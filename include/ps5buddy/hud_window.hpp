#pragma once

#include "ps5buddy/backend.hpp"

#include <memory>
#include <string>

namespace ps5buddy {

struct HudSnapshot {
    BackendState state = BackendState::Disconnected;
    std::string model_label;
    std::string status_detail;
    float mic_rms = 0.0f;
    float ai_rms = 0.0f;
    bool mic_voice = false;
    bool ai_speaking = false;
    bool muted = false;
    bool phone_call_active = false;
    std::string phone_url;
    std::string setup_url;
    std::string phone_peer;
    uint64_t frames_sent = 0;
    uint64_t frames_received = 0;
    double rss_mb = 0.0;
    double avg_ms_per_frame = 0.0;
};

// Lightweight zero-dependency Win32 GDI full-screen / desktop TV HUD showing
// live Haru-4B transcription, audio meters, and Vulkan telemetry on PS5 prospero-win.
class HudWindow {
public:
    HudWindow();
    ~HudWindow();

    HudWindow(const HudWindow&) = delete;
    HudWindow& operator=(const HudWindow&) = delete;

    bool start(bool fullscreen, const std::string& title);
    void stop();
    bool close_requested() const noexcept;

    void update_metrics(const HudSnapshot& snap);
    void append_transcript_token(const std::string& speaker, const std::string& token);
    void set_status_line(const std::string& line);
    void set_ui_language(const std::string& lang_code);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ps5buddy
