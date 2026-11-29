#include "ps5buddy/daemon.hpp"

#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

std::atomic<bool> g_stop_requested{false};

void signal_handler(int) {
    g_stop_requested.store(true);
}

void print_usage(const char* prog) {
    std::printf(
        "PS5Buddy - Full-duplex Haru-4B voice daemon with DualSense mic/mute HAL\n"
        "Usage: %s [options]\n\n"
        "Backend modes:\n"
        "  --mode remote|local|embedded|cascade|forward|loopback  Backend mode (default: remote)\n"
        "  --host <ip>                    LAN Haru-4B / default service host (default: 127.0.0.1)\n"
        "  --port <port>                  LAN Haru-4B WebSocket port (default: 8080)\n"
        "  --path <ws_path>               WebSocket endpoint path (default: /v1/dialogue)\n"
        "  --framing binary|json          WebSocket PCM framing (default: binary)\n"
        "  --speech-bin <path>            Local speech.cpp binary (default: speech)\n"
        "  --speech-lib <path>            speech.dll / libspeech.so path for --mode embedded\n"
        "  --model <gguf_path>            Haru-4B GGUF file path (e.g. C:\\PS5Buddy\\Haru-4B-Q6_K.gguf)\n"
        "  --compute-device <dev>         ggml device for embedded mode: auto|Vulkan0|Vulkan1|cpu\n"
        "  --asr-model <gguf_path>        Optional Qwen3-ASR GGUF for live 'You:' transcription in embedded mode\n"
        "  --asr-device <dev>             Device for companion ASR (default: cpu)\n"
        "  --cpu                          Force CPU inference in local/embedded mode (default: Vulkan)\n"
        "  --max-seconds <sec>            Max dialogue session length in seconds (default: 120)\n"
        "  --temperature <float>          Sampling temperature (default: 0.45)\n"
        "  --eop-bias <float>             End-of-pause response bias (default: 0.45)\n"
        "  --speak-first                  Have Haru-4B open the conversation\n"
        "  --hud                          Show native Win32 GDI live transcription window (PS5 TV / PC)\n"
        "  --hud-fullscreen               Run HUD borderless fullscreen (1920x1080 on PS5)\n"
        "  --web-port <port>              Enable Browser Phone Call HTTP/WS server (e.g. 8765)\n"
        "  --web-tls-port <port>          Enable native Browser Phone Call HTTPS/WSS server (e.g. 8443)\n"
        "  --web-cert <path>              PEM certificate for --web-tls-port (default: server.crt)\n"
        "  --web-key <path>               PEM private key for --web-tls-port (default: server.key)\n"
        "  --idle-unload <sec>            Unload local model after idle seconds (default: 120, 0=off)\n"
        "  --mic-udp <port>               Receive DualSense mic via PS5M UDP packets (e.g. 24001 on PS5)\n"
        "  --log-file <path>              Redirect stdout/stderr to log file (e.g. C:\\PS5Buddy\\ps5buddy.log)\n"
        "  --args-file <path>             Load additional CLI arguments from a text file (bypasses launcher argv limits)\n"
        "  --benchmark-frames <N>         Exit cleanly after receiving N frames (PS5 Vulkan benchmark)\n"
        "\n"
        "Cascade mode (ASR -> Ollama LLM -> TTS, supports Polish & fits 6 GB VRAM):\n"
        "  --asr-host <ip>                ASR host (default: 127.0.0.1)\n"
        "  --asr-port <port>              ASR port, e.g. speech serve qwen3-asr-0.6b (default: 8080)\n"
        "  --llm-host <ip>                Ollama host (default: 127.0.0.1)\n"
        "  --llm-port <port>              Ollama port (default: 11434)\n"
        "  --llm-model <name>             Ollama model name (default: llama3:8b)\n"
        "  --tts-host <ip>                TTS host (default: 127.0.0.1)\n"
        "  --tts-port <port>              TTS port (default: 8081)\n"
        "  --tts-voice <name>             TTS voice name (default: Paulina)\n"
        "  --system-prompt <text>         System prompt for cascade LLM\n"
        "\n"
        "Audio & DualSense options:\n"
        "  --in-device <substr>           Input mic device hint (default: \"DualSense\")\n"
        "  --out-device <substr>          Output speaker device hint (default: OS default; e.g. \"DualSense\")\n"
        "  --device <substr>              Shorthand to set both input and output device hint\n"
        "  --rate <hz>                    Hardware sample rate (default: 48000)\n"
        "  --null-audio                   Headless null audio device for testing\n"
        "  --no-hid                       Disable DualSense HID polling/LED control\n"
        "  --start-muted                  Start with microphone muted\n"
        "  --vad-threshold <float>        Base VAD RMS threshold (default: 0.012)\n"
        "  --gate-silence                 Send zeroed frames when VAD inactive\n"
        "  --lang <code>                  Dialogue language: auto|en|de|es|fr|ja|ko|pt|ru|zh (default: en)\n"
        "\n"
        "Memory budget guard:\n"
        "  --max-rss-mb <mb>              Daemon soft RSS ceiling in MB (default: 32)\n"
        "  --min-free-mb <mb>             Min free system RAM before local standby (default: 1536)\n"
        "  --verbose                      Enable verbose state/watchdog logs\n"
        "  --help                         Show this help message\n",
        prog);
}

