#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/i18n.hpp"
#include "ps5buddy/web_call_server.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ps5buddy {

namespace {

#if defined(_WIN32)
using NetSock = SOCKET;
constexpr NetSock kBadSock = INVALID_SOCKET;
inline void close_net_sock(NetSock s) { ::closesocket(s); }
void ensure_wsa() {
    static std::once_flag once;
    std::call_once(once, []() {
        WSADATA wsa{};
        (void)WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}
std::string exe_directory() {
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::string p(buf, n);
    const size_t sl = p.find_last_of("\\/");
    return (sl == std::string::npos) ? std::string{} : p.substr(0, sl + 1);
}
bool dir_exists(const std::string& p) {
    const DWORD attr = GetFileAttributesA(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}
#else
using NetSock = int;
constexpr NetSock kBadSock = -1;
inline void close_net_sock(NetSock s) { ::close(s); }
void ensure_wsa() {}
std::string exe_directory() { return {}; }
bool dir_exists(const std::string& p) {
    struct stat st{};
    return ::stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
#endif

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string sanitize_single_line(const std::string& raw, size_t max_len = 360) {
    std::string out;
    out.reserve(std::min(raw.size(), max_len));
    for (unsigned char c : raw) {
        if (c == '\r' || c == '\n' || c == '\t') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
        } else if (c >= 0x20) {
            out.push_back(static_cast<char>(c));
        }
        if (out.size() >= max_len) break;
    }
    return trim(out);
}

bool parse_bool_str(const std::string& v, bool fallback) {
    const std::string l = to_lower(trim(v));
    if (l == "1" || l == "true" || l == "yes" || l == "on") return true;
    if (l == "0" || l == "false" || l == "no" || l == "off") return false;
    return fallback;
}

std::string join_path(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    const char last = dir.back();
    if (last == '\\' || last == '/') return dir + name;
#if defined(_WIN32)
    return dir + "\\" + name;
#else
    return dir + "/" + name;
#endif
}

std::string to_ps5_display_path(const std::string& p) {
    std::string s = p;
    std::replace(s.begin(), s.end(), '\\', '/');
    const std::string low = to_lower(s);
    if (low.rfind("f:/", 0) == 0) return "/data/" + s.substr(3);
    if (low.rfind("d:/", 0) == 0) return "/mnt/ext1/" + s.substr(3);
    if (low.rfind("e:/", 0) == 0) return "/mnt/usb0/" + s.substr(3);
    if (low.rfind("z:/", 0) == 0) return "/" + s.substr(3);
    return p;
}

std::string basename_of(const std::string& p) {
    const size_t pos = p.find_last_of("\\/");
    return (pos == std::string::npos) ? p : p.substr(pos + 1);
}

std::string guess_slot_from_name(const std::string& name) {
    const std::string low = to_lower(name);
    if (low.size() > 5 && low.substr(low.size() - 5) == ".onnx") return "tts";
    if (low.find("haru") != std::string::npos) return "haru";
    if (low.find("tts") != std::string::npos || low.find("piper") != std::string::npos ||
        low.find("gosia") != std::string::npos || low.find("darkman") != std::string::npos ||
        low.find("lessac") != std::string::npos || low.find("kokoro") != std::string::npos) {
        return "tts";
    }
    if (low.find("asr") != std::string::npos || low.find("whisper") != std::string::npos ||
        low.find("parakeet") != std::string::npos || low.find("transcribe") != std::string::npos) {
        return "asr";
    }
    if (low.find("bielik") != std::string::npos || low.find("qwen") != std::string::npos ||
        low.find("gemma") != std::string::npos || low.find("llama") != std::string::npos ||
        low.find("mistral") != std::string::npos || low.find("instruct") != std::string::npos ||
        low.find("phi-") != std::string::npos) {
        return "llm";
    }
    return "other";
}

bool has_suffix_ci(const std::string& s, const char* suf) {
    const size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    return to_lower(s.substr(s.size() - n)) == suf;
}

std::string slot_label(ModelSlot s) {
    switch (s) {
        case ModelSlot::Haru: return "Haru-4B";
        case ModelSlot::Asr:  return "ASR";
        case ModelSlot::Llm:  return "Cascade LLM";
        case ModelSlot::Tts:  return "Cascade TTS";
    }
    return "Model";
}

std::string slot_id_str(ModelSlot s) {
    switch (s) {
        case ModelSlot::Haru: return "haru";
        case ModelSlot::Asr:  return "asr";
        case ModelSlot::Llm:  return "llm";
        case ModelSlot::Tts:  return "tts";
    }
    return "haru";
}

struct ParsedUrl {
    std::string scheme; // "https", "http", "ftp"
    std::string user;
    std::string pass;
    std::string host;
    uint16_t port = 0;
    std::string path;   // starts with '/'
};

bool parse_url(const std::string& raw, ParsedUrl& out) {
    const size_t sep = raw.find("://");
    if (sep == std::string::npos) return false;
    out = ParsedUrl{};
    out.scheme = to_lower(raw.substr(0, sep));
    if (out.scheme != "https" && out.scheme != "http" && out.scheme != "ftp") return false;

    const size_t auth_start = sep + 3;
    const size_t path_pos = raw.find('/', auth_start);
    std::string authority = (path_pos == std::string::npos)
                                ? raw.substr(auth_start)
                                : raw.substr(auth_start, path_pos - auth_start);
    out.path = (path_pos == std::string::npos) ? "/" : raw.substr(path_pos);

    const size_t at = authority.rfind('@');
    if (at != std::string::npos) {
        const std::string cred = authority.substr(0, at);
        authority = authority.substr(at + 1);
        const size_t col = cred.find(':');
        if (col == std::string::npos) {
            out.user = cred;
        } else {
            out.user = cred.substr(0, col);
            out.pass = cred.substr(col + 1);
        }
    }

    const size_t col = authority.rfind(':');
    if (col != std::string::npos) {
        out.host = authority.substr(0, col);
        out.port = static_cast<uint16_t>(std::atoi(authority.substr(col + 1).c_str()));
    } else {
        out.host = authority;
    }
    if (out.port == 0) {
        if (out.scheme == "https") out.port = 443;
        else if (out.scheme == "http") out.port = 80;
        else out.port = 21;
    }
    return !out.host.empty();
}

NetSock tcp_connect_host(const std::string& host, uint16_t port, int timeout_ms) {
    ensure_wsa();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* res = nullptr;
    const std::string port_s = std::to_string(port);
    if (getaddrinfo(host.c_str(), port_s.c_str(), &hints, &res) != 0 || !res) {
        return kBadSock;
    }
    NetSock sock = kBadSock;
    for (addrinfo* p = res; p != nullptr; p = p->ai_next) {
        NetSock s = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == kBadSock) continue;
#if defined(_WIN32)
        DWORD tv = static_cast<DWORD>(timeout_ms);
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
        if (::connect(s, p->ai_addr, static_cast<int>(p->ai_addrlen)) == 0) {
            sock = s;
            break;
        }
        close_net_sock(s);
    }
    freeaddrinfo(res);
    return sock;
}

struct DynClientSsl {
    using FnMethod  = const void* (*)();
    using FnCtxNew  = void* (*)(const void*);
    using FnCtxFree = void (*)(void*);
    using FnSetVer  = void (*)(void*, int, void*);
    using FnSslNew  = void* (*)(void*);
    using FnSslFree = void (*)(void*);
    using FnSetFd   = int (*)(void*, int);
    using FnCtrl    = long (*)(void*, int, long, void*);
    using FnConnect = int (*)(void*);
    using FnRead    = int (*)(void*, void*, int);
    using FnWrite   = int (*)(void*, const void*, int);
    using FnShut    = int (*)(void*);

#if defined(_WIN32)
    HMODULE crypto = nullptr;
    HMODULE ssl = nullptr;
#else
    void* crypto = nullptr;
    void* ssl = nullptr;
#endif
    FnMethod  TLS_client_method = nullptr;
    FnCtxNew  SSL_CTX_new = nullptr;
    FnCtxFree SSL_CTX_free = nullptr;
    FnSetVer  SSL_CTX_set_verify = nullptr;
    FnSslNew  SSL_new = nullptr;
    FnSslFree SSL_free = nullptr;
    FnSetFd   SSL_set_fd = nullptr;
    FnCtrl    SSL_ctrl = nullptr;
    FnConnect SSL_connect = nullptr;
    FnRead    SSL_read = nullptr;
    FnWrite   SSL_write = nullptr;
    FnShut    SSL_shutdown = nullptr;

    ~DynClientSsl() { close(); }

    bool load() {
        if (ssl) return true;
#if defined(_WIN32)
        const std::string dir = exe_directory();
        for (const auto& c : {dir + "libcrypto-3-x64.dll", dir + "libcrypto-4-x64.dll",
                              dir + "libcrypto-3.dll", dir + "libcrypto-4.dll",
                              std::string("libcrypto-3-x64.dll"), std::string("libcrypto-4-x64.dll"),
                              std::string("libcrypto-3.dll"), std::string("libcrypto-4.dll")}) {
            if (c.empty()) continue;
            HMODULE h = LoadLibraryExA(c.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!h) h = LoadLibraryA(c.c_str());
            if (h) { crypto = h; break; }
        }
        for (const auto& c : {dir + "libssl-3-x64.dll", dir + "libssl-4-x64.dll",
                              dir + "libssl-3.dll", dir + "libssl-4.dll",
                              std::string("libssl-3-x64.dll"), std::string("libssl-4-x64.dll"),
                              std::string("libssl-3.dll"), std::string("libssl-4.dll")}) {
            if (c.empty()) continue;
            HMODULE h = LoadLibraryExA(c.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!h) h = LoadLibraryA(c.c_str());
            if (h) { ssl = h; break; }
        }
        auto sym = [&](const char* n) -> void* { return ssl ? reinterpret_cast<void*>(GetProcAddress(ssl, n)) : nullptr; };
#else
        for (const char* c : {"libssl.so.3", "libssl.so", "libssl.dylib"}) {
            void* h = dlopen(c, RTLD_NOW | RTLD_LOCAL);
            if (h) { ssl = h; break; }
        }
        auto sym = [&](const char* n) -> void* { return ssl ? dlsym(ssl, n) : nullptr; };
#endif
        if (!ssl) return false;
        TLS_client_method  = reinterpret_cast<FnMethod>(sym("TLS_client_method"));
        SSL_CTX_new        = reinterpret_cast<FnCtxNew>(sym("SSL_CTX_new"));
        SSL_CTX_free       = reinterpret_cast<FnCtxFree>(sym("SSL_CTX_free"));
        SSL_CTX_set_verify = reinterpret_cast<FnSetVer>(sym("SSL_CTX_set_verify"));
        SSL_new            = reinterpret_cast<FnSslNew>(sym("SSL_new"));
        SSL_free           = reinterpret_cast<FnSslFree>(sym("SSL_free"));
        SSL_set_fd         = reinterpret_cast<FnSetFd>(sym("SSL_set_fd"));
        SSL_ctrl           = reinterpret_cast<FnCtrl>(sym("SSL_ctrl"));
        SSL_connect        = reinterpret_cast<FnConnect>(sym("SSL_connect"));
        SSL_read           = reinterpret_cast<FnRead>(sym("SSL_read"));
        SSL_write          = reinterpret_cast<FnWrite>(sym("SSL_write"));
        SSL_shutdown       = reinterpret_cast<FnShut>(sym("SSL_shutdown"));
        if (!TLS_client_method || !SSL_CTX_new || !SSL_CTX_free || !SSL_new || !SSL_free ||
            !SSL_set_fd || !SSL_connect || !SSL_read || !SSL_write) {
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (ssl) {
#if defined(_WIN32)
            FreeLibrary(ssl);
#else
            dlclose(ssl);
#endif
            ssl = nullptr;
        }
        if (crypto) {
#if defined(_WIN32)
            FreeLibrary(crypto);
#else
            dlclose(crypto);
#endif
            crypto = nullptr;
        }
    }
};

bool replace_file_atomic(const std::string& src, const std::string& dst) {
#if defined(_WIN32)
    return MoveFileExA(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
#else
    return ::rename(src.c_str(), dst.c_str()) == 0;
#endif
}

struct SlotState {
    ModelSlot slot = ModelSlot::Haru;
    std::string custom_path;
    std::string active_path;
    bool loaded = false;

    bool downloading = false;
    std::atomic<bool> cancel_flag{false};
    uint64_t dl_bytes = 0;
    uint64_t dl_total = 0;
    double speed_mbps = 0.0;
    std::string dl_source;
    std::string last_error;
    std::thread dl_thread;
};

} // namespace

struct ModelManager::Impl {
    std::string storage_dir;
    std::string config_path;
    std::string console_lang;
    bool console_lang_authoritative = false;
    mutable std::mutex mu;
    SlotState haru;
    SlotState asr;
    SlotState llm;
    SlotState tts;
    ModelTuningConfig tuning;
    ReloadCallback on_reload;
    LanguageCallback on_language;
    TuningCallback on_tuning;

    bool is_pl() const { return console_lang == "pl"; }

    SlotState& state_for(ModelSlot s) {
        switch (s) {
            case ModelSlot::Haru: return haru;
            case ModelSlot::Asr:  return asr;
            case ModelSlot::Llm:  return llm;
            case ModelSlot::Tts:  return tts;
        }
        return haru;
    }
    const SlotState& state_for(ModelSlot s) const {
        switch (s) {
            case ModelSlot::Haru: return haru;
            case ModelSlot::Asr:  return asr;
            case ModelSlot::Llm:  return llm;
            case ModelSlot::Tts:  return tts;
        }
        return haru;
    }

    bool load_config() {
        std::ifstream f(config_path);
        if (!f.good()) return false;
        std::string line;
        while (std::getline(f, line)) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = to_lower(trim(line.substr(0, eq)));
            const std::string v = trim(line.substr(eq + 1));
            if (k == "haru_path") haru.custom_path = v;
            else if (k == "asr_path") asr.custom_path = v;
            else if (k == "llm_path") llm.custom_path = v;
            else if (k == "tts_path") tts.custom_path = v;
            else if (k == "engine_mode") tuning.engine_mode = to_lower(v);
            else if (k == "tts_voice") tuning.tts_voice = to_lower(v);
            else if (k == "tts_speed") tuning.tts_speed = static_cast<float>(std::strtod(v.c_str(), nullptr));
            else if (k == "llm_max_tokens") tuning.llm_max_tokens = std::atoi(v.c_str());
            else if (k == "llm_ctx_size") tuning.llm_ctx_size = std::atoi(v.c_str());
            else if (k == "language" && ModelManager::is_supported_language(v)) tuning.language = to_lower(v);
            else if (k == "bot_name") tuning.bot_name = v;
            else if (k == "bot_gender") tuning.bot_gender = to_lower(v);
            else if (k == "other_name") tuning.other_name = v;
            else if (k == "relationship") tuning.relationship = v;
            else if (k == "situation") tuning.situation = v;
            else if (k == "persona_prompt") tuning.persona_prompt = v;
            else if (k == "backchannel") tuning.backchannel = to_lower(v);
            else if (k == "temperature") tuning.temperature = std::strtod(v.c_str(), nullptr);
            else if (k == "top_k") tuning.top_k = std::atoi(v.c_str());
            else if (k == "top_p") tuning.top_p = std::strtod(v.c_str(), nullptr);
            else if (k == "guidance_scale") tuning.guidance_scale = std::strtod(v.c_str(), nullptr);
            else if (k == "eop_bias") tuning.eop_bias = std::strtod(v.c_str(), nullptr);
            else if (k == "seed") tuning.seed = std::strtoll(v.c_str(), nullptr, 10);
            else if (k == "max_seconds") tuning.max_seconds = std::atoi(v.c_str());
            else if (k == "speak_first") tuning.speak_first = parse_bool_str(v, tuning.speak_first);
            else if (k == "voice_path") tuning.voice_path = v;
            else if (k == "idle_reset_seconds") tuning.idle_reset_seconds = std::atoi(v.c_str());
            else if (k == "gate_silence_when_idle") tuning.gate_silence_when_idle = parse_bool_str(v, tuning.gate_silence_when_idle);
            else if (k == "vad_energy_threshold") tuning.vad_energy_threshold = static_cast<float>(std::strtod(v.c_str(), nullptr));
            else if (k == "vad_barge_in_multiplier") tuning.vad_barge_in_multiplier = static_cast<float>(std::strtod(v.c_str(), nullptr));
            else if (k == "mic_agc_max_gain") tuning.mic_agc_max_gain = static_cast<float>(std::strtod(v.c_str(), nullptr));
        }
        tuning = ModelManager::sanitize_tuning(tuning);
        return true;
    }

    void save_config_locked() const {
        std::ofstream f(config_path, std::ios::trunc);
        if (!f.good()) return;
        if (!haru.custom_path.empty()) f << "haru_path=" << sanitize_single_line(haru.custom_path, 512) << "\n";
        if (!asr.custom_path.empty()) f << "asr_path=" << sanitize_single_line(asr.custom_path, 512) << "\n";
        if (!llm.custom_path.empty()) f << "llm_path=" << sanitize_single_line(llm.custom_path, 512) << "\n";
        if (!tts.custom_path.empty()) f << "tts_path=" << sanitize_single_line(tts.custom_path, 512) << "\n";
        f << "engine_mode=" << tuning.engine_mode << "\n";
        f << "tts_voice=" << tuning.tts_voice << "\n";
        f << "tts_speed=" << tuning.tts_speed << "\n";
        f << "llm_max_tokens=" << tuning.llm_max_tokens << "\n";
        f << "llm_ctx_size=" << tuning.llm_ctx_size << "\n";
        f << "language=" << tuning.language << "\n";
        f << "bot_name=" << sanitize_single_line(tuning.bot_name, 64) << "\n";
        f << "bot_gender=" << tuning.bot_gender << "\n";
        f << "other_name=" << sanitize_single_line(tuning.other_name, 64) << "\n";
        f << "relationship=" << sanitize_single_line(tuning.relationship, 128) << "\n";
        f << "situation=" << sanitize_single_line(tuning.situation, 256) << "\n";
        f << "persona_prompt=" << sanitize_single_line(tuning.persona_prompt, 360) << "\n";
        f << "backchannel=" << tuning.backchannel << "\n";
        f << "temperature=" << tuning.temperature << "\n";
        f << "top_k=" << tuning.top_k << "\n";
        f << "top_p=" << tuning.top_p << "\n";
        f << "guidance_scale=" << tuning.guidance_scale << "\n";
        f << "eop_bias=" << tuning.eop_bias << "\n";
        f << "seed=" << tuning.seed << "\n";
        f << "max_seconds=" << tuning.max_seconds << "\n";
        f << "speak_first=" << (tuning.speak_first ? "1" : "0") << "\n";
        if (!tuning.voice_path.empty()) f << "voice_path=" << sanitize_single_line(tuning.voice_path, 512) << "\n";
        f << "idle_reset_seconds=" << tuning.idle_reset_seconds << "\n";
        f << "gate_silence_when_idle=" << (tuning.gate_silence_when_idle ? "1" : "0") << "\n";
        f << "vad_energy_threshold=" << tuning.vad_energy_threshold << "\n";
        f << "vad_barge_in_multiplier=" << tuning.vad_barge_in_multiplier << "\n";
        f << "mic_agc_max_gain=" << tuning.mic_agc_max_gain << "\n";
    }

    std::vector<std::string> search_dirs() const {
        std::vector<std::string> dirs;
        auto add_unique = [&](const std::string& d) {
            if (d.empty()) return;
            for (const auto& e : dirs) {
                if (to_lower(e) == to_lower(d)) return;
            }
            dirs.push_back(d);
        };
        add_unique(storage_dir);
        add_unique(exe_directory());
#if defined(_WIN32)
        add_unique("C:\\PS5Buddy");
        add_unique("C:\\PS5Buddy\\models");
        add_unique("F:\\ps5buddy\\models");
        add_unique("F:\\ps5buddy");
        add_unique("D:\\ps5buddy\\models");
        add_unique("D:\\ps5buddy");
        add_unique("E:\\ps5buddy\\models");
        add_unique("E:\\ps5buddy");
        add_unique("F:\\prospero-win\\prefix\\drive_c\\PS5Buddy");
        add_unique("Z:\\data\\ps5buddy\\models");
        add_unique("Z:\\mnt\\ext1\\ps5buddy\\models");
        add_unique("Z:\\mnt\\usb0\\ps5buddy\\models");
        add_unique("Z:\\data\\prospero-win\\prefix\\drive_c\\PS5Buddy");
        const char* local_app = std::getenv("LOCALAPPDATA");
        if (local_app && *local_app) {
            add_unique(std::string(local_app) + "\\speech.cpp\\models");
        }
#else
        add_unique("/data/ps5buddy/models");
        add_unique("/mnt/ext1/ps5buddy/models");
        add_unique("/mnt/usb0/ps5buddy/models");
#endif
        return dirs;
    }

    bool download_http_or_https(SlotState& st, const std::string& initial_url,
                                const std::string& part_path, std::string& err_out) {
        std::string cur_url = initial_url;
        DynClientSsl dyn_ssl;

        for (int hops = 0; hops < 8; ++hops) {
            ParsedUrl u{};
            if (!parse_url(cur_url, u) || (u.scheme != "http" && u.scheme != "https")) {
                err_out = "Invalid HTTP/HTTPS URL";
                return false;
            }

            NetSock sock = tcp_connect_host(u.host, u.port, 15000);
            if (sock == kBadSock) {
                err_out = "TCP connect failed to " + u.host + ":" + std::to_string(u.port);
                return false;
            }

            void* ctx = nullptr;
            void* ssl = nullptr;
            auto cleanup = [&]() {
                if (ssl) {
                    if (dyn_ssl.SSL_shutdown) (void)dyn_ssl.SSL_shutdown(ssl);
                    dyn_ssl.SSL_free(ssl);
                    ssl = nullptr;
                }
                if (ctx) {
                    dyn_ssl.SSL_CTX_free(ctx);
                    ctx = nullptr;
                }
                if (sock != kBadSock) {
                    close_net_sock(sock);
                    sock = kBadSock;
                }
            };

            if (u.scheme == "https") {
                if (!dyn_ssl.load()) {
                    cleanup();
                    err_out = "OpenSSL client library (libssl-3-x64.dll) not available";
                    return false;
                }
                ctx = dyn_ssl.SSL_CTX_new(dyn_ssl.TLS_client_method());
                if (!ctx) { cleanup(); err_out = "SSL_CTX_new failed"; return false; }
                if (dyn_ssl.SSL_CTX_set_verify) {
                    dyn_ssl.SSL_CTX_set_verify(ctx, 0 /* SSL_VERIFY_NONE */, nullptr);
                }
                ssl = dyn_ssl.SSL_new(ctx);
                if (!ssl) { cleanup(); err_out = "SSL_new failed"; return false; }
                dyn_ssl.SSL_set_fd(ssl, static_cast<int>(sock));
                if (dyn_ssl.SSL_ctrl) {
                    // SSL_CTRL_SET_TLSEXT_HOSTNAME = 55, TLSEXT_NAMETYPE_host_name = 0
                    (void)dyn_ssl.SSL_ctrl(ssl, 55, 0, const_cast<char*>(u.host.c_str()));
                }
                if (dyn_ssl.SSL_connect(ssl) != 1) {
                    cleanup();
                    err_out = "TLS handshake failed with " + u.host;
                    return false;
                }
            }

            auto io_write = [&](const char* data, size_t len) -> bool {
                size_t sent = 0;
                while (sent < len) {
                    const int n = ssl ? dyn_ssl.SSL_write(ssl, data + sent, static_cast<int>(len - sent))
                                      : ::send(sock, data + sent, static_cast<int>(len - sent), 0);
                    if (n <= 0) return false;
                    sent += static_cast<size_t>(n);
                }
                return true;
            };
            auto io_read = [&](char* buf, size_t cap) -> int {
                return ssl ? dyn_ssl.SSL_read(ssl, buf, static_cast<int>(cap))
                           : ::recv(sock, buf, static_cast<int>(cap), 0);
            };

            std::ostringstream req;
            req << "GET " << u.path << " HTTP/1.1\r\n"
                << "Host: " << u.host;
            if ((u.scheme == "http" && u.port != 80) || (u.scheme == "https" && u.port != 443)) {
                req << ":" << u.port;
            }
            req << "\r\nUser-Agent: PS5Buddy/1.0\r\nAccept: */*\r\nConnection: close\r\n\r\n";
            const std::string req_s = req.str();
            if (!io_write(req_s.data(), req_s.size())) {
                cleanup();
                err_out = "Failed to send HTTP request";
                return false;
            }

            // Read HTTP headers
            std::string hdr_buf;
            hdr_buf.reserve(4096);
            std::vector<char> chunk(65536);
            size_t hdr_end = std::string::npos;
            while (hdr_end == std::string::npos && hdr_buf.size() < 32768) {
                if (st.cancel_flag.load()) { cleanup(); err_out = "Cancelled"; return false; }
                const int n = io_read(chunk.data(), 4096);
                if (n <= 0) break;
                hdr_buf.append(chunk.data(), static_cast<size_t>(n));
                hdr_end = hdr_buf.find("\r\n\r\n");
            }
            if (hdr_end == std::string::npos) {
                cleanup();
                err_out = "Incomplete HTTP response header";
                return false;
            }

            const std::string headers = hdr_buf.substr(0, hdr_end);
            const std::string initial_body = hdr_buf.substr(hdr_end + 4);

            int status_code = 0;
            {
                std::istringstream iss(headers);
                std::string http_ver;
                iss >> http_ver >> status_code;
            }

            std::string location;
            uint64_t content_len = 0;
            bool is_chunked = false;
            {
                std::istringstream iss(headers);
                std::string line;
                std::getline(iss, line); // skip status line
                while (std::getline(iss, line)) {
                    const size_t col = line.find(':');
                    if (col == std::string::npos) continue;
                    const std::string k = to_lower(trim(line.substr(0, col)));
                    const std::string v = trim(line.substr(col + 1));
                    if (k == "location") location = v;
                    else if (k == "content-length") content_len = std::strtoull(v.c_str(), nullptr, 10);
                    else if (k == "transfer-encoding" && to_lower(v).find("chunked") != std::string::npos) {
                        is_chunked = true;
                    }
                }
            }

            if (status_code == 301 || status_code == 302 || status_code == 303 ||
                status_code == 307 || status_code == 308) {
                cleanup();
                if (location.empty()) {
                    err_out = "HTTP redirect missing Location header";
                    return false;
                }
                if (location.find("://") == std::string::npos) {
                    if (!location.empty() && location[0] == '/') {
                        cur_url = u.scheme + "://" + u.host + ":" + std::to_string(u.port) + location;
                    } else {
                        cur_url = u.scheme + "://" + u.host + ":" + std::to_string(u.port) + "/" + location;
                    }
                } else {
                    cur_url = location;
                }
                continue;
            }

            if (status_code != 200) {
                cleanup();
                err_out = "HTTP status " + std::to_string(status_code);
                return false;
            }

            {
                std::lock_guard<std::mutex> lk(mu);
                st.dl_total = content_len;
                st.dl_bytes = 0;
                st.speed_mbps = 0.0;
            }

            std::ofstream out(part_path, std::ios::binary | std::ios::trunc);
            if (!out.good()) {
                cleanup();
                err_out = "Cannot open output file: " + part_path;
                return false;
            }

            uint64_t written = 0;
            const auto t_start = std::chrono::steady_clock::now();
            auto last_upd = t_start;
            auto update_progress = [&](bool force) {
                const auto now = std::chrono::steady_clock::now();
                if (!force && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_upd).count() < 200) {
                    return;
                }
                last_upd = now;
                const double sec = std::max(0.05, std::chrono::duration<double>(now - t_start).count());
                std::lock_guard<std::mutex> lk(mu);
                st.dl_bytes = written;
                st.speed_mbps = (static_cast<double>(written) / (1024.0 * 1024.0)) / sec;
            };

            if (!is_chunked) {
                if (!initial_body.empty()) {
                    out.write(initial_body.data(), static_cast<std::streamsize>(initial_body.size()));
                    written += initial_body.size();
                    update_progress(true);
                }
                while (!st.cancel_flag.load()) {
                    if (content_len > 0 && written >= content_len) break;
                    const int n = io_read(chunk.data(), chunk.size());
                    if (n <= 0) break;
                    out.write(chunk.data(), n);
                    if (!out.good()) {
                        cleanup();
                        err_out = "Disk write failed (check PS5 free space)";
                        return false;
                    }
                    written += static_cast<uint64_t>(n);
                    update_progress(false);
                }
            } else {
                // Minimal HTTP/1.1 chunked decoder
                std::string cbuf = initial_body;
                while (!st.cancel_flag.load()) {
                    size_t crlf = cbuf.find("\r\n");
                    while (crlf == std::string::npos) {
                        const int n = io_read(chunk.data(), 8192);
                        if (n <= 0) break;
                        cbuf.append(chunk.data(), static_cast<size_t>(n));
                        crlf = cbuf.find("\r\n");
                    }
                    if (crlf == std::string::npos) break;
                    const size_t clen = static_cast<size_t>(std::strtoull(cbuf.substr(0, crlf).c_str(), nullptr, 16));
                    cbuf.erase(0, crlf + 2);
                    if (clen == 0) break;
                    while (cbuf.size() < clen + 2 && !st.cancel_flag.load()) {
                        const int n = io_read(chunk.data(), chunk.size());
                        if (n <= 0) break;
                        cbuf.append(chunk.data(), static_cast<size_t>(n));
                    }
                    if (cbuf.size() < clen) break;
                    out.write(cbuf.data(), static_cast<std::streamsize>(clen));
                    written += clen;
                    cbuf.erase(0, std::min(cbuf.size(), clen + 2));
                    update_progress(false);
                }
            }

            out.flush();
            out.close();
            update_progress(true);
            cleanup();

            if (st.cancel_flag.load()) {
                err_out = "Download cancelled";
                return false;
            }
            if (content_len > 0 && written < content_len) {
                err_out = "Download truncated (" + std::to_string(written) + " / " + std::to_string(content_len) + " B)";
                return false;
            }
            return written > 0;
        }

        err_out = "Too many HTTP redirects";
        return false;
    }

    bool download_ftp(SlotState& st, const std::string& url, const std::string& part_path, std::string& err_out) {
        ParsedUrl u{};
        if (!parse_url(url, u) || u.scheme != "ftp") {
            err_out = "Invalid FTP URL";
            return false;
        }
        NetSock ctrl = tcp_connect_host(u.host, u.port, 12000);
        if (ctrl == kBadSock) {
            err_out = "FTP connect failed to " + u.host + ":" + std::to_string(u.port);
            return false;
        }

        std::string ctrl_buf;
        auto read_reply = [&](int& code, std::string& text) -> bool {
            code = 0;
            text.clear();
            char tmp[1024];
            while (true) {
                size_t nl = ctrl_buf.find('\n');
                while (nl == std::string::npos) {
                    const int n = ::recv(ctrl, tmp, sizeof(tmp), 0);
                    if (n <= 0) return false;
                    ctrl_buf.append(tmp, static_cast<size_t>(n));
                    nl = ctrl_buf.find('\n');
                }
                std::string line = ctrl_buf.substr(0, nl + 1);
                ctrl_buf.erase(0, nl + 1);
                text += line;
                if (line.size() >= 4 && std::isdigit(static_cast<unsigned char>(line[0])) &&
                    std::isdigit(static_cast<unsigned char>(line[1])) &&
                    std::isdigit(static_cast<unsigned char>(line[2])) && line[3] == ' ') {
                    code = std::atoi(line.substr(0, 3).c_str());
                    return true;
                }
            }
        };
        auto send_cmd = [&](const std::string& cmd) -> bool {
            const std::string line = cmd + "\r\n";
            return ::send(ctrl, line.data(), static_cast<int>(line.size()), 0) == static_cast<int>(line.size());
        };

        int code = 0;
        std::string rep;
        if (!read_reply(code, rep) || code != 220) {
            close_net_sock(ctrl);
            err_out = "Unexpected FTP greeting";
            return false;
        }

        const std::string user = u.user.empty() ? "anonymous" : u.user;
        const std::string pass = u.pass.empty() ? "ps5buddy@local" : u.pass;
        if (!send_cmd("USER " + user) || !read_reply(code, rep)) {
            close_net_sock(ctrl); err_out = "FTP USER failed"; return false;
        }
        if (code == 331) {
            if (!send_cmd("PASS " + pass) || !read_reply(code, rep) || code != 230) {
                close_net_sock(ctrl); err_out = "FTP login rejected"; return false;
            }
        } else if (code != 230) {
            close_net_sock(ctrl); err_out = "FTP USER rejected (" + std::to_string(code) + ")"; return false;
        }

        (void)send_cmd("TYPE I");
        (void)read_reply(code, rep);

        uint64_t total_bytes = 0;
        if (send_cmd("SIZE " + u.path) && read_reply(code, rep) && code == 213) {
            total_bytes = std::strtoull(trim(rep.substr(4)).c_str(), nullptr, 10);
        }

        if (!send_cmd("PASV") || !read_reply(code, rep) || code != 227) {
            close_net_sock(ctrl); err_out = "FTP PASV failed"; return false;
        }
        const size_t lp = rep.find('(');
        const size_t rp = rep.find(')', lp == std::string::npos ? 0 : lp);
        if (lp == std::string::npos || rp == std::string::npos) {
            close_net_sock(ctrl); err_out = "Malformed FTP PASV response"; return false;
        }
        unsigned h1 = 0, h2 = 0, h3 = 0, h4 = 0, p1 = 0, p2 = 0;
        if (std::sscanf(rep.substr(lp + 1, rp - lp - 1).c_str(), "%u,%u,%u,%u,%u,%u",
                        &h1, &h2, &h3, &h4, &p1, &p2) != 6) {
            close_net_sock(ctrl); err_out = "Could not parse FTP PASV address"; return false;
        }
        const std::string data_ip =
            std::to_string(h1) + "." + std::to_string(h2) + "." + std::to_string(h3) + "." + std::to_string(h4);
        const uint16_t data_port = static_cast<uint16_t>(p1 * 256u + p2);

        NetSock data = tcp_connect_host(data_ip, data_port, 12000);
        if (data == kBadSock) {
            close_net_sock(ctrl); err_out = "FTP data connect failed to " + data_ip + ":" + std::to_string(data_port); return false;
        }

        if (!send_cmd("RETR " + u.path) || !read_reply(code, rep) || (code != 150 && code != 125)) {
            close_net_sock(data); close_net_sock(ctrl);
            err_out = "FTP RETR failed (code " + std::to_string(code) + ")";
            return false;
        }

        {
            std::lock_guard<std::mutex> lk(mu);
            st.dl_total = total_bytes;
            st.dl_bytes = 0;
            st.speed_mbps = 0.0;
        }

        std::ofstream out(part_path, std::ios::binary | std::ios::trunc);
        if (!out.good()) {
            close_net_sock(data); close_net_sock(ctrl);
            err_out = "Cannot open output file: " + part_path;
            return false;
        }

        std::vector<char> buf(65536);
        uint64_t written = 0;
        const auto t_start = std::chrono::steady_clock::now();
        auto last_upd = t_start;
        while (!st.cancel_flag.load()) {
            const int n = ::recv(data, buf.data(), static_cast<int>(buf.size()), 0);
            if (n <= 0) break;
            out.write(buf.data(), n);
            if (!out.good()) {
                close_net_sock(data); close_net_sock(ctrl);
                err_out = "Disk write failed during FTP download";
                return false;
            }
            written += static_cast<uint64_t>(n);
            const auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_upd).count() >= 200) {
                last_upd = now;
                const double sec = std::max(0.05, std::chrono::duration<double>(now - t_start).count());
                std::lock_guard<std::mutex> lk(mu);
                st.dl_bytes = written;
                st.speed_mbps = (static_cast<double>(written) / (1024.0 * 1024.0)) / sec;
            }
        }

        out.flush();
        out.close();
        close_net_sock(data);
        (void)read_reply(code, rep);
        (void)send_cmd("QUIT");
        close_net_sock(ctrl);

        {
            std::lock_guard<std::mutex> lk(mu);
            st.dl_bytes = written;
        }

        if (st.cancel_flag.load()) {
            err_out = "FTP download cancelled";
            return false;
        }
        return written > 0;
    }
};

