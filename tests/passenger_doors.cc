#include "../src/graphics3d/passenger_doors.h"
#include "../src/graphics3d/instance_pose.h"
#include <cassert>
#include <cstdio>

using namespace s3d;

static void motion() {
    PassengerDoors d;
    d.arrival = UINT32_MAX - 100;
    auto at = [&](uint32_t elapsed, bool loading) { return d.sample(d.arrival + elapsed, loading); };
    assert(at(0, true) == 0);
    assert(at(240, true) == .5f); // tick counter wrapped
    assert(at(240, true) == .5f); // paused
    assert(at(480, true) == 1);
    assert(at(2000, true) == 1);
    assert(at(2000, false) == 1);
    assert(at(2450, false) == .5f);
    assert(at(2900, false) == 0);
    // A short stop should reverse the leaves at their current position.
    d.arrival = 5000;
    assert(at(240, true) == .5f);
    assert(at(240, false) == .5f);
    assert(at(465, false) == .15625f);
    assert(at(690, false) == 0);
}

static void platforms() {
    using K = PlatformKind;
    assert(boardingPlatform({1,K::Open,0}, 3, 2, true));
    assert(!boardingPlatform({1,K::Open,0}, 3, 12, true));
    assert(boardingPlatform({2,K::Open,0}, 12, 4, true));
    assert(boardingPlatform({1,K::Bare,0}, 0, 0, true));
    assert(!boardingPlatform({1,K::Bare,0}, 0, 0, false));
    assert(!boardingPlatform({1,K::Bare,1024}, 0, 0, true));
    assert(!boardingPlatform({3,K::Yard,0}, 0, 0, true));
    assert(!boardingPlatform({3,K::Goods,0}, 0, 0, true));
    assert(!boardingPlatform({}, 0, 0, false));
    assert(boardingPlatform({}, 0, 0, true));
    Quay berth;
    const Vec3 left{1,0,0};
    berth.consider({0,0,-1}, left, true); // perpendicular, no preferred side
    assert(berth.side() == 2);
    berth.consider({-1,0,-1}, left, false);
    assert(berth.side() == 1);
    berth.consider({2,0,0}, left, true); // nearby wharf, across from unrelated bank
    assert(berth.side() == 2);
    Quay reversed;
    reversed.consider({2,0,0}, left * -1, true);
    assert(reversed.side() == 1);
    PassengerDoors cached;
    assert(cached.needsPlatform(0));
    cached.setPlatform(0, 0);
    assert(!cached.needsPlatform(0) && cached.needsPlatform(15));
    cached.setPlatform(15, 1);
    assert(!cached.needsPlatform(15) && cached.sides == 1);
    cached.alignVehicle({1,0,0});
    cached.alignVehicle({1,0,0});
    assert(cached.sides == 1);
    cached.alignVehicle({-1,0,0});
    cached.alignVehicle({-1,0,0});
    assert(cached.sides == 2);
    cached.alignVehicle({0,0,1}); // a regular bend, not a turnback
    assert(cached.sides == 2);
    cached.setPlatform(20, 1);
    cached.alignVehicle({0,0,-1});
    assert(cached.sides == 1);
    cached.setPlatform(30, 3);
    cached.alignVehicle({1,0,0});
    cached.alignVehicle({-1,0,0});
    assert(cached.sides == 3);
    for (int bits : {5,10,3,6,9,12}) {
        const Vec3 right = normalize(PlatformPath(bits, 1).across);
        assert(doorSides(1, bits, right) == 2);
        assert(doorSides(2, bits, right) == 1);
        assert(doorSides(1, bits, right * -1) == 1);
        assert(doorSides(2, bits, right * -1) == 2);
        assert(doorSides(3, bits, right) == 3);
    }
    for (unsigned sides : {1u,2u,3u}) for (unsigned ends=0; ends<8; ++ends) {
        for (float amount : {0.f,.25f,1.f}) {
            InstancePose pose({}, {1,1,1}, 0);
            pose.hidden = -float(ends);
            pose.setDoors(sides, amount);
            const auto packed = unsigned(-pose.hidden);
            assert((packed & 7) == ends && (packed >> 3) == sides);
            assert((-pose.hidden-float(packed))*2 == amount);
        }
    }
}

static void obj() {
    const std::string path = "build/test-passenger-doors.obj";
    auto write = [&](const char *groups) {
        std::ofstream file(path);
        file << "v 0.1 0 -0.2\nv 0.1 0.5 -0.2\nv 0.1 0.5 0.2\nusemtl glass\n"
             << groups << "\nf 1 2 3\n";
    };
    write("g s3d-slide -0.2 -0.2\nf 1 2 3\ng s3d-entry -0.2 0.2 0 0.5\nf 1 2 3\ng car");
    bool doors = false;
    const auto mesh = loadObj(path, &doors);
    assert(doors && mesh.size() == 9);
    assert(mesh[0].mat.z == Glass + slidingSurface && mesh[0].tex.x == -.2f && mesh[0].tex.y == -.2f);
    assert(mesh[3].mat.z == Doorway && mesh[3].tex.x == 1 && mesh[3].tex.y == 0 && mesh[3].tex.z == 0);
    assert(mesh[5].tex.x == 0 && mesh[5].tex.y == 1);
    assert(mesh[6].mat.z == Glass && mesh[6].tex.x == .1f);
    Mesh preview;
    append(preview, mesh, {}, {1,1,1}, 0);
    assert(preview[0].mat.z == Glass && preview[0].tex.x == .1f);
    // A model may mix several entrance types. The optional last word is
    // local to one group, including when a legacy, untagged group follows.
    write("g s3d-entry -0.2 0.2 0 0.5 vestibule\nf 1 2 3\n"
          "g s3d-entry -0.2 0.2 0 0.5 vessel\nf 1 2 3\n"
          "g s3d-entry -0.2 0.2 0 0.5 aircraft\nf 1 2 3\n"
          "g s3d-entry -0.2 0.2 0 0.5");
    const auto lining = loadObj(path, &doors);
    assert(!doors && lining.size() == 12);
    for (size_t i = 0; i < lining.size(); ++i) {
        assert(lining[i].mat.z == Doorway);
        assert(lining[i].tex.x == mesh[3 + i % 3].tex.x);
        assert(lining[i].tex.y == mesh[3 + i % 3].tex.y);
        assert(lining[i].tex.z == float((1 + i / 3) % 4));
    }
    write("g glass");
    loadObj(path, &doors);
    assert(!doors);
    for (auto bad : {"g s3d-slide 0 1", "g s3d-slide nan 0", "g s3d-slide .2 9",
                     "g s3d-entry 0 0 0 1", "g s3d-entry 0 1 1 0"}) {
        write(bad);
        try { loadObj(path); assert(false); } catch (const std::runtime_error &) {}
    }
    std::filesystem::remove(path);
}

int main() {
    motion();
    platforms();
    obj();
    std::puts("Passenger doors, platform sides, instance flags and OBJ groups passed.");
}
