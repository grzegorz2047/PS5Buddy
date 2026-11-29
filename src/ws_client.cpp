#include "ps5buddy/ws_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <sstream>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace ps5buddy {

namespace {

#if defined(_WIN32)
void ensure_winsock_init() {
    static std::once_flag once;
    std::call_once(once, []() {
        WSADATA wsa{};
        (void)WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}
using NativeSock = SOCKET;
constexpr NativeSock kInvalidSock = INVALID_SOCKET;
inline void close_socket(NativeSock s) { ::closesocket(s); }
#else
void ensure_winsock_init() {}
using NativeSock = int;
constexpr NativeSock kInvalidSock = -1;
inline void close_socket(NativeSock s) { ::close(s); }
#endif

inline uint32_t rol32(uint32_t v, unsigned bits) noexcept {
    return (v << bits) | (v >> (32u - bits));
}

std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool set_nonblocking(NativeSock s, bool nb) {
#if defined(_WIN32)
    u_long mode = nb ? 1UL : 0UL;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return false;
    if (nb) flags |= O_NONBLOCK;
    else flags &= ~O_NONBLOCK;
    return fcntl(s, F_SETFL, flags) == 0;
#endif
}

} // namespace

std::array<uint8_t, 20> sha1_digest(const uint8_t* data, size_t len) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    const uint64_t bit_len = static_cast<uint64_t>(len) * 8ULL;
    const size_t padded_len = ((len + 9 + 63) / 64) * 64;
    std::vector<uint8_t> msg(padded_len, 0);
    if (len > 0 && data) {
        std::memcpy(msg.data(), data, len);
    }
    msg[len] = 0x80;
    for (int i = 0; i < 8; ++i) {
        msg[padded_len - 1 - i] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu);
    }

    uint32_t w[80];
    for (size_t chunk = 0; chunk < padded_len; chunk += 64) {
        for (int i = 0; i < 16; ++i) {
            const size_t off = chunk + static_cast<size_t>(i) * 4;
            w[i] = (static_cast<uint32_t>(msg[off]) << 24)
                 | (static_cast<uint32_t>(msg[off + 1]) << 16)
                 | (static_cast<uint32_t>(msg[off + 2]) << 8)
                 | (static_cast<uint32_t>(msg[off + 3]));
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0, k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const uint32_t temp = rol32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol32(b, 30);
            b = a;
            a = temp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }

    std::array<uint8_t, 20> out{};
    const uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        out[i * 4 + 0] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<uint8_t>(hs[i] & 0xFFu);
    }
    return out;
}

std::string base64_encode(const uint8_t* data, size_t len) {
    static constexpr char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        const uint32_t n0 = data[i];
        const uint32_t n1 = (i + 1 < len) ? data[i + 1] : 0;
        const uint32_t n2 = (i + 2 < len) ? data[i + 2] : 0;
        const uint32_t triple = (n0 << 16) | (n1 << 8) | n2;
        out.push_back(kTable[(triple >> 18) & 0x3Fu]);
        out.push_back(kTable[(triple >> 12) & 0x3Fu]);
        out.push_back((i + 1 < len) ? kTable[(triple >> 6) & 0x3Fu] : '=');
        out.push_back((i + 2 < len) ? kTable[triple & 0x3Fu] : '=');
    }
    return out;
}