ModelManager::ModelManager(std::string storage_dir, std::string default_language)
    : ModelManager(std::move(storage_dir), [&]() {
          ModelTuningConfig def{};
          const std::string norm = to_lower(trim(default_language));
          if (is_supported_language(norm)) def.language = norm;
          return def;
      }()) {}

ModelManager::ModelManager(std::string storage_dir, const ModelTuningConfig& default_tuning)
    : impl_(std::make_unique<Impl>()) {
    if (storage_dir.empty()) {
        storage_dir = exe_directory();
        if (storage_dir.empty()) storage_dir = ".";
    }
    while (storage_dir.size() > 3 && (storage_dir.back() == '\\' || storage_dir.back() == '/')) {
        storage_dir.pop_back();
    }
    impl_->storage_dir = storage_dir;
    impl_->config_path = join_path(storage_dir, "models.cfg");
    impl_->haru.slot = ModelSlot::Haru;
    impl_->asr.slot = ModelSlot::Asr;
    impl_->llm.slot = ModelSlot::Llm;
    impl_->tts.slot = ModelSlot::Tts;

    const ConsoleLangResult cl = detect_console_language(storage_dir);
    impl_->console_lang = cl.code;
    impl_->console_lang_authoritative = cl.authoritative;

    impl_->tuning = sanitize_tuning(default_tuning);
    const bool had_cfg = impl_->load_config();
    // On first launch (before models.cfg exists), align Haru-4B language to console language when natively supported
    if (!had_cfg && cl.authoritative && !cl.code.empty() && impl_->tuning.language == "en") {
        impl_->tuning.language = default_haru_language_for_console(cl.code);
    }
}

