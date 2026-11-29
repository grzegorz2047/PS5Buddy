#include "ps5buddy/web_call_server.hpp"
#include "ps5buddy/i18n.hpp"
#include "ps5buddy/model_manager.hpp"
#include "ps5buddy/qr_code.hpp"
#include "ps5buddy/ws_client.hpp"
#include "web_call_ui.hpp"
#include "web_i18n.hpp"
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

    // Generates (or refreshes when LAN IP changes) an Apple-iOS-compliant ECDSA P-256 Local CA
    // (ps5buddy-ca.crt + DER ca.cer) and leaf server.crt/server.key directly via libcrypto-3-x64.dll!
    bool ensure_lan_certs(const std::string& lan_ip, const std::string& cert_out, const std::string& key_out) {
        if (!crypto_lib) return false;
        std::string dir;
        const size_t sl = cert_out.find_last_of("\\/");
        if (sl != std::string::npos) dir = cert_out.substr(0, sl + 1);
        else dir = get_exe_dir();

        const std::string ca_crt_p = dir + "ps5buddy-ca.crt";
        const std::string ca_key_p = dir + "ps5buddy-ca.key";
        const std::string ca_der_p = dir + "ca.cer";
        const std::string ip_tag_p = dir + "cert_ip.txt";

        // Skip minting if cert/key/ca.cer exist and match the current LAN IP (or if user provided static certs & no ip_tag yet)
        if (file_exists(cert_out) && file_exists(key_out) && file_exists(ca_der_p)) {
            std::ifstream ipf(ip_tag_p);
            std::string saved_ip;
            if (ipf.good()) std::getline(ipf, saved_ip);
            saved_ip = trim_copy(saved_ip);
            if (saved_ip.empty() || saved_ip == lan_ip) {
                return true;
            }
            std::printf("[PS5Buddy][TLS] Console LAN IP changed (%s -> %s); regenerating leaf cert...\n",
                        saved_ip.c_str(), lan_ip.c_str());
        } else {
            std::printf("[PS5Buddy][TLS] Auto-generating Apple-iOS CA + LAN cert for %s ...\n", lan_ip.c_str());
        }

#if defined(_WIN32)
        auto csym = [&](const char* name) -> void* {
            return crypto_lib ? reinterpret_cast<void*>(GetProcAddress(crypto_lib, name)) : nullptr;
        };
#else
        auto csym = [&](const char* name) -> void* {
            return crypto_lib ? dlsym(crypto_lib, name) : nullptr;
        };
#endif
        using FnQKeygen     = void* (*)(void*, const char*, const char*, ...);
        using FnPkeyFree    = void (*)(void*);
        using FnSha256      = const void* (*)();
        using FnX509New     = void* (*)();
        using FnX509Free    = void (*)(void*);
        using FnX509SetVer  = int (*)(void*, long);
        using FnX509GetSer  = void* (*)(void*);
        using FnAsnSetInt64 = int (*)(void*, int64_t);
        using FnGmtimeAdj   = void* (*)(void*, long);
        using FnGetNotBef   = void* (*)(const void*);
        using FnGetNotAft   = void* (*)(const void*);
        using FnGetSubj     = void* (*)(const void*);
        using FnNameAddTxt  = int (*)(void*, const char*, int, const unsigned char*, int, int, int);
        using FnSetIssuer   = int (*)(void*, void*);
        using FnSetPubkey   = int (*)(void*, void*);
        using FnSign        = int (*)(void*, void*, const void*);
        using FnObjTxt2Nid  = int (*)(const char*);
        using FnV3SetCtx    = void (*)(void*, void*, void*, void*, void*, int);
        using FnV3ExtConf   = void* (*)(void*, void*, int, const char*);
        using FnAddExt      = int (*)(void*, void*, int);
        using FnExtFree     = void (*)(void*);
        using FnBioNewFile  = void* (*)(const char*, const char*);
        using FnBioFree     = int (*)(void*);
        using FnPemWrX509   = int (*)(void*, void*);
        using FnPemWrKey    = int (*)(void*, void*, const void*, unsigned char*, int, void*, void*);
        using FnPemRdX509   = void* (*)(void*, void**, void*, void*);
        using FnPemRdKey    = void* (*)(void*, void**, void*, void*);
        using FnI2dX509Bio  = int (*)(void*, void*);

        auto p_QKeygen     = reinterpret_cast<FnQKeygen>(csym("EVP_PKEY_Q_keygen"));
        auto p_PkeyFree    = reinterpret_cast<FnPkeyFree>(csym("EVP_PKEY_free"));
        auto p_Sha256      = reinterpret_cast<FnSha256>(csym("EVP_sha256"));
        auto p_X509New     = reinterpret_cast<FnX509New>(csym("X509_new"));
        auto p_X509Free    = reinterpret_cast<FnX509Free>(csym("X509_free"));
        auto p_X509SetVer  = reinterpret_cast<FnX509SetVer>(csym("X509_set_version"));
        auto p_X509GetSer  = reinterpret_cast<FnX509GetSer>(csym("X509_get_serialNumber"));
        auto p_AsnSetInt64 = reinterpret_cast<FnAsnSetInt64>(csym("ASN1_INTEGER_set_int64"));
        auto p_GmtimeAdj   = reinterpret_cast<FnGmtimeAdj>(csym("X509_gmtime_adj"));
        auto p_GetNotBef   = reinterpret_cast<FnGetNotBef>(csym("X509_getm_notBefore"));
        auto p_GetNotAft   = reinterpret_cast<FnGetNotAft>(csym("X509_getm_notAfter"));
        auto p_GetSubj     = reinterpret_cast<FnGetSubj>(csym("X509_get_subject_name"));
        auto p_NameAddTxt  = reinterpret_cast<FnNameAddTxt>(csym("X509_NAME_add_entry_by_txt"));
        auto p_SetIssuer   = reinterpret_cast<FnSetIssuer>(csym("X509_set_issuer_name"));
        auto p_SetPubkey   = reinterpret_cast<FnSetPubkey>(csym("X509_set_pubkey"));
        auto p_Sign        = reinterpret_cast<FnSign>(csym("X509_sign"));
        auto p_ObjTxt2Nid  = reinterpret_cast<FnObjTxt2Nid>(csym("OBJ_txt2nid"));
        auto p_V3SetCtx    = reinterpret_cast<FnV3SetCtx>(csym("X509V3_set_ctx"));
        auto p_V3ExtConf   = reinterpret_cast<FnV3ExtConf>(csym("X509V3_EXT_conf_nid"));
        auto p_AddExt      = reinterpret_cast<FnAddExt>(csym("X509_add_ext"));
        auto p_ExtFree     = reinterpret_cast<FnExtFree>(csym("X509_EXTENSION_free"));
        auto p_BioNewFile  = reinterpret_cast<FnBioNewFile>(csym("BIO_new_file"));
        auto p_BioFree     = reinterpret_cast<FnBioFree>(csym("BIO_free"));
        auto p_PemWrX509   = reinterpret_cast<FnPemWrX509>(csym("PEM_write_bio_X509"));
        auto p_PemWrKey    = reinterpret_cast<FnPemWrKey>(csym("PEM_write_bio_PrivateKey"));
        auto p_PemRdX509   = reinterpret_cast<FnPemRdX509>(csym("PEM_read_bio_X509"));
        auto p_PemRdKey    = reinterpret_cast<FnPemRdKey>(csym("PEM_read_bio_PrivateKey"));
        auto p_I2dX509Bio  = reinterpret_cast<FnI2dX509Bio>(csym("i2d_X509_bio"));

        if (!p_QKeygen || !p_PkeyFree || !p_Sha256 || !p_X509New || !p_X509Free || !p_X509SetVer ||
            !p_X509GetSer || !p_AsnSetInt64 || !p_GmtimeAdj || !p_GetNotBef || !p_GetNotAft ||
            !p_GetSubj || !p_NameAddTxt || !p_SetIssuer || !p_SetPubkey || !p_Sign || !p_ObjTxt2Nid ||
            !p_V3SetCtx || !p_V3ExtConf || !p_AddExt || !p_ExtFree || !p_BioNewFile || !p_BioFree ||
            !p_PemWrX509 || !p_PemWrKey || !p_PemRdX509 || !p_PemRdKey || !p_I2dX509Bio) {
            return false;
        }

        auto add_ext = [&](void* issuer_cert, void* subj_cert, const char* name, const char* val) -> bool {
            const int nid = p_ObjTxt2Nid(name);
            if (nid <= 0) return false;
            uint64_t v3ctx[24] = {};
            p_V3SetCtx(v3ctx, issuer_cert, subj_cert, nullptr, nullptr, 0);
            void* ext = p_V3ExtConf(nullptr, v3ctx, nid, val);
            if (!ext) return false;
            const int ok = p_AddExt(subj_cert, ext, -1);
            p_ExtFree(ext);
            return ok == 1;
        };

        const int64_t serial_seed = static_cast<int64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());

        // 1. Load existing Local CA (preserves iPhone trust across DHCP IP changes!) or mint a new 10-year Root CA
        void* ca_key = nullptr;
        void* ca_x509 = nullptr;
        if (file_exists(ca_crt_p) && file_exists(ca_key_p)) {
            if (void* b = p_BioNewFile(ca_crt_p.c_str(), "rb")) { ca_x509 = p_PemRdX509(b, nullptr, nullptr, nullptr); p_BioFree(b); }
            if (void* b = p_BioNewFile(ca_key_p.c_str(), "rb")) { ca_key = p_PemRdKey(b, nullptr, nullptr, nullptr); p_BioFree(b); }
        }
        if (!ca_key || !ca_x509) {
            if (ca_x509) { p_X509Free(ca_x509); ca_x509 = nullptr; }
            if (ca_key)  { p_PkeyFree(ca_key);  ca_key = nullptr; }
            ca_key = p_QKeygen(nullptr, nullptr, "EC", "P-256");
            ca_x509 = p_X509New();
            if (!ca_key || !ca_x509) {
                if (ca_x509) p_X509Free(ca_x509);
                if (ca_key)  p_PkeyFree(ca_key);
                return false;
            }
            p_X509SetVer(ca_x509, 2); // X.509 v3
            p_AsnSetInt64(p_X509GetSer(ca_x509), serial_seed > 1 ? serial_seed : 1001);
            p_GmtimeAdj(p_GetNotBef(ca_x509), -86400L);
            p_GmtimeAdj(p_GetNotAft(ca_x509), 3650L * 86400L);
            void* subj = p_GetSubj(ca_x509);
            const unsigned char cn[] = "PS5Buddy Local CA";
            p_NameAddTxt(subj, "CN", 0x1001 /* MBSTRING_ASC */, cn, -1, -1, 0);
            p_SetIssuer(ca_x509, subj);
            p_SetPubkey(ca_x509, ca_key);
            add_ext(ca_x509, ca_x509, "basicConstraints", "critical,CA:TRUE");
            add_ext(ca_x509, ca_x509, "keyUsage", "critical,digitalSignature,cRLSign,keyCertSign");
            add_ext(ca_x509, ca_x509, "subjectKeyIdentifier", "hash");
            if (p_Sign(ca_x509, ca_key, p_Sha256()) <= 0) {
                p_X509Free(ca_x509); p_PkeyFree(ca_key); return false;
            }
            if (void* b = p_BioNewFile(ca_crt_p.c_str(), "wb")) { p_PemWrX509(b, ca_x509); p_BioFree(b); }
            if (void* b = p_BioNewFile(ca_key_p.c_str(), "wb")) { p_PemWrKey(b, ca_key, nullptr, nullptr, 0, nullptr, nullptr); p_BioFree(b); }
        }
        // Always ensure DER ca.cer exists for 1-tap iPhone Safari download
        if (!file_exists(ca_der_p)) {
            if (void* b = p_BioNewFile(ca_der_p.c_str(), "wb")) { p_I2dX509Bio(b, ca_x509); p_BioFree(b); }
        }

        // 2. Mint 365-day Apple-iOS-compliant leaf cert signed by Local CA for `lan_ip`
        void* srv_key = p_QKeygen(nullptr, nullptr, "EC", "P-256");
        void* srv_x509 = p_X509New();
        bool ok = false;
        if (srv_key && srv_x509) {
            p_X509SetVer(srv_x509, 2);
            p_AsnSetInt64(p_X509GetSer(srv_x509), (serial_seed > 1 ? serial_seed : 1001) + 7);
            p_GmtimeAdj(p_GetNotBef(srv_x509), -86400L);
            p_GmtimeAdj(p_GetNotAft(srv_x509), 365L * 86400L);
            void* subj = p_GetSubj(srv_x509);
            const std::string cn_s = "PS5Buddy (" + lan_ip + ")";
            p_NameAddTxt(subj, "CN", 0x1001, reinterpret_cast<const unsigned char*>(cn_s.c_str()), -1, -1, 0);
            p_SetIssuer(srv_x509, p_GetSubj(ca_x509));
            p_SetPubkey(srv_x509, srv_key);
            const std::string san = "IP:" + lan_ip + ",IP:127.0.0.1,DNS:localhost,DNS:ps5buddy.local";
            add_ext(ca_x509, srv_x509, "basicConstraints", "critical,CA:FALSE");
            add_ext(ca_x509, srv_x509, "keyUsage", "critical,digitalSignature");
            add_ext(ca_x509, srv_x509, "extendedKeyUsage", "serverAuth");
            add_ext(ca_x509, srv_x509, "subjectAltName", san.c_str());
            if (p_Sign(srv_x509, ca_key, p_Sha256()) > 0) {
                bool w1 = false, w2 = false;
                if (void* b = p_BioNewFile(cert_out.c_str(), "wb")) { w1 = (p_PemWrX509(b, srv_x509) == 1); p_BioFree(b); }
                if (void* b = p_BioNewFile(key_out.c_str(), "wb"))  { w2 = (p_PemWrKey(b, srv_key, nullptr, nullptr, 0, nullptr, nullptr) == 1); p_BioFree(b); }
                ok = w1 && w2;
            }
        }
        if (srv_x509) p_X509Free(srv_x509);
        if (srv_key)  p_PkeyFree(srv_key);
        p_X509Free(ca_x509);
        p_PkeyFree(ca_key);

        if (ok) {
            std::ofstream ipf(ip_tag_p, std::ios::trunc);
            if (ipf.good()) ipf << lan_ip << "\n";
            std::printf("[PS5Buddy][TLS] Ready: generated Local CA + leaf cert for IP %s\n", lan_ip.c_str());
            std::fflush(stdout);
        }
        return ok;
    }

    bool load(const std::string& cert_path, const std::string& key_path,
              const std::string& lan_ip, std::string& err_out) {
        unload();

#if defined(_WIN32)
        const std::string exe_dir = get_exe_dir();
        // Preload libcrypto next to ps5buddy.exe first so Wine/Windows always resolves libssl's dependency cleanly
        const std::vector<std::string> crypto_candidates = {
            exe_dir + "libcrypto-3-x64.dll",
            exe_dir + "libcrypto-4-x64.dll",
            exe_dir + "libcrypto-3.dll",
            exe_dir + "libcrypto-4.dll",
            "libcrypto-3-x64.dll",
            "libcrypto-4-x64.dll",
            "libcrypto-3.dll",
            "libcrypto-4.dll",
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
            exe_dir + "libssl-4-x64.dll",
            exe_dir + "libssl-3.dll",
            exe_dir + "libssl-4.dll",
            "libssl-3-x64.dll",
            "libssl-4-x64.dll",
            "libssl-3.dll",
            "libssl-4.dll",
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
        for (const char* c : {"libcrypto.so.3", "libcrypto.so", "libcrypto.dylib"}) {
            void* hc = dlopen(c, RTLD_NOW | RTLD_LOCAL);
            if (hc) { crypto_lib = hc; break; }
        }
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
            unload();
            return false;
        }

        std::string cert = resolve_asset_path(cert_path);
        std::string key  = resolve_asset_path(key_path);
        if (!file_exists(cert) || !file_exists(key)) {
            const std::string base_dir = get_exe_dir();
            if (!base_dir.empty() && cert_path.find_first_of("\\/") == std::string::npos) {
                cert = base_dir + cert_path;
                key  = base_dir + key_path;
            }
        }
        (void)ensure_lan_certs(lan_ip, cert, key);
        if (!file_exists(cert) || !file_exists(key)) {
            err_out = "missing cert/key (" + cert + ", " + key + ")";
            unload();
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
    std::string i18n_js;
    std::string ui_lang;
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
                      "\"https\":%s,\"http_port\":%u,\"https_port\":%u,\"console_lang\":\"%s\"}",
                      state_to_str(m.state),
                      call_on ? "true" : "false",
                      WebCallServer::json_escape(peer).c_str(),
                      m.avg_ms_per_frame,
                      static_cast<unsigned long long>(m.frames_sent),
                      static_cast<unsigned long long>(m.frames_received),
                      https_active.load() ? "true" : "false",
                      static_cast<unsigned>(cfg.http_port),
                      static_cast<unsigned>(https_active.load() ? cfg.https_port : 0),
                      WebCallServer::json_escape(ui_lang).c_str());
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
        } else if (msg.find("\"reset_session\"") != std::string::npos) {
            if (cbs.on_reset_session) cbs.on_reset_session();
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

        // Extract Upgrade / Sec-WebSocket-Key / Content-Length headers
        std::string ws_key;
        bool has_ws_upgrade = false;
        size_t content_length = 0;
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
                } else if (k == "content-length") {
                    content_length = static_cast<size_t>(std::strtoull(v.c_str(), nullptr, 10));
                }
            }
            if (line_end == std::string::npos) break;
            line_start = line_end + 2;
        }

        auto read_post_body_max = [&](size_t max_bytes, int timeout_sec) -> std::string {
            std::string body(leftover.begin(), leftover.end());
            const size_t cap = std::min<size_t>(content_length, max_bytes);
            if (cap > body.capacity()) body.reserve(cap);
            std::vector<uint8_t> big_buf(cap > 65536 ? 16384 : 2048);
            const auto b_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout_sec);
            while (running.load() && body.size() < cap && std::chrono::steady_clock::now() < b_deadline) {
                const size_t want = std::min<size_t>(big_buf.size(), cap - body.size());
                const int n = st.read_some(big_buf.data(), want, 200);
                if (n < 0) break;
                if (n > 0) body.append(reinterpret_cast<const char*>(big_buf.data()), static_cast<size_t>(n));
            }
            return body;
        };
        auto read_post_body = [&]() -> std::string {
            return read_post_body_max(65536, 3);
        };

        auto json_val_pos = [](const std::string& body, const char* key) -> size_t {
            const std::string needle = std::string("\"") + key + "\"";
            size_t pos = 0;
            while ((pos = body.find(needle, pos)) != std::string::npos) {
                size_t q = pos + needle.size();
                while (q < body.size() && (body[q] == ' ' || body[q] == '\t' || body[q] == '\r' || body[q] == '\n')) ++q;
                if (q < body.size() && body[q] == ':') {
                    ++q;
                    while (q < body.size() && (body[q] == ' ' || body[q] == '\t' || body[q] == '\r' || body[q] == '\n')) ++q;
                    return q;
                }
                pos += needle.size();
            }
            return std::string::npos;
        };

        auto json_get_str_opt = [&](const std::string& body, const char* key, std::string& out) -> bool {
            size_t p = json_val_pos(body, key);
            if (p == std::string::npos || p >= body.size() || body[p] != '"') return false;
            ++p;
            out.clear();
            while (p < body.size() && body[p] != '"') {
                if (body[p] == '\\' && p + 1 < body.size()) {
                    ++p;
                    if (body[p] == 'n') out.push_back('\n');
                    else if (body[p] == 'r') out.push_back('\r');
                    else if (body[p] == 't') out.push_back('\t');
                    else out.push_back(body[p]);
                } else {
                    out.push_back(body[p]);
                }
                ++p;
            }
            return true;
        };

        auto json_get_str = [&](const std::string& body, const char* key) -> std::string {
            std::string v;
            (void)json_get_str_opt(body, key, v);
            return v;
        };

        auto json_get_num = [&](const std::string& body, const char* key, double& out) -> bool {
            const size_t p = json_val_pos(body, key);
            if (p == std::string::npos || p >= body.size()) return false;
            const char c = body[p];
            if (c != '-' && c != '+' && (c < '0' || c > '9')) return false;
            char* endp = nullptr;
            const double val = std::strtod(body.c_str() + p, &endp);
            if (endp == body.c_str() + p) return false;
            out = val;
            return true;
        };

        auto json_get_bool = [&](const std::string& body, const char* key, bool& out) -> bool {
            const size_t p = json_val_pos(body, key);
            if (p == std::string::npos || p >= body.size()) return false;
            if (body.compare(p, 4, "true") == 0) { out = true; return true; }
            if (body.compare(p, 5, "false") == 0) { out = false; return true; }
            return false;
        };

        if (method == "OPTIONS") {
            std::ostringstream oss;
            oss << "HTTP/1.1 204 No Content\r\n"
                << "Access-Control-Allow-Origin: *\r\n"
                << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                << "Access-Control-Allow-Headers: Content-Type\r\n"
                << "Content-Length: 0\r\nConnection: close\r\n\r\n";
            const std::string r = oss.str();
            (void)st.write_all(reinterpret_cast<const uint8_t*>(r.data()), r.size());
        } else if (method == "GET" && path == "/ws/call" && has_ws_upgrade && !ws_key.empty()) {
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
        } else if (method == "GET" && path == "/i18n.js") {
            send_http_response(st, 200, "OK", "application/javascript; charset=utf-8", i18n_js, true);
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
        } else if (method == "GET" && path == "/api/models") {
            if (cfg.model_mgr) {
                send_http_response(st, 200, "OK", "application/json; charset=utf-8", cfg.model_mgr->status_json(), true);
            } else {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"error\":\"model manager disabled\"}", true);
            }
        } else if (method == "GET" && path == "/api/models/scan") {
            if (cfg.model_mgr) {
                send_http_response(st, 200, "OK", "application/json; charset=utf-8", cfg.model_mgr->scan_json(), true);
            } else {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"files\":[]}", true);
            }
        } else if (method == "POST" && path == "/api/models/download") {
            const std::string body = read_post_body();
            if (!cfg.model_mgr) {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"ok\":false,\"message\":\"model manager disabled\"}", true);
            } else {
                const std::string slot_s = to_lower_copy(json_get_str(body, "slot"));
                ModelSlot slot = ModelSlot::Haru;
                (void)ModelManager::parse_slot(slot_s, slot);
                const std::string url = json_get_str(body, "url");
                const std::string quant = json_get_str(body, "quant");
                std::string msg;
                const bool ok = !url.empty()
                    ? cfg.model_mgr->start_url_download(slot, url, msg)
                    : cfg.model_mgr->start_preset_download(slot, quant.empty() ? "q8_0" : quant, msg);
                const std::string j = std::string("{\"ok\":") + (ok ? "true" : "false") +
                                      ",\"message\":\"" + WebCallServer::json_escape(msg) + "\"}";
                send_http_response(st, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json; charset=utf-8", j, true);
            }
        } else if (method == "POST" && path == "/api/models/path") {
            const std::string body = read_post_body();
            if (!cfg.model_mgr) {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"ok\":false,\"message\":\"model manager disabled\"}", true);
            } else {
                const std::string slot_s = to_lower_copy(json_get_str(body, "slot"));
                ModelSlot slot = ModelSlot::Haru;
                (void)ModelManager::parse_slot(slot_s, slot);
                const std::string val = json_get_str(body, "path");
                std::string msg;
                const bool ok = cfg.model_mgr->set_path_or_url(slot, val, msg);
                const std::string j = std::string("{\"ok\":") + (ok ? "true" : "false") +
                                      ",\"message\":\"" + WebCallServer::json_escape(msg) + "\"}";
                send_http_response(st, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json; charset=utf-8", j, true);
            }
        } else if (method == "POST" && path == "/api/models/cancel") {
            const std::string body = read_post_body();
            if (cfg.model_mgr) {
                const std::string slot_s = to_lower_copy(json_get_str(body, "slot"));
                ModelSlot slot = ModelSlot::Haru;
                (void)ModelManager::parse_slot(slot_s, slot);
                cfg.model_mgr->cancel_download(slot);
            }
            send_http_response(st, 200, "OK", "application/json; charset=utf-8", "{\"ok\":true}", true);
        } else if (method == "POST" && path == "/api/models/language") {
            const std::string body = read_post_body();
            if (!cfg.model_mgr) {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"ok\":false,\"message\":\"model manager disabled\"}", true);
            } else {
                const std::string lang = json_get_str(body, "language");
                std::string msg;
                const bool ok = cfg.model_mgr->set_language(lang, msg);
                const std::string j = std::string("{\"ok\":") + (ok ? "true" : "false") +
                                      ",\"language\":\"" + WebCallServer::json_escape(cfg.model_mgr->language()) +
                                      "\",\"message\":\"" + WebCallServer::json_escape(msg) + "\"}";
                send_http_response(st, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json; charset=utf-8", j, true);
            }
        } else if (method == "GET" && path == "/api/tuning") {
            if (cfg.model_mgr) {
                send_http_response(st, 200, "OK", "application/json; charset=utf-8", cfg.model_mgr->tuning_json(), true);
            } else {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"error\":\"model manager disabled\"}", true);
            }
        } else if (method == "POST" && path == "/api/tuning") {
            const std::string body = read_post_body();
            if (!cfg.model_mgr) {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"ok\":false,\"message\":\"model manager disabled\"}", true);
            } else {
                std::string msg;
                bool ok = false;
                std::string preset;
                if (json_get_str_opt(body, "preset", preset) && !preset.empty()) {
                    ok = cfg.model_mgr->apply_tuning_preset(preset, msg);
                } else {
                    ModelTuningConfig next = cfg.model_mgr->tuning();
                    std::string sv;
                    double nv = 0.0;
                    bool bv = false;
                    if (json_get_str_opt(body, "engine_mode", sv)) next.engine_mode = sv;
                    if (json_get_str_opt(body, "tts_voice", sv)) next.tts_voice = sv;
                    if (json_get_num(body, "tts_speed", nv)) next.tts_speed = static_cast<float>(nv);
                    if (json_get_num(body, "llm_max_tokens", nv)) next.llm_max_tokens = static_cast<int>(nv);
                    if (json_get_num(body, "llm_ctx_size", nv)) next.llm_ctx_size = static_cast<int>(nv);
                    if (json_get_str_opt(body, "language", sv)) next.language = sv;
                    if (json_get_str_opt(body, "bot_name", sv)) next.bot_name = sv;
                    if (json_get_str_opt(body, "bot_gender", sv)) next.bot_gender = sv;
                    if (json_get_str_opt(body, "other_name", sv)) next.other_name = sv;
                    if (json_get_str_opt(body, "relationship", sv)) next.relationship = sv;
                    if (json_get_str_opt(body, "situation", sv)) next.situation = sv;
                    if (json_get_str_opt(body, "persona_prompt", sv)) next.persona_prompt = sv;
                    if (json_get_str_opt(body, "backchannel", sv)) next.backchannel = sv;
                    if (json_get_str_opt(body, "voice_path", sv)) next.voice_path = sv;
                    if (json_get_num(body, "temperature", nv)) next.temperature = nv;
                    if (json_get_num(body, "top_k", nv)) next.top_k = static_cast<int>(nv);
                    if (json_get_num(body, "top_p", nv)) next.top_p = nv;
                    if (json_get_num(body, "guidance_scale", nv)) next.guidance_scale = nv;
                    if (json_get_num(body, "eop_bias", nv)) next.eop_bias = nv;
                    if (json_get_num(body, "seed", nv)) next.seed = static_cast<int64_t>(nv);
                    if (json_get_num(body, "max_seconds", nv)) next.max_seconds = static_cast<int>(nv);
                    if (json_get_bool(body, "speak_first", bv)) next.speak_first = bv;
                    if (json_get_num(body, "idle_reset_seconds", nv)) next.idle_reset_seconds = static_cast<int>(nv);
                    if (json_get_bool(body, "gate_silence_when_idle", bv)) next.gate_silence_when_idle = bv;
                    if (json_get_num(body, "vad_energy_threshold", nv)) next.vad_energy_threshold = static_cast<float>(nv);
                    if (json_get_num(body, "vad_barge_in_multiplier", nv)) next.vad_barge_in_multiplier = static_cast<float>(nv);
                    if (json_get_num(body, "mic_agc_max_gain", nv)) next.mic_agc_max_gain = static_cast<float>(nv);
                    ok = cfg.model_mgr->set_tuning(next, msg);
                }
                const std::string j = std::string("{\"ok\":") + (ok ? "true" : "false") +
                                      ",\"message\":\"" + WebCallServer::json_escape(msg) +
                                      "\",\"tuning\":" + cfg.model_mgr->tuning_json() + "}";
                send_http_response(st, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json; charset=utf-8", j, true);
            }
        } else if (method == "POST" && (path == "/api/tuning/reset" || path == "/api/tuning/reset_session")) {
            if (cbs.on_reset_session) cbs.on_reset_session();
            const std::string rmsg = (ui_lang == "pl")
                ? "{\"ok\":true,\"message\":\"Zresetowano kontekst rozmowy Haru-4B.\"}"
                : "{\"ok\":true,\"message\":\"Conversation context reset.\"}";
            send_http_response(st, 200, "OK", "application/json; charset=utf-8", rmsg, true);
        } else if (method == "POST" && path == "/api/tuning/voice") {
            const std::string body = read_post_body_max(10u * 1024u * 1024u, 25);
            if (!cfg.model_mgr) {
                send_http_response(st, 503, "Service Unavailable", "application/json; charset=utf-8", "{\"ok\":false,\"message\":\"model manager disabled\"}", true);
            } else {
                std::string msg;
                bool ok = false;
                if (body.size() >= 44 && std::memcmp(body.data(), "RIFF", 4) == 0 &&
                    std::memcmp(body.data() + 8, "WAVE", 4) == 0) {
                    ok = cfg.model_mgr->save_voice_reference_wav(
                        reinterpret_cast<const uint8_t*>(body.data()), body.size(), msg);
                } else {
                    bool do_clear = false;
                    std::string vpath;
                    if (json_get_bool(body, "clear", do_clear) && do_clear) {
                        ok = cfg.model_mgr->clear_voice_reference(msg);
                    } else if (json_get_str_opt(body, "path", vpath)) {
                        ok = cfg.model_mgr->set_voice_path(vpath, msg);
                    } else {
                        msg = "Wyslij nagranie WAV lub sciezke pliku .wav / .voice.gguf.";
                    }
                }
                const std::string j = std::string("{\"ok\":") + (ok ? "true" : "false") +
                                      ",\"message\":\"" + WebCallServer::json_escape(msg) +
                                      "\",\"tuning\":" + cfg.model_mgr->tuning_json() + "}";
                send_http_response(st, ok ? 200 : 400, ok ? "OK" : "Bad Request", "application/json; charset=utf-8", j, true);
            }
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
        if (impl_->openssl.load(cfg.cert_path, cfg.key_path, impl_->lan_ip, tls_err)) {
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
    impl_->ui_lang = !cfg.ui_lang.empty()
        ? normalize_ui_lang(cfg.ui_lang)
        : (cfg.model_mgr ? cfg.model_mgr->console_language() : detect_console_language().code);
    impl_->i18n_js = web_ui::build_web_i18n_js();
    impl_->html_page = web_ui::build_web_call_html(cfg.bot_name, advertised_tls_port, impl_->ui_lang);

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
        qr_setup.to_svg(4), qr_call.to_svg(4), impl_->ui_lang);

    // Load DER Root CA cert (ca.cer) for 1-tap iPhone/Android profile install via GET /ca.cer
    impl_->ca_cert_bytes.clear();
    std::vector<std::string> ca_cands;
    {
        const size_t sl = cfg.cert_path.find_last_of("\\/");
        if (sl != std::string::npos) {
            ca_cands.push_back(cfg.cert_path.substr(0, sl + 1) + "ca.cer");
        }
        ca_cands.push_back("ca.cer");
        ca_cands.push_back(cfg.cert_path);
    }
    for (const auto& cand : ca_cands) {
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
