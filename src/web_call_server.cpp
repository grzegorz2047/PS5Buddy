#include "ps5buddy/web_call_server.hpp"
#include "ps5buddy/qr_code.hpp"
#include "ps5buddy/ws_client.hpp"
#include "web_call_ui.hpp"
#include "web_setup_ui.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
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
#include <dlfcn.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace ps5buddy {

namespace {

#if defined(_WIN32)
using NativeSock = SOCKET;
constexpr NativeSock kInvalidSock = INVALID_SOCKET;
inline void close_sock(NativeSock s) { ::closesocket(s); }
inline void shutdown_sock(NativeSock s) { ::shutdown(s, SD_BOTH); }
void ensure_winsock() {
    static std::once_flag once;
    std::call_once(once, []() {
        WSADATA wsa{};
        (void)WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}
std::string get_exe_dir() {
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::string p(buf, n);
    const size_t slash = p.find_last_of("\\/");
    return (slash == std::string::npos) ? std::string{} : p.substr(0, slash + 1);
}
#else
using NativeSock = int;
constexpr NativeSock kInvalidSock = -1;
inline void close_sock(NativeSock s) { ::close(s); }
inline void shutdown_sock(NativeSock s) { ::shutdown(s, SHUT_RDWR); }
void ensure_winsock() {}
std::string get_exe_dir() { return {}; }
#endif

bool file_exists(const std::string& p) {
    if (p.empty()) return false;
    std::ifstream f(p, std::ios::binary);
    return f.good();
}

std::string resolve_asset_path(const std::string& raw) {
    if (file_exists(raw)) return raw;
    const std::string dir = get_exe_dir();
    if (!dir.empty()) {
        const std::string alt = dir + raw;
        if (file_exists(alt)) return alt;
    }
    return raw;
}

std::string to_lower_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim_copy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

const char* state_to_str(BackendState st) {
    switch (st) {
        case BackendState::Disconnected:     return "DISCONNECTED";
        case BackendState::Connecting:       return "CONNECTING";
        case BackendState::Ready:            return "READY";
        case BackendState::StandbyLowMemory: return "STANDBY_LOW_MEM";
    }
    return "UNKNOWN";
}

std::string detect_lan_ipv4() {
    auto probe = [](const char* target_ip) -> std::string {
        NativeSock s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s == kInvalidSock) return {};
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(53);
        inet_pton(AF_INET, target_ip, &dst.sin_addr);
        std::string out;
        if (::connect(s, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) == 0) {
            sockaddr_in local{};
#if defined(_WIN32)
            int len = sizeof(local);
#else
            socklen_t len = sizeof(local);
#endif
            if (::getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
                char ipbuf[INET_ADDRSTRLEN] = {};
                if (inet_ntop(AF_INET, &local.sin_addr, ipbuf, sizeof(ipbuf))) {
                    out = ipbuf;
                }
            }
        }
        close_sock(s);
        return out;
    };

    std::string ip = probe("192.168.1.1");
    if (ip.empty() || ip == "0.0.0.0" || ip == "127.0.0.1") {
        ip = probe("8.8.8.8");
    }
    if (ip.empty() || ip == "0.0.0.0") {
        ip = "127.0.0.1";
    }
    return ip;
}

void set_socket_timeouts(NativeSock s, int ms) {
#if defined(_WIN32)
    DWORD tv = static_cast<DWORD>(ms);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
    timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

bool poll_readable(NativeSock s, int timeout_ms) {
#if defined(_WIN32)
    WSAPOLLFD pfd{};
    pfd.fd = s;
    pfd.events = POLLIN;
    const int r = WSAPoll(&pfd, 1, timeout_ms);
    return (r > 0) && ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0);
#else
    pollfd pfd{};
    pfd.fd = s;
    pfd.events = POLLIN;
    const int r = ::poll(&pfd, 1, timeout_ms);
    return (r > 0) && ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0);
#endif
}

// Dynamic OpenSSL 3 loader: zero static DLL imports so ps5buddy.exe stays 100% standalone
// and seamlessly enables native HTTPS/WSS when libssl-3-x64.dll (or libssl-3.dll) is present.
struct DynOpenSsl {
    static constexpr int kFiletypePem = 1;

    using FnTlsServerMethod = const void* (*)();
    using FnCtxNew          = void* (*)(const void*);
    using FnCtxFree         = void (*)(void*);
    using FnCtxUseCertChain = int (*)(void*, const char*);
    using FnCtxUseCertFile  = int (*)(void*, const char*, int);
    using FnCtxUseKeyFile   = int (*)(void*, const char*, int);
    using FnCtxCheckKey     = int (*)(const void*);
    using FnSslNew          = void* (*)(void*);
    using FnSslFree         = void (*)(void*);
    using FnSslSetFd        = int (*)(void*, int);
    using FnSslAccept       = int (*)(void*);
    using FnSslRead         = int (*)(void*, void*, int);
    using FnSslWrite        = int (*)(void*, const void*, int);
    using FnSslShutdown     = int (*)(void*);
    using FnSslPending      = int (*)(const void*);

#if defined(_WIN32)
    HMODULE crypto_lib = nullptr;
    HMODULE lib = nullptr;
#else
    void* crypto_lib = nullptr;
    void* lib = nullptr;
#endif
    void* ctx = nullptr;