ModelManager::~ModelManager() {
    cancel_download(ModelSlot::Haru);
    cancel_download(ModelSlot::Asr);
    cancel_download(ModelSlot::Llm);
    cancel_download(ModelSlot::Tts);
    if (impl_->haru.dl_thread.joinable()) impl_->haru.dl_thread.join();
    if (impl_->asr.dl_thread.joinable()) impl_->asr.dl_thread.join();
    if (impl_->llm.dl_thread.joinable()) impl_->llm.dl_thread.join();
    if (impl_->tts.dl_thread.joinable()) impl_->tts.dl_thread.join();
}

void ModelManager::set_reload_callback(ReloadCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->on_reload = std::move(cb);
}

void ModelManager::set_language_callback(LanguageCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->on_language = std::move(cb);
}

void ModelManager::set_tuning_callback(TuningCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->on_tuning = std::move(cb);
}

const std::vector<LanguageOption>& ModelManager::supported_languages() {
    static const std::vector<LanguageOption> kLangs = {
        {"auto", "Auto"},
        {"en",   "English"},
        {"pl",   "Polski (Cascade)"},
        {"de",   "Deutsch"},
        {"es",   "Espa\xC3\xB1ol"},
        {"fr",   "Fran\xC3\xA7" "ais"},
        {"ja",   "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E (Japanese)"},
        {"ko",   "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4 (Korean)"},
        {"pt",   "Portugu\xC3\xAAs"},
        {"ru",   "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (Russian)"},
        {"zh",   "\xE4\xB8\xAD\xE6\x96\x87 (Chinese)"},
    };
    return kLangs;
}

