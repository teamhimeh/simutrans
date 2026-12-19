#pragma once
#include "cab_geometry.h"

namespace s3d {
// Metres in the inclined instrument panel frame. Keep the controls below the
// forward sightline; the hub and lever gates come into view when looking down.
inline void cabControls(Mesh &mesh, CabKind kind) {
    constexpr float tau = 6.28318530718f;
    const Vec3 graphite = color(0x292e32), dark = color(0x16191d), silver = color(0xbfc6c8);
    const Vec3 steel = cabMat(Satin), leather = cabMat(Leather), rubber = cabMat(Seal);
    const auto radial = [](float a) { return Vec3{std::cos(a), std::sin(a), 0}; };
    const auto pin = [&](Vec3 p, float r, Vec3 c) {
        cabRod(mesh, p, p + Vec3{0, 0, .002f}, r, c, steel, 12);
        box(mesh, p + Vec3{0, 0, .0021f}, {r * 1.35f, .001f, .0004f}, dark, rubber);
    };
    // A telescoping column with a moulded boot and machined retaining rings.
    const auto column = [&](float y, float z) {
        cabRod(mesh, {0, y, -.009f}, {0, y, z}, .029f, graphite, rubber, 32);
        for (int i = 0; i < 5; ++i)
            cabRing(mesh, {0, y, .009f + .011f * float(i)}, .046f - .004f * float(i), .0064f, dark,
                    rubber, 32, 6);
        cabRod(mesh, {0, y, .068f}, {0, y, .074f}, .031f, silver, steel, 32);
        cabRod(mesh, {0, y, z - .048f}, {0, y, z}, .046f, graphite, rubber, 32);
    };
    if (kind == CabKind::Road) {
        constexpr float y = -.258f, radius = .197f;
        const Vec3 hub{0, y, .179f};
        column(y, hub.z);
        cabRing(mesh, hub, radius, .0195f, graphite, leather, 128, 18);

        // Stitched inner seam. Sink the cord very slightly into the grain
        // and stitch over it, following the curvature of the leather wrap.
        cabRing(mesh, hub + Vec3{0, 0, .0155f}, radius - .012f, .0009f, dark, rubber, 128, 5);
        for (int i = 0; i < 160; ++i) {
            const float angle = tau * float(i) / 160.f;
            const Vec3 r = radial(angle), tangent{-r.y, r.x, 0};
            const Vec3 a = hub + r * .183f + Vec3{0, 0, .0142f};
            const Vec3 b = hub + r * .188f + Vec3{0, 0, .018f};
            quad(mesh, a - tangent * .0027f, b + tangent * .0014f, b + tangent * .0027f,
                 a - tangent * .0014f, color(0x9b9690), cabMat(Fabric));
        }
        for (float s : {-1.f, 1.f}) {
            // Lower spokes leave an open V below the horn pad. The upper
            // pair flare into contoured thumb rests on the leather rim.
            const auto spoke = [&](float startX, float endX, float rise, float depth, float width,
                                   float thickness, Vec3 c, Vec3 mat) {
                const size_t begin = mesh.size();
                cabBox(mesh, {}, {endX - startX, width, thickness},
                       std::min(.008f, thickness * .42f), c, mat, 2);
                const float slope = rise / (endX - startX);
                for (size_t k = begin; k < mesh.size(); ++k) {
                    Vertex &v = mesh[k];
                    const float x = v.p.x + (endX + startX) * .5f;
                    // Rotate the opposite spoke through 180° around Y so
                    // both retain their outward winding after the shear.
                    v.p = {s * x, y + v.p.y + slope * (x - startX), s * v.p.z + depth};
                    v.n = normalize({s * (v.n.x - slope * v.n.y), v.n.y, s * v.n.z});
                    v.tex = v.p;
                }
            };
            spoke(.029f, .082f, -.167f, .17f, .067f, .028f, graphite, leather);
            spoke(.052f, .194f, .022f, .171f, .056f, .038f, graphite, leather);
            spoke(.079f, .167f, .014f, .191f, .039f, .012f, color(0x828b91), steel);
            cabBox(mesh, {s * .173f, y + .027f, .176f}, {.039f, .084f, .041f}, .018f, graphite,
                   leather, 3);
            cabPanel(mesh, {s * .125f, y + .013f, .198f}, {.061f, .032f, .008f}, .006f, dark,
                     rubber);
            for (float key : {-1.f, 1.f}) {
                const float x = s * (.125f + key * .014f);
                cabPanel(mesh, {x, y + .013f, .202f}, {.025f, .024f, .005f}, .004f, color(0x40474a),
                         rubber, 3);
                box(mesh, {x, y + .013f, .2046f}, {.011f, .0017f, .0004f}, silver);
                if (key > 0)
                    box(mesh, {x, y + .013f, .2046f}, {.0017f, .010f, .0004f}, silver);
            }

            // Column stalks, knurled selector collars and index marks.
            const Vec3 tip{s * .225f, y + .108f, .103f};
            cabRod(mesh, {0, y, .089f}, tip, .008f, graphite, rubber);
            cabRod(mesh, tip, tip + Vec3{s * .044f, 0, 0}, .015f, graphite, rubber, 24);
            for (float d : {.006f, .025f, .031f, .037f})
                cabRod(mesh, tip + Vec3{s * d, 0, 0}, tip + Vec3{s * (d + .002f), 0, 0}, .0156f,
                       d < .01f ? silver : dark, rubber, 24);
            box(mesh, tip + Vec3{s * .016f, 0, .015f}, {.007f, .002f, .0005f}, silver);
        }
        cabPanel(mesh, {0, y, .184f}, {.193f, .141f, .039f}, .039f, graphite, leather, 8);
        cabPanel(mesh, {0, y, .205f}, {.178f, .125f, .012f}, .035f, dark, rubber, 8);
        cabPanel(mesh, {0, y, .212f}, {.173f, .12f, .018f}, .034f, color(0x373b3e), leather, 8);
        cabRing(mesh, {0, y, .222f}, .024f, .0019f, silver, steel);
        cabRod(mesh, {0, y, .22f}, {0, y, .223f}, .021f, dark, cabMat(Lacquer), 32);
        for (int i = -1; i <= 1; ++i)
            cabPanel(mesh, {0, y + .007f * float(i), .2235f},
                     {i == 0 ? .033f : .023f, .003f, .001f}, .001f, silver, steel, 2);
    } else if (kind == CabKind::Rail) {
        // Traction controller and brake valve on separate cast pedestals.
        // The notched quadrant sits behind the travel of each handle.
        for (float s : {-1.f, 1.f}) {
            const bool brake = s > 0;
            const Vec3 base{s * .367f, -.169f, 0};
            cabPanel(mesh, base, {.174f, .182f, .016f}, .019f, dark, rubber);
            cabPanel(mesh, base + Vec3{0, 0, .011f}, {.166f, .175f, .019f}, .017f, color(0x556264),
                     cabMat(Lacquer));
            for (float x : {-.069f, .069f})
                for (float y : {-.072f, .072f})
                    pin(base + Vec3{x, y, .020f}, .004f, silver);
            cabRod(mesh, base, base + Vec3{0, 0, .029f}, .071f, graphite, rubber, 48);
            cabRing(mesh, base + Vec3{0, 0, .029f}, .071f, .003f, silver, steel, 48, 8);
            cabRing(mesh, base + Vec3{0, 0, .03f}, .051f, .002f, dark, rubber);
            const int notches = brake ? 9 : 6;
            for (int i = 0; i <= notches; ++i) {
                const float angle = 1.5708f + s * (float(i) / float(notches) - .5f) * 2.55f;
                const Vec3 r = radial(angle), n{-r.y * .002f, r.x * .002f, 0};
                const Vec3 a = base + r * .055f + Vec3{0, 0, .0295f};
                const Vec3 b = a + r * .011f;
                quad(mesh, a - n, b - n, b + n, a + n,
                     i == notches && brake ? color(0xe36b40) : color(0xe3dfca));
            }
            const Vec3 end = base + Vec3{0, 0, .079f};
            cabRod(mesh, base, end, .032f, color(0x647074), steel, 36);
            cabRing(mesh, end, .03f, .003f, silver, steel);
            cabRod(mesh, end, end + Vec3{0, 0, .067f}, .013f, silver, steel);
            const Vec3 handle = end + Vec3{-.022f * s, .044f, .112f};
            cabRod(mesh, end + Vec3{0, 0, .046f}, handle, .015f, silver, steel, 24);
            if (brake) {
                cabBox(mesh, handle, {.046f, .087f, .05f}, .022f, color(0x733122), cabMat(Lacquer),
                       4);
                pin(handle + Vec3{0, .011f, .024f}, .005f, color(0xc89d66));
            } else {
                cabBox(mesh, handle, {.139f, .043f, .042f}, .017f, dark, rubber, 4);
                for (float side : {-1.f, 1.f}) {
                    cabRod(mesh, handle + Vec3{.056f * side, 0, 0},
                           handle + Vec3{.061f * side, 0, 0}, .022f, silver, steel, 24);
                }
                cabPanel(mesh, handle + Vec3{0, .009f, .021f}, {.091f, .012f, .005f}, .003f,
                         color(0x495155), rubber);
            }
        }
    } else if (kind == CabKind::Aircraft) {
        constexpr float y = -.237f;
        column(y, .168f);
        // Curved cast yoke, swept from the spindle up to the two handgrips.
        for (float s : {-1.f, 1.f}) {
            const auto point = [=](float t, float a) {
                const float u = 1.f - t;
                const Vec3 p{s * .161f * (1 - u * u), y - .029f * u * t + .07f * t * t,
                             .17f + .038f * t * t};
                const Vec3 tangent = normalize({s * .322f * u, -.029f + .198f * t, .076f * t});
                const Vec3 up = normalize(cross({0, 0, s}, tangent));
                const Vec3 front = cross(tangent, up) * s;
                const Vec3 n = up * std::cos(a) + front * std::sin(a);
                const Vec3 q = p + n * (.018f + .01f * u);
                return Vertex{q, n, graphite, cabMat(Lacquer), q};
            };
            for (int i = 0; i < 18; ++i)
                for (int j = 0; j < 16; ++j) {
                    const float t = float(i) / 18.f, a = tau * float(j) / 16.f;
                    const auto p = point(t, a), q = point(t, a + tau / 16.f);
                    const auto r = point(t + 1.f / 18, a + tau / 16.f), u = point(t + 1.f / 18, a);
                    if (s > 0)
                        mesh.insert(mesh.end(), {p, q, r, p, r, u});
                    else
                        mesh.insert(mesh.end(), {p, u, r, p, r, q});
                }
            const Vec3 grip{s * .16f, -.124f, .206f};
            cabBox(mesh, grip, {.044f, .143f, .05f}, .021f, graphite, leather, 4);
            for (int i = 0; i < 4; ++i)
                cabBox(mesh, grip + Vec3{-.012f * s, -.042f + .021f * float(i), .003f},
                       {.032f, .025f, .043f}, .012f, dark, rubber, 2);
            const Vec3 cap = grip + Vec3{-.012f * s, .048f, 0};
            cabBox(mesh, cap, {.068f, .062f, .049f}, .014f, graphite, rubber, 3);
            cabRod(mesh, cap + Vec3{0, 0, .023f}, cap + Vec3{0, 0, .032f}, .011f,
                   s < 0 ? color(0xb03226) : color(0x95a0a4), cabMat(Lacquer), 24);
        }
        cabPanel(mesh, {0, y, .174f}, {.124f, .103f, .083f}, .029f, graphite, rubber, 8);
        cabPanel(mesh, {0, y, .217f}, {.083f, .062f, .011f}, .012f, dark, steel);
        for (float s : {-1.f, 1.f})
            pin({s * .029f, y, .222f}, .004f, silver);
    } else {
        // Varnished helm with a stainless hub and twin engine telegraphs.
        constexpr float y = -.238f;
        const Vec3 hub{0, y, .157f};
        column(y, hub.z);
        cabRing(mesh, hub, .178f, .0155f, color(0x985630), cabMat(Wood), 112, 16);
        for (int i = 0; i < 6; ++i) {
            const Vec3 r = radial(tau * float(i) / 6.f);
            cabRod(mesh, hub, hub + r * .177f, .0065f, silver, steel);
            cabRod(mesh, hub + r * .151f, hub + r * .17f, .009f, silver, steel);
        }
        cabRod(mesh, hub, hub + Vec3{0, 0, .038f}, .041f, silver, steel, 36);
        cabRing(mesh, hub + Vec3{0, 0, .038f}, .039f, .003f, graphite, rubber);
        cabRod(mesh, hub + Vec3{0, 0, .037f}, hub + Vec3{0, 0, .041f}, .033f, color(0x483322),
               cabMat(Wood), 32);
        pin(hub + Vec3{0, 0, .04f}, .008f, silver);
        cabPanel(mesh, {.366f, -.186f, .014f}, {.169f, .178f, .046f}, .019f, color(0xaeb5b8),
                 steel);
        for (float s : {-1.f, 1.f}) {
            const Vec3 base{.366f + s * .037f, -.18f, .038f};
            cabPanel(mesh, base, {.029f, .143f, .017f}, .014f, dark, rubber);
            const Vec3 top = base + Vec3{0, .054f, .135f};
            cabRod(mesh, base, top, .009f, silver, steel, 24);
            cabBox(mesh, top, {.058f, .05f, .052f}, .021f, s < 0 ? color(0xa84130) : graphite,
                   cabMat(Lacquer), 4);
        }
    }
}
} // namespace s3d