bool base64_decode(const std::string& input, std::vector<uint8_t>& out) {
    out.clear();
    int val = 0;
    int valb = -8;
    for (unsigned char c : input) {
        if (std::isspace(c)) continue;
        if (c == '=') break;
        int d = -1;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else return false;

        val = (val << 6) + d;
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return true;
}

std::string compute_ws_accept_key(const std::string& client_key_b64) {
    const std::string combined = client_key_b64 + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto digest = sha1_digest(
        reinterpret_cast<const uint8_t*>(combined.data()), combined.size());
    return base64_encode(digest.data(), digest.size());
}

std::vector<uint8_t> encode_ws_client_frame(WsOpcode opcode,
                                            const uint8_t* payload,
                                            size_t len,
                                            uint32_t mask_key) {
    std::vector<uint8_t> frame;
    frame.reserve(len + 14);

    frame.push_back(static_cast<uint8_t>(0x80u | static_cast<uint8_t>(opcode))); // FIN=1
    if (len < 126) {
        frame.push_back(static_cast<uint8_t>(0x80u | len)); // MASK=1
    } else if (len <= 0xFFFFu) {
        frame.push_back(0x80u | 126u);
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        frame.push_back(static_cast<uint8_t>(len & 0xFFu));
    } else {
        frame.push_back(0x80u | 127u);
        const uint64_t len64 = static_cast<uint64_t>(len);
        for (int shift = 56; shift >= 0; shift -= 8) {
            frame.push_back(static_cast<uint8_t>((len64 >> shift) & 0xFFu));
        }
    }

    const uint8_t mask[4] = {
        static_cast<uint8_t>((mask_key >> 24) & 0xFFu),
        static_cast<uint8_t>((mask_key >> 16) & 0xFFu),
        static_cast<uint8_t>((mask_key >> 8) & 0xFFu),
        static_cast<uint8_t>(mask_key & 0xFFu),
    };
    frame.insert(frame.end(), mask, mask + 4);

    const size_t offset = frame.size();
    frame.resize(offset + len);
    for (size_t i = 0; i < len; ++i) {
        frame[offset + i] = static_cast<uint8_t>(payload[i] ^ mask[i & 3u]);
    }
    return frame;
}

std::vector<uint8_t> encode_ws_server_frame(WsOpcode opcode,
                                            const uint8_t* payload,
                                            size_t len) {
    std::vector<uint8_t> frame;
    frame.reserve(len + 10);

    frame.push_back(static_cast<uint8_t>(0x80u | static_cast<uint8_t>(opcode))); // FIN=1
    if (len < 126) {
        frame.push_back(static_cast<uint8_t>(len)); // MASK=0
    } else if (len <= 0xFFFFu) {
        frame.push_back(126u);
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        frame.push_back(static_cast<uint8_t>(len & 0xFFu));
    } else {
        frame.push_back(127u);
        const uint64_t len64 = static_cast<uint64_t>(len);
        for (int shift = 56; shift >= 0; shift -= 8) {
            frame.push_back(static_cast<uint8_t>((len64 >> shift) & 0xFFu));
        }
    }

    if (len > 0 && payload) {
        frame.insert(frame.end(), payload, payload + len);
    }
    return frame;
}

int parse_ws_frame(const uint8_t* buffer, size_t len, WsFrame& out_frame) {
    if (!buffer || len < 2) {
        return 0;
    }

    const uint8_t b0 = buffer[0];
    const uint8_t b1 = buffer[1];
    const bool fin = (b0 & 0x80u) != 0;
    const uint8_t op = b0 & 0x0Fu;
    const bool masked = (b1 & 0x80u) != 0;
    uint64_t payload_len = b1 & 0x7Fu;
    size_t pos = 2;

    if (payload_len == 126) {
        if (len < pos + 2) return 0;
        payload_len = (static_cast<uint64_t>(buffer[pos]) << 8) | buffer[pos + 1];
        pos += 2;
    } else if (payload_len == 127) {
        if (len < pos + 8) return 0;
        payload_len = 0;
        for (int i = 0; i < 8; ++i) {
            payload_len = (payload_len << 8) | buffer[pos + i];
        }
        pos += 8;
    }

    // Cap single frame at 16 MB for memory safety on constrained devices
    if (payload_len > 16ULL * 1024ULL * 1024ULL) {
        return -1;
    }

    uint8_t mask[4] = {0, 0, 0, 0};
    if (masked) {
        if (len < pos + 4) return 0;
        std::memcpy(mask, buffer + pos, 4);
        pos += 4;
    }

    if (len < pos + static_cast<size_t>(payload_len)) {
        return 0;
    }

    out_frame.fin = fin;
    out_frame.opcode = static_cast<WsOpcode>(op);
    out_frame.payload.resize(static_cast<size_t>(payload_len));
    if (payload_len > 0) {
        if (masked) {
            for (size_t i = 0; i < static_cast<size_t>(payload_len); ++i) {
                out_frame.payload[i] = static_cast<uint8_t>(buffer[pos + i] ^ mask[i & 3u]);
            }
        } else {
            std::memcpy(out_frame.payload.data(), buffer + pos, static_cast<size_t>(payload_len));
        }
    }
    return static_cast<int>(pos + static_cast<size_t>(payload_len));
}

WebSocketClient::WebSocketClient() {
    ensure_winsock_init();
}

WebSocketClient::~WebSocketClient() {
    disconnect();
}

bool WebSocketClient::is_connected() const noexcept {
    return static_cast<NativeSock>(sock_) != kInvalidSock;
}

void WebSocketClient::disconnect() {
    const NativeSock s = static_cast<NativeSock>(sock_);
    if (s != kInvalidSock) {
        close_socket(s);
        sock_ = static_cast<intptr_t>(kInvalidSock);
    }
    rx_buf_.clear();
}

bool WebSocketClient::connect(const std::string& host, uint16_t port, const std::string& path, int timeout_ms) {
    disconnect();

    auto try_connect_addr = [&](int family, int socktype, int protocol,
                                const sockaddr* addr, int addrlen) -> NativeSock {
        NativeSock s = socket(family, socktype, protocol);
        if (s == kInvalidSock) return kInvalidSock;

        int one = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
        set_nonblocking(s, true);

        int rc = ::connect(s, addr, addrlen);
        bool connected = (rc == 0);
        if (!connected) {
#if defined(_WIN32)
            const int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS) {
                WSAPOLLFD pfd{};
                pfd.fd = s;
                pfd.events = POLLOUT;
                if (WSAPoll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLOUT)) {
                    int so_err = 0;
                    int so_len = sizeof(so_err);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_err), &so_len) == 0 && so_err == 0) {
                        connected = true;
                    }
                }
            }