bool ModelManager::is_supported_language(const std::string& lang_code) {
    const std::string low = to_lower(trim(lang_code));
    for (const auto& opt : supported_languages()) {
        if (opt.code == low) return true;
    }
    return false;
}

ModelTuningConfig ModelManager::sanitize_tuning(ModelTuningConfig t) {
    const std::string em = to_lower(trim(t.engine_mode));
    t.engine_mode = (em == "cascade") ? "cascade" : "haru";

    const std::string lang = to_lower(trim(t.language));
    t.language = is_supported_language(lang) ? lang : "en";

    const std::string tv = to_lower(trim(t.tts_voice));
    if (tv == "ryan" || tv == "aiden" || tv == "dylan" || tv == "eric" ||
        tv == "serena" || tv == "vivian" || tv == "sohee" || tv == "ono_anna" || tv == "uncle_fu") {
        t.tts_voice = tv;
    } else {
        t.tts_voice = (to_lower(trim(t.bot_gender)) == "female") ? "serena" : "ryan";
    }
    if (!std::isfinite(t.tts_speed)) t.tts_speed = 1.0f;
    t.tts_speed = std::clamp(t.tts_speed, 0.70f, 1.40f);
    t.llm_max_tokens = std::clamp(t.llm_max_tokens, 40, 400);
    t.llm_ctx_size = std::clamp(t.llm_ctx_size, 1024, 8192);

    t.bot_name = sanitize_single_line(t.bot_name, 64);
    if (t.bot_name.empty()) t.bot_name = "Alex";

    const std::string g = to_lower(trim(t.bot_gender));
    t.bot_gender = (g == "female") ? "female" : "male";

    t.other_name = sanitize_single_line(t.other_name, 64);
    t.relationship = sanitize_single_line(t.relationship, 128);
    t.situation = sanitize_single_line(t.situation, 256);
    t.persona_prompt = sanitize_single_line(t.persona_prompt, 360);

    const std::string bc = to_lower(trim(t.backchannel));
    if (bc == "low" || bc == "mid" || bc == "high") t.backchannel = bc;
    else t.backchannel = "low";

    if (!std::isfinite(t.temperature)) t.temperature = 0.60;
    t.temperature = std::clamp(t.temperature, 0.0, 1.50);

    t.top_k = std::clamp(t.top_k, 0, 100);

    if (!std::isfinite(t.top_p)) t.top_p = 0.92;
    t.top_p = std::clamp(t.top_p, 0.05, 1.0);

    if (!std::isfinite(t.guidance_scale)) t.guidance_scale = 1.70;
    t.guidance_scale = std::clamp(t.guidance_scale, 1.0, 2.0);

    if (!std::isfinite(t.eop_bias)) t.eop_bias = 0.0;
    t.eop_bias = std::clamp(t.eop_bias, -3.0, 3.0);

    if (t.seed < 0) t.seed = -1;
    else if (t.seed > 9007199254740991LL) t.seed = 9007199254740991LL; // 2^53 - 1

    t.max_seconds = std::clamp(t.max_seconds, 60, 1800);

    if (t.idle_reset_seconds <= 0) t.idle_reset_seconds = 0;
    else t.idle_reset_seconds = std::clamp(t.idle_reset_seconds, 30, 600);

    if (!std::isfinite(t.vad_energy_threshold)) t.vad_energy_threshold = 0.015f;
    t.vad_energy_threshold = std::clamp(t.vad_energy_threshold, 0.003f, 0.100f);

    if (!std::isfinite(t.vad_barge_in_multiplier)) t.vad_barge_in_multiplier = 2.5f;
    t.vad_barge_in_multiplier = std::clamp(t.vad_barge_in_multiplier, 1.0f, 4.5f);

    if (!std::isfinite(t.mic_agc_max_gain)) t.mic_agc_max_gain = 2.5f;
    t.mic_agc_max_gain = std::clamp(t.mic_agc_max_gain, 1.0f, 6.5f);

    t.voice_path = sanitize_single_line(t.voice_path, 512);
    return t;
}

