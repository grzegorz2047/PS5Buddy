#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps5buddy {

// Zero-dependency ISO/IEC 18004 QR Code matrix (Byte mode, Error Correction Level M, Versions 1..6, up to 106 bytes).
// Used both to draw crisp native Win32 GDI QR codes on the PS5 TV HUD and inline <svg> QR codes in the Web Setup page.
struct QrCode {
    int size = 0;               // Module width/height (21, 25, 29, 33, 37, or 41)
    int version = 0;            // QR version 1..6
    int mask = 0;               // Selected mask pattern 0..7
    std::vector<uint8_t> mods;  // Row-major size*size array (1 = dark module, 0 = light module)

    bool valid() const noexcept { return size > 0 && mods.size() == static_cast<size_t>(size * size); }
    bool at(int x, int y) const noexcept {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        return mods[static_cast<size_t>(y * size + x)] != 0;
    }

    // Renders a crisp self-contained <svg> with standard 4-module white quiet zone.
    std::string to_svg(int quiet_modules = 4) const;
};

// Encodes UTF-8/ASCII text (up to 106 bytes) into an ISO/IEC 18004 QR code at Error Correction Level M (15%).
QrCode encode_qr_code(const std::string& text);

} // namespace ps5buddy
