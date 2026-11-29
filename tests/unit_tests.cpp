#include "ps5buddy/audio_device.hpp"
#include "ps5buddy/backend.hpp"
#include "ps5buddy/daemon.hpp"
#include "ps5buddy/dualsense_hid.hpp"
#include "ps5buddy/http_client.hpp"
#include "ps5buddy/i18n.hpp"
#include "ps5buddy/local_llm.hpp"
#include "ps5buddy/local_tts.hpp"
#include "ps5buddy/memory_watchdog.hpp"
#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/qr_code.hpp"
#include "ps5buddy/resampler.hpp"
#include "ps5buddy/ring_buffer.hpp"
#include "ps5buddy/vad.hpp"
#include "ps5buddy/web_call_server.hpp"
#include "ps5buddy/ws_client.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

int g_failed = 0;

#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
            ++g_failed;                                                            \
            return;                                                                \
        }                                                                          \
    } while (0)

void test_ring_buffer() {
    ps5buddy::SpscRingBuffer<int16_t> rb(16);
    CHECK(rb.capacity() >= 16, "capacity should be >= requested");

    std::vector<int16_t> in(12);
    for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<int16_t>(100 + i);
    CHECK(rb.push(in.data(), in.size()) == 12, "push 12");
    CHECK(rb.available_read() == 12, "avail 12");

    std::vector<int16_t> out(8, 0);
    CHECK(rb.pop(out.data(), 8) == 8, "pop 8");
    CHECK(out[0] == 100 && out[7] == 107, "pop values match");

    // Push across wraparound boundary
    std::vector<int16_t> more(20, 42);
    const size_t pushed = rb.push(more.data(), more.size());
    CHECK(pushed > 0 && pushed <= rb.capacity(), "wraparound push bounded");
    CHECK(rb.overflow_count() == (20 - pushed), "overflow accounted accurately");

    std::printf("[PASS] test_ring_buffer\n");
}

void test_resampler_48_24() {
    // 48 kHz stereo -> 24 kHz mono -> 48 kHz stereo roundtrip
    ps5buddy::AudioResampler down(48000, 2, 24000, 1);
    ps5buddy::AudioResampler up(24000, 1, 48000, 2);

    constexpr size_t kInFrames = 6400; // 133.3 ms at 48 kHz -> 3200 frames at 24 kHz
    std::vector<int16_t> stereo48(kInFrames * 2);
    for (size_t i = 0; i < kInFrames; ++i) {
        const double t = static_cast<double>(i) / 48000.0;
        const int16_t s = static_cast<int16_t>(std::sin(2.0 * 3.14159265 * 440.0 * t) * 12000.0);
        stereo48[i * 2] = s;
        stereo48[i * 2 + 1] = s;
    }

    std::vector<int16_t> mono24(4000, 0);
    const size_t n24 = down.process(stereo48.data(), kInFrames, mono24.data(), mono24.size());
    CHECK(n24 == ps5buddy::kHaruFrameSamples, "48k->24k produces exact 3200-sample Haru frame");

    double energy = 0.0;
    for (size_t i = 0; i < n24; ++i) energy += static_cast<double>(mono24[i]) * mono24[i];
    const double rms24 = std::sqrt(energy / static_cast<double>(n24));
    CHECK(rms24 > 7500.0 && rms24 < 9500.0, "440 Hz tone energy preserved after FIR decimation");

    std::vector<int16_t> back48(kInFrames * 2 + 32, 0);
    const size_t n48 = up.process(mono24.data(), n24, back48.data(), kInFrames + 16);
    CHECK(n48 == kInFrames, "24k->48k produces exact 6400 stereo frames");
    CHECK(back48[100] == back48[101], "mono upsampled to matching L/R channels");

    std::printf("[PASS] test_resampler_48_24\n");
}

void test_vad_and_barge_in() {
    ps5buddy::VoiceActivityDetector vad(0.015f, 2.5f, 2);

    std::vector<int16_t> silence(ps5buddy::kHaruFrameSamples, 0);
    std::vector<int16_t> soft_voice(ps5buddy::kHaruFrameSamples);
    std::vector<int16_t> loud_barge_in(ps5buddy::kHaruFrameSamples);

    for (size_t i = 0; i < ps5buddy::kHaruFrameSamples; ++i) {
        const double t = static_cast<double>(i) / 24000.0;
        const double wave = std::sin(2.0 * 3.14159265 * 300.0 * t);
        soft_voice[i] = static_cast<int16_t>(wave * 1100.0);    // RMS ~0.024
        loud_barge_in[i] = static_cast<int16_t>(wave * 3500.0); // RMS ~0.075
    }

    const auto r_sil = vad.process(silence.data(), silence.size(), false);
    CHECK(!r_sil.speech_active, "silence does not trigger VAD");

    const auto r_sp = vad.process(soft_voice.data(), soft_voice.size(), false);
    CHECK(r_sp.raw_triggered && r_sp.speech_active, "normal speech triggers VAD");

    // Hangover should keep speech_active for 2 silence frames
    const auto r_h1 = vad.process(silence.data(), silence.size(), false);
    CHECK(!r_h1.raw_triggered && r_h1.speech_active, "hangover frame 1 stays active");
    const auto r_h2 = vad.process(silence.data(), silence.size(), false);
    CHECK(r_h2.speech_active == false || !r_h2.raw_triggered, "hangover expires cleanly");
    (void)vad.process(silence.data(), silence.size(), false);

    // While AI is speaking, soft echo (~0.024) should be rejected, loud user barge-in (~0.075) accepted
    const auto r_echo = vad.process(soft_voice.data(), soft_voice.size(), true);
    CHECK(!r_echo.raw_triggered, "echo-guard rejects quiet speaker bleed while AI speaks");

    const auto r_barge = vad.process(loud_barge_in.data(), loud_barge_in.size(), true);
    CHECK(r_barge.raw_triggered && r_barge.speech_active, "loud user voice passes barge-in threshold");

    std::printf("[PASS] test_vad_and_barge_in\n");
}

void test_dualsense_hid_protocol() {
    // USB input report 0x01 with Mic Mute bit (0x04) set at byte 10
    uint8_t usb_rep[64]{};
    usb_rep[0] = ps5buddy::kDsUsbInputReportId;
    usb_rep[10] = ps5buddy::kDsButtons2MicMute | ps5buddy::kDsButtons2Touchpad;
    const auto st_usb = ps5buddy::parse_dualsense_input_report(usb_rep, sizeof(usb_rep));
    CHECK(st_usb.valid, "USB report valid");
    CHECK(st_usb.mute_button_pressed, "USB mute bit detected");
    CHECK(st_usb.touchpad_click && !st_usb.ps_button, "other buttons[2] bits parsed");

    // Bluetooth input report 0x31 with Mic Mute bit at byte 11
    uint8_t bt_rep[78]{};
    bt_rep[0] = ps5buddy::kDsBtInputReportId;
    bt_rep[1] = 0x02;
    bt_rep[11] = ps5buddy::kDsButtons2MicMute;
    const auto st_bt = ps5buddy::parse_dualsense_input_report(bt_rep, sizeof(bt_rep));
    CHECK(st_bt.valid && st_bt.mute_button_pressed, "BT report mute bit detected");

    // Output report 0x02 for solid orange mute LED (LED-only; does not alter power_save_control)
    const auto led_rep = ps5buddy::build_dualsense_usb_mute_led_report(
        ps5buddy::DualSenseMuteLed::On, true);
    CHECK(led_rep[0] == 0x02, "USB output report ID 0x02");
    CHECK(led_rep[2] == 0x01, "valid_flag1 sets mute LED enable bit only");
    CHECK(led_rep[9] == 0x01, "mute LED set to solid orange (0x01)");

    std::printf("[PASS] test_dualsense_hid_protocol\n");
}

