#pragma once
#include "math.h"

namespace s3d {
// Simulation connections remain N/E/S/W. A native diagonal joins two edge
// midpoints through the tile corner, rather than visiting the tile centre.
inline int closeDiagonalLeg(int state, int leg) {
    // Native state 1 pairs NW and SE, state 2 pairs NE and SW.
    int first = state == 1 ? 9 : 3;
    return leg == 1 ? first : (15 ^ first);
}
struct WayGeometry {
    int bits;
    Vec3 center{.5f, 0, .5f};
    static Vec3 edge(int k) {
        const Vec3 ends[] = {{.5f, 0, 0}, {1, 0, .5f}, {.5f, 0, 1}, {0, 0, .5f}};
        return ends[k];
    }
    WayGeometry(int ribi, bool diagonal) : bits(ribi ? ribi : 5) {
        if (diagonal && (bits == 3 || bits == 6 || bits == 9 || bits == 12)) {
            center = {};
            for (int k = 0; k < 4; k++)
                if (bits & (1 << k))
                    center = center + edge(k) * .5f;
        }
    }
    Vec3 outward(int k) const { return normalize(edge(k) - center); }
};

// Both tiles use the same miter at their shared boundary. This keeps rail
// gauge and ballast edges joined when a diagonal enters a cardinal section.
inline Vec3 wayJoinSide(Vec3 incoming, Vec3 outgoing) {
    const Vec3 normal = cross(incoming, {0, 1, 0});
    const Vec3 bisector = normalize(normal + cross(outgoing, {0, 1, 0}));
    const float denominator = dot(bisector, normal);
    return denominator > .1f ? bisector * (1.f / denominator) : normal;
}
} // namespace s3d