bool append_args_from_file(const std::string& path, std::vector<std::string>& out) {
    std::ifstream f(path);
    if (!f.good()) return false;
    std::string line;
    while (std::getline(f, line)) {
        size_t i = 0;
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (i >= line.size() || line[i] == '#' || line[i] == ';') continue;
        while (i < line.size()) {
            while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
            if (i >= line.size() || line[i] == '#' || line[i] == ';') break;
            std::string tok;
            if (line[i] == '"') {
                ++i;
                while (i < line.size() && line[i] != '"') {
                    tok.push_back(line[i++]);
                }
                if (i < line.size() && line[i] == '"') ++i;
            } else {
                while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) {
                    tok.push_back(line[i++]);
                }
            }
            if (!tok.empty()) out.push_back(std::move(tok));
        }
    }
    return true;
}

std::vector<std::string> expand_cli_args(int argc, char** argv) {
    std::vector<std::string> expanded;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--args-file" && i + 1 < argc) {
            const std::string path = argv[++i];
            if (!append_args_from_file(path, expanded)) {
                std::fprintf(stderr, "[PS5Buddy] WARN: Could not read --args-file '%s'\n", path.c_str());
            }
        } else {
            expanded.push_back(a);
        }
    }
    // Convenience fallback: if launched with 0 args and ps5buddy.args sits beside the exe, load it automatically
    if (expanded.empty()) {
        if (!append_args_from_file("ps5buddy.args", expanded)) {
#if defined(_WIN32)
            char exe_path[MAX_PATH] = {};
            const DWORD n = GetModuleFileNameA(nullptr, exe_path, MAX_PATH);
            if (n > 0 && n < MAX_PATH) {
                std::string p(exe_path, n);
                const size_t sl = p.find_last_of("\\/");
                if (sl != std::string::npos) {
                    (void)append_args_from_file(p.substr(0, sl + 1) + "ps5buddy.args", expanded);
                }
            }
#endif
        }
    }
    return expanded;
}

} // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    ps5buddy::DaemonConfig cfg{};
    const std::vector<std::string> cli_args = expand_cli_args(argc, argv);

    for (size_t i = 0; i < cli_args.size(); ++i) {
        const std::string& arg = cli_args[i];
        auto need_val = [&](const char* name) -> const char* {
            if (i + 1 >= cli_args.size()) {
                std::fprintf(stderr, "Missing value for %s\n", name);
                std::exit(2);
            }
            return cli_args[++i].c_str();
        };

        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--mode") {
            const std::string m = need_val("--mode");
            if (m == "remote") cfg.backend_mode = ps5buddy::BackendMode::RemoteWs;
            else if (m == "local") cfg.backend_mode = ps5buddy::BackendMode::Local;
            else if (m == "embedded") cfg.backend_mode = ps5buddy::BackendMode::Embedded;
            else if (m == "cascade") cfg.backend_mode = ps5buddy::BackendMode::Cascade;
            else if (m == "forward") {
                cfg.backend_mode = ps5buddy::BackendMode::UdpForward;
                if (cfg.remote_port == 8080) cfg.remote_port = 24001;
            }
            else if (m == "loopback") cfg.backend_mode = ps5buddy::BackendMode::Loopback;
            else {
                std::fprintf(stderr, "Unknown --mode: %s (expected remote|local|embedded|cascade|forward|loopback)\n", m.c_str());
                return 2;
            }
        } else if (arg == "--host") {
            const std::string h = need_val("--host");
            cfg.remote_host = h;
            cfg.asr_host = h;
            cfg.llm_host = h;
            cfg.tts_host = h;
        } else if (arg == "--port") {
            cfg.remote_port = static_cast<uint16_t>(std::atoi(need_val("--port")));
        } else if (arg == "--path") {
            cfg.remote_path = need_val("--path");
        } else if (arg == "--framing") {
            const std::string f = need_val("--framing");
            cfg.ws_framing = (f == "json") ? ps5buddy::WsFramingMode::JsonBase64
                                           : ps5buddy::WsFramingMode::BinaryPcm16;
        } else if (arg == "--speech-bin") {
            cfg.speech_bin_path = need_val("--speech-bin");
        } else if (arg == "--speech-lib") {
            cfg.speech_lib_path = need_val("--speech-lib");
        } else if (arg == "--model") {
            cfg.model_path = need_val("--model");
        } else if (arg == "--compute-device") {
            cfg.compute_device = need_val("--compute-device");
        } else if (arg == "--asr-model") {
            cfg.asr_model_path = need_val("--asr-model");
        } else if (arg == "--asr-device") {
            cfg.asr_device = need_val("--asr-device");
        } else if (arg == "--mic-udp") {
            cfg.mic_udp_port = static_cast<uint16_t>(std::atoi(need_val("--mic-udp")));
        } else if (arg == "--log-file") {
            cfg.log_file_path = need_val("--log-file");
        } else if (arg == "--benchmark-frames") {
            cfg.benchmark_frames = std::atoi(need_val("--benchmark-frames"));
        } else if (arg == "--cpu") {
            cfg.prefer_vulkan = false;
        } else if (arg == "--max-seconds") {
            cfg.max_seconds = std::atoi(need_val("--max-seconds"));
        } else if (arg == "--temperature") {
            cfg.temperature = std::strtod(need_val("--temperature"), nullptr);
        } else if (arg == "--eop-bias") {
            cfg.eop_bias = std::strtod(need_val("--eop-bias"), nullptr);
        } else if (arg == "--speak-first") {
            cfg.speak_first = true;
        } else if (arg == "--hud") {
            cfg.enable_hud = true;
        } else if (arg == "--hud-fullscreen") {
            cfg.enable_hud = true;
            cfg.hud_fullscreen = true;
        } else if (arg == "--web-port") {
            cfg.web_port = static_cast<uint16_t>(std::atoi(need_val("--web-port")));
        } else if (arg == "--web-tls-port") {
            cfg.web_tls_port = static_cast<uint16_t>(std::atoi(need_val("--web-tls-port")));
        } else if (arg == "--web-cert") {
            cfg.web_cert_path = need_val("--web-cert");
        } else if (arg == "--web-key") {
            cfg.web_key_path = need_val("--web-key");
        } else if (arg == "--idle-unload") {
            cfg.local_idle_unload_sec = std::atoi(need_val("--idle-unload"));
        } else if (arg == "--asr-host") {
            cfg.asr_host = need_val("--asr-host");
        } else if (arg == "--asr-port") {
            cfg.asr_port = static_cast<uint16_t>(std::atoi(need_val("--asr-port")));
        } else if (arg == "--llm-host") {
            cfg.llm_host = need_val("--llm-host");
        } else if (arg == "--llm-port") {
            cfg.llm_port = static_cast<uint16_t>(std::atoi(need_val("--llm-port")));
        } else if (arg == "--llm-model") {
            cfg.llm_model = need_val("--llm-model");
        } else if (arg == "--tts-host") {
            cfg.tts_host = need_val("--tts-host");
        } else if (arg == "--tts-port") {
            cfg.tts_port = static_cast<uint16_t>(std::atoi(need_val("--tts-port")));
        } else if (arg == "--tts-voice") {
            cfg.tts_voice = need_val("--tts-voice");
        } else if (arg == "--system-prompt") {
            cfg.cascade_system_prompt = need_val("--system-prompt");
        } else if (arg == "--in-device") {
            cfg.input_device_hint = need_val("--in-device");
        } else if (arg == "--out-device") {
            cfg.output_device_hint = need_val("--out-device");
        } else if (arg == "--device") {
            const std::string d = need_val("--device");
            cfg.input_device_hint = d;
            cfg.output_device_hint = d;
        } else if (arg == "--rate") {
            cfg.hw_sample_rate = static_cast<uint32_t>(std::atoi(need_val("--rate")));
        } else if (arg == "--null-audio") {
            cfg.use_null_audio = true;
        } else if (arg == "--no-hid") {
            cfg.enable_dualsense_hid = false;
        } else if (arg == "--start-muted") {
            cfg.start_muted = true;
        } else if (arg == "--vad-threshold") {
            cfg.vad_energy_threshold = std::strtof(need_val("--vad-threshold"), nullptr);
        } else if (arg == "--gate-silence") {
            cfg.gate_silence_when_idle = true;
        } else if (arg == "--lang") {
            cfg.language = need_val("--lang");
        } else if (arg == "--max-rss-mb") {
            cfg.max_daemon_rss_mb = static_cast<uint64_t>(std::strtoull(need_val("--max-rss-mb"), nullptr, 10));
        } else if (arg == "--min-free-mb") {
            cfg.min_system_free_mb = static_cast<uint64_t>(std::strtoull(need_val("--min-free-mb"), nullptr, 10));
        } else if (arg == "--verbose" || arg == "-v") {
            cfg.verbose = true;
        } else {
            std::fprintf(stderr, "Unknown argument: %s\n", arg.c_str());
            print_usage(argv[0]);
            return 2;
        }
    }

    if (!cfg.log_file_path.empty()) {
        if (std::freopen(cfg.log_file_path.c_str(), "w", stdout) != nullptr) {
#if defined(_WIN32)
            (void)_dup2(_fileno(stdout), _fileno(stderr));
#else
            (void)dup2(fileno(stdout), fileno(stderr));
#endif
        }
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    std::unique_ptr<ps5buddy::HudWindow> hud;
    if (cfg.enable_hud) {
        hud = std::make_unique<ps5buddy::HudWindow>();
        hud->start(cfg.hud_fullscreen, "PS5Buddy - Haru-4B Live");
        hud->set_status_line("Starting PS5Buddy & loading Haru-4B...");
    }

    ps5buddy::VoiceDaemon daemon(cfg);
    if (hud) {
        daemon.set_hud(hud.get());
    }
    if (!daemon.start()) {
        std::fprintf(stderr, "[PS5Buddy] Failed to start voice daemon.\n");
        if (hud) hud->stop();
        return 1;
    }

    std::printf("[PS5Buddy] Running. Press DualSense Mute button"
#if defined(_WIN32)
                ", [m] to toggle mute, [s] for stats, or [q]/Ctrl+C to quit.\n"
#else
                " or Ctrl+C to quit.\n"
#endif
    );

    int exit_code = 0;
    while (!g_stop_requested.load()) {
        if (hud && hud->close_requested()) {
            break;
        }
        if (cfg.benchmark_frames > 0) {
            const auto st = daemon.stats();
            if (st.frames_received >= static_cast<uint64_t>(cfg.benchmark_frames)) {
                std::printf("[PS5Buddy] Benchmark target reached (%d frames received).\n", cfg.benchmark_frames);
                break;
            }
            if (cfg.backend_mode == ps5buddy::BackendMode::Embedded &&
                st.backend_state == ps5buddy::BackendState::Disconnected) {
                std::fprintf(stderr, "[PS5Buddy] Embedded backend stopped unexpectedly during benchmark.\n");
                exit_code = 1;
                break;
            }
        }
#if defined(_WIN32)
        if (cfg.log_file_path.empty() && _kbhit()) {
            const int ch = _getch();
            if (ch == 'm' || ch == 'M') {
                daemon.toggle_mute();
            } else if (ch == 's' || ch == 'S') {
                const auto st = daemon.stats();
                std::printf("[Stats] tx=%llu rx=%llu vad=%llu rss=%.2fMB freeRAM=%.0fMB muted=%s\n",
                            static_cast<unsigned long long>(st.frames_sent),
                            static_cast<unsigned long long>(st.frames_received),
                            static_cast<unsigned long long>(st.vad_active_frames),
                            st.last_rss_mb,
                            st.last_free_ram_mb,
                            st.muted ? "yes" : "no");
            } else if (ch == 'q' || ch == 'Q') {
                break;
            }
        }
#endif
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    daemon.stop();
    if (hud) {
        hud->stop();
    }
    const auto final_stats = daemon.stats();
    std::printf("[PS5Buddy] Stopped cleanly | tx=%llu rx=%llu peak/last RSS=%.2f MB\n",
                static_cast<unsigned long long>(final_stats.frames_sent),
                static_cast<unsigned long long>(final_stats.frames_received),
                final_stats.last_rss_mb);
    return exit_code;
}
