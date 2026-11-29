#include "ps5buddy/backend.hpp"
#include "ps5buddy/http_client.hpp"
#include "ps5buddy/resampler.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace ps5buddy {

namespace {

std::string trim_whitespace(std::string s) {
    auto not_ws = [](unsigned char c) { return c > ' '; };
    while (!s.empty() && !not_ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && !not_ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

// Strip <think>...</think> reasoning blocks (e.g. Qwen3) and Markdown symbols so TTS speaks cleanly
std::string sanitize_for_tts(const std::string& in) {
    std::string no_think = in;
    while (true) {
        const size_t s = no_think.find("<think>");
        if (s == std::string::npos) break;
        const size_t e = no_think.find("</think>", s + 7);
        if (e == std::string::npos) {
            no_think.erase(s);
            break;
        }
        no_think.erase(s, (e + 8) - s);
    }

    std::string out;
    out.reserve(no_think.size());
    for (char c : no_think) {
        if (c == '*' || c == '`' || c == '#') continue;
        if (c == '\n' || c == '\r') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return trim_whitespace(out);
}

// Soft peak-normalization (AGC) before ASR: DualSense USB mic on Windows is often ~-30 dBFS;
// boosting utterance peaks up to -2.5 dBFS (capped at 12x gain) markedly improves Polish ASR.
std::vector<int16_t> normalize_utterance_for_asr(const std::vector<int16_t>& pcm) {
    if (pcm.empty()) return {};
    int32_t peak = 0;
    for (int16_t s : pcm) {
        const int32_t a = (s < 0) ? -static_cast<int32_t>(s) : static_cast<int32_t>(s);
        if (a > peak) peak = a;
    }
    if (peak < 120) {
        return pcm; // Pure silence; don't amplify noise floor
    }
    constexpr float kTargetPeak = 24576.0f; // -2.5 dBFS
    float gain = kTargetPeak / static_cast<float>(peak);
    gain = std::clamp(gain, 1.0f, 12.0f);
    if (gain <= 1.05f) {
        return pcm;
    }

    std::vector<int16_t> out(pcm.size());
    for (size_t i = 0; i < pcm.size(); ++i) {
        const float v = static_cast<float>(pcm[i]) * gain;
        out[i] = static_cast<int16_t>(std::clamp(v, -32768.0f, 32767.0f));
    }
    return out;
}

// Turn-based high-intelligence voice cascade backend (fits 6 GB VRAM + Polish support):
//   DualSense VAD utterance -> speech.cpp ASR (/v1/audio/transcriptions)
//                           -> Ollama LLM (/api/chat, rolling memory)
//                           -> TTS (/v1/audio/speech: Polish SAPI/Piper bridge or speech.cpp TTS)
// Keeps PS5Buddy daemon under ~15 MB RAM and supports instant user barge-in cancellation.
class CascadeBackend final : public IDialogueBackend {
public:
    explicit CascadeBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {}
    ~CascadeBackend() override { stop(); }

    bool start(AudioOutputCallback on_audio_out,
               TextTranscriptCallback on_text_out,
               StateChangeCallback on_state_change) override {
        stop();
        on_audio_out_ = std::move(on_audio_out);
        on_text_out_ = std::move(on_text_out);
        on_state_change_ = std::move(on_state_change);

        running_.store(true);
        cancel_playback_.store(false);
        in_utterance_ = false;
        silence_frames_ = 0;
        speech_frames_ = 0;
        preroll_.clear();
        utterance_pcm_.clear();

        set_state(BackendState::Ready);
        worker_ = std::thread([this]() { worker_loop(); });
        return true;
    }

    void stop() override {
        running_.store(false);
        cancel_playback_.store(true);
        queue_cv_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
        set_state(BackendState::Disconnected);
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool speech_detected) override {
        if (!pcm24k_mono || sample_count == 0 || !running_.load()) {
            return false;
        }

        // Barge-in: if user speaks loudly while TTS playback is streaming, cancel remaining audio
        if (speech_detected && playing_tts_.load(std::memory_order_relaxed)) {
            cancel_playback_.store(true, std::memory_order_relaxed);
        }

        const int end_silence_frames = std::max(2, cfg_.cascade_end_silence_frames);
        const size_t max_utterance_samples =
            static_cast<size_t>(std::max(3, cfg_.cascade_max_utterance_sec)) * kHaruSampleRate;

        if (!in_utterance_) {
            if (speech_detected) {
                in_utterance_ = true;
                silence_frames_ = 0;
                speech_frames_ = 1;
                utterance_pcm_.clear();
                // Prepend pre-roll frames (~400 ms) so opening syllables are never clipped
                for (const auto& pre : preroll_) {
                    utterance_pcm_.insert(utterance_pcm_.end(), pre.begin(), pre.end());
                }
                preroll_.clear();
                utterance_pcm_.insert(utterance_pcm_.end(), pcm24k_mono, pcm24k_mono + sample_count);
            } else {
                preroll_.emplace_back(pcm24k_mono, pcm24k_mono + sample_count);
                while (preroll_.size() > 4) {
                    preroll_.pop_front();
                }
            }
        } else {
            utterance_pcm_.insert(utterance_pcm_.end(), pcm24k_mono, pcm24k_mono + sample_count);
            if (speech_detected) {
                ++speech_frames_;
                silence_frames_ = 0;
            } else {
                ++silence_frames_;
            }

            const bool phrase_done = (silence_frames_ >= end_silence_frames) ||
                                     (utterance_pcm_.size() >= max_utterance_samples);
            if (phrase_done) {
                in_utterance_ = false;
                if (speech_frames_ >= 2 && utterance_pcm_.size() >= kHaruFrameSamples * 2) {
                    enqueue_utterance(std::move(utterance_pcm_));
                }
                utterance_pcm_.clear();
                silence_frames_ = 0;
                speech_frames_ = 0;
            }
        }
        return true;
    }

    void on_memory_pressure(bool /*low_memory*/) override {
        // Cascade client stays tiny (<15 MB RSS); heavy inference runs on LAN/local servers.
    }

    BackendState state() const noexcept override { return state_.load(); }

    std::string name() const override {
        return "cascade (ASR=" + cfg_.asr_host + ":" + std::to_string(cfg_.asr_port) +
               " -> LLM=" + cfg_.llm_model + "@" + cfg_.llm_host + ":" + std::to_string(cfg_.llm_port) +
               " -> TTS=" + cfg_.tts_host + ":" + std::to_string(cfg_.tts_port) + ")";
    }

private:
    struct ChatTurn {
        std::string role;
        std::string content;
    };

    void set_state(BackendState st) {
        const BackendState prev = state_.exchange(st);
        if (prev != st && on_state_change_) {
            on_state_change_(st);
        }
    }

    void enqueue_utterance(std::vector<int16_t> pcm) {
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            // Keep only the freshest utterance so replies never fall behind
            while (pending_utterances_.size() >= 2) {
                pending_utterances_.pop_front();
            }
            pending_utterances_.push_back(std::move(pcm));
        }
        queue_cv_.notify_one();
    }

    void worker_loop() {
        while (running_.load()) {
            std::vector<int16_t> utt;
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait(lock, [this]() {
                    return !running_.load() || !pending_utterances_.empty();
                });
                if (!running_.load()) break;
                utt = std::move(pending_utterances_.front());
                pending_utterances_.pop_front();
            }
            process_utterance(utt);
        }
    }

    void process_utterance(const std::vector<int16_t>& pcm24k) {
        using clock = std::chrono::steady_clock;

        // 1. Speech-to-Text (ASR via speech.cpp /v1/audio/transcriptions)
        const auto t0 = clock::now();
        const std::vector<int16_t> norm_pcm = normalize_utterance_for_asr(pcm24k);
        std::vector<uint8_t> wav_bytes = encode_wav_pcm16(
            norm_pcm.data(), norm_pcm.size(), kHaruSampleRate, kHaruChannels);

        std::vector<MultipartPart> parts;
        parts.push_back(MultipartPart{"file", "utterance.wav", "audio/wav", std::move(wav_bytes)});
        if (!cfg_.language.empty() && cfg_.language != "auto") {
            const std::string& lang = cfg_.language;
            parts.push_back(MultipartPart{"language", "", "",
                std::vector<uint8_t>(lang.begin(), lang.end())});
        }
        const std::string rf = "json";
        parts.push_back(MultipartPart{"response_format", "", "",
            std::vector<uint8_t>(rf.begin(), rf.end())});

        const HttpResponse asr_resp = http_post_multipart(
            cfg_.asr_host, cfg_.asr_port, cfg_.asr_path, parts, 20000);
        const auto t1 = clock::now();

        if (!asr_resp.ok()) {
            std::fprintf(stderr, "[Cascade][ASR] Error (HTTP %d): %s %s\n",
                         asr_resp.status_code, asr_resp.error.c_str(),
                         asr_resp.body_as_string().c_str());
            return;
        }

        std::string user_text;
        if (!json_extract_string(asr_resp.body_as_string(), "text", user_text)) {
            return;
        }
        user_text = trim_whitespace(user_text);
        if (user_text.size() < 2) {
            return; // Ignore background noise / empty transcriptions
        }

        std::printf("\n[Ty] %s\n", user_text.c_str());
        std::fflush(stdout);

        // 2. Conversational LLM (Ollama /api/chat with rolling history)
        history_.push_back({"user", user_text});
        while (history_.size() > 12) {
            history_.pop_front();
        }

        std::ostringstream req;
        req << "{\"model\":\"" << json_escape_utf8(cfg_.llm_model) << "\""
            << ",\"stream\":false"
            << ",\"keep_alive\":\"10m\""
            << ",\"options\":{\"num_ctx\":4096,\"num_predict\":180,\"temperature\":" << cfg_.temperature << "}"
            << ",\"messages\":[";
        req << "{\"role\":\"system\",\"content\":\"" << json_escape_utf8(cfg_.cascade_system_prompt) << "\"}";
        for (const auto& turn : history_) {
            req << ",{\"role\":\"" << turn.role << "\",\"content\":\""
                << json_escape_utf8(turn.content) << "\"}";
        }
        req << "]}";

        const HttpResponse llm_resp = http_post_json(
            cfg_.llm_host, cfg_.llm_port, cfg_.llm_path, req.str(), 60000);
        const auto t2 = clock::now();

        if (!llm_resp.ok()) {
            std::fprintf(stderr, "[Cascade][LLM] Error (HTTP %d): %s %s\n",
                         llm_resp.status_code, llm_resp.error.c_str(),
                         llm_resp.body_as_string().c_str());
            return;
        }

        std::string reply_text;
        const std::string llm_body = llm_resp.body_as_string();
        if (!json_extract_nested_string(llm_body, "message", "content", reply_text)) {
            (void)json_extract_string(llm_body, "content", reply_text);
        }
        reply_text = sanitize_for_tts(reply_text);
        if (reply_text.empty()) {
            return;
        }

        history_.push_back({"assistant", reply_text});
        if (on_text_out_) {
            on_text_out_(" " + reply_text);
        }

        // 3. Text-to-Speech (TTS via /v1/audio/speech -> WAV -> 24 kHz mono PCM16)
        std::ostringstream tts_req;
        tts_req << "{\"model\":\"tts\""
                << ",\"input\":\"" << json_escape_utf8(reply_text) << "\""
                << ",\"voice\":\"" << json_escape_utf8(cfg_.tts_voice) << "\""
                << ",\"language\":\"" << json_escape_utf8(cfg_.language) << "\""
                << ",\"response_format\":\"wav\"}";

        const HttpResponse tts_resp = http_post_json(
            cfg_.tts_host, cfg_.tts_port, cfg_.tts_path, tts_req.str(), 30000);
        const auto t3 = clock::now();

        const auto asr_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
        const auto llm_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
        const auto tts_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count();
        if (cfg_.verbose) {
            std::printf("[Cascade] ASR=%lldms | LLM=%lldms | TTS=%lldms\n",
                        static_cast<long long>(asr_ms),
                        static_cast<long long>(llm_ms),
                        static_cast<long long>(tts_ms));
            std::fflush(stdout);
        }

        if (!tts_resp.ok()) {
            std::fprintf(stderr, "[Cascade][TTS] Error (HTTP %d): %s\n",
                         tts_resp.status_code, tts_resp.error.c_str());
            return;
        }

        DecodedWav wav{};
        if (!decode_wav_pcm16(tts_resp.body.data(), tts_resp.body.size(), wav)) {
            std::fprintf(stderr, "[Cascade][TTS] Failed to decode WAV (%zu bytes)\n",
                         tts_resp.body.size());
            return;
        }

        // Resample decoded TTS WAV to PS5Buddy's 24 kHz mono pipeline rate
        const size_t in_frames = wav.pcm16.size() / wav.channels;
        std::vector<int16_t> pcm24_out;
        if (wav.sample_rate == kHaruSampleRate && wav.channels == 1) {
            pcm24_out = std::move(wav.pcm16);
        } else {
            AudioResampler rs(wav.sample_rate, wav.channels, kHaruSampleRate, 1);
            const size_t est_out =
                (in_frames * kHaruSampleRate + wav.sample_rate - 1) / wav.sample_rate + 64;
            pcm24_out.resize(est_out, 0);
            const size_t got = rs.process(wav.pcm16.data(), in_frames, pcm24_out.data(), est_out);
            pcm24_out.resize(got);
        }

        // Stream in 133 ms paced chunks so user barge-in can interrupt playback cleanly
        cancel_playback_.store(false, std::memory_order_relaxed);
        playing_tts_.store(true, std::memory_order_relaxed);
        for (size_t off = 0; off < pcm24_out.size() && running_.load(); off += kHaruFrameSamples) {
            if (cancel_playback_.load(std::memory_order_relaxed)) {
                break;
            }
            const size_t chunk = std::min(kHaruFrameSamples, pcm24_out.size() - off);
            if (on_audio_out_) {
                on_audio_out_(pcm24_out.data() + off, chunk);
            }
            // Pace slightly faster than real-time so playback ring never underruns
            std::this_thread::sleep_for(std::chrono::milliseconds(90));
        }
        playing_tts_.store(false, std::memory_order_relaxed);
    }

    DaemonConfig cfg_;
    AudioOutputCallback on_audio_out_;
    TextTranscriptCallback on_text_out_;
    StateChangeCallback on_state_change_;

    std::atomic<bool> running_{false};
    std::atomic<bool> playing_tts_{false};
    std::atomic<bool> cancel_playback_{false};
    std::atomic<BackendState> state_{BackendState::Disconnected};

    // VAD utterance framing (accessed only from VoiceDaemon::worker_loop)
    bool in_utterance_ = false;
    int  silence_frames_ = 0;
    int  speech_frames_ = 0;
    std::deque<std::vector<int16_t>> preroll_;
    std::vector<int16_t> utterance_pcm_;

    // Async ASR->LLM->TTS worker queue
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::deque<std::vector<int16_t>> pending_utterances_;
    std::deque<ChatTurn> history_;
    std::thread worker_;
};

} // namespace

std::unique_ptr<IDialogueBackend> create_cascade_backend(const DaemonConfig& cfg) {
    return std::make_unique<CascadeBackend>(cfg);
}

} // namespace ps5buddy
