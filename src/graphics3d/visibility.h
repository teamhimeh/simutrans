#pragma once
#include "mesh.h"

namespace s3d {
// Contiguous runs of tiles in the static buffer. Test the actual vertex
// bounds, so a tall tower or a bridge can cast a shadow from off screen.
struct MeshRange {
    int first, count;
    Vec3 low, high;
    MeshRange(int vertices, Vec3 lo, Vec3 hi) : first(0), count(vertices), low(lo), high(hi) {}
    MeshRange(const Mesh &mesh, size_t start)
        : first(int(start)), count(int(mesh.size() - start)), low(mesh[start].p), high(low) {
        for (size_t i = start; i < mesh.size(); i++) {
            const auto &v = mesh[i];
            Vec3 lo = v.p, hi = v.p;
            if (v.mat.z >= rotorSurface) {
                // Decode the same shaft as vertexData in instance_shaders.h.
                // Bound its entire sweep once, before instance scale and tilt.
                const float yaw = (v.mat.z - std::floor(v.mat.z)) * 6.2831853f;
                const float h = std::sqrt(std::max(0.f, 1 - v.tex.z*v.tex.z));
                const Vec3 across{std::cos(yaw), 0, -std::sin(yaw)};
                const Vec3 axis{-across.z*h, v.tex.z, across.x*h};
                const auto pivot = across*v.tex.x + cross(axis, across)*v.tex.y;
                const auto d = v.p - pivot;
                // The vertex follows center + u*cos(angle) + w*sin(angle).
                const auto u = d - axis*dot(axis, d), w = cross(axis, d);
                const Vec3 span{std::hypot(u.x, w.x), std::hypot(u.y, w.y), std::hypot(u.z, w.z)};
                lo = v.p - u - span;
                hi = v.p - u + span;
            }
            low = {std::min(low.x, lo.x), std::min(low.y, lo.y), std::min(low.z, lo.z)};
            high = {std::max(high.x, hi.x), std::max(high.y, hi.y), std::max(high.z, hi.z)};
        }
    }
    bool visible(const Mat4 &vp) const {
        // Inward-facing homogeneous clip planes, extracted row by row.
        for (int axis = 0; axis < 3; axis++)
            for (float sign : {-1.f, 1.f}) {
                const Vec3 n{vp.m[3] + sign * vp.m[axis], vp.m[7] + sign * vp.m[axis + 4],
                             vp.m[11] + sign * vp.m[axis + 8]};
                const Vec3 far{n.x > 0 ? high.x : low.x, n.y > 0 ? high.y : low.y,
                               n.z > 0 ? high.z : low.z};
                if (dot(n, far) + vp.m[15] + sign * vp.m[axis + 12] < -.00001f)
                    return false;
            }
        return true;
    }
};
// Bound all possible receivers between the caster and the lowest point of
// the world. Project each frustum half-space back along the sun ray. Culling
// by just the camera frustum would lose shadows from off-screen buildings.
struct ShadowClip {
    struct Plane { Vec3 n; float w; } plane[6];
    ShadowClip() = default;
    ShadowClip(const Mat4 &vp, float floor) {
        // Same direction as lightMatrix, normalized to a vertical drop of 1.
        const Vec3 ray{52.f/80, -1, -32.f/80};
        int i=0;
        for (int axis=0; axis<3; ++axis)
            for (float sign : {-1.f,1.f}) {
                Vec3 n{vp.m[3]+sign*vp.m[axis],vp.m[7]+sign*vp.m[axis+4],
                       vp.m[11]+sign*vp.m[axis+8]};
                const float travel=std::max(0.f,dot(n,ray));
                // A margin for the largest shadow filter footprint.
                float w=vp.m[15]+sign*vp.m[axis+12] - floor*travel + .35f*std::sqrt(dot(n,n));
                n.y+=travel;
                plane[i++]={n,w};
            }
    }
    bool visible(const MeshRange &box) const {
        for (const auto &[n,w] : plane) {
            Vec3 far{n.x>0 ? box.high.x:box.low.x, n.y>0 ? box.high.y:box.low.y,
                     n.z>0 ? box.high.z:box.low.z};
            if (dot(n,far)+w < -.0001f) return false;
        }
        return true;
    }
};
} // namespace s3d
