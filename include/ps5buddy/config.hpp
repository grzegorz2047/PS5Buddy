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

struct ModelTuningConfig {
    // Engine mode: "haru" (Full-Duplex Haru-4B) or "cascade" (Local ASR -> llama.cpp LLM -> Piper/Qwen3 TTS)
    std::string engine_mode = "haru";

    // Character card & conversation language (Haru-4B & Cascade)
    std::string language = "en";
    std::string bot_name = "Alex";
    std::string bot_gender = "male";     // "male" or "female"
    std::string other_name = "";         // User's name (optional)
    std::string relationship = "";       // Relationship between AI & user (optional)
    std::string situation = "Having a friendly voice phone call while gaming.";
    std::string persona_prompt = "A friendly, calm gaming buddy who speaks clear, short, natural sentences and waits for the user to finish talking.";
    std::string backchannel = "low";     // "low", "mid", "high"

    // Cascade LLM & TTS controls
    std::string tts_voice = "ryan";      // Qwen3-TTS built-in speaker (ryan/aiden/serena/vivian/dylan/eric/sohee/ono_anna/uncle_fu)
    float   tts_speed = 1.0f;            // [0.70 .. 1.40] Cascade TTS speaking speed
    int     llm_max_tokens = 160;        // [40 .. 400] Max tokens per Cascade reply
    int     llm_ctx_size = 4096;         // [1024 .. 8192] Cascade LLM context window

    // Sampling, voice stability & context length (Haru-4B & Cascade LLM)
    double  temperature = 0.60;          // [0.0 .. 1.5]
    int     top_k = 25;                  // [0 .. 100]
    double  top_p = 0.92;                // [0.05 .. 1.0]
    double  guidance_scale = 1.70;       // [1.0 .. 2.0] higher = tighter voice/timbre adherence
    double  eop_bias = 0.0;              // [-3.0 .. +3.0] 0.0 official default; lower = less self-talk/interruptions
    int64_t seed = 42;                   // -1 = random per session, >= 0 = fixed seed for voice stability
    int     max_seconds = 600;           // [60 .. 1800] 10 min (~290 MB KV-cache on PS5's 12 GB GPU)
    bool    speak_first = false;
    std::string voice_path = "";         // Optional .wav or .voice.gguf reference voice to lock speaker timbre
    uint64_t voice_revision = 0;         // Bumped when voice file is replaced on disk (not persisted)

    // Anti-self-talk, context retention & mic/VAD pipeline
    int   idle_reset_seconds = 0;        // 0 = disabled (never silently wipe context), or [30 .. 600]
    bool  gate_silence_when_idle = true; // Send clean -66 dB room-floor dither during silence/echo
    float vad_energy_threshold = 0.015f; // [0.003 .. 0.100]
    float vad_barge_in_multiplier = 2.5f;// [1.0 .. 4.5] raised threshold while AI speaks (echo guard)
    float mic_agc_max_gain = 2.5f;       // [1.0 .. 6.5] caps mic boost so room noise isn't amplified into speech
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
    float vad_energy_threshold = 0.015f;   // Normalized RMS threshold [0.0 .. 1.0]
    float vad_barge_in_multiplier = 2.5f;  // Raised threshold while AI is speaking (echo guard)
    int   vad_hangover_frames = 4;         // Keep active ~533 ms after speech stops
    bool  gate_silence_when_idle = true;   // Transmit clean -66 dB floor when VAD is inactive (prevents echo/self-talk)
    float mic_agc_max_gain = 2.5f;         // Max automatic mic gain [1.0 .. 6.5]

    // Remote WebSocket backend (`speech serve haru-4b`)
    std::string remote_host = "127.0.0.1";
    uint16_t    remote_port = 8080;
    std::string remote_path = "/v1/dialogue";
    WsFramingMode ws_framing = WsFramingMode::BinaryPcm16;
    int reconnect_initial_ms = 500;
    int reconnect_max_ms = 8000;

