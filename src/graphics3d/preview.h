#pragma once
#include "mesh.h"

namespace s3d {
// Fit the actual silhouette, including long vehicles and tall buildings, to
// any GUI aspect ratio without tying the preview to the main world's camera.
inline Mat4 previewProjection(const Mesh &mesh, float aspect, float yaw, float pitch) {
    Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    for (const auto &v : mesh) {
        low = {std::min(low.x, v.p.x), std::min(low.y, v.p.y), std::min(low.z, v.p.z)};
        high = {std::max(high.x, v.p.x), std::max(high.y, v.p.y), std::max(high.z, v.p.z)};
    }
    const Vec3 center = (low + high) * .5f;
    const float radius = std::max(.2f, std::sqrt(dot(high - low, high - low)) * .5f);
    const Vec3 direction{std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                         std::cos(pitch) * std::cos(yaw)};
    const Mat4 view = lookAt(center + direction * (radius * 3 + 2), center, {0, 1, 0});
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    for (const auto &v : mesh) {
        const Vec3 p = project(v.p, view);
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        bottom = std::min(bottom, p.y);
        top = std::max(top, p.y);
    }
    float hw = std::max(.08f, (right - left) * .5f) * 1.14f;
    float hh = std::max(.08f, (top - bottom) * .5f) * 1.14f;
    hw = std::max(hw, hh * aspect);
    hh = std::max(hh, hw / aspect);
    const float cx = (left + right) * .5f, cy = (bottom + top) * .5f;
    return mul(ortho(cx - hw, cx + hw, cy - hh, cy + hh, .01f, radius * 6 + 6), view);
}
} // namespace s3d
