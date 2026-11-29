#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/web_call_server.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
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
    if (low.find("haru") != std::string::npos) return "haru";
    if (low.find("asr") != std::string::npos || low.find("whisper") != std::string::npos ||
        low.find("qwen3-asr") != std::string::npos) {
        return "asr";
    }
    return "other";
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
    mutable std::mutex mu;
    SlotState haru;
    SlotState asr;
    std::string language = "en";
    ReloadCallback on_reload;
    LanguageCallback on_language;

    SlotState& state_for(ModelSlot s) { return (s == ModelSlot::Haru) ? haru : asr; }
    const SlotState& state_for(ModelSlot s) const { return (s == ModelSlot::Haru) ? haru : asr; }

    void load_config() {
        std::ifstream f(config_path);
        if (!f.good()) return;
        std::string line;
        while (std::getline(f, line)) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = to_lower(trim(line.substr(0, eq)));
            const std::string v = trim(line.substr(eq + 1));
            if (k == "haru_path") haru.custom_path = v;
            else if (k == "asr_path") asr.custom_path = v;
            else if (k == "language" && ModelManager::is_supported_language(v)) language = to_lower(v);
        }
    }

    void save_config_locked() const {
        std::ofstream f(config_path, std::ios::trunc);
        if (!f.good()) return;
        if (!haru.custom_path.empty()) f << "haru_path=" << haru.custom_path << "\n";
        if (!asr.custom_path.empty()) f << "asr_path=" << asr.custom_path << "\n";
        if (!language.empty()) f << "language=" << language << "\n";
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
    const std::string norm_def = to_lower(trim(default_language));
    impl_->language = is_supported_language(norm_def) ? norm_def : "en";
    impl_->load_config();
}

ModelManager::~ModelManager() {
    cancel_download(ModelSlot::Haru);
    cancel_download(ModelSlot::Asr);
    if (impl_->haru.dl_thread.joinable()) impl_->haru.dl_thread.join();
    if (impl_->asr.dl_thread.joinable()) impl_->asr.dl_thread.join();
}

void ModelManager::set_reload_callback(ReloadCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->on_reload = std::move(cb);
}

void ModelManager::set_language_callback(LanguageCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->on_language = std::move(cb);
}

const std::vector<LanguageOption>& ModelManager::supported_languages() {
    static const std::vector<LanguageOption> kLangs = {
        {"auto", "Auto (wykryj automatycznie)"},
        {"en",   "English (Angielski)"},
        {"de",   "Deutsch (Niemiecki)"},
        {"es",   "Espanol (Hiszpanski)"},
        {"fr",   "Francais (Francuski)"},
        {"ja",   "Japanese (Japonski)"},
        {"ko",   "Korean (Koreanski)"},
        {"pt",   "Portugues (Portugalski)"},
        {"ru",   "Russian (Rosyjski)"},
        {"zh",   "Chinese (Chinski)"},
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

std::string ModelManager::language() const {
    std::lock_guard<std::mutex> lk(impl_->mu);
    return impl_->language;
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
        message_out = "Nieobslugiwany jezyk modelu: " + lang_code + " (dostepne: auto, en, de, es, fr, ja, ko, pt, ru, zh)";
        return false;
    }
    LanguageCallback cb;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        impl_->language = low;
        impl_->save_config_locked();
        cb = impl_->on_language;
    }
    std::printf("[PS5Buddy][Models] Active model language set to '%s' (%s)\n", low.c_str(), label.c_str());
    std::fflush(stdout);
    if (cb) cb(low);
    message_out = "Zmieniono jezyk modelu na: " + label;
    return true;
}

void ModelManager::set_loaded_state(ModelSlot slot, bool loaded, const std::string& active_path) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    SlotState& st = impl_->state_for(slot);
    st.loaded = loaded;
    if (!active_path.empty()) st.active_path = active_path;
}

std::string ModelManager::default_filename(ModelSlot slot) {
    return (slot == ModelSlot::Haru) ? "Haru-4B.gguf" : "Qwen3-ASR-0.6B.gguf";
}

std::string ModelManager::preset_url(ModelSlot slot, const std::string& quant) {
    const std::string q = to_lower(quant);
    if (slot == ModelSlot::Haru) {
        if (q == "q4_k" || q == "q4") {
            return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q4_K.gguf";
        }
        if (q == "q6_k" || q == "q6") {
            return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q6_K.gguf";
        }
        return "https://huggingface.co/sakasegawa/Haru-4B-GGUF/resolve/main/Haru-4B-Q8_0.gguf";
    }
    if (q == "q4_k" || q == "q4") {
        return "https://huggingface.co/sakasegawa/Qwen3-ASR-0.6B-GGUF/resolve/main/Qwen3-ASR-0.6B-Q4_K.gguf";
    }
    return "https://huggingface.co/sakasegawa/Qwen3-ASR-0.6B-GGUF/resolve/main/Qwen3-ASR-0.6B-Q8_0.gguf";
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

std::string ModelManager::resolve_model_path(ModelSlot slot, const std::string& configured_path) const {
    std::string custom;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        custom = impl_->state_for(slot).custom_path;
    }
    if (!custom.empty()) {
        const std::string tr = translate_ps5_path(custom);
        if (is_valid_gguf_file(tr)) return tr;
    }
    if (!configured_path.empty() && to_lower(configured_path) != "auto") {
        const std::string tr = translate_ps5_path(configured_path);
        if (is_valid_gguf_file(tr)) return tr;
    }

    const std::vector<std::string> names = (slot == ModelSlot::Haru)
        ? std::vector<std::string>{"Haru-4B.gguf", "Haru-4B-Q8_0.gguf", "Haru-4B-Q6_K.gguf", "Haru-4B-Q5_K.gguf", "Haru-4B-Q4_K.gguf"}
        : std::vector<std::string>{"Qwen3-ASR-0.6B.gguf", "Qwen3-ASR-0.6B-Q8_0.gguf", "Qwen3-ASR-0.6B-Q6_K.gguf", "Qwen3-ASR-0.6B-Q4_K.gguf"};

    for (const auto& dir : impl_->search_dirs()) {
        for (const auto& name : names) {
            const std::string cand = join_path(dir, name);
            if (is_valid_gguf_file(cand)) return cand;
        }
    }

    // Fallback: match any scanned *.gguf whose filename indicates the slot
    const std::string want_slot = (slot == ModelSlot::Haru) ? "haru" : "asr";
    for (const auto& g : scan_gguf_files()) {
        if (g.guessed_slot == want_slot) return g.path;
    }
    return {};
}

