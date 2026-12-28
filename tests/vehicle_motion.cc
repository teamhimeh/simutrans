#include "../src/graphics3d/pak_mapping.h"
#include "../src/graphics3d/rail_consist.h"
#include "../src/graphics3d/rotor.h"
#include <cassert>
#include <cstdio>

using namespace s3d;

static bool near(Vec3 a, Vec3 b) {
    return dot(a - b, a - b) < 1e-10f;
}

static void couplers() {
    // Unequal cars crossing a grade break at the end of a diagonal.
    const std::vector<RailCoupled> train = {
        {{{.65f,.09f,.65f},normalize({1,0,1}),.15f},1.f,.234375f},
        {{{.1f,0,.05f},normalize({.3f,0,1})},.625f,.25f},
        {{{0,0,-.6f},{0,0,1}},.75f,.25f}
    };
    auto normal = train, reversed = train;
    assert(coupleRail(normal, false) && coupleRail(reversed, true));
    Vec3 hitch;
    for (size_t i = 0; i < train.size(); ++i) {
        const auto &car = normal[i];
        const auto &back = reversed[i].body;
        const float front = car.front, rear = car.length - front;
        const auto nose = car.body.point(front, 0), tail = car.body.point(-rear, 0);
        if (i) assert(near(nose, hitch));
        assert(std::abs(dot(nose-tail, nose-tail) - car.length*car.length) < 1e-5f);
        assert(dot(car.axis.forward, car.body.forward) > .9f);
        // Reversal moves the asymmetric pivot, leaving the physical ends in place.
        assert(near(nose, back.point(rear, 0)) && near(tail, back.point(-front, 0)));
        hitch = tail;
    }
    auto invalid = train;
    invalid[1].axis = invalid[0].axis;
    assert(!coupleRail(invalid, false)); // still in the depot
    invalid = train;
    invalid[1].front = -1;
    assert(!coupleRail(invalid, true)); // legacy car in a mixed train
}

static void rotation() {
    RotorMotion motion;
    assert(motion.sample(0, false, false) == 0);
    float phase = motion.sample(.05, true, false);
    assert(phase > 0 && phase < .02f); // spin up
    assert(motion.sample(10, true, true) == phase);
    for (int i = 1; i <= 25; ++i) {
        const float next = motion.sample(10 + i*.2, true, false);
        const float advance = next >= phase ? next - phase : next + 1 - phase;
        assert(next >= 0 && next < 1 && advance > 0 && advance <= .06001f);
        phase = next;
    }
    assert(motion.sample(15.1, false, false) != phase); // coast before stopping
    for (int i = 2; i <= 8; ++i) phase = motion.sample(15 + .1*i, false, false);
    assert(motion.sample(16, false, false) == phase);
}

static void blades() {
    std::filesystem::create_directories("build");
    const char *path = "build/test-vehicle-motion.obj";
    auto write = [&](const char *groups) {
        std::ofstream out(path);
        out << "v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl metal\n" << groups << "\nf 1 2 3\n";
    };
    write("g s3d-rotor .25 .375 -.5 2 0 0\nf 1 2 3\n"
          "g s3d-rotor .25 .375 -.5 0 -2 0\nf 1 2 3\n"
          "g s3d-rotor .25 .375 -.5 -3 4 0\nf 1 2 3\ng airframe");
    bool doors = true;
    const auto mesh = loadObj(path, &doors);
    assert(!doors && mesh.size() == 12);
    constexpr int blade = rotorSurface + Metal;
    assert(mesh[0].mat.z == blade + .25f && near(mesh[0].tex, {.5f,.375f,0}));
    assert(mesh[3].mat.z == blade && near(mesh[3].tex, {.25f,-.5f,-1}));
    assert(mesh[6].mat.z == blade + .75f && near(mesh[6].tex, {-.5f,.425f,.8f}));
    assert(mesh[9].mat.z == Metal && near(mesh[9].tex, mesh[9].p));
    // A tip can cross the edge of the screen even when the stopped blade
    // is completely outside. The plane of a horizontal rotor stays level.
    const Mesh horizontal(mesh.begin()+3, mesh.begin()+6);
    const MeshRange swept(horizontal, 0), stopped(mesh, 9);
    const float radius = std::sqrt(.75f*.75f + .5f*.5f);
    assert(near(swept.low, {.25f-radius, 0, -.5f-radius}));
    assert(near(swept.high, {.25f+radius, 1, -.5f+radius}));
    assert(near(stopped.low, {}) && near(stopped.high, {1,1,0}));
    const InstancePose side({1.5f,0,0}, {1,1,1}, 0);
    assert(!side.bounds(stopped).visible(identity()));
    assert(side.bounds(swept).visible(identity()));
    // Exercise an oblique shaft with vertices at different axial positions.
    const Mesh tilted(mesh.begin()+6, mesh.begin()+9);
    const MeshRange bounds(tilted, 0);
    const Vec3 axis{-.6f,.8f,0}, pivot{.25f,.375f,-.5f};
    for (const auto &v : tilted) {
        const auto d = v.p-pivot;
        for (int i = 0; i < 64; ++i) {
            const float a = i * (6.2831853f / 64);
            const auto p = pivot + d*std::cos(a) + cross(axis,d)*std::sin(a)
                         + axis*(dot(axis,d)*(1-std::cos(a)));
            assert(p.x >= bounds.low.x-1e-5f && p.x <= bounds.high.x+1e-5f);
            assert(p.y >= bounds.low.y-1e-5f && p.y <= bounds.high.y+1e-5f);
            assert(p.z >= bounds.low.z-1e-5f && p.z <= bounds.high.z+1e-5f);
        }
    }
    Mesh preview;
    append(preview, mesh, {}, {1,1,1}, 0);
    assert(preview.size() == mesh.size());
    for (size_t i = 0; i < mesh.size(); ++i) {
        assert(near(preview[i].p, mesh[i].p) && near(preview[i].tex, mesh[i].p));
        assert(near(preview[i].mat, material(Metal)));
    }
    for (auto bad : {"g s3d-rotor 0 0 0 0 0 0", "g s3d-rotor 0 0 0 1 0"}) {
        write(bad);
        bool rejected = false;
        try { loadObj(path); } catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
    }
    std::remove(path);
}

static void ownerPaint() {
    auto read = [](const char *line) {
        std::istringstream in(line);
        std::string id;
        std::filesystem::path path;
        return pak::readMapping(in, id, path);
    };
    auto owned = read("A shared.obj 1 0 paint 123456:abcdef - owner");
    auto fixed = read("B shared.obj 1 0 paint 123456:654321 - # owner");
    assert(owned.ownerPaint && !fixed.ownerPaint && !read("C shared.obj").ownerPaint);
    assert(near(owned.livery.apply(color(0x123456)), color(0xabcdef)));
    assert(near(fixed.livery.apply(color(0x123456)), color(0x654321)));
}

int main() {
    couplers();
    rotation();
    blades();
    ownerPaint();
    std::puts("Rail couplers, aircraft rotors, previews and owner paint passed");
}
