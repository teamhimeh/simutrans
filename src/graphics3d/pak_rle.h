#pragma once
#include "pak_sprite.h"

namespace s3d::pak {
using Palette = std::array<uint32_t, 31>;

// Native Simutrans runs contain RGB555, 16 owner colours, 15 light colours,
// and a separate range of 31 alpha levels for special colours and RGB343.
inline uint32_t decodePixel(unsigned value, const Palette &palette) {
    if (value < 0x8000) {
        auto expand = [](unsigned n) { n &= 31; return (n << 3) | (n >> 2); };
        return 0xff000000u | (expand(value >> 10) << 16) | (expand(value >> 5) << 8) | expand(value);
    }
    if (value < 0x8020)
        return value < 0x801f ? 0xff000000u | palette[value - 0x8000] : 0;
    value -= 0x8020;
    const unsigned alpha = ((value % 31 + 1) * 8) << 24;
    unsigned i = value / 31;
    if (i < 31) return alpha | palette[i];
    i -= 31;
    if (i >= 1024) return 0;
    return alpha | ((i >> 7) * 255 / 7 << 16) | (((i >> 3) & 15) * 17 << 8) | ((i & 7) * 255 / 7);
}

inline Sprite decode(const uint16_t *data, size_t words, int w, int h, int x, int y,
                     const Palette &palette) {
    if (!data || w < 1 || h < 1 || w > 4096 || h > 4096 || words < 3 * size_t(h)) return {};
    Sprite out(w, h, x, y);
    for (int row = 0; row < h; ++row) {
        int col = 0;
        do {
            if (words < 3) return {};
            // A flagged zero skip (0x8000) changes run type without a gap.
            const int gap = *data++ & 0x7fff;
            const int n = *data++ & 0x7fff;
            // Version 0/1 paks retain the transparent right margin as
            // [skip,0,0] even after their left edge has been cropped.
            if (!n && !*data) {
                words -= 2;
                break;
            }
            col += gap;
            if (col+n > w || size_t(n)+3 > words) return {};
            words -= size_t(n) + 2;
            for (int end = col+n; col < end; ++col)
                out.pixel(col,row) = decodePixel(*data++, palette);
        } while (*data);
        ++data;
        --words;
    }
    return out;
}
} // namespace s3d::pak