std::vector<DiscoveredGguf> ModelManager::scan_gguf_files() const {
    std::vector<DiscoveredGguf> found;
    auto push_if_new = [&](const std::string& full_path) {
        uint64_t sz = 0;
        if (!is_valid_gguf_file(full_path, &sz)) return;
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
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA(join_path(dir, "*.gguf").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    push_if_new(join_path(dir, fd.cFileName));
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
#else
        DIR* d = opendir(dir.c_str());
        if (d) {
            while (dirent* ent = readdir(d)) {
                const std::string nm = ent->d_name;
                if (nm.size() > 5 && to_lower(nm.substr(nm.size() - 5)) == ".gguf") {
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
        message_out = "Podaj sciezke pliku .gguf lub adres URL (https:// / ftp://).";
        return false;
    }

    const std::string low = to_lower(cleaned);
    if (low.rfind("https://", 0) == 0 || low.rfind("http://", 0) == 0 || low.rfind("ftp://", 0) == 0) {
        return start_url_download(slot, cleaned, message_out);
    }

    const std::string resolved = translate_ps5_path(cleaned);
    uint64_t sz = 0;
    if (!is_valid_gguf_file(resolved, &sz)) {
        message_out = "Nie znaleziono poprawnego pliku GGUF pod sciezka: " + resolved;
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
                (slot == ModelSlot::Haru ? "Haru-4B" : "Qwen3-ASR"),
                resolved.c_str(), static_cast<double>(sz) / (1024.0 * 1024.0));
    std::fflush(stdout);
    if (cb) cb(slot, resolved);
    message_out = "Zapisano i przeladowano model: " + to_ps5_display_path(resolved);
    return true;
}

bool ModelManager::start_preset_download(ModelSlot slot, const std::string& quant, std::string& message_out) {
    return start_url_download(slot, preset_url(slot, quant), message_out);
}

bool ModelManager::start_url_download(ModelSlot slot, const std::string& url, std::string& message_out) {
    ParsedUrl check{};
    if (!parse_url(url, check)) {
        message_out = "Niepoprawny adres URL (wymagane https://, http:// lub ftp://).";
        return false;
    }

    std::thread old_thread;
    {
        std::lock_guard<std::mutex> lk(impl_->mu);
        SlotState& st = impl_->state_for(slot);
        if (st.downloading) {
            message_out = "Pobieranie tego modelu juz trwa.";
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

    const std::string dest_path = join_path(impl_->storage_dir, default_filename(slot));
    const std::string part_path = dest_path + ".part";

    std::printf("[PS5Buddy][Models] Starting download (%s) %s -> %s\n",
                (slot == ModelSlot::Haru ? "Haru-4B" : "Qwen3-ASR"),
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
            if (!is_valid_gguf_file(part_path, &sz)) {
                ok = false;
                err = "Pobrany plik nie ma naglowka GGUF (zly URL lub przekierowanie?)";
            } else if (!replace_file_atomic(part_path, dest_path)) {
                ok = false;
                err = "Nie udalo sie zapisac docelowego pliku: " + dest_path;
            }
        }
        if (!ok) {
            (void)std::remove(part_path.c_str());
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

    message_out = "Rozpoczeto pobieranie bezposrednio na konsole.";
    return true;
}

void ModelManager::cancel_download(ModelSlot slot) {
    std::lock_guard<std::mutex> lk(impl_->mu);
    impl_->state_for(slot).cancel_flag.store(true);
}

ModelSlotStatus ModelManager::status(ModelSlot slot) const {
    ModelSlotStatus out{};
    out.slot_id = (slot == ModelSlot::Haru) ? "haru" : "asr";
    out.display_name = (slot == ModelSlot::Haru) ? "Haru-4B" : "Qwen3-ASR-0.6B";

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
    if (!out.active_path.empty() && is_valid_gguf_file(out.active_path, &sz)) {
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
    const std::string cur_lang = language();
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
           "\",\"language\":\"" + WebCallServer::json_escape(cur_lang) +
           "\",\"supported_languages\":" + langs.str() +
           ",\"haru\":" + fmt_slot(h) + ",\"asr\":" + fmt_slot(a) + "}";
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
