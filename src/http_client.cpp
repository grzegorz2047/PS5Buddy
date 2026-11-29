#include "ps5buddy/http_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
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
void ensure_winsock_http() {
    static std::once_flag once;
    std::call_once(once, []() {
        WSADATA wsa{};
        (void)WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}
using NativeSock = SOCKET;
constexpr NativeSock kBadSock = INVALID_SOCKET;
inline void close_sock(NativeSock s) { ::closesocket(s); }
#else
void ensure_winsock_http() {}
using NativeSock = int;
constexpr NativeSock kBadSock = -1;
inline void close_sock(NativeSock s) { ::close(s); }
#endif

bool set_sock_nonblocking(NativeSock s, bool nb) {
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

NativeSock connect_tcp(const std::string& host, uint16_t port, int connect_timeout_ms, int io_timeout_ms) {
    ensure_winsock_http();

    auto try_addr = [&](int family, int socktype, int proto,
                        const sockaddr* addr, int addrlen) -> NativeSock {
        NativeSock s = ::socket(family, socktype, proto);
        if (s == kBadSock) return kBadSock;
        int one = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
        set_sock_nonblocking(s, true);

        int rc = ::connect(s, addr, addrlen);
        bool ok = (rc == 0);
        if (!ok) {
#if defined(_WIN32)
            const int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS) {
                WSAPOLLFD pfd{};
                pfd.fd = s;
                pfd.events = POLLOUT;
                if (WSAPoll(&pfd, 1, connect_timeout_ms) > 0 && (pfd.revents & POLLOUT)) {
                    int so_err = 0;
                    int so_len = sizeof(so_err);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_err), &so_len) == 0 && so_err == 0) {
                        ok = true;
                    }
                }
            }
#else
            if (errno == EINPROGRESS) {
                pollfd pfd{};
                pfd.fd = s;
                pfd.events = POLLOUT;
                if (::poll(&pfd, 1, connect_timeout_ms) > 0 && (pfd.revents & POLLOUT)) {
                    int so_err = 0;
                    socklen_t so_len = sizeof(so_err);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &so_len) == 0 && so_err == 0) {
                        ok = true;
                    }
                }
            }
#endif
        }

        if (ok) {
            set_sock_nonblocking(s, false);
#if defined(_WIN32)
            DWORD tv = static_cast<DWORD>(std::max(1000, io_timeout_ms));
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
            timeval tv{};
            tv.tv_sec = std::max(1, io_timeout_ms / 1000);
            tv.tv_usec = (io_timeout_ms % 1000) * 1000;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
            return s;
        }
        close_sock(s);
        return kBadSock;
    };

    sockaddr_in ipv4{};
    ipv4.sin_family = AF_INET;
    ipv4.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &ipv4.sin_addr) == 1) {
        return try_addr(AF_INET, SOCK_STREAM, IPPROTO_TCP,
                        reinterpret_cast<const sockaddr*>(&ipv4), sizeof(ipv4));
    }

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* res = nullptr;
    const std::string port_str = std::to_string(port);
    if (getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res) != 0 || !res) {
        return kBadSock;
    }

    NativeSock s = kBadSock;
    for (addrinfo* p = res; p != nullptr; p = p->ai_next) {
        s = try_addr(p->ai_family, p->ai_socktype, p->ai_protocol,
                     p->ai_addr, static_cast<int>(p->ai_addrlen));
        if (s != kBadSock) break;
    }
    freeaddrinfo(res);
    return s;
}

