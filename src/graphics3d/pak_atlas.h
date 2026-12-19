#pragma once
#include "pak_sprite.h"

namespace s3d::pak {
// The window and signal codes in image_t::rgbtab cannot collide with
// ordinary RGB555 pixels. Mask before filtering, so lights survive mipmaps
// and averaged roofs and walls do not become emissive.
inline uint32_t nightPixel(uint32_t day) {
    const uint32_t alpha = day & 0xff000000;
    switch (day & 0xffffff) {
    case 0x57656f: case 0xc1b1d1: case 0x4d4d4d: return alpha | 0xd3c380;
    case 0x7f9bf1: return alpha | 0x80c3d3;
    case 0xe3e3ff: return alpha | 0xffffe3;
    case 0xff017f: return alpha | 0xe100e1;
    case 0xffff53: case 0xff211d: case 0x01dd01: case 0x0101ff: return day;
    default: return 0;
    }
}

// Regions never move: even a block cached before another city came into
// view must keep its UVs. Round each allocation (including its gutters) to
// the coarsest mip grid so neighbours cannot bleed through at a distance.
struct Atlas {
    static constexpr int side = 1024, levels = 3, border = 1 << (levels - 1);
    struct Rect {
        int x, y, layer, w, h, contentW, contentH;
        bool lights;
        Region region(const Sprite &s) const {
            // sampler2DArray rounds to the nearest integer. Store half the
            // offset to a neighbouring light mask in the spare fraction.
            float page = float(layer) + (lights ? float(w) / (2*side) : 0.f);
            return {float(x + border) / side, float(y + border) / side, page,
                    float(contentW) / side / float(s.w), float(contentH) / side / float(s.h)};
        }
    };
    struct Shelf { int used, y, h; };
    struct Page { int used = 0; std::vector<Shelf> shelves; };
    std::vector<Page> pages;

    Rect reserve(const Sprite &s, int maxEdge = side - border*2, bool lights = false) {
        maxEdge = std::min(maxEdge, (lights ? side/2 : side)-border*2);
        const float shrink = std::min(1.f, float(maxEdge) / float(std::max({1, s.w, s.h})));
        const int w = std::max(1, int(float(s.w)*shrink)), h = std::max(1, int(float(s.h)*shrink));
        auto pad = [](int n) { return (n + 3*border - 1) & ~(border - 1); };
        Rect r{0, 0, 0, pad(w), pad(h), w, h, lights};
        const int span = lights ? r.w*2 : r.w;
        Shelf *best = nullptr;
        int slack = r.h / 3 + 1;
        for (size_t i = 0; i < pages.size() && slack; ++i)
            for (auto &row : pages[i].shelves)
                if (row.used + span <= side && row.h >= r.h && row.h-r.h < slack) {
                    best = &row;
                    r.layer = int(i);
                    slack = row.h-r.h;
                    if (!slack) break;
                }
        if (!best) {
            size_t i = 0;
            while (i < pages.size() && pages[i].used + r.h > side) ++i;
            if (i == pages.size()) pages.emplace_back();
            Page &page = pages[i];
            r.layer = int(i);
            page.shelves.push_back({0, page.used, r.h});
            page.used += r.h;
            best = &page.shelves.back();
        }
        r.x = best->used;
        r.y = best->y;
        best->used += span;
        return r;
    }

    // RGBA8 with premultiplied alpha keeps foliage edges and thin details
    // bright under bilinear interpolation. The shader restores straight RGB.
    using Texel = std::array<uint8_t, 4>;
    template<typename Write>
    static void fill(const Rect &r, const Sprite &s, Write write, bool lights = false) {
        int w = r.w, h = r.h;
        std::vector<Texel> data(size_t(w)*size_t(h));
        auto source = [](int p, int span, int dim) {
            return (2*std::clamp(p-border, 0, span-1) + 1)*dim / (2*span);
        };
        for (int y = 0; y < h; ++y) {
            int v = source(y, r.contentH, s.h);
            for (int x = 0; x < w; ++x) {
                auto pixel = s.at(source(x, r.contentW, s.w), v);
                if (lights) pixel = nightPixel(pixel);
                unsigned a = pixel >> 24;
                auto channel = [=](int shift) { return uint8_t((((pixel >> shift)&255)*a + 127)/255); };
                data[size_t(y*w+x)] = {channel(16), channel(8), channel(0), uint8_t(a)};
            }
        }
        for (int l = 0; ; ++l) {
            write(l, w, h, data.data());
            if (l+1 == levels) break;
            for (int y = 0; y < h; y += 2)
                for (int x = 0; x < w; x += 2) {
                    const size_t p = size_t(y*w+x), q = p+size_t(w);
                    auto &dst = data[size_t((y/2)*(w/2)+x/2)];
                    for (size_t c = 0; c < 4; ++c)
                        dst[c] = uint8_t((data[p][c]+data[p+1][c]+data[q][c]+data[q+1][c]+2)/4);
                }
            w /= 2;
            h /= 2;
        }
    }
};
} // namespace s3d::pak
