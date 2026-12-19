#pragma once
#include "cab_geometry.h"
#include "display_rules.h"
#include <string_view>

namespace s3d {
inline const DisplayRule &instrumentStyle(CabKind kind) {
    constexpr const char *types[]={"road","rail","aircraft","ship"};
    return rules("instruments",types[int(kind)]);
}
namespace instruments {

constexpr float rad = .01745329252f;
inline const Vec3 phosphor = material(Emissive);

inline Vec3 polar(float angle, float r) { return {r * std::sin(angle), r * std::cos(angle), 0}; }

inline void stroke(Mesh &m, Vec3 a, Vec3 b, float width, Vec3 tint) {
    const Vec3 n = normalize(cross(b - a, {0, 0, 1})) * (.5f * width);
    quad(m, a + n, b + n, b - n, a - n, tint, phosphor);
}

// Single-line engraved legends. Each pair of points on the 3x3 grid
// (123 / 456 / 789) defines a stroke. Spaces lift the engraving tool.
inline void legend(Mesh &m, Vec3 origin, const char *text, float height, Vec3 tint) {
    auto glyph = [](char ch) {
        switch (ch) {
        case '0':
            return "13971";
        case '1':
            return "428 79";
        case '2':
            return "136479";
        case '3':
            return "1397 46";
        case '4':
            return "146 39";
        case '5':
        case 'S':
            return "314697";
        case '6':
            return "317964";
        case '7':
            return "137";
        case '8':
            return "13971 46";
        case '9':
            return "7964136";
        case 'A':
            return "7139 46";
        case 'B':
            return "713697 46";
        case 'D':
            return "7126897";
        case 'F':
            return "713 46";
        case 'G':
            return "317965";
        case 'I':
            return "13 28 79";
        case 'L':
            return "179";
        case 'O':
            return "13971";
        case 'P':
            return "71364";
        case 'R':
            return "71364 59";
        case 'V':
            return "14863";
        case 'E':
            return "3179 46";
        case 'H':
            return "17 39 46";
        case 'K':
            return "17 349";
        case 'M':
            return "71539";
        case 'N':
            return "7193";
        case 'T':
            return "13 28";
        case 'W':
            return "17593";
        case '/':
            return "73";
        default:
            return "";
        }
    };
    const std::string_view label(text);
    origin.x -= .45f * height * (float(label.size()) - 1.f);
    for (char ch : label) {
        Vec3 last;
        bool drawing = false;
        for (auto p = glyph(ch); *p; ++p) {
            if (*p == ' ') {
                drawing = false;
                continue;
            }
            const int i = *p - '1';
            const Vec3 v =
                origin + Vec3{float(i % 3 - 1) * .30f, float(1 - i / 3) * .50f, 0} * height;
            if (drawing) {
                const Vec3 cap = normalize(v - last) * (height * .065f);
                stroke(m, last - cap, v + cap, height * .135f, tint);
            }
            drawing = true;
            last = v;
        }
        origin.x += .90f * height;
    }
}

// Layer a rubber gasket, a turned metal ring and a recessed glass face.
// Origins for the scales and pointers are just in front of the glass.
inline void bezel(Mesh &m, Vec3 center, float radius, Vec3 trim, Vec3 face) {
    const Vec3 back = center - Vec3{0, 0, .023f};
    cabRod(m, back, center - Vec3{0, 0, .003f}, radius + .007f, color(0x13191b), cabMat(Seal), 64);
    cabRod(m, back, center - Vec3{0, 0, .0006f}, radius, face, cabMat(DialGlass), 64);
    cabRing(m, center + Vec3{0, 0, .001f}, radius + .003f, .0047f, trim, cabMat(Satin), 64, 10);
    cabRing(m, center + Vec3{0, 0, .001f}, radius - .0015f, .0015f, color(0x152021), cabMat(Seal),
            64, 6);
}

inline void pivot(Mesh &m, Vec3 center) {
    cabRod(m, center + Vec3{0, 0, .004f}, center + Vec3{0, 0, .009f}, .006f, color(0x161a1d),
           cabMat(Seal), 24);
    cabRod(m, center + Vec3{0, 0, .009f}, center + Vec3{0, 0, .010f}, .0032f, color(0x78868b),
           cabMat(Satin), 24);
}

inline void pointer(Mesh &m, Vec3 center, float angle, float length, Vec3 tint) {
    const Vec3 p = center + Vec3{0, 0, .003f};
    const Vec3 point = p + polar(angle, length);
    const Vec3 tail = p - polar(angle, length * .24f);
    const Vec3 span = polar(angle + 90 * rad, .0027f);
    quad(m, tail - span, tail + span, point + span * .18f, point - span * .18f, tint, phosphor);
}

inline void speedometer(Mesh &m, Vec3 center, float speed, CabKind kind, Vec3 trim, bool dynamic) {
    const bool rail = kind == CabKind::Rail, ship = kind == CabKind::Ship;
    const int limit = rail ? 360 : ship ? 60 : 160;
    const int count = rail ? 9 : ship ? 6 : 8;
    const float radius = rail ? .058f : .054f;
    const auto angle = [](float fraction) { return (-132.f + fraction * 264.f) * rad; };
    if (dynamic) {
        const auto &spec=instrumentStyle(kind);
        const float fraction=std::clamp(speed/std::max(1.f,spec.num("speedLimit",float(limit))),0.f,1.f);
        const float bearing=(spec.num("needleStart",-132)+fraction*spec.num("needleSweep",264))*rad;
        pointer(m,center,bearing,spec.num("needleRadius",radius*.84f),color(spec.color("needleTint",0xdc451d)));
        return;
    }
    bezel(m, center, radius, trim, color(0x101b20));
    // The rail version has a backlit ivory dial and contrasting black print.
    const Vec3 ink = color(rail ? 0x171914 : 0x84999e);
    if (rail)
        cabRod(m, center - Vec3{0, 0, .00055f}, center - Vec3{0, 0, .0002f}, radius - .003f,
               color(0x958e75), phosphor, 64);
    for (int i = 0; i <= count * 5; ++i) {
        const float a = angle(float(i) / float(count * 5));
        const bool major = i % 5 == 0;
        const Vec3 tint = !rail && i > count * 4 ? color(0xb84425) : ink;
        stroke(m, center + polar(a, radius - (major ? .012f : .008f)),
               center + polar(a, radius - .004f), major ? .0021f : .0011f, tint);
        if (major) {
            const auto number = std::to_string(i * limit / (5 * count));
            legend(m, center + polar(a, radius - .021f), number.c_str(), .007f, ink);
        }
    }
    legend(m, center - Vec3{0, .026f, 0}, ship ? "KT" : "KM/H", .006f, ink);
    pivot(m, center);
}

// Flight displays share a flush glass face and recessed aluminium surround.
inline void display(Mesh &m, Vec3 center, Vec3 trim) {
    cabPanel(m, center - Vec3{0, 0, .014f}, {.142f, .130f, .023f}, .009f, color(0x161d22),
             cabMat(Seal));
    cabPanel(m, center - Vec3{0, 0, .0048f}, {.134f, .122f, .006f}, .006f, trim, cabMat(Satin));
    cabPanel(m, center - Vec3{0, 0, .002f}, {.127f, .116f, .002f}, .004f, color(0x09171e),
             cabMat(DialGlass));
}

inline void compass(Mesh &m, Vec3 center, float bearing, Vec3 trim, bool avionics, bool dynamic) {
    if (dynamic) {
        if (avionics) {
            const Vec3 pos = center + Vec3{0, 0, .002f};
            const Vec3 ahead = polar(bearing, 1), side = polar(bearing + 90 * rad, 1);
            const Vec3 ink = color(0x71dcdd);
            stroke(m, pos - ahead * .016f, pos + ahead * .021f, .003f, ink);
            stroke(m, pos - side * .016f, pos + side * .016f, .003f, ink);
            const Vec3 tail = pos - ahead * .012f;
            stroke(m, tail - side * .006f, tail + side * .006f, .0025f, ink);
            triangle(m, pos + ahead * .042f - side * .005f, pos + ahead * .042f + side * .005f,
                     pos + ahead * .051f, color(0xf35cc7), phosphor);
        } else {
            pointer(m, center, bearing, .042f, color(0xed8d2f));
        }
        return;
    }
    if (avionics)
        display(m, center, trim);
    else
        bezel(m, center, .054f, trim, color(0x101f24));
    const Vec3 ink = color(0x83a59d);
    for (int i = 0; i < 72; ++i) {
        const float a = float(i) * 5.f * rad;
        stroke(m, center + polar(a, i % 3 ? .046f : .042f), center + polar(a, .05f),
               i % 3 ? .0009f : .0018f, ink);
        if (i % 9 == 0 && !avionics) {
            const Vec3 point = center + polar(a, i % 18 ? .022f : .026f);
            const Vec3 wing = polar(a + 90.f * rad, .005f);
            triangle(m, center - wing, center + wing, point, color(0x416764), phosphor);
        }
    }
    const char *labels[] = {"N", "E", "S", "W"};
    for (int i = 0; i < 4; ++i)
        legend(m, center + polar(float(i) * 90.f * rad, .034f), labels[i], .009f,
               i == 0 ? color(0xd84e2b) : ink);
    if (!avionics)
        pivot(m, center);
}

// The centre line, wings and roll graduations are etched on the cover. The
// ladder and horizon move together on a separate plane behind the cover.
inline void attitude(Mesh &m, Vec3 center, float pitch, float bank, Vec3 trim, bool dynamic) {
    const Vec3 ink = color(0xb5c6bb);
    const float radius = .049f;
    if (!dynamic) {
        display(m, center, trim);
        const Vec3 cover = center + Vec3{0, 0, .003f};
        for (int i = -6; i <= 6; ++i) {
            const float a = float(i) * 10.f * rad;
            stroke(m, cover + polar(a, i % 3 ? .052f : .049f), cover + polar(a, .055f),
                   i % 3 ? .0014f : .0022f, ink);
        }
        for (float side : {-1.f, 1.f}) {
            const Vec3 bend = cover + Vec3{.012f * side, 0, 0};
            const Vec3 gold = color(0xee9411);
            stroke(m, cover + Vec3{.035f * side, 0, 0}, bend, .0035f, gold);
            stroke(m, bend, bend - Vec3{0, .006f, 0}, .0035f, gold);
            stroke(m, cover, cover + Vec3{.008f * side, -.005f, 0}, .003f, gold);
        }
        return;
    }
    const float c = std::cos(bank), s = std::sin(bank);
    const float shift = std::clamp(-pitch * .055f, -.03f, .03f);
    const auto screen = [&](float x, float y, float depth = .001f) {
        return center + Vec3{x * c + y * s, y * c - x * s, depth};
    };
    // Divide the circular opening at the horizon chord, even in a steep bank.
    const auto sector = [&](float start, float end, Vec3 tint) {
        const Vec3 origin = screen(0, shift);
        auto arc = [&](float a) { return screen(std::cos(a) * radius, std::sin(a) * radius); };
        Vec3 last = arc(start);
        for (int i = 1; i <= 40; ++i) {
            const Vec3 v = arc(start + (end - start) * (float(i) / 40.f));
            triangle(m, origin, last, v, tint, phosphor);
            last = v;
        }
    };
    const float split = std::asin(shift / radius);
    sector(split, 180 * rad - split, color(0x18517e));
    sector(180 * rad - split, 360 * rad + split, color(0x74351c));
    for (int i = -6; i <= 6; ++i) {
        const float y = shift + float(i) * 5.f * rad * .055f;
        if (std::abs(y) > .044f)
            continue;
        const float w = i == 0 ? std::sqrt(radius * radius - y * y) : i % 2 ? .007f : .014f;
        stroke(m, screen(-w, y, .002f), screen(w, y, .002f), i ? .001f : .0017f, ink);
    }
    triangle(m, screen(-.004f, .041f, .002f), screen(.004f, .041f, .002f), screen(0, .048f, .002f),
             ink, phosphor);
}

inline void digit(Mesh &m, Vec3 center, int value, Vec3 ink) {
    constexpr int segments[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    constexpr int dx[] = {0, 1, 1, 0, -1, -1, 0};
    constexpr int dy[] = {2, 1, -1, -2, -1, 1, 0};
    for (int i = 0; i < 7; ++i) {
        const Vec3 tint = segments[value] & (1 << i) ? ink : color(0x091213);
        const Vec3 p = center + Vec3{float(dx[i]) * .010f, float(dy[i]) * .010f, 0};
        const Vec3 axis = dx[i] ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        const Vec3 width = cross(Vec3{0, 0, 1}, axis) * .0022f;
        const Vec3 h = axis * .007f;
        // Mitred ends leave a dark seam between adjacent lit segments.
        quad(m, p - h - width, p + h - width, p + h + width, p - h + width, tint, phosphor);
        for (float sign : {-1.f, 1.f})
            triangle(m, p + (h - width) * sign, p + axis * (.0092f * sign), p + (h + width) * sign,
                     tint, phosphor);
    }
}

inline void readout(Mesh &m, Vec3 center, int kmh, CabKind kind, Vec3 trim, bool dynamic) {
    const bool road = kind == CabKind::Road;
    const auto &spec=instrumentStyle(kind);
    const Vec3 ink=color(spec.color("digitsTint",0xffffff));
    if (!dynamic) {
        if (kind == CabKind::Aircraft) {
            display(m, center, trim);
        } else {
            cabPanel(m, center - Vec3{0, 0, .011f}, {.142f, .118f, .022f}, road ? .022f : .010f,
                     color(0x141b1e), cabMat(Seal));
            cabPanel(m, center - Vec3{0, 0, .003f}, {.134f, .109f, .007f}, .008f, trim,
                     cabMat(Satin));
            cabPanel(m, center, {.128f, .103f, .004f}, .006f, color(0x071316), cabMat(DialGlass));
        }
        legend(m, center + Vec3{0, -.022f, .003f}, "KM/H", .009f, ink);
        for (float side : {-1.f, 1.f})
            stroke(m, center + Vec3{.024f * side, -.022f, .003f},
                   center + Vec3{.052f * side, -.022f, .003f}, .001f, ink * .4f);
        return;
    }
    int speed = std::clamp(kmh, 0, 9999);
    const float range=std::max(1.f,spec.num("digitsLimit",160));
    const int segments=std::clamp(spec.integer("segments",30),0,128);
    const float step=spec.num("step",.0036f);
    for (int i=0;i<segments;++i) {
        const float x=(float(i)-.5f*float(segments-1))*step;
        const float h = i % 5 == 4 ? .008f : .005f;
        stroke(m, center + Vec3{x, -.041f, .003f}, center + Vec3{x, h - .041f, .003f}, .0024f,
               float(i) < float(segments) * float(speed) / range ? ink : color(0x101e21));
    }
    const int count = speed >= 1000 ? 4 : speed >= 100 ? 3 : speed >= 10 ? 2 : 1;
    for (int i = 0; i < count; ++i, speed /= 10)
        digit(m, center + Vec3{(.5f * float(count - 1) - float(i)) * spec.num("digitsSpacing",.029f), .013f, .003f},
              speed % 10, ink);
}

inline void carrier(Mesh &m, CabKind kind, Vec3 trim) {
    const bool road = kind == CabKind::Road;
    const bool ship = kind == CabKind::Ship;
    const Vec3 panel = color(ship                    ? 0x714631
                             : kind == CabKind::Rail ? 0x526461
                             : road                  ? 0x242c33
                                                     : 0x39444f);
    const Vec3 seal = color(0x12171b);
    const float corner = road ? .056f : .018f;
    cabPanel(m, {0, -.017f, .002f}, {.49f, .194f, .020f}, corner, seal, cabMat(Seal), 10);
    cabPanel(m, {0, -.017f, .012f}, {.480f, .184f, .009f}, corner - .004f, panel,
             cabMat(ship ? Wood : Vinyl), 10);
    cabBox(m, {0, .074f, .028f}, {road ? .398f : .458f, .014f, .071f}, .006f, seal, cabMat(Leather),
           4);
    // Recessed screw heads with slots aligned at different angles.
    for (float side : {-1.f, 1.f})
        for (float top : {-1.f, 1.f}) {
            const Vec3 p{side * .209f, top * .072f - .017f, .019f};
            cabRod(m, p - Vec3{0, 0, .004f}, p, .0055f, seal, cabMat(Seal));
            cabRod(m, p, p + Vec3{0, 0, .001f}, .0041f, trim, cabMat(Satin));
            const Vec3 v = polar(side + top * .48f, .003f);
            stroke(m, p + Vec3{0, 0, .0014f} - v, p + Vec3{0, 0, .0014f} + v, .001f,
                   color(0x080a09));
        }
    // Narrow demister grille under the cluster.
    cabPanel(m, {0, -.085f, .018f}, {.355f, .025f, .006f}, .009f, seal, cabMat(Seal));
    for (int i = -23; i <= 23; ++i)
        cabPanel(m, {float(i) * .0072f, -.085f, .021f}, {.0032f, .018f, .003f}, .0015f,
                 color(0x30383c), cabMat(Vinyl), 2);
}
} // namespace instruments

inline void cabInstruments(Mesh &mesh, CabKind kind, int kmh, float pitch, float bank, bool dynamic,
                           float yaw = 0) {
    const bool rail = kind == CabKind::Rail, ship = kind == CabKind::Ship;
    const Vec3 trim = color(ship                        ? 0xb99053
                            : rail                      ? 0x889390
                            : kind == CabKind::Aircraft ? 0x41505d
                                                        : 0x677278);
    const auto &spec=instrumentStyle(kind);
    auto position=[&](std::string_view x) {
        return Vec3{spec.num(x),spec.num("y",.001f),spec.num("z",.034f)};
    };
    if (!dynamic) instruments::carrier(mesh,kind,trim);
    const float heading=yaw+spec.num("bearingOffset",90)*instruments::rad;
    instruments::compass(mesh,position("compassX"),heading,trim,kind==CabKind::Aircraft,dynamic);
    if (kind==CabKind::Aircraft)
        instruments::attitude(mesh,position("attitudeX"),pitch,bank,trim,dynamic);
    else
        instruments::speedometer(mesh,position("needleX"),float(kmh),kind,trim,dynamic);
    instruments::readout(mesh,position("digitsX"),kmh,kind,trim,dynamic);
}
} // namespace s3d