bool send_all_bytes(NativeSock s, const uint8_t* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        const int n = ::send(s, reinterpret_cast<const char*>(data + sent),
                             static_cast<int>(std::min<size_t>(len - sent, 65536)), 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::string lower_copy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool decode_chunked_body(const uint8_t* data, size_t len, std::vector<uint8_t>& out) {
    out.clear();
    size_t pos = 0;
    while (pos < len) {
        size_t crlf = pos;
        while (crlf + 1 < len && !(data[crlf] == '\r' && data[crlf + 1] == '\n')) {
            ++crlf;
        }
        if (crlf + 1 >= len) return false;
        std::string size_str(reinterpret_cast<const char*>(data + pos), crlf - pos);
        const size_t semi = size_str.find(';');
        if (semi != std::string::npos) size_str.resize(semi);
        const unsigned long chunk_sz = std::strtoul(size_str.c_str(), nullptr, 16);
        pos = crlf + 2;
        if (chunk_sz == 0) {
            return true;
        }
        if (pos + chunk_sz > len) return false;
        out.insert(out.end(), data + pos, data + pos + chunk_sz);
        pos += chunk_sz;
        if (pos + 2 <= len && data[pos] == '\r' && data[pos + 1] == '\n') {
            pos += 2;
        }
    }
    return true;
}

void append_utf8_codepoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

bool parse_hex4(const std::string& s, size_t pos, uint32_t& out) {
    if (pos + 4 > s.size()) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 4; ++i) {
        const char c = s[pos + i];
        uint32_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(c - 'A' + 10);
        else return false;
        v = (v << 4) | d;
    }
    out = v;
    return true;
}

bool parse_json_string_at(const std::string& json, size_t quote_pos, std::string& out) {
    if (quote_pos >= json.size() || json[quote_pos] != '"') return false;
    std::string res;
    for (size_t i = quote_pos + 1; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '"') {
            out = std::move(res);
            return true;
        }
        if (c == '\\' && i + 1 < json.size()) {
            const char esc = json[++i];
            switch (esc) {
                case '"':  res.push_back('"');  break;
                case '\\': res.push_back('\\'); break;
                case '/':  res.push_back('/');  break;
                case 'b':  res.push_back('\b'); break;
                case 'f':  res.push_back('\f'); break;
                case 'n':  res.push_back('\n'); break;
                case 'r':  res.push_back('\r'); break;
                case 't':  res.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (parse_hex4(json, i + 1, cp)) {
                        i += 4;
                        // Handle UTF-16 surrogate pairs
                        if (cp >= 0xD800u && cp <= 0xDBFFu &&
                            i + 6 < json.size() && json[i + 1] == '\\' && json[i + 2] == 'u') {
                            uint32_t lo = 0;
                            if (parse_hex4(json, i + 3, lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                                i += 6;
                                cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                            }
                        }
                        append_utf8_codepoint(res, cp);
                    }
                    break;
                }
                default:
                    res.push_back(esc);
                    break;
            }
        } else {
            res.push_back(c);
        }
    }
    return false;
}

bool extract_json_str_from(const std::string& json, size_t search_start,
                           const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle, search_start);
    while (pos != std::string::npos) {
        size_t colon = pos + needle.size();
        while (colon < json.size() && std::isspace(static_cast<unsigned char>(json[colon]))) ++colon;
        if (colon < json.size() && json[colon] == ':') {
            size_t val = colon + 1;
            while (val < json.size() && std::isspace(static_cast<unsigned char>(json[val]))) ++val;
            if (val < json.size() && json[val] == '"') {
                return parse_json_string_at(json, val, out);
            }
        }
        pos = json.find(needle, pos + needle.size());
    }
    return false;
}