    FnTlsServerMethod TLS_server_method = nullptr;
    FnCtxNew          SSL_CTX_new = nullptr;
    FnCtxFree         SSL_CTX_free = nullptr;
    FnCtxUseCertChain SSL_CTX_use_certificate_chain_file = nullptr;
    FnCtxUseCertFile  SSL_CTX_use_certificate_file = nullptr;
    FnCtxUseKeyFile   SSL_CTX_use_PrivateKey_file = nullptr;
    FnCtxCheckKey     SSL_CTX_check_private_key = nullptr;
    FnSslNew          SSL_new = nullptr;
    FnSslFree         SSL_free = nullptr;
    FnSslSetFd        SSL_set_fd = nullptr;
    FnSslAccept       SSL_accept = nullptr;
    FnSslRead         SSL_read = nullptr;
    FnSslWrite        SSL_write = nullptr;
    FnSslShutdown     SSL_shutdown = nullptr;
    FnSslPending      SSL_pending = nullptr;

    ~DynOpenSsl() { unload(); }

    bool load(const std::string& cert_path, const std::string& key_path, std::string& err_out) {
        unload();
        const std::string cert = resolve_asset_path(cert_path);
        const std::string key  = resolve_asset_path(key_path);
        if (!file_exists(cert) || !file_exists(key)) {
            err_out = "missing cert/key (" + cert + ", " + key + ")";
            return false;
        }

#if defined(_WIN32)
        const std::string exe_dir = get_exe_dir();
        // Preload libcrypto next to ps5buddy.exe first so Wine/Windows always resolves libssl's dependency cleanly
        const std::vector<std::string> crypto_candidates = {
            exe_dir + "libcrypto-3-x64.dll",
            exe_dir + "libcrypto-3.dll",
            "libcrypto-3-x64.dll",
            "libcrypto-3.dll",
        };
        for (const auto& c : crypto_candidates) {
            if (c.empty()) continue;
            HMODULE hc = LoadLibraryExA(c.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!hc) hc = LoadLibraryA(c.c_str());
            if (hc) {
                crypto_lib = hc;
                break;
            }
        }
        const std::vector<std::string> candidates = {
            exe_dir + "libssl-3-x64.dll",
            exe_dir + "libssl-3.dll",
            "libssl-3-x64.dll",
            "libssl-3.dll",
        };
        for (const auto& c : candidates) {
            if (c.empty()) continue;
            HMODULE h = LoadLibraryExA(c.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (!h) h = LoadLibraryA(c.c_str());
            if (h) {
                lib = h;
                break;
            }
        }
        auto sym = [&](const char* name) -> void* {
            return lib ? reinterpret_cast<void*>(GetProcAddress(lib, name)) : nullptr;
        };
#else
        const char* candidates[] = {"libssl.so.3", "libssl.so", "libssl.dylib"};
        for (const char* c : candidates) {
            void* h = dlopen(c, RTLD_NOW | RTLD_LOCAL);
            if (h) {
                lib = h;
                break;
            }
        }
        auto sym = [&](const char* name) -> void* {
            return lib ? dlsym(lib, name) : nullptr;
        };
#endif
        if (!lib) {
            err_out = "libssl-3-x64.dll / libssl-3.dll not found";
            return false;
        }

        TLS_server_method                  = reinterpret_cast<FnTlsServerMethod>(sym("TLS_server_method"));
        SSL_CTX_new                        = reinterpret_cast<FnCtxNew>(sym("SSL_CTX_new"));
        SSL_CTX_free                       = reinterpret_cast<FnCtxFree>(sym("SSL_CTX_free"));
        SSL_CTX_use_certificate_chain_file = reinterpret_cast<FnCtxUseCertChain>(sym("SSL_CTX_use_certificate_chain_file"));
        SSL_CTX_use_certificate_file       = reinterpret_cast<FnCtxUseCertFile>(sym("SSL_CTX_use_certificate_file"));
        SSL_CTX_use_PrivateKey_file        = reinterpret_cast<FnCtxUseKeyFile>(sym("SSL_CTX_use_PrivateKey_file"));
        SSL_CTX_check_private_key          = reinterpret_cast<FnCtxCheckKey>(sym("SSL_CTX_check_private_key"));
        SSL_new                            = reinterpret_cast<FnSslNew>(sym("SSL_new"));
        SSL_free                           = reinterpret_cast<FnSslFree>(sym("SSL_free"));
        SSL_set_fd                         = reinterpret_cast<FnSslSetFd>(sym("SSL_set_fd"));
        SSL_accept                         = reinterpret_cast<FnSslAccept>(sym("SSL_accept"));
        SSL_read                           = reinterpret_cast<FnSslRead>(sym("SSL_read"));
        SSL_write                          = reinterpret_cast<FnSslWrite>(sym("SSL_write"));
        SSL_shutdown                       = reinterpret_cast<FnSslShutdown>(sym("SSL_shutdown"));
        SSL_pending                        = reinterpret_cast<FnSslPending>(sym("SSL_pending"));

        if (!TLS_server_method || !SSL_CTX_new || !SSL_CTX_free || !SSL_CTX_use_PrivateKey_file ||
            !SSL_new || !SSL_free || !SSL_set_fd || !SSL_accept || !SSL_read || !SSL_write ||
            (!SSL_CTX_use_certificate_chain_file && !SSL_CTX_use_certificate_file)) {
            err_out = "OpenSSL library missing required TLS server exports";
            unload();
            return false;
        }

        ctx = SSL_CTX_new(TLS_server_method());
        if (!ctx) {
            err_out = "SSL_CTX_new failed";
            unload();
            return false;
        }

        const int cert_ok = SSL_CTX_use_certificate_chain_file
                                ? SSL_CTX_use_certificate_chain_file(ctx, cert.c_str())
                                : SSL_CTX_use_certificate_file(ctx, cert.c_str(), kFiletypePem);
        if (cert_ok != 1) {
            err_out = "SSL_CTX_use_certificate failed for " + cert;
            unload();
            return false;
        }
        if (SSL_CTX_use_PrivateKey_file(ctx, key.c_str(), kFiletypePem) != 1) {
            err_out = "SSL_CTX_use_PrivateKey_file failed for " + key;
            unload();
            return false;
        }
        if (SSL_CTX_check_private_key && SSL_CTX_check_private_key(ctx) != 1) {
            err_out = "TLS certificate and private key do not match";
            unload();
            return false;
        }
        return true;
    }

    void unload() {
        if (ctx && SSL_CTX_free) {
            SSL_CTX_free(ctx);
        }
        ctx = nullptr;
        if (lib) {
#if defined(_WIN32)
            FreeLibrary(lib);
#else
            dlclose(lib);
#endif
            lib = nullptr;
        }
        if (crypto_lib) {
#if defined(_WIN32)
            FreeLibrary(crypto_lib);
#else
            dlclose(crypto_lib);
#endif
            crypto_lib = nullptr;
        }
    }

    bool ready() const noexcept { return lib != nullptr && ctx != nullptr; }
};

struct ConnStream {
    NativeSock sock = kInvalidSock;
    DynOpenSsl* tls = nullptr;
    void* ssl = nullptr;

