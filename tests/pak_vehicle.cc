#include "../src/graphics3d/pak_vehicle.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <set>

using namespace s3d;
using namespace s3d::pak;

namespace {
Sprite painted(int w, int h, uint32_t rgb) {
    Sprite s(w, h);
    std::fill(s.pixels.begin(), s.pixels.end(), 0xff000000u | rgb);
    return s;
}

struct Model {
    Mesh mesh;
    std::vector<Sprite> sheets;
    Vec3 low{1e6f,1e6f,1e6f}, high{-1e6f,-1e6f,-1e6f};

    Model(const std::array<Sprite,8> &views, VehicleKind kind, float length = .5f, int raster = 64,
          std::string_view name={}) {
        mesh = vehicleMesh(views,kind,length,raster,[&](const Sprite &s) {
            assert(!s.empty());
            sheets.push_back(s);
            return Region{0,0,float(sheets.size()-1),1,1};
        },name);
        if (mesh.empty()) {
            assert(sheets.empty());
            return;
        }
        assert(mesh.size()%3==0);
        for (size_t i=0; i<mesh.size(); ++i) {
            const auto &v = mesh[i];
            assert(std::isfinite(v.p.x) && std::isfinite(v.p.y) && std::isfinite(v.p.z));
            assert(std::abs(dot(v.n,v.n)-1)<.0001f);
            assert(v.mat.z==float(PakSprite));
            assert(v.tex.z==mesh[i-i%3].tex.z); // never interpolate between atlas pages
            const auto &s = sheets.at(size_t(v.tex.z));
            assert(v.tex.x>=0 && v.tex.x<=float(s.w) && v.tex.y>=0 && v.tex.y<=float(s.h));
            low = {std::min(low.x,v.p.x),std::min(low.y,v.p.y),std::min(low.z,v.p.z)};
            high = {std::max(high.x,v.p.x),std::max(high.y,v.p.y),std::max(high.z,v.p.z)};
        }
        assert(high.x>low.x && high.y>low.y && high.z>low.z);
        assert(std::abs(low.y)<.0001f);
        if (length>0) {
            assert(std::abs(low.z+.5f*length)<.0001f);
            assert(std::abs(high.z-.5f*length)<.0001f);
        }
    }

    // The centre of a painted triangle must come from its own atlas page.
    uint32_t sample(size_t i) const {
        auto uv = (mesh[i].tex+mesh[i+1].tex+mesh[i+2].tex)*(1.f/3);
        const auto &s = sheets.at(size_t(uv.z+.5f));
        return s.at(std::min(s.w-1,int(uv.x)),std::min(s.h-1,int(uv.y)));
    }