inline void write_u16_le(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

inline void write_u32_le(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline uint16_t read_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t read_u32_le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

} // namespace

HttpResponse http_post(const std::string& host,
                       uint16_t port,
                       const std::string& path,
                       const std::string& content_type,
                       const uint8_t* body,
                       size_t body_len,
                       int timeout_ms) {
    HttpResponse resp{};
    NativeSock s = connect_tcp(host, port, std::min(timeout_ms, 5000), timeout_ms);
    if (s == kBadSock) {
        resp.error = "TCP connect failed to " + host + ":" + std::to_string(port);
        return resp;
    }

    std::ostringstream hdr;
    hdr << "POST " << (path.empty() ? "/" : path) << " HTTP/1.1\r\n"
        << "Host: " << host << ":" << port << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body_len << "\r\n"
        << "Connection: close\r\n\r\n";

    const std::string hdr_str = hdr.str();
    bool sent = send_all_bytes(s, reinterpret_cast<const uint8_t*>(hdr_str.data()), hdr_str.size());
    if (sent && body_len > 0 && body) {
        sent = send_all_bytes(s, body, body_len);
    }
    if (!sent) {
        close_sock(s);
        resp.error = "HTTP send failed";
        return resp;
    }

    // Read full response until server closes (Connection: close)
    std::vector<uint8_t> raw;
    raw.reserve(16384);
    uint8_t tmp[8192];
    while (raw.size() < 32ULL * 1024ULL * 1024ULL) {
        const int n = ::recv(s, reinterpret_cast<char*>(tmp), sizeof(tmp), 0);
        if (n <= 0) break;
        raw.insert(raw.end(), tmp, tmp + n);
    }
    close_sock(s);

    // Find end of HTTP headers
    const uint8_t sep[4] = {'\r', '\n', '\r', '\n'};
    auto it = std::search(raw.begin(), raw.end(), sep, sep + 4);
    if (it == raw.end()) {
        resp.error = "Invalid or empty HTTP response";
        return resp;
    }

    const size_t hdr_len = static_cast<size_t>(it - raw.begin());
    const std::string headers_str(raw.begin(), raw.begin() + static_cast<std::ptrdiff_t>(hdr_len));
    const size_t body_off = hdr_len + 4;

    // Parse status line: HTTP/1.1 200 OK
    const size_t sp1 = headers_str.find(' ');
    if (sp1 != std::string::npos) {
        resp.status_code = std::atoi(headers_str.c_str() + sp1 + 1);
    }

    bool chunked = false;
    std::istringstream iss(headers_str);
    std::string line;
    std::getline(iss, line); // status line
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string k = lower_copy(line.substr(0, colon));
        std::string v = line.substr(colon + 1);
        while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin());
        if (k == "content-type") {
            resp.content_type = v;
        } else if (k == "transfer-encoding" && lower_copy(v).find("chunked") != std::string::npos) {
            chunked = true;
        }
    }

    const size_t raw_body_len = raw.size() - body_off;
    if (chunked) {
        if (!decode_chunked_body(raw.data() + body_off, raw_body_len, resp.body)) {
            resp.error = "Failed to decode chunked HTTP body";
        }
    } else {
        resp.body.assign(raw.begin() + static_cast<std::ptrdiff_t>(body_off), raw.end());
    }
    return resp;
}

HttpResponse http_post_json(const std::string& host,
                            uint16_t port,
                            const std::string& path,
                            const std::string& json_body,
                            int timeout_ms) {
    return http_post(host, port, path, "application/json; charset=utf-8",
                     reinterpret_cast<const uint8_t*>(json_body.data()),
                     json_body.size(), timeout_ms);
}

HttpResponse http_post_multipart(const std::string& host,
                                 uint16_t port,
                                 const std::string& path,
                                 const std::vector<MultipartPart>& parts,
                                 int timeout_ms) {
    const std::string boundary = "----PS5BuddyBoundary7MA4YWxkTrZu0gW";
    std::vector<uint8_t> body;
    for (const auto& p : parts) {
        std::ostringstream part_hdr;
        part_hdr << "--" << boundary << "\r\n"
                 << "Content-Disposition: form-data; name=\"" << p.name << "\"";
        if (!p.filename.empty()) {
            part_hdr << "; filename=\"" << p.filename << "\"";
        }
        part_hdr << "\r\n";
        if (!p.content_type.empty()) {
            part_hdr << "Content-Type: " << p.content_type << "\r\n";
        }
        part_hdr << "\r\n";
        const std::string hs = part_hdr.str();
        body.insert(body.end(), hs.begin(), hs.end());
        body.insert(body.end(), p.data.begin(), p.data.end());
        body.push_back('\r');
        body.push_back('\n');
    }
    const std::string tail = "--" + boundary + "--\r\n";
    body.insert(body.end(), tail.begin(), tail.end());

    return http_post(host, port, path, "multipart/form-data; boundary=" + boundary,
                     body.data(), body.size(), timeout_ms);
}