    bool has_pending() const {
        return (ssl && tls && tls->SSL_pending) ? (tls->SSL_pending(ssl) > 0) : false;
    }

    // Returns > 0 bytes read, 0 on timeout, -1 on EOF/error
    int read_some(uint8_t* buf, size_t max_len, int timeout_ms) {
        if (!has_pending()) {
            if (!poll_readable(sock, timeout_ms)) {
                return 0;
            }
        }
        if (ssl && tls) {
            const int n = tls->SSL_read(ssl, buf, static_cast<int>(max_len));
            return (n <= 0) ? -1 : n;
        }
        const int n = ::recv(sock, reinterpret_cast<char*>(buf), static_cast<int>(max_len), 0);
        return (n <= 0) ? -1 : n;
    }

    bool write_all(const uint8_t* data, size_t len) {
        size_t sent = 0;
        while (sent < len) {
            int n = 0;
            if (ssl && tls) {
                n = tls->SSL_write(ssl, data + sent, static_cast<int>(len - sent));
            } else {
                n = ::send(sock, reinterpret_cast<const char*>(data + sent), static_cast<int>(len - sent), 0);
            }
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    void close_clean() {
        if (ssl && tls) {
            if (tls->SSL_shutdown) (void)tls->SSL_shutdown(ssl);
            tls->SSL_free(ssl);
            ssl = nullptr;
        }
        if (sock != kInvalidSock) {
            shutdown_sock(sock);
            close_sock(sock);
            sock = kInvalidSock;
        }
    }
};

struct ActiveCallSlot {
    std::atomic<bool> stop{false};
    std::string peer_ip;
    std::mutex tx_mu;
    std::deque<std::vector<uint8_t>> tx_ctrl;
    std::deque<std::vector<uint8_t>> tx_audio;
};

struct WorkerRecord {
    std::atomic<bool> done{false};
    std::atomic<NativeSock> sock{kInvalidSock};
    std::thread thr;
};

} // namespace

struct WebCallServer::Impl {
    WebCallConfig cfg;
    WebCallCallbacks cbs;
    std::string html_page;
    std::string setup_html_page;
    std::string ca_cert_bytes;
    std::string lan_ip = "127.0.0.1";

    std::atomic<bool> running{false};
    std::atomic<bool> https_active{false};
    NativeSock http_listen = kInvalidSock;
    NativeSock https_listen = kInvalidSock;
    DynOpenSsl openssl;

    std::thread http_accept_thread;
    std::thread https_accept_thread;

    std::mutex workers_mu;
    std::vector<std::shared_ptr<WorkerRecord>> workers;

    std::mutex call_mu;
    std::shared_ptr<ActiveCallSlot> active_call;

    std::mutex metrics_mu;
    WebCallMetrics last_metrics{};
    std::chrono::steady_clock::time_point last_metrics_push = std::chrono::steady_clock::now();

