#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace s3d {
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3 operator*(float f) const { return {x * f, y * f, z * f}; }
};
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 normalize(Vec3 a) {
    float l = std::sqrt(dot(a, a));
    return l > 1e-8f ? a * (1 / l) : Vec3{};
}
struct Mat4 {
    float m[16] = {};
};
inline Mat4 identity() {
    Mat4 r;
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1;
    return r;
}
inline Mat4 mul(const Mat4 &a, const Mat4 &b) {
    Mat4 r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            for (int k = 0; k < 4; k++)
                r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
    return r;
}
inline Mat4 perspective(float fov, float aspect, float nearZ, float farZ) {
    Mat4 r;
    float f = 1 / std::tan(fov / 2);
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (farZ + nearZ) / (nearZ - farZ);
    r.m[11] = -1;
    r.m[14] = 2 * farZ * nearZ / (nearZ - farZ);
    return r;
}
inline Mat4 ortho(float left, float right, float bottom, float top, float nearZ, float farZ) {
    Mat4 r = identity();
    r.m[0] = 2 / (right - left);
    r.m[5] = 2 / (top - bottom);
    r.m[10] = -2 / (farZ - nearZ);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    r.m[14] = -(farZ + nearZ) / (farZ - nearZ);
    return r;
}
inline Mat4 lookAlong(Vec3 eye, Vec3 direction, Vec3 up) {
    Vec3 f = normalize(direction), s = normalize(cross(f, up)), u = cross(s, f);
    Mat4 r = identity();
    r.m[0] = s.x;
    r.m[4] = s.y;
    r.m[8] = s.z;
    r.m[1] = u.x;
    r.m[5] = u.y;
    r.m[9] = u.z;
    r.m[2] = -f.x;
    r.m[6] = -f.y;
    r.m[10] = -f.z;
    r.m[12] = -dot(s, eye);
    r.m[13] = -dot(u, eye);
    r.m[14] = dot(f, eye);
    return r;
}
inline Mat4 lookAt(Vec3 eye, Vec3 at, Vec3 up) {
    return lookAlong(eye, at - eye, up);
}
inline Vec3 project(Vec3 p, const Mat4 &m) {
    float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
    if (std::abs(w) < 1e-6f)
        return {0, 0, 1000};
    return {(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12]) / w,
            (m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13]) / w,
            (m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]) / w};
}
struct Ray {
    Vec3 origin, dir;
};
// Clip a ray to a row of unit tiles in the XZ plane. Keep both neighbours
// at grid lines, in the original picking order, for slopes and stacked ways.
inline bool rayTileRow(const Ray &ray, int z, int &x0, int &x1) {
    constexpr double pad = .0001;
    double enter = 0, leave = 1e9;
    const double near = double(z) - ray.origin.z - pad;
    const double far = double(z + 1) - ray.origin.z + pad;
    if (ray.dir.z == 0) {
        if (near > 0 || far < 0) return false;
    } else {
        const double a = near / ray.dir.z, b = far / ray.dir.z;
        enter = std::max(enter, std::min(a, b));
        leave = std::min(leave, std::max(a, b));
        if (leave < enter) return false;
    }
    const double a = ray.origin.x + enter * ray.dir.x;
    const double b = ray.origin.x + leave * ray.dir.x;
    x0 = std::max(x0, int(std::floor(std::min(a, b) - pad)));
    x1 = std::min(x1, int(std::floor(std::max(a, b) + pad)) + 1);
    return x0 < x1;
}
inline float rayTriangle(Ray r, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 e1 = b - a, e2 = c - a, p = cross(r.dir, e2);
    float det = dot(e1, p);
    if (std::abs(det) < 1e-7f)
        return -1;
    float inv = 1 / det;
    Vec3 t = r.origin - a;
    float u = dot(t, p) * inv;
    if (u < 0 || u > 1)
        return -1;
    Vec3 q = cross(t, e1);
    float v = dot(r.dir, q) * inv;
    if (v < 0 || u + v > 1)
        return -1;
    float d = dot(e2, q) * inv;
    return d > 0 ? d : -1;
}
// Slab intersection also handles rays parallel to a face and origins inside it.
inline float rayBox(const Ray &r, Vec3 low, Vec3 high) {
    float near = 0, far = 1e9f;
    const float origin[3] = {r.origin.x, r.origin.y, r.origin.z};
    const float direction[3] = {r.dir.x, r.dir.y, r.dir.z};
    const float a[3] = {low.x, low.y, low.z}, b[3] = {high.x, high.y, high.z};
    for (int i = 0; i < 3; i++) {
        if (std::abs(direction[i]) < 1e-8f) {
            if (origin[i] < a[i] || origin[i] > b[i])
                return -1;
        } else {
            float t0 = (a[i] - origin[i]) / direction[i], t1 = (b[i] - origin[i]) / direction[i];
            if (t0 > t1)
                std::swap(t0, t1);
            near = std::max(near, t0);
            far = std::min(far, t1);
            if (near > far)
                return -1;
        }
    }
    return far > 0 ? (near > 0 ? near : far) : -1;
}
struct Camera {
    static constexpr float fov = .82f, exteriorNear = .06f, cabNear = .015f, farClip = 400.f;
    static constexpr float pitchLimit = 1.57079632679f;
    static constexpr float mapMargin = 15.f, maxHeight = 130.f;
    Vec3 eye{32, 26, 62};
    float yaw = -1.5707963f, pitch = -0.61f;
    float verticalFov = fov, roll = 0, nearClip = exteriorNear;
    // Scale focal length, not the eye position. Using the fractional
    // scroll delta makes a gesture independent of SDL's event grouping.
    static constexpr float minFov = .20f, maxFov = 1.50f;
    void zoom(float delta) {
        if (!std::isfinite(delta) || delta == 0) return;
        const float factor = std::exp2(-std::clamp(delta, -32.f, 32.f) / 7.f);
        verticalFov = std::clamp(2 * std::atan(std::tan(verticalFov * .5f) * factor),
                                 minFov, maxFov);
    }
    Vec3 forward() const {
        return {std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw)};
    }
    // Use yaw directly: projecting/normalizing the sight vector degenerates
    // at the poles and makes keyboard speed depend on viewing pitch.
    Vec3 horizontalForward() const { return {std::cos(yaw), 0, std::sin(yaw)}; }
    Vec3 right() const { return {-std::sin(yaw), 0, std::cos(yaw)}; }
    Vec3 viewRight() const {
        const Vec3 r = right();
        return roll == 0 ? r : r * std::cos(roll) + cross(r, forward()) * std::sin(roll);
    }
    Ray ray(float px, float py, float width, float height) const {
        Vec3 f = forward(), r = viewRight(), u = cross(r, f);
        float t = std::tan(verticalFov / 2);
        return {eye, normalize(f + r * ((2 * px / width - 1) * width / height * t) +
                               u * ((1 - 2 * py / height) * t))};
    }
    Mat4 projection(float aspect) const {
        return perspective(verticalFov, aspect, nearClip, farClip);
    }
    Mat4 vp(float aspect) const {
        // For CPU frustum tests and UI coordinates. Adding and subtracting a
        // unit vector at a large map coordinate quantises the viewing angle.
        const auto f = forward();
        return mul(projection(aspect), lookAlong(eye, f, cross(viewRight(), f)));
    }
};
} // namespace s3d