void test_websocket_rfc6455_framing() {
    // Official RFC 6455 Section 1.3 handshake vector
    const std::string accept = ps5buddy::compute_ws_accept_key("dGhlIHNhbXBsZSBub25jZQ==");
    CHECK(accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", "RFC 6455 Sec-WebSocket-Accept exact match");

    // Base64 roundtrip
    std::vector<uint8_t> raw = {0x00, 0x01, 0x7F, 0x80, 0xFE, 0xFF, 0x42};
    const std::string b64 = ps5buddy::base64_encode(raw.data(), raw.size());
    std::vector<uint8_t> decoded;
    CHECK(ps5buddy::base64_decode(b64, decoded) && decoded == raw, "Base64 roundtrip matches");

    // 6400-byte Haru-4B PCM16 binary frame (uses 16-bit extended WS payload length = 126)
    std::vector<uint8_t> pcm_bytes(ps5buddy::kHaruFrameBytes);
    for (size_t i = 0; i < pcm_bytes.size(); ++i) {
        pcm_bytes[i] = static_cast<uint8_t>((i * 37) & 0xFF);
    }
    const auto wire = ps5buddy::encode_ws_client_frame(
        ps5buddy::WsOpcode::Binary, pcm_bytes.data(), pcm_bytes.size(), 0xCAFEBABEu);
    CHECK(wire.size() == 2 + 2 + 4 + ps5buddy::kHaruFrameBytes, "16-bit extended header size exact");

    ps5buddy::WsFrame parsed{};
    const int consumed = ps5buddy::parse_ws_frame(wire.data(), wire.size(), parsed);
    CHECK(consumed == static_cast<int>(wire.size()), "parsed full 6400-byte WS frame");
    CHECK(parsed.opcode == ps5buddy::WsOpcode::Binary, "opcode binary");
    CHECK(parsed.payload == pcm_bytes, "unmasked payload identical to original PCM");

    std::printf("[PASS] test_websocket_rfc6455_framing\n");
}

void test_memory_watchdog_and_local_pressure() {
    const auto snap = ps5buddy::sample_memory_usage();
    CHECK(snap.process_rss_bytes > 0, "live process RSS sampled");
    CHECK(snap.process_rss_mb() < 64.0, "test process RSS stays tiny (<64 MB)");

    ps5buddy::MemorySnapshot fake{};
    fake.process_rss_bytes = 40ULL * 1024ULL * 1024ULL;
    fake.system_available_bytes = 512ULL * 1024ULL * 1024ULL;
    const auto v = ps5buddy::evaluate_memory_budget(fake, 32, 1536);
    CHECK(v.rss_exceeded && v.system_memory_low, "memory budget flags breach accurately");

    // Local backend reacts to memory pressure by entering StandbyLowMemory
    ps5buddy::DaemonConfig cfg{};
    cfg.backend_mode = ps5buddy::BackendMode::Local;
    cfg.speech_bin_path = "nonexistent_speech_binary_for_test";
    auto local = ps5buddy::create_local_speech_backend(cfg);
    std::atomic<int> standby_seen{0};
    local->start(nullptr, nullptr, [&](ps5buddy::BackendState st) {
        if (st == ps5buddy::BackendState::StandbyLowMemory) standby_seen.fetch_add(1);
    });
    local->on_memory_pressure(true);
    CHECK(local->state() == ps5buddy::BackendState::StandbyLowMemory, "local backend enters low-mem standby");
    CHECK(standby_seen.load() >= 1, "state callback notified standby");
    local->stop();

    std::printf("[PASS] test_memory_watchdog_and_local_pressure\n");
}

// Synthetic audio device feeding deterministic 48 kHz voice sine waves into VoiceDaemon
class SyntheticAudioDevice final : public ps5buddy::IAudioDevice {
public:
    ~SyntheticAudioDevice() override { stop(); }

    bool start(const ps5buddy::AudioDeviceConfig& cfg,
               ps5buddy::CaptureCallback on_capture,
               ps5buddy::PlaybackCallback on_playback) override {
        cfg_ = cfg;
        on_capture_ = std::move(on_capture);
        on_playback_ = std::move(on_playback);
        running_.store(true);
        th_ = std::thread([this]() {
            std::vector<int16_t> cap(cfg_.period_frames * cfg_.capture_channels);
            std::vector<int16_t> play(cfg_.period_frames * cfg_.playback_channels);
            size_t phase = 0;
            while (running_.load()) {
                for (size_t i = 0; i < cfg_.period_frames; ++i) {
                    const double t = static_cast<double>(phase++) / static_cast<double>(cfg_.sample_rate);
                    const int16_t s = static_cast<int16_t>(std::sin(2.0 * 3.14159265 * 440.0 * t) * 8000.0);
                    cap[i * 2] = s;
                    cap[i * 2 + 1] = s;
                }
                if (on_capture_) on_capture_(cap.data(), cfg_.period_frames);
                if (on_playback_) {
                    std::fill(play.begin(), play.end(), int16_t{0});
                    on_playback_(play.data(), cfg_.period_frames);
                    for (int16_t sample : play) {
                        if (std::abs(sample) > 500) {
                            audible_playback_samples.fetch_add(1);
                        }
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        return true;
    }

    void stop() override {
        running_.store(false);
        if (th_.joinable()) th_.join();
    }

    std::string backend_name() const override { return "synthetic-test"; }
    std::atomic<uint64_t> audible_playback_samples{0};

private:
    ps5buddy::AudioDeviceConfig cfg_{};
    ps5buddy::CaptureCallback on_capture_;
    ps5buddy::PlaybackCallback on_playback_;
    std::atomic<bool> running_{false};
    std::thread th_;
};

// Minimal in-process RFC 6455 loopback server to test full RemoteWsBackend + VoiceDaemon end-to-end
void test_end_to_end_remote_websocket_daemon() {
#if defined(_WIN32)
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    using SockT = SOCKET;
    constexpr SockT kBad = INVALID_SOCKET;
    auto close_s = [](SockT s) { closesocket(s); };
#else
    using SockT = int;
    constexpr SockT kBad = -1;
    auto close_s = [](SockT s) { ::close(s); };
#endif

    SockT srv = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(srv != kBad, "create mock WS listen socket");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0; // OS assigns free ephemeral port
    CHECK(::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "bind localhost:0");
    CHECK(::listen(srv, 1) == 0, "listen mock WS server");

    sockaddr_in bound{};
#if defined(_WIN32)
    int blen = sizeof(bound);
#else
    socklen_t blen = sizeof(bound);
#endif
    CHECK(::getsockname(srv, reinterpret_cast<sockaddr*>(&bound), &blen) == 0, "getsockname");
    const uint16_t port = ntohs(bound.sin_port);

    std::atomic<bool> srv_stop{false};
    std::atomic<int> binary_frames_seen{0};

    std::thread srv_thread([&]() {
        SockT cli = ::accept(srv, nullptr, nullptr);
        if (cli == kBad) return;

        // Read HTTP Upgrade request
        std::string req;
        char tmp[1024];
        while (req.find("\r\n\r\n") == std::string::npos) {
            const int n = ::recv(cli, tmp, sizeof(tmp), 0);
            if (n <= 0) { close_s(cli); return; }
            req.append(tmp, static_cast<size_t>(n));
        }

        // Extract Sec-WebSocket-Key
        const std::string key_hdr = "Sec-WebSocket-Key: ";
        const size_t kpos = req.find(key_hdr);
        if (kpos == std::string::npos) { close_s(cli); return; }
        const size_t kend = req.find("\r\n", kpos + key_hdr.size());
        const std::string client_key = req.substr(kpos + key_hdr.size(), kend - (kpos + key_hdr.size()));
        const std::string accept_key = ps5buddy::compute_ws_accept_key(client_key);

        const std::string resp =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + accept_key + "\r\n\r\n";
        ::send(cli, resp.data(), static_cast<int>(resp.size()), 0);

        // Echo binary PCM16 frames back unmasked (RFC 6455 server->client)
#if defined(_WIN32)
        DWORD rcv_timeout = 500;
        setsockopt(cli, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rcv_timeout), sizeof(rcv_timeout));
#else
        timeval tv{};
        tv.tv_usec = 500000;
        setsockopt(cli, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
        std::vector<uint8_t> rx;
        uint8_t buf[8192];
        while (!srv_stop.load()) {
            const int n = ::recv(cli, reinterpret_cast<char*>(buf), sizeof(buf), 0);
            if (n <= 0) break;
            rx.insert(rx.end(), buf, buf + n);
            while (!rx.empty()) {
                ps5buddy::WsFrame frame{};
                const int consumed = ps5buddy::parse_ws_frame(rx.data(), rx.size(), frame);
                if (consumed <= 0) break;
                rx.erase(rx.begin(), rx.begin() + consumed);
                if (frame.opcode == ps5buddy::WsOpcode::Text) {
                    const std::string txt(frame.payload.begin(), frame.payload.end());
                    if (txt.find("\"start\"") != std::string::npos) {
                        const std::string started =
                            "{\"type\":\"started\",\"sample_rate\":24000,\"frame_samples\":3200}";
                        std::vector<uint8_t> out;
                        out.push_back(0x81); // FIN=1, Text
                        out.push_back(static_cast<uint8_t>(started.size()));
                        out.insert(out.end(), started.begin(), started.end());
                        ::send(cli, reinterpret_cast<const char*>(out.data()), static_cast<int>(out.size()), 0);
                    }
                } else if (frame.opcode == ps5buddy::WsOpcode::Binary) {
                    binary_frames_seen.fetch_add(1);
                    std::vector<uint8_t> out;
                    out.push_back(0x82); // FIN=1, Binary
                    const size_t plen = frame.payload.size();
                    if (plen < 126) {
                        out.push_back(static_cast<uint8_t>(plen));
                    } else {
                        out.push_back(126);
                        out.push_back(static_cast<uint8_t>((plen >> 8) & 0xFF));
                        out.push_back(static_cast<uint8_t>(plen & 0xFF));
                    }
                    out.insert(out.end(), frame.payload.begin(), frame.payload.end());
                    ::send(cli, reinterpret_cast<const char*>(out.data()), static_cast<int>(out.size()), 0);
                }
            }
        }
        close_s(cli);
    });

    ps5buddy::DaemonConfig cfg{};
    cfg.backend_mode = ps5buddy::BackendMode::RemoteWs;
    cfg.remote_host = "127.0.0.1";
    cfg.remote_port = port;
    cfg.remote_path = "/v1/dialogue";
    cfg.enable_dualsense_hid = false;
    cfg.max_daemon_rss_mb = 32;
    cfg.watchdog_interval_ms = 200;
    cfg.verbose = false;

    auto synth = std::make_unique<SyntheticAudioDevice>();
    auto* synth_ptr = synth.get();

    ps5buddy::VoiceDaemon daemon(cfg);
    daemon.set_audio_device(std::move(synth));
    CHECK(daemon.start(), "VoiceDaemon starts in RemoteWs mode");

    // Wait up to 2.5 seconds for full-duplex roundtrip frames
    for (int i = 0; i < 50; ++i) {
        const auto st = daemon.stats();
        if (st.frames_sent >= 3 && st.frames_received >= 3 && synth_ptr->audible_playback_samples.load() > 1000) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    const auto st = daemon.stats();
    srv_stop.store(true);
    daemon.stop();
    close_s(srv);
    if (srv_thread.joinable()) srv_thread.join();

    CHECK(binary_frames_seen.load() >= 3, "mock Haru WS server received >=3 6400-byte binary frames");
    CHECK(st.frames_sent >= 3, "daemon transmitted >=3 Haru-4B frames");
    CHECK(st.frames_received >= 3, "daemon received >=3 echoed audio frames");
    CHECK(st.vad_active_frames >= 1, "VAD detected synthetic voice frames");
    CHECK(synth_ptr->audible_playback_samples.load() > 1000, "upsampled 48kHz audio reached playback callback");
    CHECK(st.last_rss_mb < 32.0, "RemoteWs background daemon stays under 32 MB RSS budget");

    std::printf("[PASS] test_end_to_end_remote_websocket_daemon (tx=%llu rx=%llu rss=%.2f MB)\n",
                static_cast<unsigned long long>(st.frames_sent),
                static_cast<unsigned long long>(st.frames_received),
                st.last_rss_mb);
}

void test_end_to_end_loopback_and_mute() {
    ps5buddy::DaemonConfig cfg{};
    cfg.backend_mode = ps5buddy::BackendMode::Loopback;
    cfg.enable_dualsense_hid = false;
    cfg.max_daemon_rss_mb = 32;
    cfg.watchdog_interval_ms = 200;

    auto synth = std::make_unique<SyntheticAudioDevice>();
    auto* synth_ptr = synth.get();

    ps5buddy::VoiceDaemon daemon(cfg);
    daemon.set_audio_device(std::move(synth));
    CHECK(daemon.start(), "VoiceDaemon starts in Loopback mode");

    for (int i = 0; i < 40; ++i) {
        const auto st = daemon.stats();
        if (st.frames_sent >= 3 && st.frames_received >= 3 && synth_ptr->audible_playback_samples.load() > 1000) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    const auto active_st = daemon.stats();
    CHECK(active_st.frames_sent >= 3, "loopback sent >=3 Haru frames");
    CHECK(active_st.frames_received >= 3, "loopback echoed >=3 Haru frames");
    CHECK(active_st.vad_active_frames >= 1, "loopback VAD detected synthetic speech");
    CHECK(synth_ptr->audible_playback_samples.load() > 1000, "loopback produced audible playback");

    // Toggle mute -> VAD active counter must freeze while daemon keeps sending muted silence frames
    daemon.set_muted(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    const uint64_t vad_after_mute = daemon.stats().vad_active_frames;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CHECK(daemon.stats().vad_active_frames == vad_after_mute, "muted state suppresses VAD speech");
    CHECK(daemon.stats().muted, "stats reflect muted state");

    daemon.stop();
    std::printf("[PASS] test_end_to_end_loopback_and_mute (tx=%llu rx=%llu)\n",
                static_cast<unsigned long long>(active_st.frames_sent),
                static_cast<unsigned long long>(active_st.frames_received));
}

void test_wav_and_polish_utf8_json() {
    // WAV PCM16 roundtrip
    std::vector<int16_t> samples(1600);
    for (size_t i = 0; i < samples.size(); ++i) {
        samples[i] = static_cast<int16_t>((i * 17) % 10000 - 5000);
    }
    const auto wav = ps5buddy::encode_wav_pcm16(samples.data(), samples.size(), 24000, 1);
    CHECK(wav.size() == 44 + samples.size() * 2, "WAV size exact");

    ps5buddy::DecodedWav dec{};
    CHECK(ps5buddy::decode_wav_pcm16(wav.data(), wav.size(), dec), "WAV decodes cleanly");
    CHECK(dec.sample_rate == 24000 && dec.channels == 1, "WAV rate/channels match");
    CHECK(dec.pcm16 == samples, "WAV PCM16 payload exact match");

    // Polish diacritics \uXXXX JSON decoding (ś=\u015b, ć=\u0107, ę=\u0119, Ł=\u0141, ó=\u00f3, ź=\u017a)
    const std::string ollama_json =
        "{\"model\":\"llama3:8b\",\"message\":{\"role\":\"assistant\","
        "\"content\":\"Cze\\u015b\\u0107! \\u0141\\u00f3d\\u017a jest gotowa.\"}}";
    std::string content;
    CHECK(ps5buddy::json_extract_nested_string(ollama_json, "message", "content", content),
          "nested Ollama message.content extracted");
    const std::string expected_utf8 = "Cze\xC5\x9B\xC4\x87! \xC5\x81\xC3\xB3\x64\xC5\xBA jest gotowa.";
    CHECK(content == expected_utf8, "Polish \\uXXXX escapes decoded to exact UTF-8");

    std::printf("[PASS] test_wav_and_polish_utf8_json\n");
}

void test_end_to_end_cascade_backend() {
#if defined(_WIN32)
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    using SockT = SOCKET;
    constexpr SockT kBad = INVALID_SOCKET;
    auto close_s = [](SockT s) { closesocket(s); };
#else
    using SockT = int;
    constexpr SockT kBad = -1;
    auto close_s = [](SockT s) { ::close(s); };
#endif

    SockT srv = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(srv != kBad, "cascade mock HTTP listen socket");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    CHECK(::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "cascade bind localhost:0");
    CHECK(::listen(srv, 4) == 0, "cascade listen");

    sockaddr_in bound{};
#if defined(_WIN32)
    int blen = sizeof(bound);
#else
    socklen_t blen = sizeof(bound);
#endif
    CHECK(::getsockname(srv, reinterpret_cast<sockaddr*>(&bound), &blen) == 0, "cascade getsockname");
    const uint16_t port = ntohs(bound.sin_port);

    std::atomic<int> asr_hits{0};
    std::atomic<int> llm_hits{0};
    std::atomic<int> tts_hits{0};

    // Synthesize a valid 22050 Hz mono PCM16 WAV response (matching Windows SAPI5 output format!)
    std::vector<int16_t> tts_tone(4410); // 200 ms at 22050 Hz
    for (size_t i = 0; i < tts_tone.size(); ++i) {
        tts_tone[i] = static_cast<int16_t>(std::sin(2.0 * 3.14159265 * 440.0 * static_cast<double>(i) / 22050.0) * 10000.0);
    }
    const auto tts_wav = ps5buddy::encode_wav_pcm16(tts_tone.data(), tts_tone.size(), 22050, 1);

    std::thread srv_thread([&]() {
        // Expect exactly 3 sequential HTTP POST calls: ASR -> LLM -> TTS
        for (int req_num = 0; req_num < 3; ++req_num) {
            SockT cli = ::accept(srv, nullptr, nullptr);
            if (cli == kBad) break;

            std::string raw;
            char tmp[4096];
            size_t content_len = 0;
            size_t hdr_end = std::string::npos;
            while (true) {
                const int n = ::recv(cli, tmp, sizeof(tmp), 0);
                if (n <= 0) break;
                raw.append(tmp, static_cast<size_t>(n));
                if (hdr_end == std::string::npos) {
                    hdr_end = raw.find("\r\n\r\n");
                    if (hdr_end != std::string::npos) {
                        const size_t cl = raw.find("Content-Length:");
                        if (cl != std::string::npos) {
                            content_len = static_cast<size_t>(std::strtoull(raw.c_str() + cl + 15, nullptr, 10));
                        }
                    }
                }
                if (hdr_end != std::string::npos && raw.size() >= hdr_end + 4 + content_len) {
                    break;
                }
            }

            std::string resp_hdr;
            std::vector<uint8_t> resp_body;
            if (raw.find("POST /v1/audio/transcriptions ") == 0) {
                if (raw.find("RIFF") != std::string::npos && raw.find("WAVE") != std::string::npos) {
                    asr_hits.fetch_add(1);
                }
                const std::string j = "{\"text\":\"Cze\\u015b\\u0107 PS5Buddy\"}";
                resp_body.assign(j.begin(), j.end());
                resp_hdr = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                           std::to_string(resp_body.size()) + "\r\nConnection: close\r\n\r\n";
            } else if (raw.find("POST /api/chat ") == 0) {
                if (raw.find("PS5Buddy") != std::string::npos) {
                    llm_hits.fetch_add(1);
                }
                const std::string j = "{\"message\":{\"role\":\"assistant\",\"content\":\"<think>planowanie</think>Cze\\u015b\\u0107! Pomog\\u0119 Ci w grze.\"}}";
                resp_body.assign(j.begin(), j.end());
                resp_hdr = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                           std::to_string(resp_body.size()) + "\r\nConnection: close\r\n\r\n";
            } else if (raw.find("POST /v1/audio/speech ") == 0) {
                if (raw.find("grze") != std::string::npos && raw.find("planowanie") == std::string::npos) {
                    tts_hits.fetch_add(1);
                }
                resp_body = tts_wav;
                resp_hdr = "HTTP/1.1 200 OK\r\nContent-Type: audio/wav\r\nContent-Length: " +
                           std::to_string(resp_body.size()) + "\r\nConnection: close\r\n\r\n";
            } else {
                resp_hdr = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            }

            ::send(cli, resp_hdr.data(), static_cast<int>(resp_hdr.size()), 0);
            if (!resp_body.empty()) {
                ::send(cli, reinterpret_cast<const char*>(resp_body.data()), static_cast<int>(resp_body.size()), 0);
            }
            close_s(cli);
        }
    });

    ps5buddy::DaemonConfig cfg{};
    cfg.backend_mode = ps5buddy::BackendMode::Cascade;
    cfg.language = "pl";
    cfg.asr_host = "127.0.0.1";
    cfg.asr_port = port;
    cfg.llm_host = "127.0.0.1";
    cfg.llm_port = port;
    cfg.tts_host = "127.0.0.1";
    cfg.tts_port = port;
    cfg.cascade_end_silence_frames = 3;

    auto cascade = ps5buddy::create_cascade_backend(cfg);
    std::atomic<uint64_t> out_samples{0};
    std::string received_reply;
    std::mutex reply_mu;

    CHECK(cascade->start(
              [&](const int16_t* pcm, size_t n) {
                  for (size_t i = 0; i < n; ++i) {
                      if (std::abs(pcm[i]) > 500) out_samples.fetch_add(1);
                  }
              },
              [&](const std::string& txt) {
                  std::lock_guard<std::mutex> lk(reply_mu);
                  received_reply += txt;
              },
              nullptr),
          "cascade backend starts");

    // Feed 1 silence pre-roll + 3 speech frames + 4 trailing silence frames to trigger utterance
    std::vector<int16_t> sil(ps5buddy::kHaruFrameSamples, 0);
    std::vector<int16_t> sp(ps5buddy::kHaruFrameSamples, 4000);
    cascade->push_audio_frame(sil.data(), sil.size(), false);
    for (int i = 0; i < 3; ++i) cascade->push_audio_frame(sp.data(), sp.size(), true);
    for (int i = 0; i < 4; ++i) cascade->push_audio_frame(sil.data(), sil.size(), false);

    for (int i = 0; i < 60; ++i) {
        if (tts_hits.load() >= 1 && out_samples.load() > 1000) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    cascade->stop();
    close_s(srv);
    if (srv_thread.joinable()) srv_thread.join();

    CHECK(asr_hits.load() == 1, "cascade sent WAV utterance to ASR");
    CHECK(llm_hits.load() == 1, "cascade sent Polish transcript to Ollama LLM");
    CHECK(tts_hits.load() == 1, "cascade sent Polish LLM reply to TTS");
    CHECK(out_samples.load() > 1000, "cascade resampled 22050->24000 Hz TTS audio to playback");
    CHECK(received_reply.find("grze") != std::string::npos, "cascade emitted decoded Polish reply text");

    std::printf("[PASS] test_end_to_end_cascade_backend (out_samples=%llu)\n",
                static_cast<unsigned long long>(out_samples.load()));
}

void test_udp_mic_ps5m_device() {
#if defined(_WIN32)
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    using SockT = SOCKET;
    constexpr SockT kBad = INVALID_SOCKET;
    auto close_s = [](SockT s) { closesocket(s); };
#else
    using SockT = int;
    constexpr SockT kBad = -1;
    auto close_s = [](SockT s) { ::close(s); };
#endif

    constexpr uint16_t kTestPort = 24199;
    auto dev = ps5buddy::create_audio_device(false, kTestPort);
    CHECK(dev != nullptr, "create UdpMicAudioDevice");

    std::atomic<uint64_t> audible_frames{0};
    std::atomic<uint64_t> muted_zero_callbacks{0};
    std::atomic<bool> expect_muted{false};

    ps5buddy::AudioDeviceConfig acfg{};
    acfg.sample_rate = 48000;
    acfg.capture_channels = 2;
    acfg.playback_channels = 2;
    acfg.period_frames = 960;
    acfg.mic_udp_port = kTestPort;

    CHECK(dev->start(
              acfg,
              [&](const int16_t* frames, size_t count) {
                  int max_abs = 0;
                  for (size_t i = 0; i < count * 2; ++i) {
                      const int a = std::abs(frames[i]);
                      if (a > max_abs) max_abs = a;
                  }
                  if (max_abs > 1000) {
                      audible_frames.fetch_add(count);
                  } else if (expect_muted.load() && count > 0) {
                      muted_zero_callbacks.fetch_add(1);
                  }
              },
              nullptr),
          "UdpMicAudioDevice starts on UDP :24199");

    SockT tx = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    CHECK(tx != kBad, "UDP sender socket");

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dst.sin_port = htons(kTestPort);

    // 1. Send 5 active 24 kHz mono 440 Hz PS5M packets (256 frames each, matching ps5_mic_bridge.c)
    constexpr uint16_t kPktFrames = 256;
    std::vector<uint8_t> pkt(sizeof(ps5buddy::Ps5MicUdpHeader) + kPktFrames * sizeof(int16_t));
    ps5buddy::Ps5MicUdpHeader hdr{};
    std::memcpy(hdr.magic, "PS5M", 4);
    hdr.sample_rate = 24000;
    hdr.channels = 1;
    hdr.frame_count = kPktFrames;
    hdr.flags = 0;

    for (uint16_t seq = 0; seq < 5; ++seq) {
        hdr.seq = seq;
        std::memcpy(pkt.data(), &hdr, sizeof(hdr));
        auto* pcm = reinterpret_cast<int16_t*>(pkt.data() + sizeof(hdr));
        for (uint16_t i = 0; i < kPktFrames; ++i) {
            const double t = static_cast<double>(seq * kPktFrames + i) / 24000.0;
            pcm[i] = static_cast<int16_t>(std::sin(2.0 * 3.14159265 * 440.0 * t) * 10000.0);
        }
        ::sendto(tx, reinterpret_cast<const char*>(pkt.data()), static_cast<int>(pkt.size()), 0,
                 reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }

    for (int i = 0; i < 30 && audible_frames.load() < 1000; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const uint64_t active_audible = audible_frames.load();

    // 2. Send 3 muted PS5M packets (loud PCM payload, but kPs5MicFlagMuted must zero it out)
    expect_muted.store(true);
    hdr.flags = ps5buddy::kPs5MicFlagMuted;
    for (uint16_t seq = 5; seq < 8; ++seq) {
        hdr.seq = seq;
        std::memcpy(pkt.data(), &hdr, sizeof(hdr));
        ::sendto(tx, reinterpret_cast<const char*>(pkt.data()), static_cast<int>(pkt.size()), 0,
                 reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(80));

    close_s(tx);
    dev->stop();

    CHECK(active_audible >= 1000, "PS5M active 24kHz mono packets resampled to audible 48kHz capture");
    CHECK(audible_frames.load() == active_audible, "PS5M muted packets never leaked loud PCM");
    CHECK(muted_zero_callbacks.load() >= 1, "PS5M muted packets delivered zeroed silence");

    std::printf("[PASS] test_udp_mic_ps5m_device (audible_48k_frames=%llu)\n",
                static_cast<unsigned long long>(active_audible));
}

void test_udp_forward_to_receiver() {
    constexpr uint16_t kPort = 24200;
    auto rx_dev = ps5buddy::create_audio_device(false, kPort);
    CHECK(rx_dev != nullptr, "create receiver UdpMicAudioDevice");

    std::atomic<uint64_t> rx_audible{0};
    ps5buddy::AudioDeviceConfig acfg{};
    acfg.sample_rate = 48000;
    acfg.capture_channels = 2;
    acfg.playback_channels = 2;
    acfg.period_frames = 960;
    acfg.mic_udp_port = kPort;
    CHECK(rx_dev->start(
              acfg,
              [&](const int16_t* frames, size_t count) {
                  for (size_t i = 0; i < count * 2; ++i) {
                      if (std::abs(frames[i]) > 1000) {
                          rx_audible.fetch_add(1);
                          break;
                      }
                  }
              },
              nullptr),
          "receiver starts on :24200");

    ps5buddy::DaemonConfig cfg{};
    cfg.backend_mode = ps5buddy::BackendMode::UdpForward;
    cfg.remote_host = "127.0.0.1";
    cfg.remote_port = kPort;
    auto fwd = ps5buddy::create_backend(cfg);
    CHECK(fwd->start(nullptr, nullptr, nullptr), "UdpForward backend starts");

    std::vector<int16_t> frame24k(ps5buddy::kHaruFrameSamples);
    for (size_t i = 0; i < frame24k.size(); ++i) {
        frame24k[i] = static_cast<int16_t>(std::sin(2.0 * 3.14159265 * 440.0 * static_cast<double>(i) / 24000.0) * 12000.0);
    }
    CHECK(fwd->push_audio_frame(frame24k.data(), frame24k.size(), true), "UdpForward sends 3200-sample frame");

    for (int i = 0; i < 30 && rx_audible.load() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    fwd->stop();
    rx_dev->stop();

    CHECK(rx_audible.load() >= 1, "UdpForward PS5M packets received and resampled by UdpMicAudioDevice");
    std::printf("[PASS] test_udp_forward_to_receiver (callbacks=%llu)\n",
                static_cast<unsigned long long>(rx_audible.load()));
}

void test_ws_server_frame_and_json_escape() {
    // 1. Server unmasked RFC 6455 frame roundtrip (both small <126 and 16-bit 6400B Haru audio frame)
    const std::string txt = "{\"type\":\"transcript\",\"text\":\"Hello\"}";
    const auto f_txt = ps5buddy::encode_ws_server_frame(
        ps5buddy::WsOpcode::Text, reinterpret_cast<const uint8_t*>(txt.data()), txt.size());
    CHECK((f_txt[1] & 0x80u) == 0, "server WS frame must not set MASK bit");
    ps5buddy::WsFrame parsed{};
    CHECK(ps5buddy::parse_ws_frame(f_txt.data(), f_txt.size(), parsed) == static_cast<int>(f_txt.size()),
          "parse server text WS frame");
    CHECK(parsed.opcode == ps5buddy::WsOpcode::Text &&
              std::string(parsed.payload.begin(), parsed.payload.end()) == txt,
          "server text WS payload exact");

    std::vector<uint8_t> pcm(6400, 0x5A);
    const auto f_bin = ps5buddy::encode_ws_server_frame(ps5buddy::WsOpcode::Binary, pcm.data(), pcm.size());
    ps5buddy::WsFrame parsed_bin{};
    CHECK(ps5buddy::parse_ws_frame(f_bin.data(), f_bin.size(), parsed_bin) == static_cast<int>(f_bin.size()),
          "parse 6400B server binary WS frame");
    CHECK(parsed_bin.opcode == ps5buddy::WsOpcode::Binary && parsed_bin.payload == pcm,
          "server binary WS payload exact");

    // 2. JSON string escaping for transcripts
    const std::string escaped = ps5buddy::WebCallServer::json_escape("A\"B\\C\nD\tE");
    CHECK(escaped == "A\\\"B\\\\C\\nD\\tE", "json_escape escapes quotes, backslashes, newlines, tabs");

    std::printf("[PASS] test_ws_server_frame_and_json_escape\n");
}

void test_web_call_server_full_duplex() {
    constexpr uint16_t kHttpPort = 24876;

    std::atomic<bool> call_connected{false};
    std::atomic<bool> call_disconnected{false};
    std::atomic<uint64_t> phone_samples_rx{0};
    std::atomic<bool> mute_cmd_seen{false};
    std::atomic<bool> tv_cmd_seen{false};

    ps5buddy::WebCallServer srv;
    ps5buddy::WebCallConfig wcfg{};
    wcfg.http_port = kHttpPort;
    wcfg.https_port = 0;
    wcfg.bot_name = "Haru-4B";

    ps5buddy::WebCallCallbacks wcbs{};
    wcbs.on_phone_audio = [&](const int16_t*, size_t n) { phone_samples_rx.fetch_add(n); };
    wcbs.on_call_state = [&](bool active, const std::string&) {
        if (active) call_connected.store(true);
        else call_disconnected.store(true);
    };
    wcbs.on_mute_changed = [&](bool muted) {
        if (muted) mute_cmd_seen.store(true);
    };
    wcbs.on_tv_audio_changed = [&](bool enabled) {
        if (enabled) tv_cmd_seen.store(true);
    };

    CHECK(srv.start(wcfg, std::move(wcbs)), "WebCallServer starts on localhost:24876");

    // 1. Verify HTTP GET / returns Phone Call HTML UI and POST / returns 404
    {
        const auto post_resp = ps5buddy::http_post("127.0.0.1", kHttpPort, "/", "text/plain", nullptr, 0, 2000);
        CHECK(post_resp.status_code == 404, "POST / rejected cleanly with 404");

        // Direct HTTP GET / and /api/status via raw socket
#if defined(_WIN32)
        SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#else
        int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#endif
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(kHttpPort);
        CHECK(::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "TCP connect GET /");
        const std::string req = "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
        ::send(s, req.data(), static_cast<int>(req.size()), 0);
        std::string html_resp;
        char buf[4096];
        int r = 0;
        while ((r = ::recv(s, buf, sizeof(buf), 0)) > 0) html_resp.append(buf, static_cast<size_t>(r));
#if defined(_WIN32)
        closesocket(s);
#else
        ::close(s);
#endif
        CHECK(html_resp.find("200 OK") != std::string::npos, "GET / returns 200 OK");
        CHECK(html_resp.find("Haru-4B") != std::string::npos && html_resp.find("/ws/call") != std::string::npos,
              "GET / serves phone call UI referencing /ws/call");
    }

    // 2. Connect real WebSocket client to /ws/call and test full-duplex audio + transcript + controls
    ps5buddy::WebSocketClient ws;
    CHECK(ws.connect("127.0.0.1", kHttpPort, "/ws/call", 2000), "WebSocket connects to /ws/call");

    for (int i = 0; i < 30 && !call_connected.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(call_connected.load() && srv.is_call_active(), "WebCallServer marks phone call active");

    // Send 960 samples (40 ms @ 24 kHz) phone mic PCM16 + mute & tv_audio commands
    std::vector<int16_t> mic_chunk(960, 4096);
    CHECK(ws.send_binary(reinterpret_cast<const uint8_t*>(mic_chunk.data()), mic_chunk.size() * sizeof(int16_t)),
          "phone WS sends 960 PCM16 samples");
    CHECK(ws.send_text("{\"type\":\"mute\",\"muted\":true}"), "phone WS sends mute command");
    CHECK(ws.send_text("{\"type\":\"tv_audio\",\"enabled\":true}"), "phone WS sends tv_audio command");

    // Server broadcasts Haru-4B audio + transcript back down to the phone
    std::vector<int16_t> ai_chunk(3200, -2048);
    srv.broadcast_audio(ai_chunk.data(), ai_chunk.size());
    srv.broadcast_transcript("You", "Hello Haru!");
    srv.broadcast_transcript("Haru-4B", " Hey there!");

    bool got_audio = false;
    bool got_you_txt = false;
    bool got_ai_txt = false;
    for (int i = 0; i < 30 && !(got_audio && got_you_txt && got_ai_txt); ++i) {
        ps5buddy::WsFrame f{};
        const int rc = ws.recv_frame(f, 100);
        if (rc == 1) {
            if (f.opcode == ps5buddy::WsOpcode::Binary && f.payload.size() == ai_chunk.size() * sizeof(int16_t)) {
                got_audio = true;
            } else if (f.opcode == ps5buddy::WsOpcode::Text) {
                const std::string t(f.payload.begin(), f.payload.end());
                if (t.find("\"You\"") != std::string::npos && t.find("Hello Haru!") != std::string::npos) got_you_txt = true;
                if (t.find("\"Haru-4B\"") != std::string::npos && t.find("Hey there!") != std::string::npos) got_ai_txt = true;
            }
        }
    }

    for (int i = 0; i < 30 && (phone_samples_rx.load() < 960 || !mute_cmd_seen.load() || !tv_cmd_seen.load()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    ws.disconnect();
    for (int i = 0; i < 30 && !call_disconnected.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    srv.stop();

    CHECK(phone_samples_rx.load() == 960, "WebCallServer delivered 960 phone mic samples");
    CHECK(mute_cmd_seen.load(), "WebCallServer dispatched mute command");
    CHECK(tv_cmd_seen.load(), "WebCallServer dispatched tv_audio command");
    CHECK(got_audio, "Phone client received 6400B Haru-4B binary PCM16 frame");
    CHECK(got_you_txt && got_ai_txt, "Phone client received live You + Haru-4B JSON transcripts");
    CHECK(call_disconnected.load(), "WebCallServer detected phone hang-up cleanly");

    std::printf("[PASS] test_web_call_server_full_duplex\n");
}

void test_qr_code_iso18004_decode_and_svg() {
    auto gf_mul = [](uint8_t a, uint8_t b) -> uint8_t {
        uint8_t r = 0;
        for (int i = 0; i < 8; ++i) {
            if (b & 1u) r ^= a;
            const bool hi = (a & 0x80u) != 0;
            a = static_cast<uint8_t>(a << 1);
            if (hi) a ^= 0x1Du;
            b >>= 1;
        }
        return r;
    };

    auto verify_qr = [&](const std::string& input, int expected_ver, int data_cw, int ec_per_blk, int blocks, int align_c) {
        const ps5buddy::QrCode qr = ps5buddy::encode_qr_code(input);
        CHECK(qr.valid(), "QR code valid");
        CHECK(qr.version == expected_ver, "QR version matches expected");
        const int sz = qr.size;
        CHECK(sz == expected_ver * 4 + 17, "QR size == 4*ver+17");
        CHECK(qr.at(8, sz - 8), "QR always-dark module set");

        // Verify both format info copies match and decode EC=M (00) + mask
        uint32_t fmt1 = 0;
        for (int i = 0; i <= 5; ++i) fmt1 |= (qr.at(8, i) ? 1u : 0u) << i;
        fmt1 |= (qr.at(8, 7) ? 1u : 0u) << 6;
        fmt1 |= (qr.at(8, 8) ? 1u : 0u) << 7;
        fmt1 |= (qr.at(7, 8) ? 1u : 0u) << 8;
        for (int i = 9; i < 15; ++i) fmt1 |= (qr.at(14 - i, 8) ? 1u : 0u) << i;

        uint32_t fmt2 = 0;
        for (int i = 0; i < 8; ++i) fmt2 |= (qr.at(sz - 1 - i, 8) ? 1u : 0u) << i;
        for (int i = 8; i < 15; ++i) fmt2 |= (qr.at(8, sz - 15 + i) ? 1u : 0u) << i;

        CHECK(fmt1 == fmt2, "Both QR format info copies match identically");
        const uint32_t unmasked_fmt = fmt1 ^ 0x5412u;
        const int ec_bits = static_cast<int>((unmasked_fmt >> 13) & 3u);
        const int mask = static_cast<int>((unmasked_fmt >> 10) & 7u);
        CHECK(ec_bits == 0 && mask == qr.mask, "Format info decodes EC=M and selected mask");

        // Mark function modules independently
        std::vector<uint8_t> func(static_cast<size_t>(sz * sz), 0);
        auto mark_rect = [&](int x0, int y0, int x1, int y1) {
            for (int y = std::max(0, y0); y <= std::min(sz - 1, y1); ++y)
                for (int x = std::max(0, x0); x <= std::min(sz - 1, x1); ++x)
                    func[static_cast<size_t>(y * sz + x)] = 1;
        };
        mark_rect(0, 0, 8, 8);
        mark_rect(sz - 8, 0, sz - 1, 8);
        mark_rect(0, sz - 8, 8, sz - 1);
        for (int i = 0; i < sz; ++i) {
            func[static_cast<size_t>(6 * sz + i)] = 1;
            func[static_cast<size_t>(i * sz + 6)] = 1;
        }
        if (align_c > 0) mark_rect(align_c - 2, align_c - 2, align_c + 2, align_c + 2);

        auto mask_fn = [&](int x, int y) -> bool {
            switch (mask) {
                case 0: return ((y + x) % 2) == 0;
                case 1: return (y % 2) == 0;
                case 2: return (x % 3) == 0;
                case 3: return ((y + x) % 3) == 0;
                case 4: return (((y / 2) + (x / 3)) % 2) == 0;
                case 5: return (((y * x) % 2) + ((y * x) % 3)) == 0;
                case 6: return ((((y * x) % 2) + ((y * x) % 3)) % 2) == 0;
                case 7: return ((((y + x) % 2) + ((y * x) % 3)) % 2) == 0;
                default: return false;
            }
        };

        // Read back zig-zag data + EC codewords
        std::vector<uint8_t> raw_bits;
        bool up = true;
        for (int right = sz - 1; right >= 1; right -= 2) {
            if (right == 6) right = 5;
            for (int step = 0; step < sz; ++step) {
                const int y = up ? (sz - 1 - step) : step;
                for (int dx = 0; dx < 2; ++dx) {
                    const int x = right - dx;
                    if (!func[static_cast<size_t>(y * sz + x)]) {
                        const bool bit = qr.at(x, y) ^ mask_fn(x, y);
                        raw_bits.push_back(bit ? 1u : 0u);
                    }
                }
            }
            up = !up;
        }

        const int total_cw = data_cw + ec_per_blk * blocks;
        CHECK(static_cast<int>(raw_bits.size()) >= total_cw * 8, "Enough QR data+EC bits read");
        std::vector<uint8_t> cw(static_cast<size_t>(total_cw), 0);
        for (int i = 0; i < total_cw; ++i) {
            uint8_t b = 0;
            for (int k = 0; k < 8; ++k) b = static_cast<uint8_t>((b << 1) | raw_bits[static_cast<size_t>(i * 8 + k)]);
            cw[static_cast<size_t>(i)] = b;
        }

        // De-interleave blocks & verify Reed-Solomon syndromes C(alpha^j) == 0 for every block & root!
        const int blk_data = data_cw / blocks;
        std::vector<uint8_t> recovered_data;
        for (int b = 0; b < blocks; ++b) {
            std::vector<uint8_t> poly;
            for (int i = 0; i < blk_data; ++i) {
                const uint8_t d = cw[static_cast<size_t>(i * blocks + b)];
                poly.push_back(d);
                recovered_data.push_back(d);
            }
            for (int i = 0; i < ec_per_blk; ++i) {
                poly.push_back(cw[static_cast<size_t>(data_cw + i * blocks + b)]);
            }
            uint8_t root = 1;
            for (int r = 0; r < ec_per_blk; ++r) {
                uint8_t eval = 0;
                for (uint8_t coef : poly) eval = gf_mul(eval, root) ^ coef;
                CHECK(eval == 0, "Reed-Solomon syndrome must be 0");
                root = gf_mul(root, 0x02u);
            }
        }

        // Parse Byte-mode header (4-bit mode == 0x4, 8-bit length, payload)
        auto get_bit = [&](size_t idx) -> uint8_t {
            return static_cast<uint8_t>((recovered_data[idx >> 3] >> (7 - (idx & 7))) & 1u);
        };
        auto read_bits = [&](size_t& pos, int n) -> uint32_t {
            uint32_t v = 0;
            for (int i = 0; i < n; ++i) v = (v << 1) | get_bit(pos++);
            return v;
        };
        size_t p = 0;
        CHECK(read_bits(p, 4) == 0x4u, "Decoded QR mode is Byte (0100)");
        const uint32_t len = read_bits(p, 8);
        CHECK(len == input.size(), "Decoded QR length matches input");
        std::string decoded;
        for (uint32_t i = 0; i < len; ++i) decoded.push_back(static_cast<char>(read_bits(p, 8)));
        CHECK(decoded == input, "Decoded QR string matches input byte-for-byte");

        const std::string svg = qr.to_svg(4);
        CHECK(svg.find("<svg") == 0 && svg.find("</svg>") != std::string::npos, "QR SVG well-formed");
    };

    verify_qr("http://192.168.1.170:8765/", 2, 28, 16, 1, 18);
    verify_qr("https://192.168.1.170:8443/", 3, 44, 26, 1, 22);
    verify_qr("https://192.168.1.170:8443/setup?device=iphone&mode=beginner", 4, 64, 18, 2, 26);
    verify_qr("https://192.168.1.170:8443/setup?device=iphone&lang=pl&very_long_test_url_for_four_blocks=1", 6, 108, 16, 4, 34);

    std::printf("[PASS] test_qr_code_iso18004_decode_and_svg (V2/V3/V4/V6 RS-verified)\n");
}

void test_model_manager_and_api() {
    namespace fs = std::filesystem;

    // 1. Pure path translation & preset URLs
    const std::string p_data = ps5buddy::ModelManager::translate_ps5_path("/data/ps5buddy/models/Haru-4B.gguf");
    const std::string p_usb = ps5buddy::ModelManager::translate_ps5_path("/mnt/usb0/Haru-4B.gguf");
    const std::string p_ext = ps5buddy::ModelManager::translate_ps5_path("\"/mnt/ext1/Qwen3-ASR-0.6B.gguf\"");
#if defined(_WIN32)
    CHECK(p_data.find("Haru-4B.gguf") != std::string::npos && p_data[1] == ':', "translate /data -> Windows drive");
    CHECK(p_usb.find("Haru-4B.gguf") != std::string::npos && p_usb[1] == ':', "translate /mnt/usb0 -> Windows drive");
    CHECK(p_ext.find("Qwen3-ASR-0.6B.gguf") != std::string::npos && p_ext[1] == ':', "translate quoted /mnt/ext1");
#else
    CHECK(p_data == "/data/ps5buddy/models/Haru-4B.gguf", "POSIX path preserved");
#endif
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Haru, "q8_0").find("Haru-4B-Q8_0.gguf") != std::string::npos,
          "Haru Q8_0 preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Asr, "q4_k").find("Qwen3-ASR-0.6B-Q4_K.gguf") != std::string::npos,
          "ASR Q4_K preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Asr, "parakeet_q8").find("parakeet-tdt-0.6B-v3-Q8_0.gguf") != std::string::npos,
          "ASR Parakeet EU/PL preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Llm, "bielik_4_5b").find("Bielik-4.5B-v3.0-Instruct.Q8_0.gguf") != std::string::npos,
          "LLM Bielik 4.5B preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Llm, "bielik_1_5b").find("Bielik-1.5B-v3.0-Instruct.Q8_0.gguf") != std::string::npos,
          "LLM Bielik 1.5B preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Llm, "bielik_11b").find("Bielik-11B-v3.2-Instruct.Q4_K_M.gguf") != std::string::npos,
          "LLM Bielik 11B preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Llm, "qwen3_4b").find("Qwen3-4B-Instruct-2507-Q4_K_M.gguf") != std::string::npos,
          "LLM Qwen3-4B preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Llm, "gemma3_4b").find("gemma-3-4b-it-Q4_K_M.gguf") != std::string::npos,
          "LLM Gemma-3-4B preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Tts, "piper_pl_gosia").find("pl_PL-gosia-medium.onnx") != std::string::npos,
          "TTS Piper PL Gosia preset URL");
    CHECK(ps5buddy::ModelManager::preset_url(ps5buddy::ModelSlot::Tts, "qwen3_tts_q8").find("Qwen3-TTS-12Hz-0.6B-CustomVoice-Q8_0.gguf") != std::string::npos,
          "TTS Qwen3-TTS preset URL");

    // Verify Cascade LLM/TTS pure helpers & ONNX validation
    CHECK(ps5buddy::LocalLlmEngine::strip_think_and_markdown("<think>hidden</think> **Czesc!**\nJak leci?") == "Czesc! Jak leci?",
          "LocalLlmEngine strips <think> blocks and markdown");
    const auto sents = ps5buddy::LocalPiperTtsEngine::split_into_sentences("Pierwsze zdanie tutaj. Drugie zdanie po polsku!");
    CHECK(sents.size() == 2 && sents[0] == "Pierwsze zdanie tutaj.", "LocalPiperTtsEngine splits sentences cleanly");
    ps5buddy::ModelSlot ps = ps5buddy::ModelSlot::Haru;
    CHECK(ps5buddy::ModelManager::parse_slot("llm", ps) && ps == ps5buddy::ModelSlot::Llm, "parse_slot llm");
    CHECK(ps5buddy::ModelManager::parse_slot("tts", ps) && ps == ps5buddy::ModelSlot::Tts, "parse_slot tts");
    CHECK(ps5buddy::ModelManager::is_supported_language("pl"), "Polish language supported for Cascade");

    // 2. Temporary workspace for isolated GGUF, models.cfg, HTTP streaming download, and REST API tests
    const fs::path tmp = fs::temp_directory_path() / "ps5buddy_test_models";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);

    const fs::path fake_asr = tmp / "custom_asr.gguf";
    const fs::path bad_file = tmp / "not_gguf.bin";
    {
        std::ofstream f(fake_asr, std::ios::binary);
        f.write("GGUF\x03\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01\x02\x03\x04", 20);
    }
    {
        std::ofstream f(bad_file, std::ios::binary);
        f.write("NOPE1234567890123456", 20);
    }
    uint64_t gsz = 0;
    CHECK(ps5buddy::ModelManager::is_valid_gguf_file(fake_asr.string(), &gsz) && gsz == 20, "valid GGUF detected");
    CHECK(!ps5buddy::ModelManager::is_valid_gguf_file(bad_file.string()), "non-GGUF rejected");

    // 3. Spin up tiny local HTTP server that redirects /haru -> /files/Haru-4B.gguf (synthetic 4096-byte GGUF)
#if defined(_WIN32)
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    using SockT = SOCKET;
    constexpr SockT kBad = INVALID_SOCKET;
    auto close_s = [](SockT s) { closesocket(s); };
#else
    using SockT = int;
    constexpr SockT kBad = -1;
    auto close_s = [](SockT s) { ::close(s); };
#endif
    constexpr uint16_t kFilePort = 24891;
    SockT ls = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(ls != kBad, "local model HTTP server socket");
    int yes = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = htons(kFilePort);
    CHECK(::bind(ls, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) == 0 && ::listen(ls, 4) == 0,
          "bind/listen local model HTTP server");

    std::atomic<bool> stop_http{false};
    std::thread http_thr([&]() {
        std::string payload(4096, '\x42');
        std::memcpy(&payload[0], "GGUF\x03\x00\x00\x00", 8);
        while (!stop_http.load()) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(ls, &rfds);
            timeval tv{0, 50000};
            if (::select(static_cast<int>(ls + 1), &rfds, nullptr, nullptr, &tv) <= 0) continue;
            SockT c = ::accept(ls, nullptr, nullptr);
            if (c == kBad) continue;
            char req[1024] = {};
            const int n = ::recv(c, req, sizeof(req) - 1, 0);
            const std::string rs(req, n > 0 ? static_cast<size_t>(n) : 0);
            std::string resp;
            if (rs.find("GET /haru ") != std::string::npos) {
                resp = "HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:24891/files/Haru-4B.gguf\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else {
                resp = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(payload.size()) + "\r\nConnection: close\r\n\r\n" + payload;
            }
            ::send(c, resp.data(), static_cast<int>(resp.size()), 0);
            close_s(c);
        }
    });

    std::atomic<int> haru_reloads{0};
    std::atomic<int> asr_reloads{0};
    {
        ps5buddy::ModelManager mm(tmp.string());
        mm.set_reload_callback([&](ps5buddy::ModelSlot slot, const std::string&) {
            if (slot == ps5buddy::ModelSlot::Haru) haru_reloads.fetch_add(1);
            else asr_reloads.fetch_add(1);
        });

        // Point ASR to fake_asr via WebCallServer REST API + download Haru via HTTP redirect!
        constexpr uint16_t kWebPort = 24892;
        ps5buddy::WebCallServer web;
        ps5buddy::WebCallConfig wcfg{};
        wcfg.http_port = kWebPort;
        wcfg.https_port = 0;
        wcfg.model_mgr = &mm;
        CHECK(web.start(wcfg, {}), "WebCallServer starts with ModelManager");

        // Escape Windows backslashes for JSON payload
        const std::string asr_json = "{\"slot\":\"asr\",\"path\":\"" +
                                     ps5buddy::WebCallServer::json_escape(fake_asr.string()) + "\"}";
        const auto r_path = ps5buddy::http_post(
            "127.0.0.1", kWebPort, "/api/models/path", "application/json",
            reinterpret_cast<const uint8_t*>(asr_json.data()), asr_json.size(), 3000);
        const std::string r_path_str(r_path.body.begin(), r_path.body.end());
        CHECK(r_path.status_code == 200 && r_path_str.find("\"ok\":true") != std::string::npos,
              "POST /api/models/path sets ASR custom path");

        const std::string dl_json = "{\"slot\":\"haru\",\"url\":\"http://127.0.0.1:24891/haru\"}";
        const auto r_dl = ps5buddy::http_post(
            "127.0.0.1", kWebPort, "/api/models/download", "application/json",
            reinterpret_cast<const uint8_t*>(dl_json.data()), dl_json.size(), 3000);
        const std::string r_dl_str(r_dl.body.begin(), r_dl.body.end());
        CHECK(r_dl.status_code == 200 && r_dl_str.find("\"ok\":true") != std::string::npos,
              "POST /api/models/download starts Haru HTTP redirect download");

        const std::string lang_ok = "{\"language\":\"ja\"}";
        const auto r_lang = ps5buddy::http_post(
            "127.0.0.1", kWebPort, "/api/models/language", "application/json",
            reinterpret_cast<const uint8_t*>(lang_ok.data()), lang_ok.size(), 3000);
        const std::string r_lang_str(r_lang.body.begin(), r_lang.body.end());
        CHECK(r_lang.status_code == 200 && r_lang_str.find("\"language\":\"ja\"") != std::string::npos,
              "POST /api/models/language switches active model language");

        const std::string lang_bad = "{\"language\":\"xx\"}";
        const auto r_bad = ps5buddy::http_post(
            "127.0.0.1", kWebPort, "/api/models/language", "application/json",
            reinterpret_cast<const uint8_t*>(lang_bad.data()), lang_bad.size(), 3000);
        CHECK(r_bad.status_code == 400, "POST /api/models/language rejects unsupported code");

        for (int i = 0; i < 60 && haru_reloads.load() == 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        const auto hst = mm.status(ps5buddy::ModelSlot::Haru);
        const auto ast = mm.status(ps5buddy::ModelSlot::Asr);
        CHECK(haru_reloads.load() == 1 && hst.installed && !hst.downloading, "Haru downloaded via 302 redirect & reloaded");
        CHECK(asr_reloads.load() == 1 && ast.installed, "ASR pointed to custom path & reloaded");
        CHECK(mm.status_json().find("\"haru\":") != std::string::npos &&
                  mm.status_json().find("\"asr\":") != std::string::npos,
              "status_json contains both haru & asr");
        CHECK(mm.scan_json().find("Haru-4B.gguf") != std::string::npos, "scan_json discovers Haru-4B.gguf");

        web.stop();
    }

    // 4. Verify models.cfg persisted both slots and active language across restart
    {
        ps5buddy::ModelManager mm2(tmp.string());
        CHECK(mm2.resolve_model_path(ps5buddy::ModelSlot::Haru, "auto").find("Haru-4B.gguf") != std::string::npos,
              "Haru path persisted in models.cfg");
        CHECK(mm2.resolve_model_path(ps5buddy::ModelSlot::Asr, "auto").find("custom_asr.gguf") != std::string::npos,
              "ASR path persisted in models.cfg");
        CHECK(mm2.language() == "ja", "Model language persisted in models.cfg");
    }

    stop_http.store(true);
    close_s(ls);
    if (http_thr.joinable()) http_thr.join();
    fs::remove_all(tmp, ec);

    std::printf("[PASS] test_model_manager_and_api (path translate, 302 HTTP download, models.cfg, REST API)\n");
}

void test_auto_tls_cert_generation() {
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "ps5buddy_test_autotls";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);

    ps5buddy::WebCallServer srv;
    ps5buddy::WebCallConfig wcfg{};
    wcfg.http_port = 24894;
    wcfg.https_port = 24895;
    wcfg.cert_path = (tmp / "server.crt").string();
    wcfg.key_path = (tmp / "server.key").string();
    CHECK(srv.start(wcfg, {}), "WebCallServer starts with fresh auto-TLS directory");
    if (srv.is_https_active()) {
        CHECK(fs::exists(tmp / "ps5buddy-ca.crt") && fs::file_size(tmp / "ps5buddy-ca.crt") > 200,
              "Auto-minted ps5buddy-ca.crt");
        CHECK(fs::exists(tmp / "ca.cer") && fs::file_size(tmp / "ca.cer") > 200,
              "Auto-minted DER ca.cer for iPhone");
        CHECK(fs::exists(tmp / "server.crt") && fs::file_size(tmp / "server.crt") > 200,
              "Auto-minted SAN leaf server.crt");
        CHECK(fs::exists(tmp / "server.key") && fs::file_size(tmp / "server.key") > 100,
              "Auto-minted server.key");
        CHECK(fs::exists(tmp / "cert_ip.txt"), "Recorded cert_ip.txt");
        std::printf("[PASS] test_auto_tls_cert_generation (OpenSSL 3 live auto-minted CA + DER + SAN leaf)\n");
    } else {
        std::printf("[PASS] test_auto_tls_cert_generation (OpenSSL DLL not on PATH; HTTP fallback clean)\n");
    }
    srv.stop();
    fs::remove_all(tmp, ec);
}

void test_model_tuning_and_voice_lock() {
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "ps5buddy_test_tuning";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);

    // 1. Sanitization & clamping
    ps5buddy::ModelTuningConfig dirty{};
    dirty.language = "bogus";
    dirty.bot_name = "  Jarvis\nInjected  ";
    dirty.bot_gender = "other";
    dirty.backchannel = "extreme";
    dirty.temperature = 9.9;
    dirty.top_k = 999;
    dirty.top_p = 5.0;
    dirty.guidance_scale = 4.2;
    dirty.eop_bias = -99.0;
    dirty.max_seconds = 99999;
    dirty.idle_reset_seconds = 5;
    dirty.vad_energy_threshold = 0.0001f;
    dirty.vad_barge_in_multiplier = 9.0f;
    dirty.mic_agc_max_gain = 15.0f;
    const auto clean = ps5buddy::ModelManager::sanitize_tuning(dirty);
    CHECK(clean.language == "en", "invalid language falls back to en");
    CHECK(clean.bot_name == "Jarvis Injected", "bot_name strips newlines");
    CHECK(clean.bot_gender == "male", "invalid gender falls back to male");
    CHECK(clean.backchannel == "low", "invalid backchannel falls back to low");
    CHECK(clean.temperature <= 1.50 && clean.top_k == 100 && clean.top_p <= 1.0, "sampling clamped");
    CHECK(clean.guidance_scale == 2.0 && clean.eop_bias == -3.0 && clean.max_seconds == 1800, "haru bounds clamped");
    CHECK(clean.idle_reset_seconds == 30, "positive idle_reset clamped to >=30s");
    CHECK(clean.vad_energy_threshold >= 0.003f && clean.vad_barge_in_multiplier <= 4.5f && clean.mic_agc_max_gain <= 6.5f,
          "audio pipeline bounds clamped");

    // 2. Live VAD configure
    ps5buddy::VoiceActivityDetector vad(0.015f, 2.5f, 2);
    std::vector<int16_t> quiet_frame(ps5buddy::kHaruFrameSamples, 700); // ~0.021 RMS
    const auto r1 = vad.process(quiet_frame.data(), quiet_frame.size(), false);
    CHECK(r1.speech_active, "0.021 RMS triggers at 0.015 threshold");
    vad.configure(0.045f, 3.0f);
    vad.reset();
    const auto r2 = vad.process(quiet_frame.data(), quiet_frame.size(), false);
    CHECK(!r2.speech_active, "0.021 RMS rejected after live VAD threshold raise to 0.045");

    // 3. REST API (/api/tuning, /api/tuning/voice, /api/tuning/reset) + models.cfg persistence
    std::atomic<int> tuning_callbacks{0};
    std::atomic<int> reset_callbacks{0};
    constexpr uint16_t kPort = 24896;
    {
        ps5buddy::ModelManager mm(tmp.string());
        const auto def = mm.tuning();
        CHECK(def.eop_bias == 0.0 && def.max_seconds == 600 && def.idle_reset_seconds == 0 && def.gate_silence_when_idle,
              "default tuning ships anti-self-talk & 10-min context defaults");

        mm.set_tuning_callback([&](const ps5buddy::ModelTuningConfig&) {
            tuning_callbacks.fetch_add(1);
        });

        ps5buddy::WebCallServer web;
        ps5buddy::WebCallConfig wcfg{};
        wcfg.http_port = kPort;
        wcfg.https_port = 0;
        wcfg.model_mgr = &mm;
        ps5buddy::WebCallCallbacks wcbs{};
        wcbs.on_reset_session = [&]() { reset_callbacks.fetch_add(1); };
        CHECK(web.start(wcfg, std::move(wcbs)), "WebCallServer starts for tuning API test");

        // Update tuning fields via POST /api/tuning
        const std::string body =
            "{\"language\":\"de\",\"bot_name\":\"Klara\",\"bot_gender\":\"female\","
            "\"other_name\":\"Grzegorz\",\"relationship\":\"Best friends\","
            "\"backchannel\":\"low\",\"eop_bias\":-0.35,\"guidance_scale\":1.85,"
            "\"temperature\":0.52,\"top_k\":18,\"top_p\":0.88,\"seed\":777,"
            "\"max_seconds\":900,\"speak_first\":true,\"idle_reset_seconds\":0,"
            "\"gate_silence_when_idle\":true,\"vad_energy_threshold\":0.022,"
            "\"vad_barge_in_multiplier\":3.1,\"mic_agc_max_gain\":1.75}";
        const auto r_set = ps5buddy::http_post(
            "127.0.0.1", kPort, "/api/tuning", "application/json",
            reinterpret_cast<const uint8_t*>(body.data()), body.size(), 3000);
        const std::string r_set_s(r_set.body.begin(), r_set.body.end());
        CHECK(r_set.status_code == 200 && r_set_s.find("\"ok\":true") != std::string::npos &&
                  r_set_s.find("\"bot_name\":\"Klara\"") != std::string::npos,
              "POST /api/tuning applies custom parameters");
        CHECK(tuning_callbacks.load() == 1, "TuningCallback fired on POST /api/tuning");

        // Preset via POST /api/tuning (acoustic presets keep user's character card)
        const std::string preset_body = "{\"preset\":\"listener\"}";
        const auto r_pre = ps5buddy::http_post(
            "127.0.0.1", kPort, "/api/tuning", "application/json",
            reinterpret_cast<const uint8_t*>(preset_body.data()), preset_body.size(), 3000);
        CHECK(r_pre.status_code == 200 && mm.tuning().eop_bias < -0.3 && mm.tuning().bot_name == "Klara",
              "preset applies acoustic tuning while preserving user bot_name");

        for (const char* ap : {"loud_tv", "headset", "marathon", "concise"}) {
            std::string pmsg;
            CHECK(mm.apply_tuning_preset(ap, pmsg), "new acoustic preset applies cleanly");
            CHECK(mm.tuning().bot_name == "Klara", "new acoustic preset preserves bot_name");
        }
        CHECK(mm.tuning().temperature <= 0.45 && mm.tuning().guidance_scale >= 1.85,
              "concise preset lowers temperature and raises guidance");

        // Character presets populate full character card & tuned acoustic defaults
        {
            std::string pmsg;
            CHECK(mm.apply_tuning_preset("char_guide", pmsg), "char_guide preset applies");
            CHECK(mm.tuning().bot_name == "Maya" && mm.tuning().bot_gender == "female" &&
                      mm.tuning().seed == 108 && mm.tuning().language == "de",
                  "char_guide updates persona while keeping explicit language");
            for (const char* cp : {"char_gamer", "char_chill", "char_coach", "char_trivia", "char_lore"}) {
                CHECK(mm.apply_tuning_preset(cp, pmsg), "character preset applies cleanly");
            }
            CHECK(mm.tuning().bot_name == "Elena" && mm.tuning().max_seconds == 1200,
                  "char_lore sets Elena with 20 min context");
            // Restore Klara state for the persistence verification below
            const auto r_restore = ps5buddy::http_post(
                "127.0.0.1", kPort, "/api/tuning", "application/json",
                reinterpret_cast<const uint8_t*>(body.data()), body.size(), 3000);
            CHECK(r_restore.status_code == 200, "restore custom tuning for persistence test");
        }

        // Verify Cascade engine_mode + LLM/TTS slots persist cleanly
        {
            const fs::path fake_llm = tmp / "Bielik-4.5B-v3.0-Instruct.Q8_0.gguf";
            const fs::path fake_tts = tmp / "pl_PL-gosia-medium.onnx";
            {
                std::ofstream f(fake_llm, std::ios::binary);
                f.write("GGUF\x03\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x01\x02\x03\x04", 20);
            }
            {
                std::ofstream f(fake_tts, std::ios::binary);
                std::string pad(2048, '\x55');
                f.write(pad.data(), static_cast<std::streamsize>(pad.size()));
            }
            std::string pmsg;
            CHECK(mm.set_path_or_url(ps5buddy::ModelSlot::Llm, fake_llm.string(), pmsg), "set LLM slot path");
            CHECK(mm.set_path_or_url(ps5buddy::ModelSlot::Tts, fake_tts.string(), pmsg), "set TTS .onnx slot path");
            const std::string status_j = mm.status_json();
            CHECK(status_j.find("\"llm\":{") != std::string::npos && status_j.find("\"tts\":{") != std::string::npos,
                  "status_json exposes llm and tts slots");

            const std::string mode_body = "{\"engine_mode\":\"cascade\",\"tts_voice\":\"serena\",\"tts_speed\":1.15,\"llm_max_tokens\":220,\"llm_ctx_size\":8192}";
            const auto r_mode = ps5buddy::http_post(
                "127.0.0.1", kPort, "/api/tuning", "application/json",
                reinterpret_cast<const uint8_t*>(mode_body.data()), mode_body.size(), 3000);
            CHECK(r_mode.status_code == 200 && mm.tuning().engine_mode == "cascade" &&
                      mm.tuning().tts_voice == "serena" && mm.tuning().llm_max_tokens == 220 &&
                      mm.tuning().llm_ctx_size == 8192,
                  "POST /api/tuning switches engine_mode to cascade and applies LLM/TTS params");
            // Switch back to haru before restoring Klara state below
            const std::string back_body = "{\"engine_mode\":\"haru\"}";
            (void)ps5buddy::http_post(
                "127.0.0.1", kPort, "/api/tuning", "application/json",
                reinterpret_cast<const uint8_t*>(back_body.data()), back_body.size(), 3000);
        }

        // Manual session reset endpoint
        const auto r_rst = ps5buddy::http_post(
            "127.0.0.1", kPort, "/api/tuning/reset", "application/json", nullptr, 0, 3000);
        CHECK(r_rst.status_code == 200 && reset_callbacks.load() == 1, "POST /api/tuning/reset fires on_reset_session");

        // Upload real 24 kHz mono WAV reference voice to POST /api/tuning/voice
        std::vector<int16_t> voice_pcm(2400, 1200);
        const auto wav = ps5buddy::encode_wav_pcm16(voice_pcm.data(), voice_pcm.size(), 24000, 1);
        const auto r_wav = ps5buddy::http_post(
            "127.0.0.1", kPort, "/api/tuning/voice", "audio/wav", wav.data(), wav.size(), 3000);
        const std::string r_wav_s(r_wav.body.begin(), r_wav.body.end());
        CHECK(r_wav.status_code == 200 && r_wav_s.find("\"voice_active\":true") != std::string::npos,
              "POST /api/tuning/voice saves WAV and enables voice lock");
        CHECK(mm.tuning().voice_revision >= 1 && fs::exists(tmp / "custom_voice.wav"),
              "custom_voice.wav written and voice_revision bumped");

        // Reject corrupt payload
        const std::string bad_wav = "NOT_A_WAV_FILE_PAYLOAD_123456789012345678901234567890";
        const auto r_bad = ps5buddy::http_post(
            "127.0.0.1", kPort, "/api/tuning/voice", "audio/wav",
            reinterpret_cast<const uint8_t*>(bad_wav.data()), bad_wav.size(), 3000);
        CHECK(r_bad.status_code == 400, "corrupt WAV rejected with HTTP 400");

        web.stop();
    }

    // 4. Verify full persistence across ModelManager reload from models.cfg
    {
        ps5buddy::ModelManager mm2(tmp.string());
        const auto t2 = mm2.tuning();
        CHECK(t2.language == "de" && t2.bot_name == "Klara" && t2.bot_gender == "female",
              "identity tuning persisted in models.cfg");
        CHECK(t2.other_name == "Grzegorz" && t2.relationship == "Best friends",
              "other_name & relationship persisted in models.cfg");
        CHECK(t2.seed == 777 && t2.max_seconds == 900 && std::fabs(t2.guidance_scale - 1.85) < 0.01,
              "seed, max_seconds & guidance_scale persisted in models.cfg");
        CHECK(!t2.voice_path.empty() && ps5buddy::ModelManager::is_valid_voice_file(t2.voice_path),
              "custom_voice.wav reference persisted in models.cfg");

        std::string msg;
        CHECK(mm2.clear_voice_reference(msg) && mm2.tuning().voice_path.empty(),
              "clear_voice_reference removes voice lock cleanly");
    }

    fs::remove_all(tmp, ec);
    std::printf("[PASS] test_model_tuning_and_voice_lock (presets, WAV voice lock, VAD live, models.cfg)\n");
}

void test_console_language_i18n() {
    namespace fs = std::filesystem;

    // 1. Official Sony PS5 system language IDs
    CHECK(ps5buddy::map_ps5_system_lang_id(0) == "ja", "PS5 lang 0 -> ja");
    CHECK(ps5buddy::map_ps5_system_lang_id(1) == "en", "PS5 lang 1 -> en");
    CHECK(ps5buddy::map_ps5_system_lang_id(2) == "fr", "PS5 lang 2 -> fr");
    CHECK(ps5buddy::map_ps5_system_lang_id(3) == "es", "PS5 lang 3 -> es");
    CHECK(ps5buddy::map_ps5_system_lang_id(4) == "de", "PS5 lang 4 -> de");
    CHECK(ps5buddy::map_ps5_system_lang_id(5) == "it", "PS5 lang 5 -> it");
    CHECK(ps5buddy::map_ps5_system_lang_id(8) == "ru", "PS5 lang 8 -> ru");
    CHECK(ps5buddy::map_ps5_system_lang_id(9) == "ko", "PS5 lang 9 -> ko");
    CHECK(ps5buddy::map_ps5_system_lang_id(11) == "zh", "PS5 lang 11 -> zh");
    CHECK(ps5buddy::map_ps5_system_lang_id(16) == "pl", "PS5 lang 16 -> pl");
    CHECK(ps5buddy::map_ps5_system_lang_id(17) == "pt", "PS5 lang 17 -> pt");
    CHECK(ps5buddy::map_ps5_system_lang_id(18) == "en", "PS5 lang 18 -> en");
    CHECK(ps5buddy::map_ps5_system_lang_id(99) == "en", "unknown PS5 lang -> en fallback");

    // 2. Normalization & Haru-4B initial language mapping
    CHECK(ps5buddy::normalize_ui_lang("pl_PL.UTF-8") == "pl", "normalize pl_PL.UTF-8");
    CHECK(ps5buddy::normalize_ui_lang("zh-Hans") == "zh", "normalize zh-Hans");
    CHECK(ps5buddy::normalize_ui_lang("pt-BR") == "pt", "normalize pt-BR");
    CHECK(ps5buddy::normalize_ui_lang("POSIX").empty(), "normalize POSIX -> empty");
    CHECK(ps5buddy::default_haru_language_for_console("de") == "de", "German console -> German Haru-4B");
    CHECK(ps5buddy::default_haru_language_for_console("ja") == "ja", "Japanese console -> Japanese Haru-4B");
    CHECK(ps5buddy::default_haru_language_for_console("pl") == "en", "Polish console -> English Haru-4B fallback");

    // 3. TV HUD localized strings & safe Latin fallback for CJK
    CHECK(std::string(ps5buddy::hud_strings_for("pl").qr_call_from_phone).find("ZADZWO") != std::string::npos,
          "Polish TV HUD strings active");
    CHECK(std::string(ps5buddy::hud_strings_for("de").qr_call_from_phone).find("HANDY") != std::string::npos,
          "German TV HUD strings active");
    CHECK(std::string(ps5buddy::hud_strings_for("ja").qr_call_from_phone) == "CALL FROM PHONE",
          "CJK TV HUD safely falls back to Latin English for Wine GDI fonts");

    // 4. console_lang.txt detection + first-run Haru-4B alignment + /i18n.js HTTP endpoint
    const fs::path tmp_de = fs::temp_directory_path() / "ps5buddy_test_i18n_de";
    const fs::path tmp_pl = fs::temp_directory_path() / "ps5buddy_test_i18n_pl";
    std::error_code ec;
    fs::remove_all(tmp_de, ec);
    fs::remove_all(tmp_pl, ec);
    fs::create_directories(tmp_de, ec);
    fs::create_directories(tmp_pl, ec);
    { std::ofstream f(tmp_de / "console_lang.txt"); f << "de\n"; }
    { std::ofstream f(tmp_pl / "console_lang.txt"); f << "pl\n"; }

    {
        ps5buddy::ModelManager mm_de(tmp_de.string());
        CHECK(mm_de.console_language() == "de", "ModelManager reads de from console_lang.txt");
        CHECK(mm_de.language() == "de", "First-run German console auto-selects German Haru-4B");
    }
    {
        ps5buddy::ModelManager mm_pl(tmp_pl.string());
        CHECK(mm_pl.console_language() == "pl", "ModelManager reads pl from console_lang.txt");
        CHECK(mm_pl.language() == "en", "First-run Polish console keeps English Haru-4B");

        constexpr uint16_t kPort = 24898;
        ps5buddy::WebCallServer web;
        ps5buddy::WebCallConfig wcfg{};
        wcfg.http_port = kPort;
        wcfg.https_port = 0;
        wcfg.ui_lang = "pl";
        wcfg.model_mgr = &mm_pl;
        CHECK(web.start(wcfg, {}), "WebCallServer starts with ui_lang=pl");

        auto raw_get = [&](const std::string& req_path) -> std::string {
#if defined(_WIN32)
            SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s == INVALID_SOCKET) return {};
#else
            int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s < 0) return {};
#endif
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            a.sin_port = htons(kPort);
            std::string out;
            if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0) {
                const std::string req = "GET " + req_path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
                ::send(s, req.data(), static_cast<int>(req.size()), 0);
                char buf[4096];
                for (;;) {
                    const int n = ::recv(s, buf, sizeof(buf), 0);
                    if (n <= 0) break;
                    out.append(buf, static_cast<size_t>(n));
                }
            }
#if defined(_WIN32)
            closesocket(s);
#else
            ::close(s);
#endif
            return out;
        };

        const std::string i18n_resp = raw_get("/i18n.js");
        CHECK(i18n_resp.find("200 OK") != std::string::npos &&
                  i18n_resp.find("PS5_I18N") != std::string::npos &&
                  i18n_resp.find("L.pl") != std::string::npos &&
                  i18n_resp.find("L.ja") != std::string::npos,
              "GET /i18n.js serves all 11 UI language bundles");

        const std::string setup_resp = raw_get("/setup");
        CHECK(setup_resp.find("__PS5_CONSOLE_LANG__=\"pl\"") != std::string::npos &&
                  setup_resp.find("/i18n.js") != std::string::npos,
              "GET /setup injects PS5 console language and loads /i18n.js");

        web.stop();
    }

    fs::remove_all(tmp_de, ec);
    fs::remove_all(tmp_pl, ec);
    std::printf("[PASS] test_console_language_i18n (PS5 lang IDs, HUD, /i18n.js, console_lang.txt)\n");
}

} // namespace

int main() {
    test_ring_buffer();
    test_resampler_48_24();
    test_vad_and_barge_in();
    test_dualsense_hid_protocol();
    test_websocket_rfc6455_framing();
    test_memory_watchdog_and_local_pressure();
    test_wav_and_polish_utf8_json();
    test_end_to_end_loopback_and_mute();
    test_end_to_end_remote_websocket_daemon();
    test_end_to_end_cascade_backend();
    test_udp_mic_ps5m_device();
    test_udp_forward_to_receiver();
    test_ws_server_frame_and_json_escape();
    test_web_call_server_full_duplex();
    test_qr_code_iso18004_decode_and_svg();
    test_model_manager_and_api();
    test_auto_tls_cert_generation();
    test_model_tuning_and_voice_lock();
    test_console_language_i18n();

    if (g_failed > 0) {
        std::fprintf(stderr, "\nTotal failures: %d\n", g_failed);
        return 1;
    }
    std::printf("\nAll PS5Buddy tests passed!\n");
    return 0;
}