    static NativeSock bind_listen_socket(uint16_t port) {
        NativeSock s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kInvalidSock) return kInvalidSock;
        int reuse = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(s, 16) != 0) {
            close_sock(s);
            return kInvalidSock;
        }
        return s;
    }

    void reap_finished_workers_locked() {
        auto it = workers.begin();
        while (it != workers.end()) {
            if ((*it)->done.load(std::memory_order_acquire)) {
                if ((*it)->thr.joinable()) (*it)->thr.join();
                it = workers.erase(it);
            } else {
                ++it;
            }
        }
    }

    void accept_loop(NativeSock listen_sock, bool use_tls) {
        while (running.load()) {
            if (!poll_readable(listen_sock, 120)) {
                continue;
            }
            if (!running.load()) break;

            sockaddr_in peer{};
#if defined(_WIN32)
            int peer_len = sizeof(peer);
#else
            socklen_t peer_len = sizeof(peer);
#endif
            NativeSock client = ::accept(listen_sock, reinterpret_cast<sockaddr*>(&peer), &peer_len);
            if (client == kInvalidSock) {
                continue;
            }

            char ipbuf[INET_ADDRSTRLEN] = {};
            const std::string peer_ip =
                inet_ntop(AF_INET, &peer.sin_addr, ipbuf, sizeof(ipbuf)) ? std::string(ipbuf) : std::string("unknown");

            int one = 1;
            setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
            set_socket_timeouts(client, 5000);

            std::lock_guard<std::mutex> lk(workers_mu);
            reap_finished_workers_locked();
            if (workers.size() >= 16) {
                close_sock(client);
                continue;
            }

            auto rec = std::make_shared<WorkerRecord>();
            rec->sock.store(client, std::memory_order_release);
            rec->thr = std::thread([this, rec, client, peer_ip, use_tls]() {
                handle_client(client, peer_ip, use_tls);
                rec->sock.store(kInvalidSock, std::memory_order_release);
                rec->done.store(true, std::memory_order_release);
            });
            workers.push_back(std::move(rec));
        }
    }

    std::string build_status_json() {
        WebCallMetrics m;
        {
            std::lock_guard<std::mutex> lk(metrics_mu);
            m = last_metrics;
        }
        bool call_on = false;
        std::string peer;
        {
            std::lock_guard<std::mutex> lk(call_mu);
            if (active_call && !active_call->stop.load()) {
                call_on = true;
                peer = active_call->peer_ip;
            }
        }
        char buf[512];
        std::snprintf(buf, sizeof(buf),
                      "{\"state\":\"%s\",\"call_active\":%s,\"peer\":\"%s\","
                      "\"avg_ms\":%.1f,\"frames_sent\":%llu,\"frames_received\":%llu,"
                      "\"https\":%s,\"http_port\":%u,\"https_port\":%u}",
                      state_to_str(m.state),
                      call_on ? "true" : "false",
                      WebCallServer::json_escape(peer).c_str(),
                      m.avg_ms_per_frame,
                      static_cast<unsigned long long>(m.frames_sent),
                      static_cast<unsigned long long>(m.frames_received),
                      https_active.load() ? "true" : "false",
                      static_cast<unsigned>(cfg.http_port),
                      static_cast<unsigned>(https_active.load() ? cfg.https_port : 0));
        return std::string(buf);
    }

    void send_http_response(ConnStream& st, int code, const char* reason,
                            const char* content_type, const std::string& body,
                            bool cors = false) {
        std::ostringstream oss;
        oss << "HTTP/1.1 " << code << " " << reason << "\r\n"
            << "Content-Type: " << content_type << "\r\n"
            << "Content-Length: " << body.size() << "\r\n";
        if (cors) {
            oss << "Access-Control-Allow-Origin: *\r\n";
        }
        oss << "Cache-Control: no-store\r\n"
            << "Connection: close\r\n\r\n";
        const std::string hdr = oss.str();
        (void)st.write_all(reinterpret_cast<const uint8_t*>(hdr.data()), hdr.size());
        if (!body.empty()) {
            (void)st.write_all(reinterpret_cast<const uint8_t*>(body.data()), body.size());
        }
    }

    void handle_ws_text_command(const std::string& msg) {
        if (msg.find("\"mute\"") != std::string::npos) {
            const bool muted = (msg.find("true") != std::string::npos);
            if (cbs.on_mute_changed) cbs.on_mute_changed(muted);
        } else if (msg.find("\"tv_audio\"") != std::string::npos) {
            const bool enabled = (msg.find("true") != std::string::npos);
            if (cbs.on_tv_audio_changed) cbs.on_tv_audio_changed(enabled);
        } else if (msg.find("\"ping\"") != std::string::npos) {
            std::lock_guard<std::mutex> lk(call_mu);
            if (active_call) {
                const std::string pong = "{\"type\":\"pong\"}";
                auto frame = encode_ws_server_frame(
                    WsOpcode::Text, reinterpret_cast<const uint8_t*>(pong.data()), pong.size());
                std::lock_guard<std::mutex> qlk(active_call->tx_mu);
                if (active_call->tx_ctrl.size() < 128) active_call->tx_ctrl.push_back(std::move(frame));
            }
        }
    }

