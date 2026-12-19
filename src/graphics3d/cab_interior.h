#pragma once
#include "cab_controls.h"
#include "cab_instruments.h"
#include "cab_shell.h"

namespace s3d {
namespace cab_detail {
// Recessed vent with individual blades and a thumb slider.
inline void vent(Mesh &m, float x, Vec3 trim) {
    const Vec3 black = color(0x101317), rubber = cabMat(Seal);
    const Vec3 p{x, -.017f, 0};
    cabPanel(m, p, {.193f, .086f, .018f}, .022f, black, rubber);
    cabPanel(m, p + Vec3{0, 0, .007f}, {.184f, .078f, .009f}, .018f, trim, cabMat(Satin));
    cabPanel(m, p + Vec3{0, 0, .009f}, {.179f, .073f, .008f}, .016f, color(0x080b0d), rubber);
    for (int i = -5; i <= 5; ++i)
        box(m, p + Vec3{float(i) * .014f, 0, .014f}, {.003f, .062f, .003f}, color(0x20292e),
            rubber);
    for (int i = -2; i <= 2; ++i) {
        const float y = float(i) * .013f;
        const float length = i == 2 || i == -2 ? .157f : .170f;
        cabBox(m, p + Vec3{0, y, .017f}, {length, .004f, .012f}, .0018f, color(0x343a3f),
               cabMat(Vinyl), 1);
    }
    const Vec3 tab = p + Vec3{-.032f, 0, .024f};
    cabPanel(m, tab, {.042f, .016f, .011f}, .005f, black, rubber);
    cabPanel(m, tab + Vec3{0, 0, .006f}, {.034f, .005f, .003f}, .002f, trim, cabMat(Satin), 2);
}

inline void rotary(Mesh &m, Vec3 p, float angle, Vec3 trim, bool pale) {
    const Vec3 black = color(0x101417), chrome = cabMat(Satin);
    cabRod(m, p, p + Vec3{0, 0, .008f}, .024f, black, cabMat(Seal), 32);
    cabRing(m, p + Vec3{0, 0, .009f}, .021f, .002f, trim, chrome, 32, 6);
    const Vec3 knob = p + Vec3{0, 0, .031f};
    const Vec3 cap = color(pale ? 0xbec5bf : 0x373d42);
    cabRod(m, p, knob, .017f, cap, cabMat(Vinyl), 32);
    cabRing(m, knob, .0155f, .0016f, cap, cabMat(Vinyl), 32, 6);
    for (int i = 0; i < 24; ++i) {
        const Vec3 grip = instruments::polar(tau * float(i) / 24, .017f);
        cabRod(m, knob + grip - Vec3{0, 0, .019f}, knob + grip - Vec3{0, 0, .002f}, .00095f,
               cap * .76f, cabMat(Seal), 6);
    }
    for (int i = -4; i <= 4; ++i) {
        const Vec3 t = p + Vec3{0, 0, .0006f};
        const float a = float(i) * .57f;
        instruments::stroke(m, t + instruments::polar(a, .026f), t + instruments::polar(a, .030f),
                            .0017f, color(0x818984));
    }
    const Vec3 end = knob + Vec3{0, 0, .0019f};
    instruments::stroke(m, end + instruments::polar(angle, .006f),
                        end + instruments::polar(angle, .016f), .003f,
                        pale ? black : color(0xc6c7b3));
}

// Single-colour backlit rocker artwork, in millimetres.
inline void rockerIcon(Mesh &m, Vec3 a, int index) {
    const Vec3 ink = color(index == 4 ? 0xd43f2f : 0x93a49f);
    auto point = [&](float x, float y) { return a + Vec3{x * .001f, y * .001f, 0}; };
    auto line = [&](float x, float y, float u, float v) {
        instruments::stroke(m, point(x, y), point(u, v), .00165f, ink);
    };
    auto ring = [&](float x, float y, float r) {
        cabRing(m, point(x, y), r * .001f, .00082f, ink, material(Emissive), 20, 4);
    };
    if (index < 2) {
        ring(4, 0, 5.5f);
        for (int i = -1; i <= 1; ++i) {
            float y = 4.5f * float(i);
            line(-9, y - 3 * float(index), -3, y);
        }
    } else if (index == 2 || index == 3) {
        // Windscreen and rear screen demisters.
        const float w = index == 2 ? 5.f : 8.f;
        line(-w, -6, w, -6);
        line(-w, -6, -8, 5);
        line(w, -6, 8, 5);
        line(-8, 5, 0, 7);
        line(8, 5, 0, 7);
        for (float x : {-3.5f, 0.f, 3.5f})
            line(x, -3, x + 1, 4);
    } else if (index == 4) {
        line(-8, -6, 8, -6);
        line(-8, -6, 0, 7);
        line(8, -6, 0, 7);
    } else if (index < 7) {
        // Front and rear door controls.
        line(-7, -6, 7, -6);
        line(-7, -6, -7, 7);
        line(7, -6, 7, 7);
        line(-7, 7, 7, 7);
        line(0, -6, 0, 7);
        const float x = index == 5 ? -4.f : 4.f;
        line(x, 0, x, 5);
    } else if (index == 7) {
        ring(0, 0, 2);
        for (float d : {-1.f, 1.f}) {
            line(1, 2 * d, 4 * d, 7 * d);
            line(4 * d, 7 * d, -1 * d, 6 * d);
            line(2 * d, -1, 7 * d, -4 * d);
            line(7 * d, -4 * d, 6 * d, 1 * d);
        }
    } else if (index == 8) {
        ring(0, 2, 5);
        line(-3, -5, 3, -5);
        line(-2, -8, 2, -8);
    } else {
        ring(0, 0, 7);
        line(0, 4, 0, -1);
        line(-1, -4, 1, -4);
    }
}

// Recessed switches. Their coloured lenses and printed symbols are cosmetic.
inline void switches(Mesh &m, float side, CabKind kind, Vec3 trim) {
    const Vec3 p{side * .360f, -.017f, 0};
    const Vec3 dark = color(0x171b20), rubber = cabMat(Seal);
    const bool rail = kind == CabKind::Rail, air = kind == CabKind::Aircraft;
    cabPanel(m, p, {.206f, .093f, .018f}, .014f, dark, rubber);
    cabPanel(m, p + Vec3{0, 0, .009f}, {.197f, .084f, .007f}, .009f,
             color(air    ? 0x4d5d6b
                   : rail ? 0x59625e
                          : 0x33383d));
    if (air) {
        const char *labels[] = {"BARO", "MIN", "RANGE", "SPD", "HDG", "ALT"};
        for (int i = -1; i <= 1; ++i) {
            const Vec3 base = p + Vec3{float(i) * .063f, -.006f, .0125f};
            rotary(m, base, side * .48f + float(i) * .95f, trim, true);
            instruments::legend(m, base + Vec3{0, .037f, .0007f}, labels[i + (side < 0 ? 1 : 4)],
                                .008f, color(0xa7b5af));
        }
        return;
    }
    for (int i = 0; i < 5; ++i) {
        const Vec3 key = p + Vec3{(float(i) - 2) * .036f, 0, .014f};
        const bool lit = i == (side > 0 ? 3 : 0);
        const Vec3 lamp = color(lit ? (side > 0 ? 0x53b68a : 0xf39937) : 0x424d50);
        if (rail) {
            const Vec3 cap = color(i == 4 ? 0xb23621 : i == 0 ? 0x328074 : 0xb7b7a6);
            cabRod(m, key - Vec3{0, 0, .003f}, key + Vec3{0, 0, .010f}, .016f, dark, rubber, 28);
            cabRing(m, key + Vec3{0, 0, .010f}, .014f, .0017f, trim, cabMat(Satin), 28, 6);
            cabRod(m, key, key + Vec3{0, 0, .018f}, .0115f, cap, cabMat(Lacquer), 28);
            cabRing(m, key + Vec3{0, 0, .018f}, .010f, .0015f, cap, cabMat(Lacquer), 28, 6);
            cabPanel(m, key + Vec3{0, .026f, .001f}, {.023f, .009f, .007f}, .002f, dark, rubber, 2);
            instruments::legend(m, key + Vec3{0, -.026f, .0005f},
                                std::to_string(i + (side < 0 ? 1 : 6)).c_str(), .008f,
                                color(0x98a29f));
        } else {
            cabPanel(m, key, {.034f, .067f, .009f}, .005f, dark, rubber, 3);
            cabBox(m, key + Vec3{0, 0, .012f}, {.029f, .060f, .022f}, .005f, color(0x343b41));
            cabPanel(m, key + Vec3{0, -.018f, .023f}, {.021f, .009f, .003f}, .003f, dark, rubber,
                     2);
            rockerIcon(m, key + Vec3{0, .006f, .0238f}, i + (side > 0 ? 5 : 0));
        }
        cabPanel(m, key + Vec3{0, rail ? .026f : -.018f, rail ? .005f : .025f},
                 {.014f, .0034f, .0018f}, .0016f, lamp, lit ? material(Emissive) : cabMat(Lacquer),
                 2);
    }
}

inline void dashboard(Mesh &m, CabKind kind) {
    const bool air = kind == CabKind::Aircraft, ship = kind == CabKind::Ship,
               rail = kind == CabKind::Rail;
    const Vec3 skin = color(air ? 0x536678 : ship ? 0x99603a : rail ? 0x63817a : 0x454b50);
    const Vec3 trim = color(ship ? 0xc29b59 : 0x9ba5aa);
    const Vec3 dark = color(0x24292e), finish = cabMat(ship ? Wood : rail ? Lacquer : Vinyl);
    cabBox(m, {0, -.129f, -.095f}, {1.86f, .34f, .174f}, .034f, skin, finish, 4);
    cabBox(m, {0, .041f, -.091f}, {1.86f, .025f, .216f}, .012f, dark, cabMat(Leather), 4);
    cabRod(m, {-.91f, .034f, .015f}, {.91f, .034f, .015f}, .002f, color(0x777570), cabMat(Fabric));
    cabBox(m, {0, -.277f, -.002f}, {1.81f, .042f, .045f}, .020f, dark, cabMat(Leather), 3);
    for (float s : {-1.f, 1.f}) {
        switches(m, s, kind, trim);
        vent(m, s * .577f, trim);
        // Separate front panels with a fine shadow gap and perimeter fasteners.
        const Vec3 p{s * .577f, -.168f, 0};
        cabPanel(m, p, {.200f, .156f, .019f}, .018f, dark, cabMat(Seal));
        cabPanel(m, p + Vec3{0, 0, .008f}, {.192f, .148f, .009f}, .015f, skin, finish);
        for (float dx : {-.082f, .082f})
            for (float dy : {-.060f, .060f}) {
                Vec3 screw = p + Vec3{dx, dy, .012f};
                cabRod(m, screw, screw + Vec3{0, 0, .002f}, .0045f, trim, cabMat(Satin));
                box(m, screw + Vec3{0, 0, .002f}, {.006f, .001f, .0007f}, dark);
            }
        if (air) {
            // Guarded toggle switches for external and cabin lighting.
            const char *labels[] = {"NAV", "BEAM", "STROBE", "PANEL", "DOME", "READ"};
            for (int i = -1; i <= 1; ++i) {
                const Vec3 t = p + Vec3{float(i) * .054f, 0, .013f};
                cabPanel(m, t, {.029f, .077f, .011f}, .01f, dark, cabMat(Seal));
                cabRing(m, t + Vec3{0, 0, .009f}, .014f, .003f, trim, cabMat(Satin), 24, 6);
                const Vec3 end = t + Vec3{0, (i == 0 ? -.013f : .013f) * s, .048f};
                cabRod(m, t, end, .0055f, trim, cabMat(Satin));
                cabBox(m, end, {.021f, .017f, .016f}, .007f, color(0xb8c2bf));
                instruments::legend(m, t + Vec3{0, .049f, 0}, labels[i + (s < 0 ? 1 : 4)], .007f,
                                    color(0xa1b0b3));
            }
        } else if (s > 0) {
            for (int i = -1; i <= 1; ++i)
                rotary(m, p + Vec3{float(i) * .061f, 0, .0125f}, float(i) * .67f + .13f, trim,
                       false);
        } else {
            cabPanel(m, p + Vec3{0, .018f, .017f}, {.107f, .035f, .016f}, .012f, dark,
                     cabMat(Seal));
            cabBox(m, p + Vec3{0, .012f, .027f}, {.090f, .018f, .017f}, .008f, trim, cabMat(Satin));
        }
        box(m, {s * .705f, -.111f, -.008f}, {.003f, .278f, .002f}, dark);
        // Rounded side speaker grilles.
        const Vec3 speaker{s * .772f, -.053f, 0};
        cabPanel(m, speaker, {.106f, .151f, .017f}, .034f, dark, cabMat(Fabric), 8);
        for (int i = -9; i <= 9; ++i) {
            float span = .042f - .0015f * float(std::max(0, std::abs(i) - 5));
            Vec3 a = speaker + Vec3{0, .0068f * float(i), .009f};
            cabRod(m, a - Vec3{span, 0, 0}, a + Vec3{span, 0, 0}, .0013f, skin, cabMat(Vinyl), 6);
        }
    }
}
} // namespace cab_detail

// All parts use metres relative to the driver. Model the console in its own
// plane with positive Z towards the seat, then tilt it below the windscreen.
inline void cabInteriorPart(Mesh &mesh, CabKind kind, int kmh, float pitch, float bank, float yaw,
                            bool dynamic) {
    if (!dynamic)
        cabShell(mesh, kind);
    const size_t panel = mesh.size();
    if (!dynamic) {
        cab_detail::dashboard(mesh, kind);
        cabControls(mesh, kind);
    }
    cabInstruments(mesh, kind, kmh, pitch, bank, dynamic, yaw);
    const float angle = kind == CabKind::Aircraft ? .663225f : .558505f;
    const float c = std::cos(angle), s = std::sin(angle);
    const auto tilt = [&](Vec3 v) { return Vec3{v.x, v.y * c + v.z * s, v.z * c - v.y * s}; };
    for (size_t i = panel; i < mesh.size(); ++i) {
        mesh[i].p = tilt(mesh[i].p + Vec3{0, 0, -.88f});
        mesh[i].n = tilt(mesh[i].n);
    }
}
} // namespace s3d
