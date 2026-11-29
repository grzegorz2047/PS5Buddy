#pragma once

#include "ps5buddy/backend.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ps5buddy {

class ModelManager;

struct WebCallConfig {
    uint16_t http_port = 0;         // Plain HTTP + WS port (e.g. 8765), 0 = disabled
    uint16_t https_port = 0;        // Native TLS HTTPS + WSS port (e.g. 8443), 0 = disabled
    std::string cert_path = "server.crt";
    std::string key_path  = "server.key";
    std::string bot_name  = "Haru-4B";
    std::string ui_lang   = "";        // Console language ("pl", "en", "de", ...); empty = auto-detect in browser
    ModelManager* model_mgr = nullptr; // Optional built-in Model Manager API (/api/models*)
};

struct WebCallMetrics {
    BackendState state = BackendState::Disconnected;
    float mic_rms = 0.0f;
    float ai_rms = 0.0f;
    bool ai_speaking = false;
    bool muted = false;
    uint64_t frames_sent = 0;
    uint64_t frames_received = 0;
    double avg_ms_per_frame = 0.0;
};

struct WebCallCallbacks {
    // 24 kHz mono PCM16 audio received live from the phone browser's microphone
    std::function<void(const int16_t* pcm24k_mono, size_t samples)> on_phone_audio;
    // Triggered when a phone browser call starts or hangs up
    std::function<void(bool active, const std::string& peer_ip)> on_call_state;
    // Triggered when the caller taps Mute, TV Speaker, or Reset Session on the phone UI
    std::function<void(bool muted)> on_mute_changed;
    std::function<void(bool tv_audio_enabled)> on_tv_audio_changed;
    std::function<void()> on_reset_session;
};

// Zero-dependency embedded HTTP/HTTPS + RFC 6455 WebSocket server that turns any smartphone
// or desktop browser on the LAN into a real-time phone call interface for PS5Buddy / Haru-4B.
// Optionally loads OpenSSL 3 dynamically (libssl-3-x64.dll / libssl-3.dll) for native HTTPS/WSS
// directly on PS5 (required by iOS Safari & Android Chrome for getUserMedia microphone access).
class WebCallServer {
public:
    WebCallServer();
    ~WebCallServer();

    WebCallServer(const WebCallServer&) = delete;
    WebCallServer& operator=(const WebCallServer&) = delete;

    bool start(const WebCallConfig& cfg, WebCallCallbacks cbs);
    void stop();

    bool is_running() const noexcept;
    bool is_https_active() const noexcept;
    bool is_call_active() const noexcept;
    std::string active_peer_ip() const;
    std::string advertised_url() const;
    std::string setup_url() const;

    // Non-blocking broadcasts from VoiceDaemon threads to the active browser phone call
    void broadcast_audio(const int16_t* pcm24k_mono, size_t samples);
    void broadcast_transcript(const std::string& speaker, const std::string& text);
    void update_metrics(const WebCallMetrics& metrics);

    // Pure helper exposed for unit tests
    static std::string json_escape(const std::string& s);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ps5buddy