bool ModelManager::is_valid_voice_file(const std::string& path, uint64_t* out_size) {
    if (path.empty()) return false;
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.good()) return false;
    const std::streamoff sz = f.tellg();
    if (sz < 44) return false;
    f.seekg(0, std::ios::beg);
    char hdr[12] = {};
    f.read(hdr, 12);
    if (!f.good()) return false;
    const bool is_wav = (std::memcmp(hdr, "RIFF", 4) == 0 && std::memcmp(hdr + 8, "WAVE", 4) == 0);
    const bool is_gguf = (std::memcmp(hdr, "GGUF", 4) == 0);
    if (!is_wav && !is_gguf) return false;
    if (out_size) *out_size = static_cast<uint64_t>(sz);
    return true;
}

std::string ModelManager::language() const {
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->tuning.language;
}

std::string ModelManager::console_language() const {
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->console_lang;
}

bool ModelManager::set_language(const std::string& lang_code, std::string& message_out) {
    const std::string low = to_lower(trim(lang_code));
    std::string label;
    for (const auto& opt : supported_languages()) {
        if (opt.code == low) {
            label = opt.label;
            break;
        }
    }
    if (label.empty()) {
        message_out = (impl_->is_pl() ? "Nieobslugiwany jezyk modelu: " : "Unsupported model language: ") + lang_code;
        return false;
    }
    LanguageCallback lcb;
    TuningCallback tcb;
    ModelTuningConfig snap;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        impl_->tuning.language = low;
        impl_->save_config_locked();
        snap = impl_->tuning;
        lcb = impl_->on_language;
        tcb = impl_->on_tuning;
    }
    std::printf("[PS5Buddy][Models] Active model language set to '%s' (%s)\n", low.c_str(), label.c_str());
    std::fflush(stdout);
    if (tcb) tcb(snap);
    else if (lcb) lcb(low);
    message_out = (impl_->is_pl() ? "Zmieniono jezyk modelu na: " : "Model language switched to: ") + label;
    return true;
}

ModelTuningConfig ModelManager::tuning() const {
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->tuning;
}

bool ModelManager::set_tuning(const ModelTuningConfig& next, std::string& message_out) {
    ModelTuningConfig clean = sanitize_tuning(next);
    if (!clean.voice_path.empty()) {
        const std::string tr = translate_ps5_path(clean.voice_path);
        if (!is_valid_voice_file(tr)) {
            message_out = (impl_->is_pl()
                ? "Nie znaleziono poprawnego pliku glosu (.wav lub .voice.gguf): "
                : "Valid voice file (.wav or .voice.gguf) not found: ") + tr;
            return false;
        }
        clean.voice_path = tr;
    }

    TuningCallback tcb;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        impl_->tuning = clean;
        impl_->save_config_locked();
        tcb = impl_->on_tuning;
    }
    std::printf("[PS5Buddy][Tuning] Saved: lang=%s name=%s gender=%s bc=%s temp=%.2f top_k=%d top_p=%.2f "
                "guidance=%.2f eop=%.2f seed=%lld max_s=%d idle_rst=%d gate=%d vad=%.3f barge=%.2f agc=%.2f voice=%s\n",
                clean.language.c_str(), clean.bot_name.c_str(), clean.bot_gender.c_str(),
                clean.backchannel.c_str(), clean.temperature, clean.top_k, clean.top_p,
                clean.guidance_scale, clean.eop_bias, static_cast<long long>(clean.seed),
                clean.max_seconds, clean.idle_reset_seconds, clean.gate_silence_when_idle ? 1 : 0,
                clean.vad_energy_threshold, clean.vad_barge_in_multiplier, clean.mic_agc_max_gain,
                clean.voice_path.empty() ? "(default)" : clean.voice_path.c_str());
    std::fflush(stdout);
    if (tcb) tcb(clean);
    message_out = impl_->is_pl() ? "Zapisano ustawienia i zastosowano na PS5!" : "Tuning saved and applied on PS5!";
    return true;
}

bool ModelManager::apply_tuning_preset(const std::string& preset_id, std::string& message_out) {
    const std::string p = to_lower(trim(preset_id));
    ModelTuningConfig cur = tuning(); // Preserve user's language, name, persona, voice_path unless default/character
    const auto ensure_card_lang = [&]() {
        if (cur.language.empty() || cur.language == "auto") {
            cur.language = "en";
        }
    };

    if (p == "default") {
        cur = ModelTuningConfig{};
    } else if (p == "stable") {
        cur.backchannel = "low";
        cur.temperature = 0.55;
        cur.top_k = 20;
        cur.top_p = 0.90;
        cur.guidance_scale = 1.75;
        cur.eop_bias = 0.0;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.015f;
        cur.vad_barge_in_multiplier = 2.5f;
        cur.mic_agc_max_gain = 2.5f;
    } else if (p == "loud_tv") {
        cur.backchannel = "low";
        cur.temperature = 0.55;
        cur.top_k = 20;
        cur.top_p = 0.90;
        cur.guidance_scale = 1.80;
        cur.eop_bias = -0.25;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.028f;
        cur.vad_barge_in_multiplier = 3.5f;
        cur.mic_agc_max_gain = 1.5f;
    } else if (p == "headset") {
        cur.backchannel = "mid";
        cur.temperature = 0.65;
        cur.top_k = 25;
        cur.top_p = 0.92;
        cur.guidance_scale = 1.65;
        cur.eop_bias = 0.30;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.008f;
        cur.vad_barge_in_multiplier = 1.4f;
        cur.mic_agc_max_gain = 3.25f;
    } else if (p == "marathon") {
        cur.backchannel = "low";
        cur.temperature = 0.52;
        cur.top_k = 18;
        cur.top_p = 0.88;
        cur.guidance_scale = 1.85;
        cur.eop_bias = -0.10;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 1200;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.016f;
        cur.vad_barge_in_multiplier = 2.6f;
        cur.mic_agc_max_gain = 2.25f;
    } else if (p == "concise") {
        cur.backchannel = "low";
        cur.temperature = 0.40;
        cur.top_k = 12;
        cur.top_p = 0.82;
        cur.guidance_scale = 1.90;
        cur.eop_bias = -0.15;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.016f;
        cur.vad_barge_in_multiplier = 2.6f;
        cur.mic_agc_max_gain = 2.25f;
    } else if (p == "buddy") {
        cur.backchannel = "mid";
        cur.temperature = 0.70;
        cur.top_k = 25;
        cur.top_p = 0.95;
        cur.guidance_scale = 1.60;
        cur.eop_bias = 0.25;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.013f;
        cur.vad_barge_in_multiplier = 2.3f;
        cur.mic_agc_max_gain = 3.0f;
    } else if (p == "listener") {
        cur.backchannel = "low";
        cur.temperature = 0.50;
        cur.top_k = 18;
        cur.top_p = 0.88;
        cur.guidance_scale = 1.85;
        cur.eop_bias = -0.45;
        if (cur.seed < 0) cur.seed = 42;
        cur.max_seconds = 900;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.020f;
        cur.vad_barge_in_multiplier = 3.0f;
        cur.mic_agc_max_gain = 2.0f;
    } else if (p == "lively") {
        cur.backchannel = "high";
        cur.temperature = 0.85;
        cur.top_k = 40;
        cur.top_p = 0.98;
        cur.guidance_scale = 1.50;
        cur.eop_bias = 0.55;
        cur.max_seconds = 600;
        cur.speak_first = true;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.012f;
        cur.vad_barge_in_multiplier = 2.2f;
        cur.mic_agc_max_gain = 3.5f;
    } else if (p == "char_gamer") {
        ensure_card_lang();
        cur.bot_name = "Alex";
        cur.bot_gender = "male";
        cur.relationship = "Gaming buddy";
        cur.situation = "Playing PlayStation 5 together on the couch";
        cur.persona_prompt = "Relaxed, witty PlayStation gaming buddy who gives short tactical tips, celebrates big plays, and keeps banter natural and concise.";
        cur.seed = 42;
        cur.backchannel = "low";
        cur.temperature = 0.62;
        cur.top_k = 25;
        cur.top_p = 0.92;
        cur.guidance_scale = 1.75;
        cur.eop_bias = 0.10;
        cur.max_seconds = 600;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.015f;
        cur.vad_barge_in_multiplier = 2.5f;
        cur.mic_agc_max_gain = 2.5f;
    } else if (p == "char_guide") {
        ensure_card_lang();
        cur.bot_name = "Maya";
        cur.bot_gender = "female";
        cur.relationship = "Game walkthrough assistant";
        cur.situation = "Helping a player with quests, bosses, trophies, and builds on PS5";
        cur.persona_prompt = "Clear, calm, and knowledgeable female gaming guide. Gives direct, concise tips without spoilers unless asked, and keeps answers structured and easy to follow.";
        cur.seed = 108;
        cur.backchannel = "low";
        cur.temperature = 0.45;
        cur.top_k = 16;
        cur.top_p = 0.86;
        cur.guidance_scale = 1.85;
        cur.eop_bias = -0.10;
        cur.max_seconds = 900;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.016f;
        cur.vad_barge_in_multiplier = 2.6f;
        cur.mic_agc_max_gain = 2.25f;
    } else if (p == "char_chill") {
        ensure_card_lang();
        cur.bot_name = "Sora";
        cur.bot_gender = "female";
        cur.relationship = "Close friend";
        cur.situation = "Quiet late-night voice chat after a long day";
        cur.persona_prompt = "Warm, gentle, unhurried conversational companion with a soft calm tone. Listens patiently, responds thoughtfully in short natural sentences, never rushes or interrupts.";
        cur.seed = 256;
        cur.backchannel = "low";
        cur.temperature = 0.58;
        cur.top_k = 22;
        cur.top_p = 0.90;
        cur.guidance_scale = 1.85;
        cur.eop_bias = -0.30;
        cur.max_seconds = 900;
        cur.speak_first = false;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.015f;
        cur.vad_barge_in_multiplier = 2.6f;
        cur.mic_agc_max_gain = 2.25f;
    } else if (p == "char_coach") {
        ensure_card_lang();
        cur.bot_name = "Liam";
        cur.bot_gender = "male";
        cur.relationship = "Friendly language tutor";
        cur.situation = "Practicing natural spoken English conversation over voice call";
        cur.persona_prompt = "Patient, encouraging native English conversation tutor. Speaks clearly at a natural pace, gently corrects grammar when helpful, and asks engaging follow-up questions.";
        cur.seed = 777;
        cur.backchannel = "low";
        cur.temperature = 0.52;
        cur.top_k = 20;
        cur.top_p = 0.88;
        cur.guidance_scale = 1.80;
        cur.eop_bias = -0.15;
        cur.max_seconds = 900;
        cur.speak_first = true;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.015f;
        cur.vad_barge_in_multiplier = 2.5f;
        cur.mic_agc_max_gain = 2.5f;
    } else if (p == "char_trivia") {
        ensure_card_lang();
        cur.bot_name = "Max";
        cur.bot_gender = "male";
        cur.relationship = "Game show host";
        cur.situation = "Hosting a fast-paced voice trivia and gaming quiz on PS5";
        cur.persona_prompt = "Energetic, witty voice quiz host. Asks one short trivia question at a time about games, movies, science, or history, keeps score, and reacts with humor.";
        cur.seed = 314;
        cur.backchannel = "mid";
        cur.temperature = 0.72;
        cur.top_k = 30;
        cur.top_p = 0.94;
        cur.guidance_scale = 1.70;
        cur.eop_bias = 0.25;
        cur.max_seconds = 600;
        cur.speak_first = true;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.014f;
        cur.vad_barge_in_multiplier = 2.4f;
        cur.mic_agc_max_gain = 2.75f;
    } else if (p == "char_lore") {
        ensure_card_lang();
        cur.bot_name = "Elena";
        cur.bot_gender = "female";
        cur.relationship = "Dungeon Master";
        cur.situation = "Running an interactive spoken text-adventure RPG from the couch";
        cur.persona_prompt = "Imaginative, expressive fantasy and sci-fi narrator. Describes vivid scenes in 2-3 punchy sentences and always ends by asking what the player does next.";
        cur.seed = 512;
        cur.backchannel = "low";
        cur.temperature = 0.78;
        cur.top_k = 35;
        cur.top_p = 0.95;
        cur.guidance_scale = 1.75;
        cur.eop_bias = -0.05;
        cur.max_seconds = 1200;
        cur.speak_first = true;
        cur.idle_reset_seconds = 0;
        cur.gate_silence_when_idle = true;
        cur.vad_energy_threshold = 0.015f;
        cur.vad_barge_in_multiplier = 2.5f;
        cur.mic_agc_max_gain = 2.5f;
    } else {
        message_out = (impl_->is_pl() ? "Nieznany profil strojenia: " : "Unknown tuning preset: ") + preset_id;
        return false;
    }
    if (!set_tuning(cur, message_out)) return false;
    message_out = (impl_->is_pl() ? "Zastosowano profil: " : "Applied preset: ") + p;
    return true;
}

