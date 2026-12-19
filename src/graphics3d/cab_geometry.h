#pragma once
#include "mesh.h"

namespace s3d {
enum class CabKind { Road, Rail, Aircraft, Ship };

// Cabin parts use metres and their own material shader. Keep their surface IDs
// separate from the OBJ material namespace.
enum CabFinish { Vinyl = 32, Leather, Seal, Satin, Wood, Fabric, Lacquer, DialGlass };
inline Vec3 cabMat(CabFinish finish) {
    switch (finish) {
    case Leather:
        return {.54f, 0, float(finish)};
    case Seal:
        return {.75f, 0, float(finish)};
    case Satin:
        return {.32f, .79f, float(finish)};
    case Wood:
        return {.38f, 0, float(finish)};
    case Fabric:
        return {.92f, 0, float(finish)};
    case Lacquer:
        return {.29f, .1f, float(finish)};
    case DialGlass:
        return {.18f, 0, float(finish)};
    default:
        return {.56f, 0, float(finish)};
    }
}
namespace cab_detail {
constexpr float tau = 6.28318530718f;
struct Sample {
    Vec3 p, n;
};
inline void patch(Mesh &m, Sample a, Sample b, Sample c, Sample d, Vec3 col, Vec3 mat) {
    auto vertex = [=](Sample s) -> Vertex { return {s.p, s.n, col, mat, s.p}; };
    const auto va = vertex(a), vb = vertex(b), vc = vertex(c), vd = vertex(d);
    m.insert(m.end(), {va, vb, vc, va, vc, vd});
}
} // namespace cab_detail

// Round all twelve edges and the eight corners by projecting the boundary
// of a subdivided cuboid onto a smaller cuboid expanded by a sphere.
inline void cabBox(Mesh &m, Vec3 center, Vec3 size, float radius, Vec3 col,
                   Vec3 mat = cabMat(Vinyl), int steps = 2) {
    const float r = std::min(radius, .499f * std::min({size.x, size.y, size.z}));
    if (r <= 0) {
        box(m, center, size, col, mat);
        return;
    }
    const Vec3 axis[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Vec3 core = size * .5f - Vec3{r, r, r};
    steps = std::clamp(steps, 1, 12);
    const int end = steps * 2 + 1;
    auto coordinate = [&](int i, float extent) {
        const float t = float(steps - std::min(i, end - i)) / float(steps);
        return (i <= steps ? -1.f : 1.f) * (extent + r * t);
    };
    for (int k = 0; k < 3; ++k)
        for (float sign : {-1.f, 1.f}) {
            const Vec3 u = axis[(k + 1) % 3], v = axis[(k + 2) % 3], n = axis[k] * sign;
            auto sample = [&](int i, int j) -> cab_detail::Sample {
                const Vec3 p = n * (dot(core, axis[k]) + r) +
                               u * (sign * coordinate(i, dot(core, u))) +
                               v * coordinate(j, dot(core, v));
                const Vec3 q{std::clamp(p.x, -core.x, core.x), std::clamp(p.y, -core.y, core.y),
                             std::clamp(p.z, -core.z, core.z)};
                const auto normal = normalize(p - q);
                return {center + q + normal * r, normal};
            };
            for (int i = 0; i < end; ++i)
                for (int j = 0; j < end; ++j)
                    cab_detail::patch(m, sample(i, j), sample(i + 1, j), sample(i + 1, j + 1),
                                      sample(i, j + 1), col, mat);
        }
}

// Rounded rectangle with a rolled edge on the +Z face. The back sits
// flush on the carrier panel. Surface coordinates stay in object space.
inline void cabPanel(Mesh &m, Vec3 center, Vec3 size, float radius, Vec3 col,
                     Vec3 mat = cabMat(Vinyl), int steps = 5) {
    const float r = std::min(radius, .499f * std::min(size.x, size.y));
    if (r <= 0) {
        box(m, center, size, col, mat);
        return;
    }
    const float fillet = std::min({.0032f, .56f * r, .45f * size.z});
    steps = std::clamp(steps, 1, 32);
    const int count = 4 * (steps + 1);
    auto sample = [&](int i, int layer) -> cab_detail::Sample {
        const int corner = i / (steps + 1);
        const float angle =
            (float(corner) + float(i % (steps + 1)) / float(steps)) * (cab_detail::tau * .25f);
        const float bevel = float(std::max(0, layer - 1)) * (cab_detail::tau * .125f);
        const Vec3 n{std::cos(angle), std::sin(angle), 0};
        const Vec3 origin{(corner == 0 || corner == 3 ? 1.f : -1.f) * (size.x * .5f - r),
                          (corner < 2 ? 1.f : -1.f) * (size.y * .5f - r),
                          layer == 0 ? -size.z * .5f : size.z * .5f - fillet};
        Vec3 normal = n * std::cos(bevel) + Vec3{0, 0, std::sin(bevel)};
        return {center + origin + n * (r - fillet) + normal * fillet, normal};
    };
    for (int i = 0; i < count; ++i) {
        const int j = (i + 1) % count;
        for (int k = 0; k < 3; ++k)
            cab_detail::patch(m, sample(i, k), sample(j, k), sample(j, k + 1), sample(i, k + 1),
                              col, mat);
        triangle(m, center + Vec3{0, 0, size.z * .5f}, sample(i, 3).p, sample(j, 3).p, col, mat);
        triangle(m, center - Vec3{0, 0, size.z * .5f}, sample(j, 0).p, sample(i, 0).p, col, mat);
    }
}

inline void cabRod(Mesh &m, Vec3 a, Vec3 b, float radius, Vec3 col, Vec3 mat = cabMat(Vinyl),
                   int sides = 16) {
    const auto n = normalize(b - a);
    if (dot(n, n) < .5f || radius <= 0)
        return;
    const auto u = normalize(cross(n, std::abs(n.y) < .9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    const auto v = cross(n, u);
    auto radial = [&](int i) {
        const float t = cab_detail::tau * float(i % sides) / float(sides);
        return u * std::cos(t) + v * std::sin(t);
    };
    for (int i = 0; i < sides; ++i) {
        const auto r = radial(i), s = radial(i + 1);
        const auto ar = a + r * radius, as = a + s * radius, br = b + r * radius,
                   bs = b + s * radius;
        cab_detail::patch(m, {ar, r}, {as, s}, {bs, s}, {br, r}, col, mat);
        triangle(m, a, as, ar, col, mat);
        triangle(m, b, br, bs, col, mat);
    }
}
inline void cabRing(Mesh &m, Vec3 center, float major, float minor, Vec3 col,
                    Vec3 mat = cabMat(Vinyl), int segments = 48, int sides = 8) {
    auto sample = [&](int i, int j) -> cab_detail::Sample {
        const float a = cab_detail::tau * float(i % segments) / float(segments);
        const float b = cab_detail::tau * float(j % sides) / float(sides);
        const Vec3 dir{std::cos(a), std::sin(a), 0};
        const Vec3 normal = dir * std::cos(b) + Vec3{0, 0, std::sin(b)};
        return {center + dir * major + normal * minor, normal};
    };
    for (int i = 0; i < segments; ++i)
        for (int j = 0; j < sides; ++j)
            cab_detail::patch(m, sample(i, j), sample(i + 1, j), sample(i + 1, j + 1),
                              sample(i, j + 1), col, mat);
}
} // namespace s3d
