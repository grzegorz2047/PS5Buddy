#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ps5buddy {

struct HttpResponse {
    int status_code = 0;
    std::string content_type;
    std::vector<uint8_t> body;
    std::string error;

    bool ok() const noexcept { return status_code >= 200 && status_code < 300; }
    std::string body_as_string() const {
        return std::string(body.begin(), body.end());
    }
};

struct MultipartPart {
    std::string name;
    std::string filename;     // Optional (non-empty for file uploads)
    std::string content_type; // Optional (e.g. "audio/wav")
    std::vector<uint8_t> data;
};

// Lightweight zero-dependency HTTP/1.1 client over WinSock2 / POSIX sockets.
// Supports Content-Length, Transfer-Encoding: chunked, and direct IPv4 fast path.
HttpResponse http_post(const std::string& host,
                       uint16_t port,
                       const std::string& path,
                       const std::string& content_type,
                       const uint8_t* body,
                       size_t body_len,
                       int timeout_ms = 30000);

HttpResponse http_post_json(const std::string& host,
                            uint16_t port,
                            const std::string& path,
                            const std::string& json_body,
                            int timeout_ms = 30000);

HttpResponse http_post_multipart(const std::string& host,
                                 uint16_t port,
                                 const std::string& path,
                                 const std::vector<MultipartPart>& parts,
                                 int timeout_ms = 30000);

// Minimal PCM16 RIFF WAVE encoder & decoder (handles arbitrary chunk layouts)
std::vector<uint8_t> encode_wav_pcm16(const int16_t* samples,
                                      size_t frame_count,
                                      uint32_t sample_rate,
                                      uint16_t channels);

struct DecodedWav {
    uint32_t sample_rate = 0;
    uint16_t channels = 0;
    std::vector<int16_t> pcm16;
};

bool decode_wav_pcm16(const uint8_t* data, size_t len, DecodedWav& out);

// UTF-8 safe JSON helpers (properly decodes \uXXXX escapes for Polish diacritics ą ć ę ł ń ó ś ź ż)
std::string json_escape_utf8(const std::string& in);
bool json_extract_string(const std::string& json, const std::string& key, std::string& out);
bool json_extract_nested_string(const std::string& json,
                                const std::string& parent_key,
                                const std::string& child_key,
                                std::string& out);

} // namespace ps5buddy