#else
            if (errno == EINPROGRESS) {
                pollfd pfd{};
                pfd.fd = s;
                pfd.events = POLLOUT;
                if (::poll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLOUT)) {
                    int so_err = 0;
                    socklen_t so_len = sizeof(so_err);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &so_len) == 0 && so_err == 0) {
                        connected = true;
                    }
                }
            }
#endif
        }

        if (connected) {
            set_nonblocking(s, false);
            return s;
        }
        close_socket(s);
        return kInvalidSock;
    };

    NativeSock s = kInvalidSock;

    // Fast path for numeric IPv4 LAN addresses (bypasses DNS resolver completely)
    sockaddr_in ipv4{};
    ipv4.sin_family = AF_INET;
    ipv4.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &ipv4.sin_addr) == 1) {
        s = try_connect_addr(AF_INET, SOCK_STREAM, IPPROTO_TCP,
                             reinterpret_cast<const sockaddr*>(&ipv4), sizeof(ipv4));
    } else {
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;

        addrinfo* res = nullptr;
        const std::string port_str = std::to_string(port);
        if (getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res) != 0 || !res) {
            return false;
        }

        for (addrinfo* p = res; p != nullptr; p = p->ai_next) {
            s = try_connect_addr(p->ai_family, p->ai_socktype, p->ai_protocol,
                                 p->ai_addr, static_cast<int>(p->ai_addrlen));
            if (s != kInvalidSock) break;
        }
        freeaddrinfo(res);
    }

    if (s == kInvalidSock) {
        return false;
    }
    sock_ = static_cast<intptr_t>(s);

    // Build deterministic-entropy RFC 6455 client handshake key
    uint8_t nonce[16];
    for (int i = 0; i < 16; ++i) {
        rng_state_ = rng_state_ * 1664525u + 1013904223u;
        nonce[i] = static_cast<uint8_t>((rng_state_ >> 16) & 0xFFu);
    }
    const std::string ws_key = base64_encode(nonce, sizeof(nonce));
    const std::string expected_accept = compute_ws_accept_key(ws_key);

    const std::string req_path = path.empty() ? "/" : path;
    std::ostringstream req;
    req << "GET " << req_path << " HTTP/1.1\r\n"
        << "Host: " << host << ":" << port << "\r\n"
        << "Upgrade: websocket\r\n"
        << "Connection: Upgrade\r\n"
        << "Sec-WebSocket-Key: " << ws_key << "\r\n"
        << "Sec-WebSocket-Version: 13\r\n\r\n";

    const std::string req_str = req.str();
    if (!send_all(reinterpret_cast<const uint8_t*>(req_str.data()), req_str.size())) {
        disconnect();
        return false;
    }

    // Read HTTP Upgrade response until \r\n\r\n
    std::string header_buf;
    header_buf.reserve(512);
    uint8_t chunk[512];
    size_t hdr_end = std::string::npos;
    while (hdr_end == std::string::npos && header_buf.size() < 8192) {
        const int n = recv_some(chunk, sizeof(chunk), timeout_ms);
        if (n <= 0) {
            disconnect();
            return false;
        }
        header_buf.append(reinterpret_cast<const char*>(chunk), static_cast<size_t>(n));
        hdr_end = header_buf.find("\r\n\r\n");
    }

    if (hdr_end == std::string::npos) {
        disconnect();
        return false;
    }

    const std::string headers = header_buf.substr(0, hdr_end);
    const std::string headers_lower = to_lower_ascii(headers);
    if (headers_lower.find(" 101 ") == std::string::npos ||
        headers.find(expected_accept) == std::string::npos) {
        disconnect();
        return false;
    }

    // Keep any bytes already buffered right after the HTTP header for WS frame parsing
    const size_t body_start = hdr_end + 4;
    if (body_start < header_buf.size()) {
        rx_buf_.assign(header_buf.begin() + static_cast<std::ptrdiff_t>(body_start), header_buf.end());
    }
    return true;
}

