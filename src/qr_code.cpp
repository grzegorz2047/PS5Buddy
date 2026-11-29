#include "ps5buddy/qr_code.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <vector>

namespace ps5buddy {

namespace {

struct QrVersionSpec {
    int version;
    int size;
    int data_codewords;
    int ec_per_block;
    int num_blocks;
    int align_center; // 0 for V1; single alignment center (c, c) for V2..V6
};

// ISO/IEC 18004 Table 9 — Error Correction Level M (15%), Versions 1..6
constexpr std::array<QrVersionSpec, 6> kSpecs = {{
    {1, 21,  16, 10, 1,  0},
    {2, 25,  28, 16, 1, 18},
    {3, 29,  44, 26, 1, 22},
    {4, 33,  64, 18, 2, 26},
    {5, 37,  86, 24, 2, 30},
    {6, 41, 108, 16, 4, 34},
}};

uint8_t gf_mul(uint8_t a, uint8_t b) {
    uint8_t res = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1u) res ^= a;
        const bool hi = (a & 0x80u) != 0;
        a = static_cast<uint8_t>(a << 1);
        if (hi) a ^= 0x1Du; // x^8 + x^4 + x^3 + x^2 + 1 (0x11D)
        b >>= 1;
    }
    return res;
}

std::vector<uint8_t> rs_compute_divisor(int degree) {
    std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
    result[static_cast<size_t>(degree - 1)] = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            result[static_cast<size_t>(j)] = gf_mul(result[static_cast<size_t>(j)], root);
            if (j + 1 < degree) {
                result[static_cast<size_t>(j)] ^= result[static_cast<size_t>(j + 1)];
            }
        }
        root = gf_mul(root, 0x02u);
    }
    return result;
}

std::vector<uint8_t> rs_compute_remainder(const uint8_t* data, size_t len, const std::vector<uint8_t>& divisor) {
    std::vector<uint8_t> rem(divisor.size(), 0);
    for (size_t i = 0; i < len; ++i) {
        const uint8_t factor = data[i] ^ rem[0];
        rem.erase(rem.begin());
        rem.push_back(0);
        for (size_t j = 0; j < divisor.size(); ++j) {
            rem[j] ^= gf_mul(divisor[j], factor);
        }
    }
    return rem;
}

bool mask_bit(int mask, int x, int y) {
    switch (mask) {
        case 0: return ((y + x) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((y + x) % 3) == 0;
        case 4: return (((y / 2) + (x / 3)) % 2) == 0;
        case 5: return (((y * x) % 2) + ((y * x) % 3)) == 0;
        case 6: return ((((y * x) % 2) + ((y * x) % 3)) % 2) == 0;
        case 7: return ((((y + x) % 2) + ((y * x) % 3)) % 2) == 0;
        default: return false;
    }
}

uint32_t format_info_bits_ec_m(int mask) {
    // EC Level M indicator = 0b00 (ISO 18004 Table 25)
    const uint32_t data = static_cast<uint32_t>(mask & 7);
    uint32_t rem = data;
    for (int i = 0; i < 10; ++i) {
        rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
    }
    return ((data << 10) | rem) ^ 0x5412u;
}

void draw_format_bits(std::vector<uint8_t>& mods, std::vector<uint8_t>& is_func, int size, int mask) {
    const uint32_t bits = format_info_bits_ec_m(mask);
    auto set_f = [&](int x, int y, bool dark) {
        const size_t idx = static_cast<size_t>(y * size + x);
        mods[idx] = dark ? 1u : 0u;
        is_func[idx] = 1u;
    };

    // First copy around top-left finder
    for (int i = 0; i <= 5; ++i) set_f(8, i, ((bits >> i) & 1u) != 0);
    set_f(8, 7, ((bits >> 6) & 1u) != 0);
    set_f(8, 8, ((bits >> 7) & 1u) != 0);
    set_f(7, 8, ((bits >> 8) & 1u) != 0);
    for (int i = 9; i < 15; ++i) set_f(14 - i, 8, ((bits >> i) & 1u) != 0);

    // Second copy (top-right horizontal & bottom-left vertical) + always-dark module
    for (int i = 0; i < 8; ++i) set_f(size - 1 - i, 8, ((bits >> i) & 1u) != 0);
    for (int i = 8; i < 15; ++i) set_f(8, size - 15 + i, ((bits >> i) & 1u) != 0);
    set_f(8, size - 8, true);
}

int compute_penalty_score(const std::vector<uint8_t>& mods, int size) {
    int penalty = 0;
    auto get = [&](int x, int y) -> uint8_t {
        return mods[static_cast<size_t>(y * size + x)];
    };

    // 1. Adjacent same-color modules in rows and columns
    for (int y = 0; y < size; ++y) {
        int run_len = 1;
        for (int x = 1; x < size; ++x) {
            if (get(x, y) == get(x - 1, y)) {
                ++run_len;
                if (run_len == 5) penalty += 3;
                else if (run_len > 5) penalty += 1;
            } else {
                run_len = 1;
            }
        }
    }
    for (int x = 0; x < size; ++x) {
        int run_len = 1;
        for (int y = 1; y < size; ++y) {
            if (get(x, y) == get(x, y - 1)) {
                ++run_len;
                if (run_len == 5) penalty += 3;
                else if (run_len > 5) penalty += 1;
            } else {
                run_len = 1;
            }
        }
    }

    // 2. 2x2 blocks of same color
    for (int y = 0; y < size - 1; ++y) {
        for (int x = 0; x < size - 1; ++x) {
            const uint8_t c = get(x, y);
            if (c == get(x + 1, y) && c == get(x, y + 1) && c == get(x + 1, y + 1)) {
                penalty += 3;
            }
        }
    }

    // 3. Balance of dark vs light modules
    int dark = 0;
    for (uint8_t m : mods) dark += (m != 0);
    const int total = size * size;
    const int k = std::abs(dark * 20 - total * 10) / total;
    penalty += k * 10;
    return penalty;
}

} // namespace

