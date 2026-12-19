#include "../src/graphics3d/pak_mapping.h"
#include <cassert>
#include <iostream>

using namespace s3d;
using namespace s3d::pak;

static ModelOptions read(const std::string &line) {
    std::istringstream stream(line);
    std::string id;
    std::filesystem::path file;
    return readMapping(stream, id, file);
}

int main() {
    std::istringstream in("\"2階 バス\" \"試験パック/車体 1.obj\" 1.2 -90 tile paint 012345:FEABCD - height 1.1 # note");
    std::string id;
    std::filesystem::path file;
    auto o = readMapping(in,id,file);
    assert(id=="2階 バス" && file.u8string()=="試験パック/車体 1.obj");
    assert(o.sideways() && !o.footprint && o.placementSpecified && o.livery.active());
    const auto car = o.fit({1,1,1},.5f,1.f,.2f);
    assert(std::abs(car.x-.6f)<1e-5f && std::abs(car.y-1.32f)<1e-5f && car.z==1.2f);
    auto lot = read("Tennis_Court tennis.obj 1 270 footprint layouts stacked");
    const auto placement = lot.fit({2,2,3},0,1,1);
    assert(lot.footprint && lot.byLayout && lot.stacked && placement.x==3 && placement.z==2);
    auto base = read("Bus bus.obj");
    const auto bus = base.fit({1,1,1},.5f,.2f,2);
    assert(bus.x==1 && bus.y==1 && bus.z==.25f && !base.placementSpecified);
    assert(read("Depot garage.obj 1 0 # height 4").heightScale==1);
    assert(read("Depot garage.obj 1 0 height 4").heightScale==4);
    assert(read("Depot garage.obj 2 # -90").rotation==0);
    assert(read("@layout/1/Stop shop.obj 1 0 tile").placementSpecified);
    for (const auto &line : {
        "Bus", "Bus \"\"", "Bus /absolute.obj", "Bus a/../escape.obj", "Bus file.obj zero 0",
        "Bus file.obj 0 0", "Bus file.obj 1 NaN", "Bus file.obj inf 0", "Bus file.obj 1 90x",
        "Bus file.obj 1 0 height 0", "Bus file.obj 1 0 height 3x", "Bus file.obj 1 0 paint ABCD -",
        "Bus file.obj -1 0", "Bus file.obj 101 0", "Bus file.obj 1 0 height 25"
    }) {
        bool rejected = false;
        try { read(line); } catch (const std::runtime_error &) { rejected=true; }
        assert(rejected);
    }
    // Every row of the renderer's original starter pack stays valid.
    std::ifstream starter("assets/pak3d/starter/models.tab");
    std::string line;
    size_t rows = 0;
    while (std::getline(starter,line)) {
        if (line.empty() || line[0]=='#') continue;
        read(line);
        ++rows;
    }
    assert(rows>600);
    std::cout << "pak3d mapping, rotations, optional fields, invalid entries and "
              << rows << " original definitions passed\n";
}