bool WebSocketClient::send_all(const uint8_t* data, size_t len) {
    const NativeSock s = static_cast<NativeSock>(sock_);
    if (s == kInvalidSock) return false;
    size_t sent = 0;
    while (sent < len) {
        const int n = ::send(s, reinterpret_cast<const char*>(data + sent),
                             static_cast<int>(len - sent), 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

int WebSocketClient::recv_some(uint8_t* buf, size_t max_len, int timeout_ms) {
    const NativeSock s = static_cast<NativeSock>(sock_);
    if (s == kInvalidSock) return -1;

#if defined(_WIN32)
    WSAPOLLFD pfd{};
    pfd.fd = s;
    pfd.events = POLLIN;
    const int pr = WSAPoll(&pfd, 1, timeout_ms);
    if (pr == 0) return 0;
    if (pr < 0 || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
        if (!(pfd.revents & POLLIN)) return -1;
    }
#else
    pollfd pfd{};
    pfd.fd = s;
    pfd.events = POLLIN;
    const int pr = ::poll(&pfd, 1, timeout_ms);
    if (pr == 0) return 0;
    if (pr < 0) return (errno == EINTR) ? 0 : -1;
    if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) && !(pfd.revents & POLLIN)) {
        return -1;
    }
#endif

    const int n = ::recv(s, reinterpret_cast<char*>(buf), static_cast<int>(max_len), 0);
    return (n <= 0) ? -1 : n;
}

bool WebSocketClient::send_binary(const uint8_t* data, size_t len) {
    rng_state_ = rng_state_ * 1664525u + 1013904223u;
    const auto frame = encode_ws_client_frame(WsOpcode::Binary, data, len, rng_state_);
    return send_all(frame.data(), frame.size());
}

bool WebSocketClient::send_text(const std::string& text) {
    rng_state_ = rng_state_ * 1664525u + 1013904223u;
    const auto frame = encode_ws_client_frame(
        WsOpcode::Text, reinterpret_cast<const uint8_t*>(text.data()), text.size(), rng_state_);
    return send_all(frame.data(), frame.size());
}

bool WebSocketClient::send_pong(const std::vector<uint8_t>& payload) {
    rng_state_ = rng_state_ * 1664525u + 1013904223u;
    const auto frame = encode_ws_client_frame(WsOpcode::Pong, payload.data(), payload.size(), rng_state_);
    return send_all(frame.data(), frame.size());
}

int WebSocketClient::recv_frame(WsFrame& out_frame, int timeout_ms) {
    while (true) {
        if (!rx_buf_.empty()) {
            const int consumed = parse_ws_frame(rx_buf_.data(), rx_buf_.size(), out_frame);
            if (consumed < 0) {
                disconnect();
                return -1;
            }
            if (consumed > 0) {
                rx_buf_.erase(rx_buf_.begin(), rx_buf_.begin() + consumed);
                if (out_frame.opcode == WsOpcode::Ping) {
                    (void)send_pong(out_frame.payload);
                    continue;
                }
                if (out_frame.opcode == WsOpcode::Close) {
                    disconnect();
                    return -1;
                }
                return 1;
            }
        }

        uint8_t tmp[8192];
        const int n = recv_some(tmp, sizeof(tmp), timeout_ms);
        if (n == 0) {
            return 0;
        }
        if (n < 0) {
            disconnect();
            return -1;
        }
        rx_buf_.insert(rx_buf_.end(), tmp, tmp + n);
        timeout_ms = 50; // Finish reading any partial frame swiftly
    }
}

} // namespace ps5buddy
