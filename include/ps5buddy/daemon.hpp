#pragma once

#include "ps5buddy/audio_device.hpp"
#include "ps5buddy/backend.hpp"
#include "ps5buddy/config.hpp"
#include "ps5buddy/dualsense_hid.hpp"
#include "ps5buddy/hud_window.hpp"
#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/resampler.hpp"
#include "ps5buddy/ring_buffer.hpp"
#include "ps5buddy/vad.hpp"
#include "ps5buddy/web_call_server.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

namespace ps5buddy {

struct DaemonStats {
    uint64_t frames_sent = 0;
    uint64_t frames_received = 0;
    uint64_t vad_active_frames = 0;
    uint64_t capture_overflows = 0;
    uint64_t playback_overflows = 0;
    double   last_rss_mb = 0.0;
    double   last_free_ram_mb = 0.0;
    double   avg_ms_per_frame = 0.0;
    float    last_mic_rms = 0.0f;
    float    last_ai_rms = 0.0f;
    bool     ai_speaking = false;
    bool     muted = false;
    BackendState backend_state = BackendState::Disconnected;
};

// Full-duplex voice daemon orchestrator:
//   DualSense Mic (48kHz) -> RingBuf -> Resampler (24kHz) -> VAD/Mute -> Haru-4B Backend (7.5Hz / 133ms)
//   Haru-4B Backend (24kHz) -> Resampler (48kHz) -> RingBuf -> DualSense Speaker/Headset
class VoiceDaemon {
public:
    explicit VoiceDaemon(DaemonConfig cfg);
    ~VoiceDaemon();

    VoiceDaemon(const VoiceDaemon&) = delete;
    VoiceDaemon& operator=(const VoiceDaemon&) = delete;

    // Optional dependency injection for tests (if omitted, creates platform defaults from config)
    void set_audio_device(std::unique_ptr<IAudioDevice> dev);
    void set_backend(std::unique_ptr<IDialogueBackend> backend);
    void set_hud(HudWindow* hud) { hud_ = hud; }

    bool start();
    void stop();
    bool is_running() const noexcept { return running_.load(); }

    void set_muted(bool muted);
    bool is_muted() const noexcept { return muted_.load(); }
    void toggle_mute();

    DaemonStats stats() const noexcept;

private:
    void on_hw_capture(const int16_t* frames, size_t frame_count);
    void on_hw_playback(int16_t* frames, size_t frame_count);
    void on_backend_audio(const int16_t* pcm24k_mono, size_t sample_count);
    void on_backend_text(const std::string& text);
    void on_backend_state(BackendState st);
    void on_web_phone_audio(const int16_t* pcm24k_mono, size_t sample_count);
    void on_web_call_state(bool active, const std::string& peer_ip);

    void worker_loop();
    void sync_dualsense_led();

    DaemonConfig cfg_;
    std::string ui_lang_;
    std::unique_ptr<ModelManager> model_mgr_;
    std::unique_ptr<IAudioDevice> audio_;
    std::unique_ptr<IDialogueBackend> backend_;
    std::unique_ptr<WebCallServer> web_server_;
    HudWindow* hud_ = nullptr;
    DualSenseHid dualsense_;

    // Pre-allocated lock-free ring buffers (~1.5s of audio each -> < 300 KB total RAM)
    SpscRingBuffer<int16_t> capture_ring_;
    SpscRingBuffer<int16_t> playback_ring_;
    SpscRingBuffer<int16_t> web_capture_ring_;

    AudioResampler capture_resampler_;
    AudioResampler playback_resampler_;
    VoiceActivityDetector vad_;

    std::atomic<bool> running_{false};
    std::atomic<bool> muted_{false};
    std::atomic<bool> ai_speaking_{false};
    std::atomic<bool> playback_primed_{false};
    std::atomic<bool> web_call_active_{false};
    std::atomic<bool> web_tv_audio_{false};
    std::atomic<bool> gate_silence_when_idle_{true};
    std::atomic<float> vad_energy_threshold_{0.015f};
    std::atomic<uint64_t> last_web_audio_ms_{0};
    std::atomic<uint64_t> last_ai_speech_ms_{0};
    int playback_empty_streak_ = 0;
    int16_t last_play_sample_ = 0;
    std::atomic<BackendState> backend_state_{BackendState::Disconnected};

    std::atomic<uint64_t> frames_sent_{0};
    std::atomic<uint64_t> frames_received_{0};
    std::atomic<uint64_t> vad_active_frames_{0};
    std::atomic<uint64_t> last_rss_bytes_{0};
    std::atomic<uint64_t> last_free_bytes_{0};
    std::atomic<float>    last_mic_rms_{0.0f};
    std::atomic<float>    last_ai_rms_{0.0f};

    std::thread worker_thread_;
};

} // namespace ps5buddy
