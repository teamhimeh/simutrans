#include "../src/graphics3d/follow.h"
#include "../src/graphics3d/streets.h"
#include <cassert>
#include <cstdio>

using namespace s3d;

static bool equal(Vec3 a, Vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static void run(Vec3 entry, Vec3 direction, Vec3 exit, unsigned steps) {
    const bool bend = steps != 256;
    const Vec3 aim{0, .12f, 0};
    const Vec3 center = entry + direction * .5f;
    FollowCamera orbit;
    Vec3 previous = entry;
    orbit.reset(entry + aim);
    orbit.distance = 1.08f;
    for (unsigned k = 1; k <= steps; ++k) {
        const Vec3 chord = roadProgress(entry, direction + exit, k, 256, steps);
        const Vec3 now = bend ? railBendPose(chord, center, direction + exit, exit, false,
                                             "Raised front", .75f).position : chord;
        // An equal simulation step changes position on every frame, even
        // far from the origin and between the old 16 sprite positions.
        assert(!equal(previous, now));
        if (!bend) assert(equal(now - previous, direction * (1.f / 256)));
        orbit.trackRail(previous + aim, now + aim, k % 3 ? .016f : .073f, true);
        assert(equal(orbit.target, now + aim) && equal(orbit.velocity, {}));
        assert(orbit.distance == 1.08f);
        previous = now;
    }
    assert(equal(previous, bend ? center + exit * .5f : entry + direction));
}

int main() {
    assert(s3d::displayRules().load("assets/pak3d/rules")==0);
    assert(s3d::displayRules().read("tests/fixtures/pak3d/rules/rail.rules")==0);
    for (Vec3 entry : {Vec3{1026.5f, .942f, 293.f}, Vec3{1848, .5f, 1424}}) {
        for (auto dir : {Vec3{1,0,0}, Vec3{0,0,1}, Vec3{-1,0,0}, Vec3{0,0,-1}}) {
            run(entry, dir, {}, 256);
            for (auto steps : {128u,181u,200u}) {
                run(entry, dir, cross(dir, {0,1,0}), steps);
                run(entry, dir, cross(dir, {0,-1,0}), steps);
            }
        }
        for (float dt : {1.f/60, 1.f/25, .1f}) {
            FollowCamera orbit;
            orbit.reset(entry);
            Vec3 car = entry + Vec3{3,0,0};
            orbit.trackRail(entry, car, dt, false); // formation reversed
            assert(orbit.target.x > entry.x && orbit.target.x < car.x);
            for (int n = 0; n < 120; ++n) {
                const Vec3 before = car;
                const float gap = car.x - orbit.target.x;
                car.x += 1.f / 256;
                orbit.trackRail(before, car, dt, true);
                assert(orbit.target.x <= car.x && car.x - orbit.target.x <= gap);
            }
            assert(equal(orbit.target, car));
            // A reroute can change the anchor without swapping the lead.
            const Vec3 jump = car + Vec3{1, .225f, 0};
            orbit.trackRail(car, jump, dt, true);
            assert(orbit.target.x > car.x && orbit.target.x < jump.x);
            // A map teleport must never sweep the orbit through the map.
            orbit.trackRail(jump, {17,2,8}, dt, false);
            assert(equal(orbit.target, {17,2,8}) && equal(orbit.velocity, {}));
        }
    }
    std::puts("Rail sub-tile motion, orbit lock, reversal and relocation passed");
}
