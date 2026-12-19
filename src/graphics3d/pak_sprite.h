#pragma once
#include "mesh.h"
#include <array>
#include <cstdint>
#include <functional>

namespace s3d::pak {
// Source pixels are straight-alpha ARGB. x/y retain the pak's signed anchor
// offset. Coordinates passed to at(), pixel() and uv() are image-local.
struct Sprite {
    int w = 0, h = 0, x = 0, y = 0;
    std::vector<uint32_t> pixels;
    Sprite() = default;
    Sprite(int width, int height, int dx = 0, int dy = 0)
        : w(std::max(0, width)), h(std::max(0, height)), x(dx), y(dy), pixels(size_t(w)*size_t(h)) {}
    bool empty() const { return pixels.empty(); }
    uint32_t at(int u, int v) const {
        return unsigned(u) < unsigned(w) && unsigned(v) < unsigned(h) ? pixels[index(u,v)] : 0;
    }
    size_t index(int u, int v) const { return size_t(v)*size_t(w)+size_t(u); }
    uint32_t &pixel(int u, int v) { return pixels[index(u,v)]; }
};

struct Region {
    float x = 0, y = 0, layer = 0, sx = 1, sy = 1;
    Vec3 uv(float u, float v) const { return {x + u*sx, y + v*sy, layer}; }
};
using Upload = std::function<Region(const Sprite &)>;
} // namespace s3d::pak
