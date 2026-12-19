#include "../src/graphics3d/pak_ways.h"
#include <cassert>
#include <chrono>
#include <iostream>

namespace fs = std::filesystem;
using namespace s3d;

int main() {
    auto &table=displayRules();
    table.clear();
    assert(!table.load("assets/pak3d/rules"));
    // The common directory is shipped to every player. Descriptor selectors
    // belong in an external pak, even if they only match part of an ID.
    for (const auto &f:fs::directory_iterator("assets/pak3d/rules")) {
        if (f.path().extension()!=".rules") continue;
        std::ifstream input(f.path());
        for (std::string line;std::getline(input,line);) {
            std::istringstream fields(line);
            std::string category, pattern;
            if (!(fields>>category>>std::quoted(pattern))) continue;
            for (auto name:{"way","wayobject","family","bridge","tunnel","vehicle","building",
                           "field","roadsign","crossing","tree","pedestrian","groundobj"}) {
                if (category==name) assert(pattern=="*");
            }
        }
    }
    assert(nativeWayForm("Stripe merge",false,true).kind.empty());
    assert(nativeWayForm("Drain",false,false).kind.empty());
    assert(!rules("way","Arch front").has("bridgePart"));
    assert(!rules("vehicle","Hauler").num("tractorLength"));
    assert(rules("way","S3D_RoadGarden").get("road").empty());
    // Image-only paks can supply hints without a models.tab.
    assert(!table.load("tests/fixtures/pak3d"));
    assert(rules("way","S3D_RoadGarden").get("road").empty());
    assert(rules("way","Arch front").has("bridgePart"));
    assert(nativeWayForm("Stripe merge",false,true).kind=="roadmark");
    assert(nativeWayForm("Stripe merge",false,false).kind.empty());
    for (int i=1; i<=12; ++i) {
        const std::string id="Bed "+std::to_string(100+i).substr(1);
        auto garden=nativeWayForm(id,false,false);
        assert(garden.kind=="garden" && garden.spriteTile);
        assert(rules("way",id).color("flower")==(i==2 ? 0xcc3300u : 0xcc9900u));
    }
    for (const char *id:{"Footpath upper","Footpath lower","Footpath level"}) {
        auto path=nativeWayForm(id,false,false);
        assert(path.kind=="walk" && path.spriteTile);
    }
    auto channel=nativeWayForm("Drain",false,false);
    assert(channel.kind=="channel" && !channel.spriteTile);
    assert(nativeWayForm("Pool",false,false).kind=="basin");
    assert(nativeWayForm("River",false,false).kind.empty());
    assert(nativeWayForm("Narrow gauge",false,false).kind.empty());
    table.clear();
    assert(!table.load("assets/pak3d/rules"));
    assert(!table.load("assets/starter/pak3d"));
    assert(rules("way","S3D_RoadGarden").is("road","garden"));
    assert(!rules("way","Arch front").has("bridgePart"));
    assert(nativeWayForm("Drain",false,false).kind.empty());
    const auto base=fs::temp_directory_path()/
        ("simutrans-display-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(base/"pak/rules/deeper");
    fs::create_directories(base/"user");
    std::ofstream(base/"pak/01.rules") <<
        "\xef\xbb\xbfway \"町*?線\" kind=roadmark tone=013049 requires=tram\n"
        "way \"=A*B\" kind=median\n"
        "way \"町 営線\" tone=ce8124 front=3 # comment\n"
        "vehicle \"町 営線\" eyeHeight=.095\n";
    std::ofstream(base/"pak/02.rules") << "way \"町 営線\" tone=345678\n";
    std::ofstream(base/"pak/rules/00.rules") << "way \"町 営線\" front=2 back=5\n";
    std::ofstream(base/"pak/rules/deeper/wrong.rules") << "way * kind=bad\n";
    assert(!table.load(base/"pak"));
    auto v=nativeWayForm("町 営線",false,true);
    assert(v.kind=="roadmark" && v.tone==0x345678 && v.sides.front==2 && v.sides.back==5);
    assert(nativeWayForm("町 営線",false,false).kind.empty());
    assert(rules("vehicle","町 営線").num("eyeHeight")==.095f);
    assert(rules("way","A*B").is("kind","median") && rules("way","A2B").get("kind").empty());
    auto rev=rulesRevision();
    std::ofstream(base/"user/extra.rules") <<
        "way \"町 営線\" front=~ tone=#102030 test=on bad=nan overflow=1e80 piece=5a\n"
        "way \"町 営線\" tone=aaaaaa broken\n"
        "way \"unterminated field=yes\n";
    assert(table.load(base/"user")==2 && rulesRevision()>rev);
    v=nativeWayForm("町 営線",false,true);
    assert(v.tone==0x102030 && !v.sides.front && v.sides.back==5);
    const auto &r=rules("way","町 営線");
    assert(r.has("test") && r.num("bad",3)==3 && r.num("overflow",2)==2 && r.integer("piece",4)==4);
    table.clear();
    assert(!table.load(base/"missing"));
    assert(rules("way","町 営線").get("tone").empty());
    fs::remove_all(base);
    std::cout << "Display rule matching, overrides, reload and isolation OK\n";
}