QrCode encode_qr_code(const std::string& text) {
    QrCode qr{};
    const size_t nbytes = text.size();

    // Pick smallest QR version (1..6) whose EC-M Byte-mode capacity fits `text`
    const QrVersionSpec* spec = nullptr;
    for (const auto& s : kSpecs) {
        const size_t max_bytes = static_cast<size_t>((s.data_codewords * 8 - 12) / 8);
        if (nbytes <= max_bytes) {
            spec = &s;
            break;
        }
    }
    if (!spec) {
        return qr; // Too long for V1..V6
    }

    // 1. Encode bit stream: Mode 0100 (Byte), 8-bit length, payload bytes, 4-bit terminator, pad bytes 0xEC/0x11
    std::vector<uint8_t> bits;
    bits.reserve(static_cast<size_t>(spec->data_codewords) * 8);
    auto push_bits = [&](uint32_t val, int count) {
        for (int i = count - 1; i >= 0; --i) {
            bits.push_back(static_cast<uint8_t>((val >> i) & 1u));
        }
    };

    push_bits(0x4u, 4); // Byte mode
    push_bits(static_cast<uint32_t>(nbytes), 8);
    for (unsigned char c : text) {
        push_bits(c, 8);
    }

    const size_t data_cap_bits = static_cast<size_t>(spec->data_codewords) * 8;
    const size_t term_bits = std::min<size_t>(4, data_cap_bits - bits.size());
    push_bits(0, static_cast<int>(term_bits));
    while (bits.size() % 8 != 0) bits.push_back(0);

    std::vector<uint8_t> data_bytes;
    data_bytes.reserve(static_cast<size_t>(spec->data_codewords));
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t b = 0;
        for (int k = 0; k < 8; ++k) b = static_cast<uint8_t>((b << 1) | bits[i + static_cast<size_t>(k)]);
        data_bytes.push_back(b);
    }
    static constexpr uint8_t kPad[2] = {0xECu, 0x11u};
    for (size_t p = 0; data_bytes.size() < static_cast<size_t>(spec->data_codewords); ++p) {
        data_bytes.push_back(kPad[p & 1u]);
    }

    // 2. Split into blocks, compute Reed-Solomon EC codewords, and interleave
    const int block_data_len = spec->data_codewords / spec->num_blocks;
    const std::vector<uint8_t> divisor = rs_compute_divisor(spec->ec_per_block);

    std::vector<std::vector<uint8_t>> data_blocks(static_cast<size_t>(spec->num_blocks));
    std::vector<std::vector<uint8_t>> ec_blocks(static_cast<size_t>(spec->num_blocks));
    for (int b = 0; b < spec->num_blocks; ++b) {
        const size_t off = static_cast<size_t>(b * block_data_len);
        data_blocks[static_cast<size_t>(b)].assign(
            data_bytes.begin() + static_cast<std::ptrdiff_t>(off),
            data_bytes.begin() + static_cast<std::ptrdiff_t>(off + static_cast<size_t>(block_data_len)));
        ec_blocks[static_cast<size_t>(b)] = rs_compute_remainder(
            data_blocks[static_cast<size_t>(b)].data(),
            static_cast<size_t>(block_data_len),
            divisor);
    }

    std::vector<uint8_t> final_codewords;
    final_codewords.reserve(static_cast<size_t>(spec->data_codewords + spec->num_blocks * spec->ec_per_block));
    for (int i = 0; i < block_data_len; ++i) {
        for (int b = 0; b < spec->num_blocks; ++b) {
            final_codewords.push_back(data_blocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
        }
    }
    for (int i = 0; i < spec->ec_per_block; ++i) {
        for (int b = 0; b < spec->num_blocks; ++b) {
            final_codewords.push_back(ec_blocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
        }
    }

    // 3. Draw function patterns onto matrix
    const int sz = spec->size;
    std::vector<uint8_t> base_mods(static_cast<size_t>(sz * sz), 0);
    std::vector<uint8_t> is_func(static_cast<size_t>(sz * sz), 0);

    auto set_func = [&](int x, int y, bool dark) {
        if (x < 0 || y < 0 || x >= sz || y >= sz) return;
        const size_t idx = static_cast<size_t>(y * sz + x);
        base_mods[idx] = dark ? 1u : 0u;
        is_func[idx] = 1u;
    };

    // Timing patterns (row 6 and col 6)
    for (int i = 0; i < sz; ++i) {
        set_func(6, i, (i % 2) == 0);
        set_func(i, 6, (i % 2) == 0);
    }

    // 3 Finder patterns + 1-module white separator
    auto draw_finder = [&](int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int d = std::max(std::abs(dx), std::abs(dy));
                set_func(cx + dx, cy + dy, (d != 2 && d != 4));
            }
        }
    };
    draw_finder(3, 3);
    draw_finder(sz - 4, 3);
    draw_finder(3, sz - 4);

    // Alignment pattern (V2..V6 have exactly 1 non-overlapping alignment pattern at (align_center, align_center))
    if (spec->align_center > 0) {
        const int c = spec->align_center;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int d = std::max(std::abs(dx), std::abs(dy));
                set_func(c + dx, c + dy, d != 1);
            }
        }
    }

    // Reserve format info slots before zig-zag data placement
    draw_format_bits(base_mods, is_func, sz, 0);

    // 4. Zig-zag data codeword placement
    size_t bit_idx = 0;
    const size_t total_data_bits = final_codewords.size() * 8;
    bool upward = true;
    for (int right = sz - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int step = 0; step < sz; ++step) {
            const int y = upward ? (sz - 1 - step) : step;
            for (int dx = 0; dx < 2; ++dx) {
                const int x = right - dx;
                const size_t idx = static_cast<size_t>(y * sz + x);
                if (!is_func[idx]) {
                    bool dark = false;
                    if (bit_idx < total_data_bits) {
                        const uint8_t byte = final_codewords[bit_idx >> 3];
                        dark = ((byte >> (7 - (bit_idx & 7))) & 1u) != 0;
                        ++bit_idx;
                    }
                    base_mods[idx] = dark ? 1u : 0u;
                }
            }
        }
        upward = !upward;
    }

    // 5. Evaluate all 8 mask patterns and select the lowest penalty score
    int best_mask = 0;
    int best_penalty = 0x7FFFFFFF;
    std::vector<uint8_t> best_mods;

    for (int m = 0; m < 8; ++m) {
        std::vector<uint8_t> cand = base_mods;
        for (int y = 0; y < sz; ++y) {
            for (int x = 0; x < sz; ++x) {
                const size_t idx = static_cast<size_t>(y * sz + x);
                if (!is_func[idx] && mask_bit(m, x, y)) {
                    cand[idx] ^= 1u;
                }
            }
        }
        draw_format_bits(cand, is_func, sz, m);
        const int pen = compute_penalty_score(cand, sz);
        if (pen < best_penalty) {
            best_penalty = pen;
            best_mask = m;
            best_mods = std::move(cand);
        }
    }

    qr.size = sz;
    qr.version = spec->version;
    qr.mask = best_mask;
    qr.mods = std::move(best_mods);
    return qr;
}

std::string QrCode::to_svg(int quiet_modules) const {
    if (!valid()) return {};
    const int q = std::max(0, quiet_modules);
    const int dim = size + q * 2;
    std::ostringstream oss;
    oss << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " << dim << " " << dim
        << "\" shape-rendering=\"crispEdges\">"
        << "<rect width=\"" << dim << "\" height=\"" << dim << "\" fill=\"#ffffff\"/>"
        << "<path fill=\"#0b1120\" d=\"";
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (at(x, y)) {
                oss << "M" << (x + q) << "," << (y + q) << "h1v1h-1z";
            }
        }
    }
    oss << "\"/></svg>";
    return oss.str();
}

} // namespace ps5buddy
