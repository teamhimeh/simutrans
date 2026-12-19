#pragma once
#include "cab_geometry.h"
#include <array>

namespace s3d {

// Eye-space metres, looking down -Z. The glazing is open so it never writes
// depth over the landscape. The same aperture defines the seals and the trim.
inline void cabShell(Mesh &mesh, CabKind kind) {
    const bool air = kind == CabKind::Aircraft, rail = kind == CabKind::Rail;
    const bool ship = kind == CabKind::Ship, road = kind == CabKind::Road;
    const Vec3 trim = color(air ? 0x606d7c : rail ? 0x557068 : ship ? 0x865234 : 0x50555a);
    const Vec3 lining = color(air ? 0xa7afbf : rail ? 0xbac3ba : ship ? 0xd2cbbf : 0xb7b5ae);
    const Vec3 post = air ? trim : ship ? color(0xddd6c2) : lining;
    const Vec3 rubber = color(0x16191e), slate = color(0x31353a), silver = color(0xa8aeb2);
    const Vec3 skin = cabMat(ship ? Wood : rail ? Lacquer : Vinyl);
    const Vec3 metal = cabMat(Satin), seal = cabMat(Seal), vinyl = cabMat(Vinyl);
    const float side = air ? .925f : .874f;
    const float sill = air ? -.76f : -.62f;
    const float bottom = air ? -.67f : -.531f;
    const float top = air ? .255f : rail ? .393f : ship ? .444f : .398f;
    const float radius = rail ? .119f : road ? .144f : air ? .075f : .060f;
    // Aircraft windscreens slope toward the pilot. The wheelhouse has a
    // slight reverse rake to reduce reflections from the instruments.
    const float depth = air ? .986f : ship ? .874f : .955f;
    const float rake = air ? .306f : rail ? .041f : ship ? -.092f : .104f;
    const float wrap = road ? .088f : air ? .062f : .028f;
    auto glass = [&](float x, float y) { return -depth + rake * (y - bottom) + wrap * x * x; };
    const float foot = air ? .854f : ship ? .773f : .819f;
    const float crown = air ? .558f : rail ? .778f : ship ? .839f : .713f;
    const float slope = (crown - foot) / (top - bottom);
    auto width = [&](float y) { return foot + slope * (y - bottom); };

    // Cross section from the rubber lip on the glass to the upholstered
    // return. Retain the undercut and the thin bead between the two gaskets.
    struct Profile {
        float out, relief;
        Vec3 tint, mat;
    };
    // clang-format off
    const Profile mould[] = {
        { .006f, -.018f, rubber, seal}, { .000f, -.011f, rubber, seal},
        {-.002f, -.003f, rubber, seal}, { .000f,  .002f, rubber, seal},
        { .004f,  .005f, rubber, seal}, { .010f,  .005f, slate, seal},
        { .012f,  .001f, rubber, seal}, { .015f,  .001f, rubber, seal},
        { .017f,  .008f, silver, metal}, { .020f,  .009f, slate, seal},
        { .022f,  .006f, rubber, seal}, { .025f,  .006f, post * .74f, vinyl},
        { .027f,  .014f, post, vinyl}, { .032f,  .020f, post, vinyl},
        { .039f,  .022f, post, vinyl}, { .055f,  .021f, post, vinyl},
        { .063f,  .018f, post, vinyl}, { .068f,  .012f, post * .82f, vinyl},
        { .071f,  .003f, slate, seal}, { .072f, -.008f, slate, seal},
        { .081f, -.010f, rubber, seal},
    };
    // clang-format on
    constexpr size_t last = sizeof(mould) / sizeof(mould[0]) - 1;
    for (float sign : {-1.f, 1.f}) {
        // Sweep one continuous section around both radiused corners. Smooth
        // normals follow the changing rake and the rolled edges of the seals.
        std::array<cab_detail::Sample, last + 1> prev;
        bool first = true;
        auto sweep = [&](float x, float y, float nx, float ny) {
            decltype(prev) row;
            for (size_t i = 0; i <= last; ++i) {
                float px = x + nx * mould[i].out, py = y + ny * mould[i].out;
                // Flare the outer skirt into the sill and the roof at the
                // corners, leaving the inside radius of the aperture intact.
                if (i == last) {
                    px += nx * (1 - nx) * radius;
                    py += ny * ((1 - std::abs(ny)) * radius + (ny < 0 ? .021f : .0f));
                }
                row[i].p = {sign * px, py, glass(px, py) + mould[i].relief};
            }
            const float dx = slope * nx - ny;
            const Vec3 tangent{dx, nx, rake * nx + wrap * 2.f * x * dx};
            for (size_t i = 0; i <= last; ++i) {
                Vec3 across = row[std::min(i + 1, last)].p - row[i ? i - 1 : 0].p;
                across.x *= sign;
                row[i].n = normalize(cross(across, tangent));
                row[i].n.x *= sign;
            }
            if (!first) {
                for (size_t i = 0; i < last; ++i) {
                    auto b = prev[i + 1], d = row[i];
                    if (sign < 0)
                        std::swap(b, d);
                    cab_detail::patch(mesh, prev[i], b, row[i + 1], d, mould[i].tint, mould[i].mat);
                }
            }
            prev = row;
            first = false;
        };
        constexpr int steps = 10;
        for (int i = 0; i < steps; ++i)
            sweep((width(bottom) - radius) * float(i) / steps, bottom, 0, -1);
        for (int i = -steps; i <= steps; ++i) {
            const float a = float(i) * 1.57079633f / steps;
            const float nx = std::cos(a), ny = std::sin(a);
            const float y = i <= 0 ? bottom + radius * (1 + ny) : top - radius * (1 - ny);
            sweep(width(y) + radius * (nx - 1), y, nx, ny);
            if (i == 0)
                sweep(width(top - radius), top - radius, 1, 0);
        }
        for (int i = steps - 1; i >= 0; --i)
            sweep((width(top) - radius) * float(i) / steps, top, 0, 1);

        for (float y : {bottom + radius + .022f, top - radius - .022f}) {
            const float x = width(y) + .047f;
            const Vec3 seat{sign * x, y, glass(x, y) + .020f};
            const Vec3 out = normalize({-sign * .119f, -rake, 1});
            cabRod(mesh, seat, seat + out * .003f, .008f, slate, seal, 12);
            cabRod(mesh, seat + out * .002f, seat + out * .004f, .0057f, silver, metal, 12);
            cabRod(mesh, seat + out * .003f, seat + out * .0044f, .0025f, rubber, seal, 6);
        }
        // Parked blade, spring carrier and pivot, tucked below the sightline.
        const float bladeY = bottom + (air ? .069f : .065f);
        auto wiper = [&](float u, float lift, float offset) {
            const float x = sign * (.085f + .63f * u);
            const float y = bladeY + .019f * u + lift;
            return Vec3{x, y, glass(x, y) - offset};
        };
        const auto hinge = wiper(.52f, -.008f, .023f);
        const auto pivot = wiper(.97f, -.077f, .034f);
        for (int i = 0; i < 8; ++i) {
            const float t = float(i) * .125f;
            cabRod(mesh, wiper(t, 0, .004f), wiper(t + .125f, 0, .004f), .005f, rubber, seal, 8);
        }
        for (float u : {.23f, .81f})
            cabRod(mesh, wiper(u, 0, .004f), hinge, .004f, slate, metal, 8);
        cabRod(mesh, pivot, hinge, .007f, slate, metal, 10);
        cabRod(mesh, hinge, hinge + Vec3{0, 0, .016f}, .011f, rubber, seal, 12);

        // Door trim, drop window channel, padded armrest and grab handle.
        const auto pos = [&](float inset, float y, float z) {
            return Vec3{sign * (side - inset), y, z};
        };
        box(mesh, pos(0, sill - .50f, .26f), {.081f, 1.04f, 2.49f}, trim, skin);
        cabBox(mesh, pos(.017f, sill + .022f, .26f), {.108f, .053f, 2.45f}, .019f, post, vinyl);
        cabRod(mesh, pos(.018f, sill + .053f, -.91f), pos(.018f, sill + .053f, 1.36f), .011f,
               rubber, seal, 10);
        const float jamb = air ? .269f : rail ? .49f : .55f;
        cabBox(mesh, pos(.01f, .01f, jamb), {.083f, 1.63f, .098f}, .022f, post, vinyl);
        for (float z : {jamb - .052f, jamb + .052f})
            cabRod(mesh, pos(.017f, sill + .05f, z), pos(.017f, .503f, z), .012f, rubber, seal, 10);
        cabBox(mesh, pos(.045f, sill - .227f, -.127f), {.038f, .396f, 1.25f}, .015f, trim * .73f,
               skin, 1);
        cabBox(mesh, pos(.116f, sill - .187f, .082f), {.144f, .076f, .677f}, .032f, slate,
               cabMat(Leather));
        cabBox(mesh, pos(.066f, sill - .086f, -.369f), {.024f, .081f, .31f}, .011f, rubber, seal,
               1);
        for (float z : {-.468f, -.27f})
            cabRod(mesh, pos(.075f, sill - .086f, z), pos(.13f, sill - .086f, z), .018f, slate,
                   vinyl, 12);
        cabRod(mesh, pos(.127f, sill - .086f, -.482f), pos(.127f, sill - .086f, -.256f), .014f,
               silver, metal, 16);
        cabBox(mesh, pos(.024f, .471f, .26f), {.147f, .119f, 2.38f}, .035f, lining, vinyl);
    }

    // Headliner, sunshade housing, rear bulkhead and ribbed floor mat.
    box(mesh, {0, .59f, .2f}, {2, .15f, 2.62f}, lining, cabMat(Fabric));
    cabBox(mesh, {0, (top + .60f) * .5f + .026f, glass(0, top) + .064f}, {1.85f, .60f - top, .173f},
           .038f, post, vinyl);
    cabRod(mesh, {-.80f, top + .056f, glass(0, top) + .14f},
           {.80f, top + .056f, glass(0, top) + .14f}, .018f, slate, seal);
    box(mesh, {0, -.27f, 1.42f}, {1.93f, 1.72f, .105f}, trim, skin);
    cabBox(mesh, {0, -.045f, 1.364f}, {1.65f, .779f, .068f}, .03f, lining, cabMat(Fabric));
    box(mesh, {0, -1.28f, .24f}, {1.95f, .16f, 2.65f}, rubber, seal);
    box(mesh, {0, sill - .40f, -.85f}, {1.92f, .80f, .29f}, slate, vinyl);
    for (int i = -17; i <= 17; ++i)
        box(mesh, {float(i) * .032f, -1.197f, -.20f}, {.013f, .009f, 1.04f}, slate, seal);
}
} // namespace s3d