    void run_ws_call_session(ConnStream& st, const std::string& peer_ip, std::vector<uint8_t> initial_rx) {
        auto slot = std::make_shared<ActiveCallSlot>();
        slot->peer_ip = peer_ip;

        {
            std::lock_guard<std::mutex> lk(call_mu);
            if (active_call) {
                active_call->stop.store(true);
            }
            active_call = slot;
        }

        std::printf("[PS5Buddy][WebCall] Phone call CONNECTED from %s\n", peer_ip.c_str());
        std::fflush(stdout);
        if (cbs.on_call_state) {
            cbs.on_call_state(true, peer_ip);
        }

        std::vector<uint8_t> rx_buf = std::move(initial_rx);
        uint8_t tmp[8192];

        while (running.load() && !slot->stop.load()) {
            // 1. Flush any queued outbound control/transcript & Haru-4B audio frames (single-threaded TLS!)
            bool flushed_any = false;
            for (int batch = 0; batch < 12; ++batch) {
                std::vector<uint8_t> pkt;
                {
                    std::lock_guard<std::mutex> lk(slot->tx_mu);
                    if (!slot->tx_ctrl.empty()) {
                        pkt = std::move(slot->tx_ctrl.front());
                        slot->tx_ctrl.pop_front();
                    } else if (!slot->tx_audio.empty()) {
                        pkt = std::move(slot->tx_audio.front());
                        slot->tx_audio.pop_front();
                    }
                }
                if (pkt.empty()) break;
                flushed_any = true;
                if (!st.write_all(pkt.data(), pkt.size())) {
                    slot->stop.store(true);
                    break;
                }
            }
            if (slot->stop.load()) break;

            // 2. Poll & read incoming phone mic frames / WS control frames
            const int n = st.read_some(tmp, sizeof(tmp), flushed_any ? 0 : 8);
            if (n < 0) {
                break;
            }
            if (n > 0) {
                rx_buf.insert(rx_buf.end(), tmp, tmp + n);
            }

            // 3. Parse all complete RFC 6455 frames currently buffered
            while (!rx_buf.empty() && !slot->stop.load()) {
                WsFrame frame{};
                const int consumed = parse_ws_frame(rx_buf.data(), rx_buf.size(), frame);
                if (consumed < 0) {
                    slot->stop.store(true);
                    break;
                }
                if (consumed == 0) {
                    break;
                }
                rx_buf.erase(rx_buf.begin(), rx_buf.begin() + consumed);

                if (frame.opcode == WsOpcode::Binary) {
                    const size_t samples = frame.payload.size() / sizeof(int16_t);
                    if (samples > 0 && cbs.on_phone_audio) {
                        cbs.on_phone_audio(reinterpret_cast<const int16_t*>(frame.payload.data()), samples);
                    }
                } else if (frame.opcode == WsOpcode::Text) {
                    std::string txt(frame.payload.begin(), frame.payload.end());
                    handle_ws_text_command(txt);
                } else if (frame.opcode == WsOpcode::Ping) {
                    auto pong = encode_ws_server_frame(WsOpcode::Pong, frame.payload.data(), frame.payload.size());
                    if (!st.write_all(pong.data(), pong.size())) {
                        slot->stop.store(true);
                        break;
                    }
                } else if (frame.opcode == WsOpcode::Close) {
                    auto cls = encode_ws_server_frame(WsOpcode::Close, nullptr, 0);
                    (void)st.write_all(cls.data(), cls.size());
                    slot->stop.store(true);
                    break;
                }
            }
        }

        bool still_owner = false;
        {
            std::lock_guard<std::mutex> lk(call_mu);
            if (active_call == slot) {
                active_call.reset();
                still_owner = true;
            }
        }
        std::printf("[PS5Buddy][WebCall] Phone call ENDED (%s)\n", peer_ip.c_str());
        std::fflush(stdout);
        if (still_owner && cbs.on_call_state) {
            cbs.on_call_state(false, peer_ip);
        }
    }