std::vector<uint8_t> encode_wav_pcm16(const int16_t* samples,
                                      size_t frame_count,
                                      uint32_t sample_rate,
                                      uint16_t channels) {
    const uint32_t data_bytes = static_cast<uint32_t>(frame_count * channels * sizeof(int16_t));
    std::vector<uint8_t> wav;
    wav.reserve(44 + data_bytes);

    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    write_u32_le(wav, 36u + data_bytes);
    wav.insert(wav.end(), {'W', 'A', 'V', 'E'});

    wav.insert(wav.end(), {'f', 'm', 't', ' '});
    write_u32_le(wav, 16u);
    write_u16_le(wav, 1u); // PCM
    write_u16_le(wav, channels);
    write_u32_le(wav, sample_rate);
    write_u32_le(wav, sample_rate * channels * 2u);
    write_u16_le(wav, static_cast<uint16_t>(channels * 2u));
    write_u16_le(wav, 16u);

    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    write_u32_le(wav, data_bytes);
    if (data_bytes > 0 && samples) {
        const auto* raw = reinterpret_cast<const uint8_t*>(samples);
        wav.insert(wav.end(), raw, raw + data_bytes);
    }
    return wav;
}

bool decode_wav_pcm16(const uint8_t* data, size_t len, DecodedWav& out) {
    out = DecodedWav{};
    if (!data || len < 44) return false;
    if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
        return false;
    }

    uint16_t audio_fmt = 0;
    uint16_t bits_per_sample = 0;
    bool found_fmt = false;
    bool found_data = false;

    size_t pos = 12;
    while (pos + 8 <= len) {
        const uint8_t* cid = data + pos;
        const uint32_t csize = read_u32_le(data + pos + 4);
        pos += 8;
        const size_t avail = std::min<size_t>(csize, len - pos);

        if (std::memcmp(cid, "fmt ", 4) == 0 && avail >= 16) {
            audio_fmt = read_u16_le(data + pos);
            out.channels = read_u16_le(data + pos + 2);
            out.sample_rate = read_u32_le(data + pos + 4);
            bits_per_sample = read_u16_le(data + pos + 14);
            found_fmt = true;
        } else if (std::memcmp(cid, "data", 4) == 0) {
            if (found_fmt && out.channels > 0 && out.sample_rate > 0) {
                if ((audio_fmt == 1 || audio_fmt == 0xFFFE) && bits_per_sample == 16) {
                    const size_t n_samples = avail / sizeof(int16_t);
                    out.pcm16.resize(n_samples);
                    std::memcpy(out.pcm16.data(), data + pos, n_samples * sizeof(int16_t));
                    found_data = true;
                } else if (audio_fmt == 3 && bits_per_sample == 32) {
                    // 32-bit IEEE float WAV -> convert cleanly to PCM16
                    const size_t n_samples = avail / sizeof(float);
                    out.pcm16.resize(n_samples);
                    for (size_t i = 0; i < n_samples; ++i) {
                        float f = 0.0f;
                        std::memcpy(&f, data + pos + i * sizeof(float), sizeof(float));
                        f = std::clamp(f, -1.0f, 1.0f);
                        out.pcm16[i] = static_cast<int16_t>(f * 32767.0f);
                    }
                    found_data = true;
                }
            }
            break;
        }
        pos += csize + (csize & 1u); // RIFF chunks are word-aligned
    }
    return found_fmt && found_data && !out.pcm16.empty();
}

std::string json_escape_utf8(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 16);
    for (unsigned char c : in) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool json_extract_string(const std::string& json, const std::string& key, std::string& out) {
    return extract_json_str_from(json, 0, key, out);
}

bool json_extract_nested_string(const std::string& json,
                                const std::string& parent_key,
                                const std::string& child_key,
                                std::string& out) {
    const std::string needle = "\"" + parent_key + "\"";
    const size_t p = json.find(needle);
    if (p == std::string::npos) return false;
    const size_t brace = json.find('{', p + needle.size());
    if (brace == std::string::npos) return false;
    return extract_json_str_from(json, brace + 1, child_key, out);
}

} // namespace ps5buddy
