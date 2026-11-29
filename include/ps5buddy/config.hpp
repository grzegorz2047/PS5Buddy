#pragma once

#include <cstdint>
#include <string>

namespace ps5buddy {

// Haru-4B native full-duplex audio parameters (7.5 Hz frame cadence = 133.33 ms)
constexpr uint32_t kHaruSampleRate = 24000;
constexpr uint16_t kHaruChannels = 1;
constexpr size_t   kHaruFrameSamples = 3200; // 24000 / 7.5 = 3200 samples (~133.3 ms)
constexpr size_t   kHaruFrameBytes = kHaruFrameSamples * sizeof(int16_t);

enum class BackendMode {
    RemoteWs,  // Thin background daemon (<20 MB RAM) streaming over LAN WebSocket to `speech serve` (Haru-4B)
    Local,     // Local `speech.cpp` subprocess (`speech worker` over pipes)
    Embedded,  // Single-process in-memory `speech.dll`/`libspeech` C API (ideal for PS5 prospero-win RADV Vulkan!)
    Cascade,   // VAD Utterance -> speech.cpp ASR (Polish/EN) -> Ollama LLM -> TTS (fits 6 GB VRAM!)
    UdpForward,// Captures PC/DualSense mic and streams PS5M v1 UDP packets directly to PS5 (--mic-udp 24001)
    Loopback,  // Local audio diagnostic echo (no AI model required)
};

enum class WsFramingMode {
    BinaryPcm16, // Raw PCM16 little-endian binary WebSocket frames (lowest overhead)
    JsonBase64,  // JSON text frames carrying base64-encoded PCM16 chunks
};

struct DaemonConfig {
    BackendMode backend_mode = BackendMode::RemoteWs;

    // Audio hardware configuration (DualSense USB audio operates natively at 48 kHz)
    uint32_t hw_sample_rate = 48000;
    uint16_t hw_capture_channels = 2;
    uint16_t hw_playback_channels = 2;
    std::string input_device_hint = "DualSense"; // Matches WinMM 31-char truncated "Headset Microphone (DualSense W"
    std::string output_device_hint = "";         // Empty = OS default speakers/headphones (or pass "DualSense")
    bool use_null_audio = false;                 // Headless / automated test mode
    uint16_t mic_udp_port = 0;                   // If > 0, receive mic PCM16 via PS5M UDP packets (for PS5 prospero-win!)
    std::string log_file_path;                   // Optional log file mirror (e.g. C:\PS5Buddy\ps5buddy.log on PS5)
    int benchmark_frames = 0;                    // If > 0, exit cleanly after N frames and print ms/frame stats
    bool enable_hud = false;                     // Show native Win32 GDI live transcription HUD (PS5 TV / PC)
    bool hud_fullscreen = false;                 // Borderless fullscreen HUD filling PS5 1920x1080 display

    // Embedded Browser Phone Call server (call Haru-4B directly from smartphone / PC browser over LAN)
    uint16_t    web_port = 0;                    // Plain HTTP + WS port (e.g. 8765), 0 = disabled
    uint16_t    web_tls_port = 0;                // Native HTTPS + WSS port via dynamic OpenSSL 3 (e.g. 8443), 0 = disabled
    std::string web_cert_path = "server.crt";    // PEM certificate path (resolved relative to CWD or exe dir)
    std::string web_key_path = "server.key";     // PEM private key path (resolved relative to CWD or exe dir)

    // DualSense HID mute button & orange LED feedback
    bool enable_dualsense_hid = true;
    bool start_muted = false;

    // Continuous full-duplex VAD & barge-in settings
    float vad_energy_threshold = 0.012f;   // Normalized RMS threshold [0.0 .. 1.0]
    float vad_barge_in_multiplier = 2.2f;  // Raised threshold while AI is speaking (echo guard)
    int   vad_hangover_frames = 4;         // Keep active ~533 ms after speech stops
    bool  gate_silence_when_idle = false;  // If true, transmit zeroed frames when VAD is inactive

