#pragma once
#include "visibility.h"

namespace s3d {
// Source colours are packed into an exactly representable 24-bit integer.
// Alias descriptors share the mesh, including the lower detail version.
struct PaintSwap {
    Vec3 replacement;
    float source = -1;
    void parse(const std::string &pair) {
        if (pair == "-")
            return;
        if (pair.size() != 13 || pair[6] != ':' ||
            pair.find_first_not_of("0123456789abcdefABCDEF:") != std::string::npos ||
            pair.find(':') != 6 || pair.rfind(':') != 6)
            throw std::runtime_error("Expected RRGGBB:RRGGBB colour pair");
        source = float(std::stoul(pair.substr(0, 6), nullptr, 16));
        replacement = color(unsigned(std::stoul(pair.substr(7), nullptr, 16)));
    }
};
struct Livery {
    PaintSwap body, stripe;
    bool active() const { return body.source >= 0 || stripe.source >= 0; }
    // Keep GUI previews in sync with the instanced vertex shader.
    Vec3 apply(Vec3 rgb) const {
        const auto channel = [](float c) {
            return unsigned(std::clamp(c, 0.f, 1.f) * 255.f + .5f);
        };
        const float key = float((channel(rgb.x) << 16) | (channel(rgb.y) << 8) | channel(rgb.z));
        return key == body.source ? body.replacement
               : key == stripe.source ? stripe.replacement : rgb;
    }
};
// Bits 0/1 select the leading/trailing ends of a consist. Bit 2 means
// that local +Z points opposite travel, including the pak's fixed yaw.
inline void resolveTrainLamp(Vertex &v, unsigned ends) {
    const int kind = int(v.mat.z);
    if ((kind < RailLamp || kind > RailTail) && kind != RailWarm) return;
    const bool forward = (v.tex.z > 0) != bool(ends & 4);
    const bool head = forward && (ends & 1) && kind != RailTail;
    const bool tail = !forward && (ends & 2) && kind != RailHead && kind != RailWarm;
    v.mat = material(head || tail ? Emissive : Glass);
    v.c = color(head ? (kind == RailWarm ? 0xffb635 : 0xfff5d8) : tail ? 0xff2011 : 0x363c3e);
}
// Seven vec4s. Factor the linear part into a rotation and three scales so
// normals can use the inverse transpose without inverting a matrix per vertex.
struct InstancePose {
    Vec3 x;
    float sx;
    Vec3 y;
    float sy;
    Vec3 z;
    float sz;
    Vec3 offset;
    float hidden = 0; // positive for ghost scenery, negative for vehicle state
    Vec3 tint;
    float tintWeight = 0;
    Livery livery;
    InstancePose(Vec3 pos, Vec3 scale, float angle)
        : sx(scale.x), y{0, 1, 0}, sy(scale.y), sz(scale.z), offset(pos) {
        const float c = std::cos(angle), s = std::sin(angle);
        x = {c, 0, -s};
        z = {s, 0, c};
    }
    void setDoors(unsigned sides, float amount) {
        // Bits 0..2 retain the train lamps. Bits 3/4 select local -X/+X.
        // Leave half a unit of headroom so rounding never carries into a bit.
        hidden -= float(sides * 8) + amount * .5f;
    }
    void tilt(Vec3 pivot, Vec3 forward, float rise) {
        if (rise == 0)
            return;
        const float c = 1.f / std::sqrt(1.f + rise * rise), s = c * rise;
        const auto rotate = [&](Vec3 v) {
            const float d = dot(v, forward);
            Vec3 r = v + forward * (d * (c - 1.f) - s * v.y);
            r.y = v.y * c + s * d;
            return r;
        };
        offset = pivot + rotate(offset - pivot);
        x = rotate(x);
        y = rotate(y);
        z = rotate(z);
    }
    Vec3 point(Vec3 p) const { return offset + (x * (sx * p.x) + y * (sy * p.y) + z * (sz * p.z)); }
    MeshRange bounds(const MeshRange &local) const {
        // Transform the support point on each axis instead of enumerating
        // the mesh again. This also covers banked aircraft and pitched buses.
        const Vec3 half = (local.high - local.low) * .5f;
        const Vec3 center = point(local.low + half);
        const auto absolute = [](Vec3 v) {
            return Vec3{std::abs(v.x), std::abs(v.y), std::abs(v.z)};
        };
        const Vec3 r =
            absolute(x) * (sx * half.x) + absolute(y) * (sy * half.y) + absolute(z) * (sz * half.z);
        return {local.count, center - r, center + r};
    }
};
constexpr int poseVectors = 7;
static_assert(sizeof(InstancePose) == 4 * poseVectors * sizeof(float), "Unexpected GPU instance stride");
} // namespace s3d