bool ModelManager::set_voice_path(const std::string& path_or_empty, std::string& message_out) {
    const std::string cleaned = trim(path_or_empty);
    if (cleaned.empty()) {
        return clear_voice_reference(message_out);
    }
    const std::string resolved = translate_ps5_path(cleaned);
    uint64_t sz = 0;
    if (!is_valid_voice_file(resolved, &sz)) {
        message_out = (impl_->is_pl()
            ? "Plik musi byc poprawnym .wav lub .voice.gguf: "
            : "File must be a valid .wav or .voice.gguf: ") + resolved;
        return false;
    }
    ModelTuningConfig next = tuning();
    next.voice_path = resolved;
    next.voice_revision += 1;
    if (!set_tuning(next, message_out)) return false;
    message_out = (impl_->is_pl() ? "Zablokowano glos z pliku: " : "Voice locked from: ") + to_ps5_display_path(resolved);
    return true;
}

bool ModelManager::save_voice_reference_wav(const uint8_t* wav_data, size_t len, std::string& message_out) {
    constexpr size_t kMaxWavBytes = 10u * 1024u * 1024u; // 10 MB (~3.5 min 24kHz mono WAV)
    if (!wav_data || len < 44 || len > kMaxWavBytes ||
        std::memcmp(wav_data, "RIFF", 4) != 0 || std::memcmp(wav_data + 8, "WAVE", 4) != 0) {
        message_out = impl_->is_pl()
            ? "Niepoprawny plik WAV (wymagany RIFF/WAVE, min. 3 s, maks. 10 MB)."
            : "Invalid WAV file (RIFF/WAVE required, min 3 s, max 10 MB).";
        return false;
    }
    const std::string dst = join_path(impl_->storage_dir, "custom_voice.wav");
    const std::string tmp = dst + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.good()) {
            message_out = (impl_->is_pl() ? "Nie mozna zapisac pliku glosu na PS5: " : "Cannot write voice file: ") + tmp;
            return false;
        }
        out.write(reinterpret_cast<const char*>(wav_data), static_cast<std::streamsize>(len));
        if (!out.good()) {
            message_out = impl_->is_pl() ? "Blad zapisu pliku glosu (sprawdz wolne miejsce na PS5)." : "Failed writing voice file (check free space).";
            return false;
        }
    }
    if (!replace_file_atomic(tmp, dst)) {
        (void)std::remove(tmp.c_str());
        message_out = (impl_->is_pl() ? "Nie udalo sie podmienic pliku glosu: " : "Could not replace voice file: ") + dst;
        return false;
    }
    ModelTuningConfig next = tuning();
    next.voice_path = dst;
    next.voice_revision += 1;
    if (!set_tuning(next, message_out)) return false;
    char mb[32];
    std::snprintf(mb, sizeof(mb), "%.0f KB", static_cast<double>(len) / 1024.0);
    message_out = std::string(impl_->is_pl() ? "Zapisano i zablokowano probke glosu (" : "Saved and locked voice sample (") + mb + ")!";
    return true;
}

bool ModelManager::clear_voice_reference(std::string& message_out) {
    ModelTuningConfig next = tuning();
    next.voice_path.clear();
    if (!set_tuning(next, message_out)) return false;
    message_out = impl_->is_pl()
        ? "Usunieto blokade glosu (wrocono do domyslnego glosu Haru-4B)."
        : "Voice lock cleared (using default Haru-4B voice).";
    return true;
}

std::string ModelManager::tuning_json() const {
    const ModelTuningConfig t = tuning();
    uint64_t voice_bytes = 0;
    const bool voice_ok = !t.voice_path.empty() && is_valid_voice_file(t.voice_path, &voice_bytes);

    std::ostringstream langs;
    langs << "[";
    const auto& supported = supported_languages();
    for (size_t i = 0; i < supported.size(); ++i) {
        if (i > 0) langs << ",";
        langs << "{\"code\":\"" << supported[i].code
              << "\",\"label\":\"" << WebCallServer::json_escape(supported[i].label) << "\"}";
    }
    langs << "]";

    char nums[640];
    std::snprintf(nums, sizeof(nums),
                  "\"tts_speed\":%.2f,\"llm_max_tokens\":%d,\"llm_ctx_size\":%d,"
                  "\"temperature\":%.2f,\"top_k\":%d,\"top_p\":%.2f,"
                  "\"guidance_scale\":%.2f,\"eop_bias\":%.2f,\"seed\":%lld,"
                  "\"max_seconds\":%d,\"speak_first\":%s,"
                  "\"idle_reset_seconds\":%d,\"gate_silence_when_idle\":%s,"
                  "\"vad_energy_threshold\":%.4f,\"vad_barge_in_multiplier\":%.2f,"
                  "\"mic_agc_max_gain\":%.2f,\"voice_active\":%s,\"voice_kb\":%.0f",
                  static_cast<double>(t.tts_speed), t.llm_max_tokens, t.llm_ctx_size,
                  t.temperature, t.top_k, t.top_p,
                  t.guidance_scale, t.eop_bias, static_cast<long long>(t.seed),
                  t.max_seconds, t.speak_first ? "true" : "false",
                  t.idle_reset_seconds, t.gate_silence_when_idle ? "true" : "false",
                  static_cast<double>(t.vad_energy_threshold),
                  static_cast<double>(t.vad_barge_in_multiplier),
                  static_cast<double>(t.mic_agc_max_gain),
                  voice_ok ? "true" : "false",
                  static_cast<double>(voice_bytes) / 1024.0);

    std::ostringstream oss;
    oss << "{\"console_language\":\"" << WebCallServer::json_escape(console_language())
        << "\",\"engine_mode\":\"" << WebCallServer::json_escape(t.engine_mode)
        << "\",\"tts_voice\":\"" << WebCallServer::json_escape(t.tts_voice)
        << "\",\"language\":\"" << WebCallServer::json_escape(t.language)
        << "\",\"bot_name\":\"" << WebCallServer::json_escape(t.bot_name)
        << "\",\"bot_gender\":\"" << WebCallServer::json_escape(t.bot_gender)
        << "\",\"other_name\":\"" << WebCallServer::json_escape(t.other_name)
        << "\",\"relationship\":\"" << WebCallServer::json_escape(t.relationship)
        << "\",\"situation\":\"" << WebCallServer::json_escape(t.situation)
        << "\",\"persona_prompt\":\"" << WebCallServer::json_escape(t.persona_prompt)
        << "\",\"backchannel\":\"" << WebCallServer::json_escape(t.backchannel)
        << "\",\"voice_path\":\"" << WebCallServer::json_escape(to_ps5_display_path(t.voice_path))
        << "\"," << nums
        << ",\"supported_languages\":" << langs.str() << "}";
    return oss.str();
}

void ModelManager::set_loaded_state(ModelSlot slot, bool loaded, const std::string& active_path) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    SlotState& st = impl_->state_for(slot);
    st.loaded = loaded;
    if (!active_path.empty()) st.active_path = active_path;
}

bool ModelManager::parse_slot(const std::string& slot_str, ModelSlot& out) {
    const std::string s = to_lower(trim(slot_str));
    if (s == "haru") { out = ModelSlot::Haru; return true; }
    if (s == "asr")  { out = ModelSlot::Asr;  return true; }
    if (s == "llm")  { out = ModelSlot::Llm;  return true; }
    if (s == "tts")  { out = ModelSlot::Tts;  return true; }
    return false;
}

std::string ModelManager::default_filename(ModelSlot slot) {
    switch (slot) {
        case ModelSlot::Haru: return "Haru-4B.gguf";
        case ModelSlot::Asr:  return "Qwen3-ASR-0.6B.gguf";
        case ModelSlot::Llm:  return "Bielik-4.5B-v3.0-Instruct.Q8_0.gguf";
        case ModelSlot::Tts:  return "pl_PL-gosia-medium.onnx";
    }
    return "Haru-4B.gguf";
}