    // Remote WebSocket backend (`speech serve haru-4b`)
    std::string remote_host = "127.0.0.1";
    uint16_t    remote_port = 8080;
    std::string remote_path = "/v1/dialogue";
    WsFramingMode ws_framing = WsFramingMode::BinaryPcm16;
    int reconnect_initial_ms = 500;
    int reconnect_max_ms = 8000;

    // Local / Embedded `speech.cpp` backend (PC Vulkan or PS5 prospero-win RADV Vulkan 8160 MiB)
    std::string speech_bin_path = "speech";
    std::string speech_lib_path = "speech.dll"; // Loaded dynamically in --mode embedded (next to exe or PATH)
    std::string model_path = "haru-4b:q4_k";
    std::string compute_device = "auto"; // "auto", "gpu", "cpu", or device name from `speech devices` (e.g. "Vulkan0" on PS5)
    std::string asr_model_path;          // Optional companion Qwen3-ASR GGUF for live "You:" HUD transcription in embedded mode
    std::string asr_device = "cpu";      // Run companion ASR on CPU (0 GPU contention with Haru-4B) or Vulkan0
    std::string language = "en";         // Haru-4B declared languages: auto, de, en, es, fr, ja, ko, pt, ru, zh
    std::string bot_name = "Alex";
    std::string bot_gender = "male";     // "male" or "female"
    std::string backchannel = "mid";     // "low", "mid", "high"
    std::string situation = "Having a friendly voice phone call while gaming.";
    std::string persona_prompt = "A friendly, responsive gaming buddy who speaks clear, short, natural English sentences.";
    double temperature = 0.65;           // Official Haru-4B Q8_0 sweet spot (0.45 made Q8_0 over-predict silence)
    int    top_k = 25;
    double guidance_scale = 1.5;
    double eop_bias = 0.90;              // Positive bias makes Haru-4B start replying promptly after user speaks
    int  max_seconds = 120;              // Bounds per-conversation VRAM/RAM cache growth in speech.cpp
    bool speak_first = false;
    bool prefer_vulkan = true;
    int  local_idle_unload_sec = 120; // Unload local model after inactivity to release RAM (0 = never)

    // Cascade mode (ASR -> Ollama LLM -> TTS): ideal for 6 GB VRAM & Polish language support
    std::string asr_host = "127.0.0.1";
    uint16_t    asr_port = 8080;
    std::string asr_path = "/v1/audio/transcriptions";

    std::string llm_host = "127.0.0.1";
    uint16_t    llm_port = 11434;
    std::string llm_path = "/api/chat";
    std::string llm_model = "llama3:8b";
    std::string cascade_system_prompt =
        "Jestes PS5Buddy - inteligentnym, konkretnym kumplem do rozmowy glosowej podczas grania na PS5. "
        "Odpowiadaj zawsze w jezyku uzytkownika (domyslnie po polsku), rzeczowo i naturalnie, "
        "w 1-3 krotkich zdaniach bez markdownu, wypunktowan ani emotikon.";

    std::string tts_host = "127.0.0.1";
    uint16_t    tts_port = 8081;
    std::string tts_path = "/v1/audio/speech";
    std::string tts_voice = "Paulina"; // Matches "Microsoft Paulina Desktop - Polish" (or "Zira" / speech.cpp voice)

    int cascade_end_silence_frames = 7;  // ~933 ms of silence ends an utterance (avoids mid-sentence cuts)
    int cascade_max_utterance_sec = 18;

    // Memory budget watchdog (essential for constrained background execution)
    uint64_t max_daemon_rss_mb = 32;     // Target ceiling in remote daemon mode (set e.g. 6144 in local mode)
    uint64_t min_system_free_mb = 1536;  // Unload local model / standby if system free RAM drops below this
    int      watchdog_interval_ms = 1000;
    bool     verbose = false;
};

} // namespace ps5buddy
