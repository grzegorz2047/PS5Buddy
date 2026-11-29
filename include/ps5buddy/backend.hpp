#pragma once

#include "ps5buddy/config.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ps5buddy {

class ModelManager;
enum class ModelSlot;

enum class BackendState {
    Disconnected,
    Connecting,
    Ready,
    StandbyLowMemory,
};

using AudioOutputCallback = std::function<void(const int16_t* pcm24k_mono, size_t sample_count)>;
using TextTranscriptCallback = std::function<void(const std::string& text)>;
using StateChangeCallback = std::function<void(BackendState new_state)>;

// Switchable full-duplex dialogue backend interface.
// All backends operate on Haru-4B's native 24 kHz mono PCM16 frames (3200 samples / 133.3 ms).
class IDialogueBackend {
public:
    virtual ~IDialogueBackend() = default;

    virtual bool start(AudioOutputCallback on_audio_out,
                       TextTranscriptCallback on_text_out,
                       StateChangeCallback on_state_change) = 0;

    virtual void stop() = 0;

    // Pushes one 24 kHz mono PCM16 frame (typically 3200 samples = 133.3 ms) to Haru-4B.
    // `speech_detected` indicates VAD status for standby/idle-unload tracking or optional gating.
    virtual bool push_audio_frame(const int16_t* pcm24k_mono,
                                  size_t sample_count,
                                  bool speech_detected) = 0;

    // Called by the memory watchdog when system free RAM drops below configured threshold.
    // Local backend releases the 4.5-7 GB model immediately; remote backend stays lightweight.
    virtual void on_memory_pressure(bool low_memory) = 0;

    // Resets the active dialogue KV-cache cleanly without reloading the model (~50 ms).
    // Called when a fresh browser phone call connects so Haru-4B greets and responds immediately.
    virtual void reset_session() {}
    virtual void set_model_manager(ModelManager*) {}
    virtual void reload_model(ModelSlot, const std::string&) {}
    virtual void set_language(const std::string&) {}
    virtual void apply_tuning(const ModelTuningConfig&) {}

    virtual BackendState state() const noexcept = 0;
    virtual double last_avg_ms() const noexcept { return 0.0; }
    virtual std::string name() const = 0;
};

std::unique_ptr<IDialogueBackend> create_remote_ws_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_local_speech_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_embedded_speech_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_cascade_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_udp_forward_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_loopback_backend(const DaemonConfig& cfg);
std::unique_ptr<IDialogueBackend> create_backend(const DaemonConfig& cfg);

} // namespace ps5buddy