    // Local / Embedded `speech.cpp` backend (PC Vulkan or PS5 prospero-win RADV Vulkan 12 GB)
    std::string speech_bin_path = "speech";
    std::string speech_lib_path = "speech.dll"; // Loaded dynamically in --mode embedded (next to exe or PATH)
    std::string model_path = "haru-4b:q4_k";
    std::string compute_device = "auto"; // "auto", "gpu", "cpu", or device name from `speech devices` (e.g. "Vulkan0" on PS5)
    std::string asr_model_path;          // Companion/Cascade ASR GGUF (Qwen3-ASR / Parakeet-TDT-v3)
    std::string asr_device = "cpu";      // Run ASR on CPU (0 GPU contention) or Vulkan0
    std::string llm_model_path;          // Local Cascade LLM GGUF (Bielik / Qwen3 / Gemma 3 via llama.dll)
    std::string tts_model_path;          // Local Cascade TTS (.onnx Piper via sherpa-onnx OR .gguf Qwen3-TTS via speech.dll)
    std::string engine_mode = "haru";    // "haru" or "cascade"
    std::string cascade_tts_voice = "ryan";
    float       tts_speed = 1.0f;
    int         llm_max_tokens = 160;
    int         llm_ctx_size = 4096;
    std::string language = "en";         // Haru-4B declared languages: auto, de, en, es, fr, ja, ko, pt, ru, zh
    std::string bot_name = "Alex";
    std::string bot_gender = "male";     // "male" or "female"
    std::string other_name = "";         // User's name in Haru-4B character card
    std::string relationship = "";       // Relationship in Haru-4B character card
    std::string backchannel = "low";     // "low", "mid", "high"
    std::string situation = "Having a friendly voice phone call while gaming.";
    std::string persona_prompt = "A friendly, calm gaming buddy who speaks clear, short, natural sentences and waits for the user to finish talking.";
    double  temperature = 0.60;
    int     top_k = 25;
    double  top_p = 0.92;
    double  guidance_scale = 1.70;
    double  eop_bias = 0.0;              // Official Haru-4B default (0.0); positive replies faster, negative waits longer
    int64_t seed = 42;                   // Fixed seed keeps speaker voice more consistent across sessions (-1 = random)
    int     max_seconds = 600;           // 10 min conversation context (~0.3 GB KV-cache on PS5 12 GB GPU)
    int     idle_reset_seconds = 0;      // 0 = disabled (never wipe context silently on silence)
    bool    speak_first = false;
    std::string voice_path;              // Optional .wav or .voice.gguf reference voice to anchor speaker identity
    bool prefer_vulkan = true;
    int  local_idle_unload_sec = 120; // Unload local model after inactivity to release RAM (0 = never)

    ModelTuningConfig to_tuning() const {
        ModelTuningConfig t{};
        t.engine_mode = engine_mode;
        t.language = language;
        t.bot_name = bot_name;
        t.bot_gender = bot_gender;
        t.other_name = other_name;
        t.relationship = relationship;
        t.situation = situation;
        t.persona_prompt = persona_prompt;
        t.backchannel = backchannel;
        t.tts_voice = cascade_tts_voice;
        t.tts_speed = tts_speed;
        t.llm_max_tokens = llm_max_tokens;
        t.llm_ctx_size = llm_ctx_size;
        t.temperature = temperature;
        t.top_k = top_k;
        t.top_p = top_p;
        t.guidance_scale = guidance_scale;
        t.eop_bias = eop_bias;
        t.seed = seed;
        t.max_seconds = max_seconds;
        t.speak_first = speak_first;
        t.voice_path = voice_path;
        t.idle_reset_seconds = idle_reset_seconds;
        t.gate_silence_when_idle = gate_silence_when_idle;
        t.vad_energy_threshold = vad_energy_threshold;
        t.vad_barge_in_multiplier = vad_barge_in_multiplier;
        t.mic_agc_max_gain = mic_agc_max_gain;
        return t;
    }

    void apply_tuning(const ModelTuningConfig& t) {
        engine_mode = t.engine_mode;
        language = t.language;
        bot_name = t.bot_name;
        bot_gender = t.bot_gender;
        other_name = t.other_name;
        relationship = t.relationship;
        situation = t.situation;
        persona_prompt = t.persona_prompt;
        backchannel = t.backchannel;
        cascade_tts_voice = t.tts_voice;
        tts_speed = t.tts_speed;
        llm_max_tokens = t.llm_max_tokens;
        llm_ctx_size = t.llm_ctx_size;
        temperature = t.temperature;
        top_k = t.top_k;
        top_p = t.top_p;
        guidance_scale = t.guidance_scale;
        eop_bias = t.eop_bias;
        seed = t.seed;
        max_seconds = t.max_seconds;
        speak_first = t.speak_first;
        voice_path = t.voice_path;
        idle_reset_seconds = t.idle_reset_seconds;
        gate_silence_when_idle = t.gate_silence_when_idle;
        vad_energy_threshold = t.vad_energy_threshold;
        vad_barge_in_multiplier = t.vad_barge_in_multiplier;
        mic_agc_max_gain = t.mic_agc_max_gain;
    }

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