std::string ModelManager::preset_url(ModelSlot slot, const std::string& quant) {
    const std::string q = to_lower(trim(quant));
    if (slot == ModelSlot::Haru) {
        if (q == "q4_k" || q == "q4") {
            return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q4_K.gguf";
        }
        if (q == "q6_k" || q == "q6") {
            return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q6_K.gguf";
        }
        return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q8_0.gguf";
    }
    if (slot == ModelSlot::Asr) {
        if (q == "parakeet_q8" || q == "parakeet") {
            return "https://huggingface.co/sakasegawa/parakeet-tdt-0.6b-v3-GGUF/resolve/main/parakeet-tdt-0.6B-v3-Q8_0.gguf";
        }
        if (q == "qwen17_q4" || q == "qwen17") {
            return "https://huggingface.co/sakasegawa/Qwen3-ASR-1.7B-GGUF/resolve/main/Qwen3-ASR-1.7B-Q4_K.gguf";
        }
        if (q == "q4_k" || q == "q4") {
            return "https://huggingface.co/sakasegawa/Qwen3-ASR-0.6B-GGUF/resolve/main/Qwen3-ASR-0.6B-Q4_K.gguf";
        }
        return "https://huggingface.co/sakasegawa/Qwen3-ASR-0.6B-GGUF/resolve/main/Qwen3-ASR-0.6B-Q8_0.gguf";
    }
    if (slot == ModelSlot::Llm) {
        if (q == "bielik_1_5b") {
            return "https://huggingface.co/speakleash/Bielik-1.5B-v3.0-Instruct-GGUF/resolve/main/Bielik-1.5B-v3.0-Instruct.Q8_0.gguf";
        }
        if (q == "bielik_11b") {
            return "https://huggingface.co/speakleash/Bielik-11B-v3.2-Instruct-GGUF/resolve/main/Bielik-11B-v3.2-Instruct.Q4_K_M.gguf";
        }
        if (q == "qwen3_4b") {
            return "https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/main/Qwen3-4B-Instruct-2507-Q4_K_M.gguf";
        }
        if (q == "gemma3_4b") {
            return "https://huggingface.co/unsloth/gemma-3-4b-it-GGUF/resolve/main/gemma-3-4b-it-Q4_K_M.gguf";
        }
        return "https://huggingface.co/speakleash/Bielik-4.5B-v3.0-Instruct-GGUF/resolve/main/Bielik-4.5B-v3.0-Instruct.Q8_0.gguf";
    }
    // ModelSlot::Tts
    if (q == "piper_pl_darkman") {
        return "https://huggingface.co/csukuangfj/vits-piper-pl_PL-darkman-medium/resolve/main/pl_PL-darkman-medium.onnx";
    }
    if (q == "piper_en_lessac") {
        return "https://huggingface.co/csukuangfj/vits-piper-en_US-lessac-medium/resolve/main/en_US-lessac-medium.onnx";
    }
    if (q == "qwen3_tts_q8") {
        return "https://huggingface.co/sakasegawa/Qwen3-TTS-12Hz-0.6B-CustomVoice-GGUF/resolve/main/Qwen3-TTS-12Hz-0.6B-CustomVoice-Q8_0.gguf";
    }
    if (q == "qwen3_tts_q4") {
        return "https://huggingface.co/sakasegawa/Qwen3-TTS-12Hz-0.6B-CustomVoice-GGUF/resolve/main/Qwen3-TTS-12Hz-0.6B-CustomVoice-Q4_K.gguf";
    }
    return "https://huggingface.co/csukuangfj/vits-piper-pl_PL-gosia-medium/resolve/main/pl_PL-gosia-medium.onnx";
}

std::string ModelManager::translate_ps5_path(const std::string& input) {
    std::string s = trim(input);
    if (s.empty()) return {};
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
#if defined(_WIN32)
    if (!s.empty() && s[0] == '/') {
        auto map_prefix = [&](const char* unix_pfx, const char* win_drive, const char* fallback_z) -> std::string {
            const size_t n = std::strlen(unix_pfx);
            if (s.size() >= n && s.compare(0, n, unix_pfx) == 0 && (s.size() == n || s[n] == '/')) {
                std::string rest = s.substr(n);
                std::replace(rest.begin(), rest.end(), '/', '\\');
                if (dir_exists(std::string(win_drive) + "\\")) {
                    return std::string(win_drive) + (rest.empty() ? "\\" : rest);
                }
                return std::string(fallback_z) + rest;
            }
            return {};
        };
        std::string mapped = map_prefix("/data", "F:", "Z:\\data");
        if (!mapped.empty()) return mapped;
        mapped = map_prefix("/mnt/ext1", "D:", "Z:\\mnt\\ext1");
        if (!mapped.empty()) return mapped;
        mapped = map_prefix("/mnt/usb0", "E:", "Z:\\mnt\\usb0");
        if (!mapped.empty()) return mapped;

        std::string rest = s;
        std::replace(rest.begin(), rest.end(), '/', '\\');
        return "Z:" + rest;
    }
#endif
    return s;
}

bool ModelManager::is_valid_gguf_file(const std::string& path, uint64_t* out_size) {
    if (path.empty()) return false;
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.good()) return false;
    const std::streamoff sz = f.tellg();
    if (sz < 16) return false;
    f.seekg(0, std::ios::beg);
    char magic[4] = {};
    f.read(magic, 4);
    if (!f.good() || std::memcmp(magic, "GGUF", 4) != 0) return false;
    if (out_size) *out_size = static_cast<uint64_t>(sz);
    return true;
}

bool ModelManager::is_valid_model_file(ModelSlot slot, const std::string& path, uint64_t* out_size) {
    if (is_valid_gguf_file(path, out_size)) return true;
    if (slot == ModelSlot::Tts && has_suffix_ci(path, ".onnx")) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f.good()) return false;
        const std::streamoff sz = f.tellg();
        if (sz < 1024) return false;
        if (out_size) *out_size = static_cast<uint64_t>(sz);
        return true;
    }
    return false;
}

std::string ModelManager::resolve_model_path(ModelSlot slot, const std::string& configured_path) const {
    std::string custom;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        custom = impl_->state_for(slot).custom_path;
    }
    if (!custom.empty()) {
        const std::string tr = translate_ps5_path(custom);
        if (is_valid_model_file(slot, tr)) return tr;
    }
    if (!configured_path.empty() && to_lower(configured_path) != "auto") {
        const std::string tr = translate_ps5_path(configured_path);
        if (is_valid_model_file(slot, tr)) return tr;
    }

    std::vector<std::string> names;
    if (slot == ModelSlot::Haru) {
        names = {"Haru-4B.gguf", "Haru-4B-Q8_0.gguf", "Haru-4B-Q6_K.gguf", "Haru-4B-Q5_K.gguf", "Haru-4B-Q4_K.gguf"};
    } else if (slot == ModelSlot::Asr) {
        names = {"Qwen3-ASR-0.6B.gguf", "Qwen3-ASR-0.6B-Q8_0.gguf", "Qwen3-ASR-0.6B-Q6_K.gguf", "Qwen3-ASR-0.6B-Q4_K.gguf",
                 "parakeet-tdt-0.6B-v3-Q8_0.gguf", "parakeet-tdt-0.6B-v3-F16.gguf", "Qwen3-ASR-1.7B-Q4_K.gguf", "Qwen3-ASR-1.7B-Q8_0.gguf"};
    } else if (slot == ModelSlot::Llm) {
        names = {"Bielik-4.5B-v3.0-Instruct.Q8_0.gguf", "Bielik-1.5B-v3.0-Instruct.Q8_0.gguf",
                 "Bielik-11B-v3.2-Instruct.Q4_K_M.gguf", "Qwen3-4B-Instruct-2507-Q4_K_M.gguf",
                 "gemma-3-4b-it-Q4_K_M.gguf"};
    } else {
        names = {"pl_PL-gosia-medium.onnx", "pl_PL-darkman-medium.onnx", "en_US-lessac-medium.onnx",
                 "Qwen3-TTS-12Hz-0.6B-CustomVoice-Q8_0.gguf", "Qwen3-TTS-12Hz-0.6B-CustomVoice-Q4_K.gguf"};
    }

    for (const auto& dir : impl_->search_dirs()) {
        for (const auto& name : names) {
            const std::string cand = join_path(dir, name);
            if (is_valid_model_file(slot, cand)) return cand;
        }
    }

    // Fallback: match any scanned *.gguf / *.onnx whose filename indicates the slot
    const std::string want_slot = slot_id_str(slot);
    for (const auto& g : scan_gguf_files()) {
        if (g.guessed_slot == want_slot && is_valid_model_file(slot, g.path)) return g.path;
    }
    return {};
}

std::vector<DiscoveredGguf> ModelManager::scan_gguf_files() const {
    std::vector<DiscoveredGguf> found;
    auto push_if_new = [&](const std::string& full_path) {
        uint64_t sz = 0;
        const bool ok_gguf = is_valid_gguf_file(full_path, &sz);
        const bool ok_onnx = !ok_gguf && is_valid_model_file(ModelSlot::Tts, full_path, &sz);
        if (!ok_gguf && !ok_onnx) return;
        const std::string low = to_lower(full_path);
        for (const auto& e : found) {
            if (to_lower(e.path) == low) return;
        }
        DiscoveredGguf item{};
        item.path = full_path;
        item.ps5_path = to_ps5_display_path(full_path);
        item.filename = basename_of(full_path);
        item.size_mb = static_cast<double>(sz) / (1024.0 * 1024.0);
        item.guessed_slot = guess_slot_from_name(item.filename);
        found.push_back(std::move(item));
    };

    for (const auto& dir : impl_->search_dirs()) {
        if (!dir_exists(dir)) continue;
#if defined(_WIN32)
        for (const char* pat : {"*.gguf", "*.onnx"}) {
            WIN32_FIND_DATAA fd{};
            HANDLE h = FindFirstFileA(join_path(dir, pat).c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                        push_if_new(join_path(dir, fd.cFileName));
                    }
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
        }
#else
        DIR* d = opendir(dir.c_str());
        if (d) {
            while (dirent* ent = readdir(d)) {
                const std::string nm = ent->d_name;
                if (has_suffix_ci(nm, ".gguf") || has_suffix_ci(nm, ".onnx")) {
                    push_if_new(join_path(dir, nm));
                }
            }
            closedir(d);
        }
#endif
    }
    return found;
}