    void handle_client(NativeSock client, const std::string& peer_ip, bool use_tls) {
        ConnStream st{};
        st.sock = client;

        if (use_tls) {
            if (!openssl.ready()) {
                st.close_clean();
                return;
            }
            void* ssl = openssl.SSL_new(openssl.ctx);
            if (!ssl) {
                st.close_clean();
                return;
            }
            openssl.SSL_set_fd(ssl, static_cast<int>(client));
            if (openssl.SSL_accept(ssl) != 1) {
                openssl.SSL_free(ssl);
                st.close_clean();
                return;
            }
            st.tls = &openssl;
            st.ssl = ssl;
        }

        // Read HTTP request header (up to 16 KB, max ~4 seconds total)
        std::string req;
        req.reserve(2048);
        uint8_t chunk[2048];
        size_t hdr_end = std::string::npos;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        while (running.load() && hdr_end == std::string::npos && req.size() < 16384) {
            if (std::chrono::steady_clock::now() >= deadline) break;
            const int n = st.read_some(chunk, sizeof(chunk), 150);
            if (n < 0) break;
            if (n == 0) continue;
            req.append(reinterpret_cast<const char*>(chunk), static_cast<size_t>(n));
            hdr_end = req.find("\r\n\r\n");
        }

        if (hdr_end == std::string::npos) {
            st.close_clean();
            return;
        }

        const std::string header_block = req.substr(0, hdr_end);
        std::vector<uint8_t> leftover;
        if (hdr_end + 4 < req.size()) {
            leftover.assign(req.begin() + static_cast<std::ptrdiff_t>(hdr_end + 4), req.end());
        }

        // Parse request line ("GET /path HTTP/1.1")
        const size_t first_crlf = header_block.find("\r\n");
        const std::string req_line =
            (first_crlf == std::string::npos) ? header_block : header_block.substr(0, first_crlf);

        std::istringstream rl(req_line);
        std::string method, raw_target;
        rl >> method >> raw_target;
        std::string path = raw_target;
        const size_t qpos = path.find('?');
        if (qpos != std::string::npos) path.resize(qpos);

        // Extract Upgrade / Sec-WebSocket-Key headers
        std::string ws_key;
        bool has_ws_upgrade = false;
        size_t line_start = (first_crlf == std::string::npos) ? header_block.size() : (first_crlf + 2);
        while (line_start < header_block.size()) {
            const size_t line_end = header_block.find("\r\n", line_start);
            const std::string line = (line_end == std::string::npos)
                                         ? header_block.substr(line_start)
                                         : header_block.substr(line_start, line_end - line_start);
            const size_t colon = line.find(':');
            if (colon != std::string::npos) {
                const std::string k = to_lower_copy(trim_copy(line.substr(0, colon)));
                const std::string v = trim_copy(line.substr(colon + 1));
                if (k == "sec-websocket-key") ws_key = v;
                else if (k == "upgrade" && to_lower_copy(v).find("websocket") != std::string::npos) {
                    has_ws_upgrade = true;
                }
            }
            if (line_end == std::string::npos) break;
            line_start = line_end + 2;
        }

        if (method == "GET" && path == "/ws/call" && has_ws_upgrade && !ws_key.empty()) {
            const std::string accept_key = compute_ws_accept_key(ws_key);
            std::ostringstream resp;
            resp << "HTTP/1.1 101 Switching Protocols\r\n"
                 << "Upgrade: websocket\r\n"
                 << "Connection: Upgrade\r\n"
                 << "Sec-WebSocket-Accept: " << accept_key << "\r\n\r\n";
            const std::string resp_str = resp.str();
            if (st.write_all(reinterpret_cast<const uint8_t*>(resp_str.data()), resp_str.size())) {
                run_ws_call_session(st, peer_ip, std::move(leftover));
            }
        } else if (method == "GET" && (path == "/setup" || path == "/start" || path == "/qr")) {
            send_http_response(st, 200, "OK", "text/html; charset=utf-8", setup_html_page);
        } else if (method == "GET" && (path == "/call" || path == "/phone")) {
            send_http_response(st, 200, "OK", "text/html; charset=utf-8", html_page);
        } else if (method == "GET" && (path == "/" || path == "/index.html")) {
            // Plain HTTP when HTTPS is active -> friendly Beginner Setup Wizard + QR (no SSL warning!).
            // HTTPS (or HTTP-only mode) -> direct Phone Call dialer!
            const std::string& page = (!use_tls && https_active.load()) ? setup_html_page : html_page;
            send_http_response(st, 200, "OK", "text/html; charset=utf-8", page);
        } else if (method == "GET" && (path == "/ca.cer" || path == "/cert" || path == "/ca.crt")) {
            if (!ca_cert_bytes.empty()) {
                std::ostringstream oss;
                oss << "HTTP/1.1 200 OK\r\n"
                    << "Content-Type: application/x-x509-ca-cert\r\n"
                    << "Content-Disposition: attachment; filename=\"PS5Buddy-CA.cer\"\r\n"
                    << "Content-Length: " << ca_cert_bytes.size() << "\r\n"
                    << "Cache-Control: no-store\r\n"
                    << "Connection: close\r\n\r\n";
                const std::string hdr = oss.str();
                (void)st.write_all(reinterpret_cast<const uint8_t*>(hdr.data()), hdr.size());
                (void)st.write_all(reinterpret_cast<const uint8_t*>(ca_cert_bytes.data()), ca_cert_bytes.size());
            } else {
                send_http_response(st, 404, "Not Found", "text/plain; charset=utf-8", "CA certificate not found");
            }
        } else if (method == "GET" && path == "/api/status") {
            send_http_response(st, 200, "OK", "application/json; charset=utf-8", build_status_json(), true);
        } else if (method == "GET" && path == "/favicon.ico") {
            send_http_response(st, 204, "No Content", "image/x-icon", "");
        } else {
            send_http_response(st, 404, "Not Found", "text/plain; charset=utf-8", "Not Found");
        }

        st.close_clean();
    }
};

WebCallServer::WebCallServer() : impl_(std::make_unique<Impl>()) {}
WebCallServer::~WebCallServer() { stop(); }

std::string WebCallServer::json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char esc[8];
                    std::snprintf(esc, sizeof(esc), "\\u%04x", static_cast<unsigned>(c));
                    out += esc;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool WebCallServer::start(const WebCallConfig& cfg, WebCallCallbacks cbs) {
    stop();
    ensure_winsock();

    impl_->cfg = cfg;
    impl_->cbs = std::move(cbs);
    impl_->lan_ip = detect_lan_ipv4();
    impl_->https_active.store(false);

    bool any_bound = false;

    if (cfg.https_port > 0) {
        std::string tls_err;
        if (impl_->openssl.load(cfg.cert_path, cfg.key_path, tls_err)) {
            impl_->https_listen = Impl::bind_listen_socket(cfg.https_port);
            if (impl_->https_listen != kInvalidSock) {
                impl_->https_active.store(true);
                any_bound = true;
            } else {
                std::printf("[PS5Buddy][WebCall] WARN: Could not bind HTTPS port %u\n",
                            static_cast<unsigned>(cfg.https_port));
                impl_->openssl.unload();
            }
        } else {
            std::printf("[PS5Buddy][WebCall] INFO: Native HTTPS unavailable (%s) — HTTP still active\n",
                        tls_err.c_str());
        }
    }

    if (cfg.http_port > 0) {
        impl_->http_listen = Impl::bind_listen_socket(cfg.http_port);
        if (impl_->http_listen != kInvalidSock) {
            any_bound = true;
        } else {
            std::printf("[PS5Buddy][WebCall] WARN: Could not bind HTTP port %u\n",
                        static_cast<unsigned>(cfg.http_port));
        }
    }

    if (!any_bound) {
        impl_->openssl.unload();
        return false;
    }

    const uint16_t advertised_tls_port = impl_->https_active.load() ? cfg.https_port : 0;
    impl_->html_page = web_ui::build_web_call_html(cfg.bot_name, advertised_tls_port);

    const std::string setup_url_str =
        (cfg.http_port > 0)
            ? ("http://" + impl_->lan_ip + ":" + std::to_string(cfg.http_port) + "/")
            : ("https://" + impl_->lan_ip + ":" + std::to_string(cfg.https_port) + "/setup");
    const std::string call_url_str =
        (advertised_tls_port > 0)
            ? ("https://" + impl_->lan_ip + ":" + std::to_string(advertised_tls_port) + "/")
            : ("http://" + impl_->lan_ip + ":" + std::to_string(cfg.http_port) + "/call");
    const QrCode qr_setup = encode_qr_code(setup_url_str);
    const QrCode qr_call = encode_qr_code(call_url_str);
    impl_->setup_html_page = web_ui::build_web_setup_html(
        cfg.bot_name, impl_->lan_ip, advertised_tls_port, setup_url_str,
        qr_setup.to_svg(4), qr_call.to_svg(4));

    // Load DER Root CA cert (ca.cer) for 1-tap iPhone/Android profile install via GET /ca.cer
    impl_->ca_cert_bytes.clear();
    for (const auto& cand : {std::string("ca.cer"), cfg.cert_path}) {
        const std::string resolved = resolve_asset_path(cand);
        std::ifstream f(resolved, std::ios::binary);
        if (f.good()) {
            impl_->ca_cert_bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
            if (!impl_->ca_cert_bytes.empty()) break;
        }
    }

    impl_->running.store(true);
    if (impl_->http_listen != kInvalidSock) {
        impl_->http_accept_thread = std::thread([this]() {
            impl_->accept_loop(impl_->http_listen, false);
        });
    }
    if (impl_->https_listen != kInvalidSock) {
        impl_->https_accept_thread = std::thread([this]() {
            impl_->accept_loop(impl_->https_listen, true);
        });
    }

    if (impl_->https_active.load()) {
        std::printf("[PS5Buddy][WebCall] Browser Phone Call HTTPS ready: https://%s:%u/\n",
                    impl_->lan_ip.c_str(), static_cast<unsigned>(cfg.https_port));
    }
    if (impl_->http_listen != kInvalidSock) {
        std::printf("[PS5Buddy][WebCall] Browser Phone Call HTTP  ready: http://%s:%u/\n",
                    impl_->lan_ip.c_str(), static_cast<unsigned>(cfg.http_port));
    }
    std::fflush(stdout);
    return true;
}

void WebCallServer::stop() {
    if (!impl_->running.exchange(false)) {
        return;
    }

    {
        std::lock_guard<std::mutex> lk(impl_->call_mu);
        if (impl_->active_call) {
            impl_->active_call->stop.store(true);
        }
    }

    if (impl_->http_listen != kInvalidSock) {
        shutdown_sock(impl_->http_listen);
        close_sock(impl_->http_listen);
        impl_->http_listen = kInvalidSock;
    }
    if (impl_->https_listen != kInvalidSock) {
        shutdown_sock(impl_->https_listen);
        close_sock(impl_->https_listen);
        impl_->https_listen = kInvalidSock;
    }

    if (impl_->http_accept_thread.joinable()) impl_->http_accept_thread.join();
    if (impl_->https_accept_thread.joinable()) impl_->https_accept_thread.join();

    // Unblock & join all active client connection workers cleanly
    std::vector<std::shared_ptr<WorkerRecord>> snap;
    {
        std::lock_guard<std::mutex> lk(impl_->workers_mu);
        snap.swap(impl_->workers);
    }
    for (auto& w : snap) {
        const NativeSock s = w->sock.load(std::memory_order_acquire);
        if (s != kInvalidSock) {
            shutdown_sock(s);
        }
    }
    for (auto& w : snap) {
        if (w->thr.joinable()) w->thr.join();
    }

    impl_->https_active.store(false);
    impl_->openssl.unload();
}

bool WebCallServer::is_running() const noexcept {
    return impl_->running.load();
}

bool WebCallServer::is_https_active() const noexcept {
    return impl_->https_active.load();
}

bool WebCallServer::is_call_active() const noexcept {
    std::lock_guard<std::mutex> lk(impl_->call_mu);
    return impl_->active_call && !impl_->active_call->stop.load();
}

std::string WebCallServer::active_peer_ip() const {
    std::lock_guard<std::mutex> lk(impl_->call_mu);
    if (impl_->active_call && !impl_->active_call->stop.load()) {
        return impl_->active_call->peer_ip;
    }
    return {};
}

std::string WebCallServer::advertised_url() const {
    if (impl_->https_active.load() && impl_->cfg.https_port > 0) {
        return "https://" + impl_->lan_ip + ":" + std::to_string(impl_->cfg.https_port);
    }
    if (impl_->cfg.http_port > 0) {
        return "http://" + impl_->lan_ip + ":" + std::to_string(impl_->cfg.http_port);
    }
    return {};
}

std::string WebCallServer::setup_url() const {
    if (impl_->cfg.http_port > 0) {
        return "http://" + impl_->lan_ip + ":" + std::to_string(impl_->cfg.http_port) + "/";
    }
    if (impl_->https_active.load() && impl_->cfg.https_port > 0) {
        return "https://" + impl_->lan_ip + ":" + std::to_string(impl_->cfg.https_port) + "/setup";
    }
    return {};
}

void WebCallServer::broadcast_audio(const int16_t* pcm24k_mono, size_t samples) {
    if (!pcm24k_mono || samples == 0 || !impl_->running.load()) return;

    std::shared_ptr<ActiveCallSlot> slot;
    {
        std::lock_guard<std::mutex> lk(impl_->call_mu);
        slot = impl_->active_call;
    }
    if (!slot || slot->stop.load()) return;

    auto frame = encode_ws_server_frame(
        WsOpcode::Binary,
        reinterpret_cast<const uint8_t*>(pcm24k_mono),
        samples * sizeof(int16_t));

    std::lock_guard<std::mutex> qlk(slot->tx_mu);
    while (slot->tx_audio.size() >= 16) {
        slot->tx_audio.pop_front(); // Drop stale frame so latency never drifts
    }
    slot->tx_audio.push_back(std::move(frame));
}

void WebCallServer::broadcast_transcript(const std::string& speaker, const std::string& text) {
    if (text.empty() || !impl_->running.load()) return;

    std::shared_ptr<ActiveCallSlot> slot;
    {
        std::lock_guard<std::mutex> lk(impl_->call_mu);
        slot = impl_->active_call;
    }
    if (!slot || slot->stop.load()) return;

    const std::string json = "{\"type\":\"transcript\",\"speaker\":\"" +
                             json_escape(speaker) + "\",\"text\":\"" +
                             json_escape(text) + "\"}";
    auto frame = encode_ws_server_frame(
        WsOpcode::Text,
        reinterpret_cast<const uint8_t*>(json.data()),
        json.size());

    std::lock_guard<std::mutex> qlk(slot->tx_mu);
    if (slot->tx_ctrl.size() >= 128) {
        slot->tx_ctrl.pop_front();
    }
    slot->tx_ctrl.push_back(std::move(frame));
}

void WebCallServer::update_metrics(const WebCallMetrics& metrics) {
    bool push_ws = false;
    {
        std::lock_guard<std::mutex> lk(impl_->metrics_mu);
        impl_->last_metrics = metrics;
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - impl_->last_metrics_push).count() >= 500) {
            impl_->last_metrics_push = now;
            push_ws = true;
        }
    }
    if (!push_ws || !impl_->running.load()) return;

    std::shared_ptr<ActiveCallSlot> slot;
    {
        std::lock_guard<std::mutex> lk(impl_->call_mu);
        slot = impl_->active_call;
    }
    if (!slot || slot->stop.load()) return;

    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"metrics\",\"state\":\"%s\",\"avg_ms\":%.1f,"
                  "\"mic_rms\":%.3f,\"ai_rms\":%.3f,\"ai_speaking\":%s,\"muted\":%s}",
                  state_to_str(metrics.state),
                  metrics.avg_ms_per_frame,
                  metrics.mic_rms,
                  metrics.ai_rms,
                  metrics.ai_speaking ? "true" : "false",
                  metrics.muted ? "true" : "false");
    auto frame = encode_ws_server_frame(
        WsOpcode::Text,
        reinterpret_cast<const uint8_t*>(buf),
        std::strlen(buf));

    std::lock_guard<std::mutex> qlk(slot->tx_mu);
    if (slot->tx_ctrl.size() < 128) {
        slot->tx_ctrl.push_back(std::move(frame));
    }
}

} // namespace ps5buddy
