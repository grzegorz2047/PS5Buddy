#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ps5buddy {

// PS5M v1 UDP microphone packet header (16 bytes, little-endian)
// Sent by native PS5 `ps5_mic_bridge.elf` (libSceAudioIn -> 127.0.0.1:24001) or PC sender.
#pragma pack(push, 1)
struct Ps5MicUdpHeader {
    char     magic[4];    // "PS5M"
    uint16_t seq;         // Wrapping packet sequence number
    uint16_t flags;       // Bit 0 (0x01): DualSense mic muted
    uint32_t sample_rate; // e.g., 24000 or 48000 Hz
    uint16_t channels;    // 1 (mono) or 2 (stereo)
    uint16_t frame_count; // PCM16 frames following this header
};
#pragma pack(pop)
static_assert(sizeof(Ps5MicUdpHeader) == 16, "Ps5MicUdpHeader must be 16 bytes");
constexpr uint16_t kPs5MicFlagMuted = 0x0001;

struct AudioDeviceConfig {
    uint32_t sample_rate = 48000;
    uint16_t capture_channels = 2;
    uint16_t playback_channels = 2;
    size_t   period_frames = 960; // 20 ms at 48 kHz
    std::string input_device_hint = "DualSense";
    std::string output_device_hint = "";
    uint16_t mic_udp_port = 0;    // When > 0, receive mic capture over PS5M UDP packets
};

using CaptureCallback = std::function<void(const int16_t* frames, size_t frame_count)>;
using PlaybackCallback = std::function<void(int16_t* frames, size_t frame_count)>;

class IAudioDevice {
public:
    virtual ~IAudioDevice() = default;
    virtual bool start(const AudioDeviceConfig& cfg,
                       CaptureCallback on_capture,
                       PlaybackCallback on_playback) = 0;
    virtual void stop() = 0;
    virtual std::string backend_name() const = 0;
};

// Picks native OS backend (WinMM on Windows, ALSA on Linux, OSS on FreeBSD), UDP-mic+playback mode, or null device.
std::unique_ptr<IAudioDevice> create_audio_device(bool use_null_device, uint16_t mic_udp_port = 0);

} // namespace ps5buddy
