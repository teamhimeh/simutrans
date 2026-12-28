// clang++ -std=c++17 -O2 tests/rail_bends.cc -o build/rail-bends && build/rail-bends
#include "../src/graphics3d/streets.h"
#include "../src/graphics3d/way_geometry.h"
#include <algorithm>
#include <cassert>
#include <cstdio>

using namespace s3d;

namespace {
bool near(Vec3 a, Vec3 b) { return dot(a - b, a - b) < 1e-10f; }
Vec3 side(Vec3 heading) { return cross(heading, {0, 1, 0}); }

// Compare the actual tram mesh, fittings and running pose with the independently
// supplied road bend. A native diagonal may not use the tile centre as its pivot.
void check(int k, bool from45, bool to45, int startTrim, int endTrim) {
    const int j = (k + 1) % 4, bits = (1 << k) | (1 << j);
    const Vec3 center{2.5f, .25f, 3.5f}, in = railAxis(k) * -1, out = railAxis(j);
    const Vec3 a = center - in * .5f, b = center + out * .5f;
    const Vec3 midpoint = (a + b) * .5f, tangent = normalize(in + out);
    RailTile tile{};
    tile.arm[k] = {midpoint, a, side(tangent) * -1, side(in) * -1};
    tile.arm[j] = {midpoint, b, side(tangent), side(out)};
    const int continuation = 1 << ((k + 2) % 4);
    tile.joins.neighbor[k] = from45 ? continuation : 16;
    tile.joins.neighbor[j] = to45 ? continuation : 32;
    RoadBend road{true, (from45 ? 1 << k : 0) | (to45 ? 1 << j : 0)};
    tile.joins.inset[k] = road.inset[k] = startTrim * RoadBend::trim;
    tile.joins.inset[j] = road.inset[j] = endTrim * RoadBend::trim;
    assert(tile.joins.transition() && tile.joins.trimmed(k));
    auto path = [&](float t) { return road.sample(center, in, out, t); };

    for (bool detail : {false, true}) for (bool street : {true, false}) {
        const auto style = railStyle("", false, street, true, 0);
        Mesh mesh;
        trackTile(mesh, tile, bits, false, street, true, "", detail, detail, -1);
        const int count = detail ? 16 : 8;
        railCornerSections(tile, k, railArm(""), count, [&](const WaySpan &span, int n) {
            const auto first = path(float(n) / count), last = path(float(n + 1) / count);
            assert(near(span.a, first.position) && near(span.b, last.position));
            assert(near(span.side, side(first.forward)) && near(span.endSide, side(last.forward)));
            for (float gauge : {-style.gauge, style.gauge}) {
                const auto point = span.at(1, gauge, railSurface);
                assert(std::any_of(mesh.begin(), mesh.end(), [&](const Vertex &v) {
                    return v.mat.z == Metal && dot(v.p - point, v.p - point) < .003f * .003f;
                }));
            }
        });
    }
    for (int edge : {k, j}) for (int n = 0; n < 4; ++n) {
        const auto wire = railFittingSpan(tile, bits, edge, n * .25f, (n + 1) * .25f);
        const float sign = edge == k ? -1.f : 1.f;
        const auto start = path(.5f + sign * n * .125f);
        const auto end = path(.5f + sign * (n + 1) * .125f);
        assert(near(wire.a, start.position) && near(wire.b, end.position));
        assert(near(wire.side, side(start.forward) * sign));
        assert(near(wire.endSide, side(end.forward) * sign));
    }
    for (int step = 0; step <= 181; ++step) {
        const auto pos = roadProgress(a, in + out, step, 256, 181);
        const auto expected = path(step / 181.f);
        for (float length : {0.f, .25f, .625f, 1.f}) {
            const auto forward = railBendPose(pos, center, in + out, out, true, "", length, tile.joins);
            const auto reverse = railBendPose(pos, center, (in + out) * -1, in * -1, true, "", length, tile.joins);
            assert(near(forward.position, reverse.position));
            assert(near(forward.forward, reverse.forward * -1));
            // Bogies move the body towards the inside of a curve. At the
            // seam every car must reach the same position and tangent.
            if (length == 0 || step == 0 || step == 181) {
                assert(near(expected.position, forward.position));
                assert(near(expected.forward, forward.forward));
            }
        }
    }
}

// A shared tram end has one connected edge, so railRoutes is empty. Its
// track, wire and vehicle still follow the curved half of the street.
void terminus(int k, int turn) {
    const Vec3 center{2.5f, .25f, 3.5f}, axis = railAxis(k);
    RailTile tile{};
    tile.arm[k] = {center, center + axis * .5f, side(axis), side(axis)};
    RoadBend road{};
    tile.joins.turn[k] = road.turns[k] = turn + 1;
    const int bits = 1 << k;
    assert(!railRoutes(bits, -1, ""));
    // The adjacent corner cannot use a diagonal through the missing arm.
    const int back = (k + 2) % 4;
    RailJoins adjoining{};
    adjoining.turn[back] = turn + 1;
    assert(!adjoining.diagonal(back, (turn+1)%4 == back ? turn : back, true));
    // A single four-way image can carry two close diagonals. Only the
    // connected leg should set the wire's position on this tile edge.
    const int leg = (1 << back) | (1 << turn);
    const int state = leg == 9 || leg == 6 ? 1 : 2;
    const int selected = closeDiagonalLeg(state, 1) & (1 << back) ? 1 : 2;
    assert(closeDiagonalLeg(state, selected) == leg);
    assert(!(closeDiagonalLeg(state, 3 - selected) & leg));
    RailTile corner{};
    corner.joins = adjoining;
    corner.arm[back].b = tile.arm[k].b;
    corner.arm[turn].b = center + axis + railAxis(turn) * .5f;
    const auto fromBend = railFittingSpan(corner, leg, back);
    assert(near(fromBend.a, railFittingSpan(corner, leg, turn).a));
    assert(!near(fromBend.b, tile.arm[k].b));
    for (int approach : {bits, bits | (1 << back)}) {
        const auto toBend = railFittingSpan(tile, approach, k);
        assert(near(fromBend.b, toBend.b) && near(fromBend.endSide, toBend.endSide * -1));
    }
    const auto style = railStyle("", false, true, true, 0);
    for (int level : {0, 1, 2}) {
        Mesh mesh;
        trackTile(mesh, tile, bits, false, true, true, "", level > 0, level > 1, -1);
        const int n = level == 2 ? 8 : level == 1 ? 6 : 3;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i)/n;
            const auto path = road.approach(center, axis, t);
            const auto wire = railFittingSpan(tile, bits, k, 0, t);
            assert(near(wire.a, center) && near(wire.b, path.position));
            assert(near(wire.endSide, side(path.forward)));
            for (float x : {-style.gauge, style.gauge}) {
                const auto head = path.position + side(path.forward)*x + Vec3{0,railSurface,0};
                assert(std::any_of(mesh.begin(), mesh.end(), [&](const Vertex &v) {
                    return v.mat.z == Metal && dot(v.p-head, v.p-head) < .003f*.003f;
                }));
            }
        }
    }
    for (int i = 0; i <= 128; ++i) {
        const float t = i/128.f;
        const auto pos = center + axis*(.5f*t);
        const auto expected = road.approach(center, axis, t);
        for (float sign : {-1.f, 1.f}) {
            // At the exact centre the engine stops applying the curved half.
            if (sign < 0 && !i) continue;
            const auto train = railStraightPose(pos, center, axis*sign, turn+1, 0);
            assert(near(train.position, expected.position));
            assert(near(train.forward, expected.forward*sign));
        }
    }
}