    void checkClosed() const {
        using Position = std::array<float,3>;
        std::map<std::pair<Position,Position>,int> edges;
        for (size_t i=0; i<mesh.size(); i+=3) {
            for (size_t k=0; k<3; ++k) {
                const auto p = mesh[i+k].p, q = mesh[i+(k+1)%3].p;
                Position a{p.x,p.y,p.z}, b{q.x,q.y,q.z};
                edges[{a,b}]++;
                edges[{b,a}]--;
            }
        }
        for (const auto &edge : edges) assert(edge.second==0);
    }
};

void directions() {
    using namespace vehicle;
    Views views;
    for (unsigned i=0; i<8; ++i) {
        const bool side = i==SW || i==NE, end = i==SE || i==NW;
        views[i] = painted(side?24:end?8:22, side?12:end?20:18, 0x331100u+i);
        views[i].x = 250-int(i); // different anchors must never change local geometry
        views[i].y = int(i)*75;
    }
    for (Direction i : {SE,NW})
        for (int y=0; y<12; ++y)
            for (int x=0; x<8; ++x)
                views[i].pixel(x,y)=0xffaabbcc;
    Model m(views,VehicleKind::Rail);
    m.checkClosed();
    std::set<uint32_t> used;
    for (size_t i=0; i<m.mesh.size(); i+=3) {
        const uint32_t c=m.sample(i);
        used.insert(c);
        const auto n=m.mesh[i].n;
        if (n.z>.999f) assert(c==0xff331100u+SE);
        if (n.z<-.999f) assert(c==0xff331100u+NW);
        if (n.x>.999f) assert(c==0xff331100u+SW);
        if (n.x<-.999f) assert(c==0xff331100u+NE);
        if (n.y>.999f) assert(c==0xffaabbccu);
    }
    assert(used.size()==9); // four corners, two sides, two ends and roof
    assert(displayRules().read("tests/reconstruction.rules")==0);
    Model altered(views,VehicleKind::Rail,.5f,64,"Altered");
    altered.checkClosed();
    assert(altered.sheets.size()==2); // SW + SE only, with mirrored opposite sides.
    assert(std::abs(altered.high.x-.75f*m.high.x)<.00001f);
    assert(std::abs(altered.high.y-1.5f*m.high.y)<.00001f);
    Model simple(views,VehicleKind::Rail,.5f,64,"No corners");
    assert(simple.sheets.size()==4);
    for (const auto &v:simple.mesh)
        if (v.n.y>.999f) assert(v.tex.z==3); // rear supplies both roof halves
    auto intact = m.mesh;
    for (auto &s : views) s.x=s.y=0;
    Model shifted(views,VehicleKind::Rail);
    assert(shifted.mesh.size()==intact.size());
    for (size_t i=0; i<intact.size(); ++i)
        assert(dot(shifted.mesh[i].p-intact[i].p,shifted.mesh[i].p-intact[i].p)==0);

    // Sloping cab implied by the alpha silhouettes must alter geometry.
    for (int x=0; x<8; ++x)
        for (int y=0; y<7-x; ++y) {
            views[SW].pixel(x,y)=0;
            views[NE].pixel(23-x,y)=0;
        }
    Model sloped(views,VehicleKind::Rail);
    sloped.checkClosed();
    float nose=0,tail=0;
    for (const auto &v : sloped.mesh) {
        if (v.p.z==sloped.high.z) nose=std::max(nose,v.p.y);
        if (v.p.z==sloped.low.z) tail=std::max(tail,v.p.y);
    }
    assert(nose<tail*.8f);
}

void incomplete() {
    using namespace vehicle;
    Views views;
    views[S]=Sprite(3,3);
    assert(Model(views,VehicleKind::Car,0).mesh.empty());
    views.fill(painted(1,1,0x336699));
    assert(Model(views,VehicleKind::Rail).mesh.empty());
    views.fill({});
    views[SW]=painted(21,10,0x772299);
    views[SE]=painted(7,17,0x342869);
    Model four(views,VehicleKind::Rail);
    four.checkClosed();
    assert(four.sheets.size()==2);
    views[NE]=views[SW];
    views[NW]=views[SE];
    Model repeated(views,VehicleKind::Rail);
    assert(repeated.sheets.size()==four.sheets.size());

    Sprite oblique(18,14);
    for (int x=0; x<18; ++x)
        for (int y=0; y<5; ++y)
            oblique.pixel(x,8-x/2+y)=0xffaabbcc;
    views.fill(oblique);
    Model single(views,VehicleKind::Road);
    single.checkClosed();
    assert(!single.mesh.empty());

    // Arbitrary slot subsets, including the legacy case where the reader
    // fills missing opposite slots with the very same image.
    for (int mask=1; mask<256; ++mask) {
        views.fill({});
        for (size_t i=0; i<8; ++i) if (mask & (1<<i)) views[i]=oblique;
        Model subset(views,VehicleKind::Road);
        assert(!subset.mesh.empty());
        subset.checkClosed();
    }
    // Even a single head-on view with transparent margins must paint its
    // inferred sides, without holes left by an empty first column or row.
    views.fill({});
    views[SE]=Sprite(8,17);
    for (int y=1; y<16; ++y)
        for (int x=1; x<7; ++x) views[SE].pixel(x,y)=0xff335577;
    Model narrow(views,VehicleKind::Car,0);
    narrow.checkClosed();
    for (size_t i=0; i<narrow.mesh.size(); i+=3) assert(narrow.sample(i)==0xff335577);

    // The missing SW side must face forward when only NE is supplied.
    views[NE]=painted(16,8,0x445566);
    for (int y=0; y<8; ++y) views[NE].pixel(15,y)=0xffabcdef;
    Model mirrored(views,VehicleKind::Rail);
    assert(mirrored.sheets[0].at(0,0)==0xffabcdef);
}

void ship() {
    using namespace vehicle;
    Views views;
    views[SW]=Sprite(48,20);
    views[SE]=Sprite(12,36);
    // A noisy roofline plus a short funnel. Neither should tilt the deck.
    for (int x=0; x<48; ++x) {
        const int top = x>=12 && x<16 ? 0 : 7+x%2;
        for (int y=top; y<20; ++y) views[SW].pixel(x,y)=0xff114477;
    }
    for (int y=0; y<36; ++y)
        for (int x=0; x<12; ++x)
            if (y<18 || std::abs(float(x)-5.5f)<float(36-y)*.4f) views[SE].pixel(x,y)=0xffeeeeee;
    Model liner(views,VehicleKind::Ship,0,32);
    liner.checkClosed();
    assert(liner.high.z-liner.low.z<1.31f);
    std::set<float> levels;
    for (const auto &v : liner.mesh) if (v.n.y>.9999f) levels.insert(v.p.y);
    assert(levels.size()==3);
}

void wings() {
    using namespace vehicle;
    Views views;
    auto &s=views[SW], &f=views[SE];
    s=Sprite(48,18);
    f=Sprite(56,36);
    for (int x=0; x<s.w; ++x)
        for (int y=x>38?1:9; y<15; ++y) s.pixel(x,y)=0xffaabbcc;
    for (int y=3; y<f.h; ++y) {
        int half = y<7 ? 10 : (y>=18 && y<26) ? 28 : 3;
        for (int x=28-half; x<28+half; ++x) f.pixel(x,y)=0xffccaabb;
    }
    Model plane(views,VehicleKind::Air,0,16);
    assert(!plane.mesh.empty());
    plane.checkClosed();
    assert(plane.high.z-plane.low.z<=1.13f);
    float wingTop=0,wingBottom=1;
    for (const auto &v : plane.mesh) if (std::abs(v.p.x)>.75f*plane.high.x) {
        wingTop=std::max(wingTop,v.p.y);
        wingBottom=std::min(wingBottom,v.p.y);
    }
    assert(wingTop>wingBottom && wingTop-wingBottom<.3f*plane.high.y);
    // Separated engine pixels with a one-pixel strut that meets the wing.
    for (int x=36; x<40; ++x)
        for (int y=x==37?26:28; y<32; ++y) f.pixel(x,y)=0xff555555;
    views[NE]=painted(48,18,0x12abef);
    views[NW]=painted(56,36,0x445566);
    Model jet(views,VehicleKind::Air,0,16);
    jet.checkClosed();
    assert(jet.mesh.size()>plane.mesh.size());
    bool found=false;
    for (size_t i=0; i<jet.mesh.size(); i+=3)
        if (jet.mesh[i].n.z>.99f && jet.sample(i)==0xff555555) found=true;
    assert(found);
}
void pakOverrides() {
    assert(rules("vehicle","Hauler").get("tractorLength").empty());
    assert(rules("vehicle","S3D_313_Leading").get("eyeHeight").empty());
    assert(rules("vehicle","JumboCruiser").get("jointFront").empty());
    assert(rules("reconstruction","vehicle_rail").num("spriteGuessWidth")==.106f);

    DisplayRules fleet, starter;
    assert(fleet.read("tests/fixtures/pak3d/rules/ways.rules")==0);
    assert(fleet.resolve("vehicle","Hauler").num("tractorLength")==.25f);
    assert(fleet.resolve("vehicle","Cargo (A)").has("longDrawbar"));
    assert(fleet.resolve("vehicle","JumboCruiser").get("jointFront").empty());
    assert(starter.read("assets/starter/pak3d/rules/vehicles.rules")==0);
    assert(starter.resolve("vehicle","JumboCruiser").is("jointFront","doubleDeck"));
    assert(starter.resolve("vehicle","S3D_313_Leading").num("eyeHeight")==.095f);
    assert(starter.resolve("vehicle","Hauler").get("tractorLength").empty());
}
} // namespace

int main() {
    pakOverrides();
    directions();
    incomplete();
    ship();
    wings();
    std::puts("PAK vehicle directions, silhouettes, sparse layouts, ships and aircraft passed");
}
