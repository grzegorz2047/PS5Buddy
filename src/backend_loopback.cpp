#include "ps5buddy/backend.hpp"

#include <atomic>
#include <vector>

namespace ps5buddy {

namespace {

// Zero-dependency local diagnostic echo backend (verifies DualSense mic -> resampler -> VAD -> speaker)
class LoopbackBackend final : public IDialogueBackend {
public:
    explicit LoopbackBackend(DaemonConfig cfg) : cfg_(std::move(cfg)) {}

    bool start(AudioOutputCallback on_audio_out,
               TextTranscriptCallback /*on_text_out*/,
               StateChangeCallback on_state_change) override {
        on_audio_out_ = std::move(on_audio_out);
        on_state_change_ = std::move(on_state_change);
        state_.store(BackendState::Ready);
        if (on_state_change_) {
            on_state_change_(BackendState::Ready);
        }
        return true;
    }

    void stop() override {
        state_.store(BackendState::Disconnected);
        if (on_state_change_) {
            on_state_change_(BackendState::Disconnected);
        }
    }

    bool push_audio_frame(const int16_t* pcm24k_mono,
                          size_t sample_count,
                          bool /*speech_detected*/) override {
        if (!pcm24k_mono || sample_count == 0 || state_.load() != BackendState::Ready) {
            return false;
        }
        // Attenuate slightly (0.5x) to avoid acoustic feedback loop during mic/speaker tests
        buf_.resize(sample_count);
        for (size_t i = 0; i < sample_count; ++i) {
            buf_[i] = static_cast<int16_t>(pcm24k_mono[i] / 2);
        }
        if (on_audio_out_) {
            on_audio_out_(buf_.data(), buf_.size());
        }
        return true;
    }

    void on_memory_pressure(bool /*low_memory*/) override {}
    BackendState state() const noexcept override { return state_.load(); }
    std::string name() const override { return "loopback-echo"; }

private:
    DaemonConfig cfg_;
    AudioOutputCallback on_audio_out_;
    StateChangeCallback on_state_change_;
    std::atomic<BackendState> state_{BackendState::Disconnected};
    std::vector<int16_t> buf_;
};

} // namespace

std::unique_ptr<IDialogueBackend> create_loopback_backend(const DaemonConfig& cfg) {
    return std::make_unique<LoopbackBackend>(cfg);
}

std::unique_ptr<IDialogueBackend> create_backend(const DaemonConfig& cfg) {
    switch (cfg.backend_mode) {
        case BackendMode::RemoteWs:
            return create_remote_ws_backend(cfg);
        case BackendMode::Local:
            return create_local_speech_backend(cfg);
        case BackendMode::Embedded:
            return create_embedded_speech_backend(cfg);
        case BackendMode::Cascade:
            return create_cascade_backend(cfg);
        case BackendMode::UdpForward:
            return create_udp_forward_backend(cfg);
        case BackendMode::Loopback:
            return create_loopback_backend(cfg);
    }
    return create_remote_ws_backend(cfg);
}

} // namespace ps5buddy
