#pragma once
#include "mesh.h"

namespace s3d {
// One vehicle clearance occupies the same world space with single or double
// heights. Native tile z, corner deltas and flight levels all count steps.
constexpr float crossingHeight = .45f;
constexpr float tunnelClearance = crossingHeight - .01f;
constexpr float stepHeight(int clearance, int pakFactor) {
    return (clearance ? clearance : pakFactor) == 2 ? crossingHeight * .5f : crossingHeight;
}

// A building has one vertical scale over the whole tile. Respect the low
// end of sloping decks and leave a small gap between the two roof faces.
inline float deckHeadroom(const Vec3 (&deck)[4], float originY, float depth) {
    const float low = std::min({deck[0].y, deck[1].y, deck[2].y, deck[3].y});
    return low - depth - .001f - originY;
}
inline float fitRoofScale(float scale, float modelTop, float room) {
    return modelTop > 0 ? std::min(scale, std::max(0.f, room) / modelTop) : scale;
}

// Matching the tile's base height alone would join different galleries at
// the bottom of a slope. Compare both ends of the common edge.
inline bool sharedTunnelEdge(const Vec3 (&floor)[4], int edge, const Vec3 (&other)[4]) {
    return std::abs(floor[edge].y - other[(edge + 3) % 4].y) < .0001f &&
           std::abs(floor[(edge + 1) % 4].y - other[(edge + 2) % 4].y) < .0001f;
}

// Follow the way slope, including the flat track through a sloping portal.
// Shared floor corners must also be shared by the walls and ceiling.
inline void tunnelLining(Mesh &mesh, const Vec3 (&floor)[4], int walls, bool ceiling, Vec3 tint) {
    const Vec3 clearance{0, tunnelClearance, 0};
    quad(mesh, floor[0], floor[3], floor[2], floor[1], color(0x899087));
    for (int i = 0; i < 4; ++i) {
        if (walls & (1 << i)) {
            const Vec3 a = floor[i], b = floor[(i + 1) % 4];
            quad(mesh, a, b, b + clearance, a + clearance, tint);
        }
    }
    if (ceiling)
        quad(mesh, floor[0] + clearance, floor[1] + clearance, floor[2] + clearance,
             floor[3] + clearance, tint);
}

// Leave the bore open below the roof and join the surrounding slope above
// it. Paired portals omit an inner bank. Cutaway views have no roof.
template<class Strip>
inline void portalTerrain(float a, float b, float floor, int piece, bool ceiling, Strip strip) {
    float from = 0, to = 1;
    const float roof = floor + tunnelClearance;
    if (ceiling && std::min(a,b) < roof && roof < std::max(a,b)) {
        const float cut = (roof-a)/(b-a);
        if (a < b) {
            strip(0, 1, cut, 1);
            to = cut;
        } else {
            strip(0, 1, 0, cut);
            from = cut;
        }
    }
    if (piece != 1) strip(0, .18f, from, to);
    if (piece != 2) strip(.82f, 1, from, to);
}

// Tile corners are clockwise NW, NE, SE, SW. The neighbouring edge runs in
// reverse, so its matching endpoints are edge+3 and edge+2, respectively.
inline void retainingWall(Mesh &mesh, Vec3 a, Vec3 b, float lowerA, float lowerB,
                          Vec3 col = color(0x999b90)) {
    const float da = a.y - lowerA, db = b.y - lowerB;
    if (da <= 0 && db <= 0)
        return;
    Vec3 c{b.x, lowerB, b.z}, d{a.x, lowerA, a.z};
    // Opposing slopes can cross within an edge. Clip at their intersection;
    // clamping each end separately would fill space above the lower terrain
    // and overlap the other tile's wall.
    if (da < 0 || db < 0) {
        const float t = da / (da - db);
        const Vec3 meet = a + (b - a) * t;
        if (da < 0)
            a = d = meet;
        else
            b = c = meet;
    }
    auto face = [&](Vec3 p, Vec3 q, Vec3 r) {
        const auto area = cross(q - p, r - p);
        if (dot(area, area) > 1e-12f)
            triangle(mesh, p, q, r, col, material(Concrete));
    };
    // Outward winding on all four tile edges; tapering ends emit one triangle.
    face(a, b, c);
    face(a, c, d);
}
} // namespace s3d
