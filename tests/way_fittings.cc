// Standalone CPU checks. An optional infrastructure.tab exercises every
// resolved linear object and all four rotations against the same geometry.
#include "../src/graphics3d/viaduct.h"
#include <cassert>
#include <cstdio>
#include <set>

using namespace s3d;
struct Structure {
    std::string kind;
    EdgePair sides;
    unsigned tone=0;
};
#include "../src/graphics3d/way_fittings.inc"
#include "../src/graphics3d/way_furniture.inc"

static Mesh build(std::string kind,const char *id,int bits=5,bool diagonal=false,bool detail=true) {
    Mesh m;
    const WayGeometry geo(bits,diagonal);
    Structure obj{kind,{0,0,0xadb4b5}};
    for (int k=0;k<4;k++) if (bits&(1<<k)) {
        const Vec3 side=cross(geo.outward(k),{0,1,0});
        WaySpan path{geo.center,geo.edge(k),side,side};
        pathDecoration(m,path,obj,detail,trackDeck,k,geo,id);
    }
    if (m.empty()) {
        int first=0;
        while (first<3 && !(bits&(1<<first))) ++first;
        wayFurniture(m,kind,id,geo.center,geo.outward(first),obj.sides.tint,detail);
    }
    assert(!m.empty() && m.size()%3==0);
    for (auto &v:m) {
        assert(std::isfinite(v.p.x+v.p.y+v.p.z));
        assert(std::isfinite(v.n.x+v.n.y+v.n.z));
    }
    return m;
}

int main(int argc,char **argv) {
    // Baseline dimensions apply to every pak, but names alone have no meaning.
    assert(rules("roadsign","Gantry live").num("signHeight")==1);
    assert(rules("roadsign","Gantry live").get("sign").empty());
    assert(rules("roadsign","NoEntry").get("sign").empty());
    assert(rules("wayobject","Feeder").integer("wireSegments")==4);
    assert(!rules("wayobject","Feeder").has("mastCantilever"));
    assert(rules("field","Orchard").get("crop").empty());

    DisplayRules starter;
    assert(starter.read("assets/starter/pak3d/rules/fittings.rules")==0);
    assert(starter.resolve("roadsign","NoEntry").is("sign","barred"));
    assert(starter.resolve("roadsign","Minimum80").is("sign","speed"));
    assert(starter.resolve("roadsign","Gantry live").get("sign").empty());

    assert(displayRules().read("tests/fixtures/pak3d/rules/fittings.rules")==0);
    // The same descriptor may match a family and a more specific variant.
    const auto &gate=rules("roadsign","Gantry live");
    assert(gate.is("sign","guide") && gate.has("truss") && gate.has("electronic"));
    assert(gate.color("board")==0x433335 && gate.num("signHeight")==1);
    assert(rules("roadsign","Gantry hazard").is("sign","warning"));
    assert(rules("roadsign","Exit").is("sign","guide"));
    assert(rules("roadsign","Zebra").is("sign","diamond"));
    assert(rules("roadsign","Limit").is("sign","speed"));
    assert(rules("wayobject","Gantry live").get("sign").empty());
    assert(rules("field","Orchard").has("flowers"));
    assert(!rules("field","Wheat").has("flowers"));
    assert(rules("wayobject","Feeder").has("mastCantilever"));
    assert(rules("wayobject","my_custom_fitting").get("mast").empty());
    for (const auto id:{"Wire A","Wire B","Wire C"}) {
        auto m=build("railfence",id);
        for (auto &v:m) assert(v.p.y>=contactWire);
        assert(build("railfence",id,5,false,false).size()==12);
    }
    for (int bits:{3,5,6,9,10,12}) {
        auto face=build("railpost","Mast near",bits,true);
        auto rear=build("railpost","Mast far",bits,true);
        auto side=[&](const Mesh &m) {
            for (auto &v:m) if (v.p.y>.35f) {
                Vec3 relative=v.p-WayGeometry(bits,true).center;
                return relative.x+relative.z;
            }
            assert(false);
            return 0.f;
        };
        if (bits==5 || bits==10) assert(side(face)>.1f && side(rear)<-.1f);
    }
    auto lo=build("window","Glazing low");
    auto hi=build("window","Glazing high");
    for (size_t j=0;j<lo.size();++j) assert(hi.at(j).p.y-lo[j].p.y>.13f);
    auto back=build("plant","Pots left");
    auto center=build("plant","Pots center");
    auto front=build("plant","Pots right");
    assert(front.size()==center.size() && center.size()==back.size());
    for(size_t j=0;j<back.size();++j) {
        assert(center[j].p.x-back[j].p.x>.39f);
        assert(front[j].p.x-center[j].p.x>.39f);
    }
    auto ap=build("third","Center feed");
    for (const auto &v:ap) assert(std::abs(v.p.x-.5f)<.01f && v.p.y<railSurface);
    assert(build("lights","Lights sparse").size()<build("lights","Lights dense").size());
    if (argc>1) {
        std::ifstream input(argv[1]);
        assert(input.good());
        std::string line,type,name,kind;
        int seen=0;
        // Guide rails are part of the deck mesh (guided_deck.h).
        const std::set<std::string> external={"edge","empty","guide","wire","wirepole","rigid","gantry","trolley"};
        while (std::getline(input,line)) {
            std::istringstream in(line);
            if (!(in>>type>>std::quoted(name)>>kind) || type!="wayobject" || external.count(kind)) continue;
            for (bool detail:{true,false}) for (int bits:{1,2,4,8,3,5,6,9,10,12,7,15})
                build(kind,name.c_str(),bits,true,detail);
            ++seen;
        }
        std::printf("Checked %d way-object definitions\n",seen);
    }
    std::puts("Trackside furniture, planters, wires, and screen geometry passed.");
}