bool ModelManager::set_path_or_url(ModelSlot slot, const std::string& path_or_url, std::string& message_out) {
    const std::string cleaned = trim(path_or_url);
    if (cleaned.empty()) {
        message_out = impl_->is_pl()
            ? "Podaj sciezke pliku modelu (.gguf/.onnx) lub adres URL (https:// / ftp://)."
            : "Enter a model file path (.gguf/.onnx) or URL (https:// / ftp://).";
        return false;
    }

    const std::string low = to_lower(cleaned);
    if (low.rfind("https://", 0) == 0 || low.rfind("http://", 0) == 0 || low.rfind("ftp://", 0) == 0) {
        return start_url_download(slot, cleaned, message_out);
    }

    const std::string resolved = translate_ps5_path(cleaned);
    uint64_t sz = 0;
    if (!is_valid_model_file(slot, resolved, &sz)) {
        message_out = (impl_->is_pl()
            ? "Nie znaleziono poprawnego pliku modelu pod sciezka: "
            : "Valid model file not found at: ") + resolved;
        return false;
    }

    ReloadCallback cb;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        SlotState& st = impl_->state_for(slot);
        st.custom_path = resolved;
        st.active_path = resolved;
        st.last_error.clear();
        impl_->save_config_locked();
        cb = impl_->on_reload;
    }
    std::printf("[PS5Buddy][Models] Pointed %s -> %s (%.1f MB)\n",
                slot_label(slot).c_str(),
                resolved.c_str(), static_cast<double>(sz) / (1024.0 * 1024.0));
    std::fflush(stdout);
    if (cb) cb(slot, resolved);
    message_out = (impl_->is_pl() ? "Zapisano i przeladowano model: " : "Saved and reloaded model: ") +
                  to_ps5_display_path(resolved);
    return true;
}

bool ModelManager::start_preset_download(ModelSlot slot, const std::string& quant, std::string& message_out) {
    return start_url_download(slot, preset_url(slot, quant), message_out);
}

bool ModelManager::start_url_download(ModelSlot slot, const std::string& url, std::string& message_out) {
    ParsedUrl check{};
    if (!parse_url(url, check)) {
        message_out = impl_->is_pl()
            ? "Niepoprawny adres URL (wymagane https://, http:// lub ftp://)."
            : "Invalid URL (expected https://, http://, or ftp://).";
        return false;
    }

    std::thread old_thread;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        SlotState& st = impl_->state_for(slot);
        if (st.downloading) {
            message_out = impl_->is_pl() ? "Pobieranie tego modelu juz trwa." : "Download already in progress.";
            return false;
        }
        if (st.dl_thread.joinable()) {
            old_thread = std::move(st.dl_thread);
        }
        st.downloading = true;
        st.cancel_flag.store(false);
        st.dl_bytes = 0;
        st.dl_total = 0;
        st.speed_mbps = 0.0;
        st.dl_source = url;
        st.last_error.clear();
    }
    if (old_thread.joinable()) old_thread.join();

    // Preserve distinct model filename from URL for multi-model slots (LLM / TTS / ASR)
    std::string target_name = default_filename(slot);
    {
        std::string url_path = check.path;
        const size_t qm = url_path.find('?');
        if (qm != std::string::npos) url_path.erase(qm);
        const std::string base = basename_of(url_path);
        const bool valid_ext = has_suffix_ci(base, ".gguf") || (slot == ModelSlot::Tts && has_suffix_ci(base, ".onnx"));
        if (valid_ext && base.size() >= 6 && base.size() <= 128 &&
            base.find("..") == std::string::npos && base.find('/') == std::string::npos && base.find('\\') == std::string::npos) {
            target_name = base;
        }
    }

    const std::string dest_path = join_path(impl_->storage_dir, target_name);
    const std::string part_path = dest_path + ".part";

    std::printf("[PS5Buddy][Models] Starting download (%s) %s -> %s\n",
                slot_label(slot).c_str(),
                url.c_str(), dest_path.c_str());
    std::fflush(stdout);

    SlotState& st_ref = impl_->state_for(slot);
    st_ref.dl_thread = std::thread([this, slot, url, dest_path, part_path]() {
        SlotState& st = impl_->state_for(slot);
        std::string err;
        const bool is_ftp = (to_lower(url).rfind("ftp://", 0) == 0);
        bool ok = is_ftp ? impl_->download_ftp(st, url, part_path, err)
                         : impl_->download_http_or_https(st, url, part_path, err);

        if (ok) {
            uint64_t sz = 0;
            if (!is_valid_model_file(slot, part_path, &sz)) {
                ok = false;
                err = impl_->is_pl()
                    ? "Pobrany plik nie jest poprawnym modelem (.gguf/.onnx)"
                    : "Downloaded file is not a valid model (.gguf/.onnx)";
            } else if (!replace_file_atomic(part_path, dest_path)) {
                ok = false;
                err = (impl_->is_pl() ? "Nie udalo sie zapisac docelowego pliku: " : "Failed to save file: ") + dest_path;
            }
        }
        if (!ok) {
            (void)std::remove(part_path.c_str());
        }

        // For Piper .onnx voices over HTTP/HTTPS, automatically fetch sibling tokens.txt alongside it!
        if (ok && slot == ModelSlot::Tts && has_suffix_ci(dest_path, ".onnx") && !is_ftp) {
            const size_t slash = url.rfind('/');
            if (slash != std::string::npos) {
                const std::string tok_url = url.substr(0, slash + 1) + "tokens.txt";
                const std::string stem = dest_path.substr(0, dest_path.size() - 5);
                const std::string tok_dst = stem + ".tokens.txt";
                const std::string tok_part = tok_dst + ".part";
                std::string tok_err;
                if (impl_->download_http_or_https(st, tok_url, tok_part, tok_err)) {
                    (void)replace_file_atomic(tok_part, tok_dst);
                    std::printf("[PS5Buddy][Models] Downloaded companion Piper tokens -> %s\n", tok_dst.c_str());
                    std::fflush(stdout);
                } else {
                    (void)std::remove(tok_part.c_str());
                    std::fprintf(stderr, "[PS5Buddy][Models] Note: sibling tokens.txt fetch skipped (%s)\n", tok_err.c_str());
                }
            }
        }

        ReloadCallback cb;
        {
            std::lock_guard<std::mutex> lk(impl_->mu);
            st.downloading = false;
            if (ok) {
                st.custom_path = dest_path;
                st.active_path = dest_path;
                st.last_error.clear();
                impl_->save_config_locked();
                cb = impl_->on_reload;
            } else {
                st.last_error = err;
            }
        }

        if (ok) {
            std::printf("[PS5Buddy][Models] Download complete -> %s\n", dest_path.c_str());
            std::fflush(stdout);
            if (cb) cb(slot, dest_path);
        } else {
            std::fprintf(stderr, "[PS5Buddy][Models] Download failed: %s\n", err.c_str());
            std::fflush(stderr);
        }
    });

    message_out = impl_->is_pl() ? "Rozpoczeto pobieranie bezposrednio na konsole." : "Download started directly onto PS5.";
    return true;
}

void ModelManager::cancel_download(ModelSlot slot) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->state_for(slot).cancel_flag.store(true);
}

ModelSlotStatus ModelManager::status(ModelSlot slot) const {
    ModelSlotStatus out{};
    out.slot_id = slot_id_str(slot);
    out.display_name = slot_label(slot);

    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        const SlotState& st = impl_->state_for(slot);
        out.loaded = st.loaded;
        out.active_path = st.active_path;
        out.custom_path = st.custom_path;
        out.downloading = st.downloading;
        out.download_bytes = st.dl_bytes;
        out.download_total = st.dl_total;
        out.speed_mbps = st.speed_mbps;
        out.download_source = st.dl_source;
        out.last_error = st.last_error;
    }

    if (out.active_path.empty()) {
        out.active_path = resolve_model_path(slot, "auto");
    }
    uint64_t sz = 0;
    if (!out.active_path.empty() && is_valid_model_file(slot, out.active_path, &sz)) {
        out.installed = true;
        out.size_mb = static_cast<double>(sz) / (1024.0 * 1024.0);
    }
    if (out.download_total > 0) {
        out.download_pct = std::min(100.0, (100.0 * static_cast<double>(out.download_bytes)) /
                                           static_cast<double>(out.download_total));
    }
    return out;
}

std::string ModelManager::status_json() const {
    auto fmt_slot = [](const ModelSlotStatus& s) -> std::string {
        char nums[256];
        std::snprintf(nums, sizeof(nums),
                      "\"size_mb\":%.1f,\"downloading\":%s,\"dl_bytes\":%llu,"
                      "\"dl_total\":%llu,\"dl_pct\":%.1f,\"speed_mbps\":%.2f",
                      s.size_mb,
                      s.downloading ? "true" : "false",
                      static_cast<unsigned long long>(s.download_bytes),
                      static_cast<unsigned long long>(s.download_total),
                      s.download_pct,
                      s.speed_mbps);
        std::ostringstream oss;
        oss << "{\"slot\":\"" << s.slot_id
            << "\",\"name\":\"" << s.display_name
            << "\",\"installed\":" << (s.installed ? "true" : "false")
            << ",\"loaded\":" << (s.loaded ? "true" : "false")
            << ",\"path\":\"" << WebCallServer::json_escape(to_ps5_display_path(s.active_path))
            << "\"," << nums
            << ",\"error\":\"" << WebCallServer::json_escape(s.last_error) << "\"}";
        return oss.str();
    };

    const ModelSlotStatus h = status(ModelSlot::Haru);
    const ModelSlotStatus a = status(ModelSlot::Asr);
    const ModelSlotStatus l = status(ModelSlot::Llm);
    const ModelSlotStatus t = status(ModelSlot::Tts);
    const ModelTuningConfig cur_t = tuning();
    std::ostringstream langs;
    langs << "[";
    const auto& supported = supported_languages();
    for (size_t i = 0; i < supported.size(); ++i) {
        if (i > 0) langs << ",";
        langs << "{\"code\":\"" << supported[i].code
              << "\",\"label\":\"" << WebCallServer::json_escape(supported[i].label) << "\"}";
    }
    langs << "]";
    return "{\"storage_dir\":\"" + WebCallServer::json_escape(to_ps5_display_path(impl_->storage_dir)) +
           "\",\"console_language\":\"" + WebCallServer::json_escape(console_language()) +
           "\",\"engine_mode\":\"" + WebCallServer::json_escape(cur_t.engine_mode) +
           "\",\"language\":\"" + WebCallServer::json_escape(cur_t.language) +
           "\",\"supported_languages\":" + langs.str() +
           ",\"haru\":" + fmt_slot(h) + ",\"asr\":" + fmt_slot(a) +
           ",\"llm\":" + fmt_slot(l) + ",\"tts\":" + fmt_slot(t) + "}";
}

std::string ModelManager::scan_json() const {
    const auto files = scan_gguf_files();
    std::ostringstream oss;
    oss << "{\"files\":[";
    for (size_t i = 0; i < files.size(); ++i) {
        if (i > 0) oss << ",";
        char szbuf[32];
        std::snprintf(szbuf, sizeof(szbuf), "%.1f", files[i].size_mb);
        oss << "{\"path\":\"" << WebCallServer::json_escape(files[i].path)
            << "\",\"ps5_path\":\"" << WebCallServer::json_escape(files[i].ps5_path)
            << "\",\"name\":\"" << WebCallServer::json_escape(files[i].filename)
            << "\",\"size_mb\":" << szbuf
            << ",\"slot\":\"" << files[i].guessed_slot << "\"}";
    }
    oss << "]}";
    return oss.str();
}

} // namespace ps5buddy
