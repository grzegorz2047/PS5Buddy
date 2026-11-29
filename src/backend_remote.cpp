#include "ps5buddy/backend.hpp"
#include "ps5buddy/ws_client.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace ps5buddy {

namespace {

std::string json_escape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (char c : in) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

bool extract_json_string_field(const std::string& json, const char* key, std::string& out) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return false;
    std::string val;
    for (size_t i = pos + 1; i < json.size(); ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            const char next = json[++i];
            if (next == 'n') val.push_back('\n');
            else if (next == 'r') val.push_back('\r');
            else if (next == 't') val.push_back('\t');
            else val.push_back(next);
        } else if (json[i] == '"') {
            out = std::move(val);
            return true;
        } else {
            val.push_back(json[i]);
        }
    }
    return false;
}

// Thin LAN WebSocket backend implementing speech.cpp 0.11.x `/v1/dialogue` wire protocol:
//   1. Client connects -> sends {"type":"start","language":...,"persona":...,"max_seconds":...}
//   2. Server runs prompt -> sends {"type":"started","sample_rate":24000,"frame_samples":3200}
//      followed by initial model audio frame (binary PCM16 LE mono).
//   3. Full-duplex streaming: client sends raw binary PCM16 frames; server replies with optional
//      {"type":"text","text":"..."} + binary PCM16 frames.
//   4. Graceful shutdown sends {"type":"hang_up"}.
class RemoteWsBackend final : public IDialogueBackend {
public:
    explicit RemoteWsBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {}
    ~RemoteWsBackend() override { stop(); }

    bool start(AudioOutputCallback on_audio_out,
               TextTranscriptCallback on_text_out,
               StateChangeCallback on_state_change) override {
        stop();
        on_audio_out_ = std::move(on_audio_out);
        on_text_out_ = std::move(on_text_out);
        on_state_change_ = std::move(on_state_change);

        running_.store(true);
        set_state(BackendState::Connecting);
        net_thread_ = std::thread([this]() { network_loop(); });
        return true;
    }

    void stop() override {
        running_.store(false);
        {
            std::lock_guard<std::mutex> lock(ws_mutex_);
            if (ws_.is_connected()) {
                (void)ws_.send_text("{\"type\":\"hang_up\"}");
            }
            ws_.disconnect();
        }
        if (net_thread_.joinable()) {
            net_thread_.join();
        }
        set_state(BackendState::Disconnected);
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool /*speech_detected*/) override {
        if (!pcm24k_mono || sample_count == 0 || state_.load() != BackendState::Ready) {
            return false;
        }

        std::lock_guard<std::mutex> lock(ws_mutex_);
        if (!ws_.is_connected()) {
            return false;
        }

        const auto* raw_bytes = reinterpret_cast<const uint8_t*>(pcm24k_mono);
        const size_t byte_len = sample_count * sizeof(int16_t);

        bool ok = false;
        if (cfg_.ws_framing == WsFramingMode::BinaryPcm16) {
            ok = ws_.send_binary(raw_bytes, byte_len);
        } else {
            const std::string b64 = base64_encode(raw_bytes, byte_len);
            std::ostringstream oss;
            oss << "{\"type\":\"audio\",\"sample_rate\":" << kHaruSampleRate
                << ",\"pcm16_b64\":\"" << b64 << "\"}";
            ok = ws_.send_text(oss.str());
        }

        if (!ok) {
            ws_.disconnect();
            set_state(BackendState::Disconnected);
        }
        return ok;
    }

    void on_memory_pressure(bool /*low_memory*/) override {
        // Remote backend has near-zero memory footprint (<10 MB); stays alive cleanly.
    }

    BackendState state() const noexcept override { return state_.load(); }

    std::string name() const override {
        return "remote-ws (ws://" + cfg_.remote_host + ":" +
               std::to_string(cfg_.remote_port) + cfg_.remote_path + ")";
    }

private:
    void set_state(BackendState st) {
        const BackendState prev = state_.exchange(st);
        if (prev != st && on_state_change_) {
            on_state_change_(st);
        }
    }

    bool send_start_message() {
        // Only send options declared by speech.cpp Haru-4B dialogue API (`speech.h` / `/v1/models`)
        std::ostringstream oss;
        oss << "{\"type\":\"start\"";
        if (!cfg_.language.empty()) {
            oss << ",\"language\":\"" << json_escape(cfg_.language) << "\"";
        }
        if (!cfg_.bot_name.empty()) {
            oss << ",\"name\":\"" << json_escape(cfg_.bot_name) << "\"";
        }
        if (!cfg_.bot_gender.empty()) {
            oss << ",\"gender\":\"" << json_escape(cfg_.bot_gender) << "\"";
        }
        if (!cfg_.backchannel.empty()) {
            oss << ",\"backchannel\":\"" << json_escape(cfg_.backchannel) << "\"";
        }
        if (!cfg_.situation.empty()) {
            oss << ",\"situation\":\"" << json_escape(cfg_.situation) << "\"";
        }
        if (!cfg_.persona_prompt.empty()) {
            oss << ",\"persona\":\"" << json_escape(cfg_.persona_prompt) << "\"";
        }
        if (cfg_.temperature > 0.0) {
            oss << ",\"temperature\":" << cfg_.temperature;
        }
        if (cfg_.top_k > 0) {
            oss << ",\"top_k\":" << cfg_.top_k;
        }
        if (cfg_.guidance_scale >= 1.0 && cfg_.guidance_scale <= 2.0) {
            oss << ",\"guidance_scale\":" << cfg_.guidance_scale;
        }
        if (cfg_.max_seconds > 0) {
            oss << ",\"max_seconds\":" << cfg_.max_seconds;
        }
        if (cfg_.speak_first) {
            oss << ",\"speak_first\":true";
        }
        oss << "}";

        std::lock_guard<std::mutex> lock(ws_mutex_);
        return ws_.send_text(oss.str());
    }