// A tram ramp with a bend at each end is drawn as a single horizontal
// mesh and clipped against both grade breaks. Test the road surface and
// rail heads in world coordinates, including the overhanging triangles.
void grade(int heading, int before, int after, float rise, bool detail) {
    const Vec3 center{2.5f, .25f, 3.5f}, axis = railAxis(heading);
    const Vec3 border = center - axis * .5f;
    const int entry = (heading + 2) % 4;
    RailTile tile{};
    for (int edge : {entry, heading}) {
        const auto dir = railAxis(edge);
        tile.arm[edge] = {center, center + dir * .5f, side(dir), side(dir)};
    }
    tile.joins.turn[entry] = before + 1;
    tile.joins.turn[heading] = after + 1;
    Mesh mesh;
    trackTile(mesh, tile, (1 << entry) | (1 << heading), false, true, true, "", detail, detail, -1);
    for (int edge : {entry, heading}) {
        RailTile tileEnd{};
        const int back = (edge + 2) % 4;
        const int turn = edge == entry ? before : after;
        const auto pivot = center + railAxis(edge);
        for (int arm : {back, turn}) {
            const auto dir = railAxis(arm);
            tileEnd.arm[arm] = {pivot, pivot + dir * .5f, side(dir), side(dir)};
        }
        tileEnd.joins.turn[back] = turn + 1;
        trackTile(mesh, tileEnd, (1 << back) | (1 << turn), false, true, true, "", detail, detail, -1);
    }
    gradeRoad(mesh, 0, border, axis, -.5f * rise, rise);
    gradeRoad(mesh, 0, border + axis, axis, 0, -rise);
    bool lower = false, upper = false;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        float lo = 2, hi = -1;
        for (size_t j = i; j < i + 3; ++j) {
            const auto p = mesh[j].p;
            const float d = dot(p - border, axis);
            lo = std::min(lo, d);
            hi = std::max(hi, d);
            const float h = p.y - center.y - rise * (std::clamp(d, 0.f, 1.f) - .5f);
            assert(h >= roadSurface - 1e-5f && h <= railSurface + 1e-5f);
        }
        for (float seam : {0.f, 1.f}) assert(lo >= seam - 1e-5f || hi <= seam + 1e-5f);
        lower |= lo < -1e-5f;
        upper |= hi > 1.f + 1e-5f;
    }
    assert(lower && upper);
}
} // namespace

int main() {
    for (int k = 0; k < 4; ++k) {
        for (int trims : {1, 2}) {
            check(k, true, false, 0, trims);
            check(k, false, true, trims, 0);
        }
        check(k, false, false, 0, 1);
        check(k, false, false, 1, 0);
        check(k, false, false, 1, 1);
        const int left = (k + 3) % 4, right = (k + 1) % 4;
        terminus(k, left);
        terminus(k, right);
        for (int before : {left, right}) for (int after : {left, right})
            for (float rise : {-.25f, -.125f, .125f, .25f}) for (bool detail : {false, true})
                grade(k, before, after, rise, detail);
    }
    std::puts("Tram hairpins, fittings, meshes and bidirectional bogie motion passed");
}