    void network_loop() {
        int backoff_ms = std::max(100, cfg_.reconnect_initial_ms);

        while (running_.load()) {
            set_state(BackendState::Connecting);
            bool connected = false;
            {
                std::lock_guard<std::mutex> lock(ws_mutex_);
                connected = ws_.connect(cfg_.remote_host, cfg_.remote_port, cfg_.remote_path, 2500);
            }

            if (!connected) {
                set_state(BackendState::Disconnected);
                for (int waited = 0; waited < backoff_ms && running_.load(); waited += 50) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                backoff_ms = std::min(backoff_ms * 2, cfg_.reconnect_max_ms);
                continue;
            }

            backoff_ms = std::max(100, cfg_.reconnect_initial_ms);
            if (!send_start_message()) {
                std::lock_guard<std::mutex> lock(ws_mutex_);
                ws_.disconnect();
                set_state(BackendState::Disconnected);
                continue;
            }

            // Wait for `{"type":"started",...}` (or first binary frame from simple mock servers)
            bool session_started = false;

            while (running_.load()) {
                WsFrame frame{};
                int rc = 0;
                {
                    std::lock_guard<std::mutex> lock(ws_mutex_);
                    if (!ws_.is_connected()) {
                        rc = -1;
                    } else {
                        rc = ws_.recv_frame(frame, 15);
                    }
                }

                if (rc < 0) {
                    break;
                }
                if (rc == 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    continue;
                }

                if (frame.opcode == WsOpcode::Binary && frame.payload.size() >= sizeof(int16_t)) {
                    if (!session_started) {
                        session_started = true;
                        set_state(BackendState::Ready);
                    }
                    const size_t sample_count = frame.payload.size() / sizeof(int16_t);
                    std::vector<int16_t> pcm(sample_count);
                    std::memcpy(pcm.data(), frame.payload.data(), sample_count * sizeof(int16_t));
                    if (on_audio_out_) {
                        on_audio_out_(pcm.data(), pcm.size());
                    }
                } else if (frame.opcode == WsOpcode::Text) {
                    const std::string msg(frame.payload.begin(), frame.payload.end());
                    std::string msg_type;
                    (void)extract_json_string_field(msg, "type", msg_type);

                    if (msg_type == "started") {
                        session_started = true;
                        set_state(BackendState::Ready);
                    } else if (msg_type == "text") {
                        std::string spoken;
                        if (extract_json_string_field(msg, "text", spoken) && !spoken.empty() && on_text_out_) {
                            on_text_out_(spoken);
                        }
                    } else if (msg_type == "error") {
                        std::string err_txt;
                        (void)extract_json_string_field(msg, "error", err_txt);
                        std::fprintf(stderr, "[PS5Buddy][RemoteWs] Server error: %s\n",
                                     err_txt.empty() ? msg.c_str() : err_txt.c_str());
                        break;
                    } else if (msg_type == "end") {
                        if (cfg_.verbose) {
                            std::printf("[PS5Buddy][RemoteWs] Conversation reached max_seconds; starting fresh session\n");
                        }
                        break;
                    } else {
                        // Compatibility with JSON-base64 audio servers
                        std::string b64_audio;
                        if (extract_json_string_field(msg, "pcm16_b64", b64_audio) ||
                            extract_json_string_field(msg, "audio", b64_audio)) {
                            if (!session_started) {
                                session_started = true;
                                set_state(BackendState::Ready);
                            }
                            std::vector<uint8_t> decoded;
                            if (base64_decode(b64_audio, decoded) && decoded.size() >= sizeof(int16_t)) {
                                const size_t n = decoded.size() / sizeof(int16_t);
                                std::vector<int16_t> pcm(n);
                                std::memcpy(pcm.data(), decoded.data(), n * sizeof(int16_t));
                                if (on_audio_out_) {
                                    on_audio_out_(pcm.data(), pcm.size());
                                }
                            }
                        } else if (on_text_out_ && !msg.empty()) {
                            on_text_out_(msg);
                        }
                    }
                }
            }

            {
                std::lock_guard<std::mutex> lock(ws_mutex_);
                ws_.disconnect();
            }
            set_state(BackendState::Disconnected);
        }
    }

    DaemonConfig cfg_;
    AudioOutputCallback on_audio_out_;
    TextTranscriptCallback on_text_out_;
    StateChangeCallback on_state_change_;

    WebSocketClient ws_;
    std::mutex ws_mutex_;
    std::atomic<bool> running_{false};
    std::atomic<BackendState> state_{BackendState::Disconnected};
    std::thread net_thread_;
};

} // namespace

std::unique_ptr<IDialogueBackend> create_remote_ws_backend(const DaemonConfig& cfg) {
    return std::make_unique<RemoteWsBackend>(cfg);
}

} // namespace ps5buddy
