#include "../src/graphics3d/platform_catalog.h"
#include <cassert>
#include <cstdio>

using namespace s3d;

static bool near(Vec3 a,Vec3 b) { return dot(a-b,a-b)<1e-9f; }

int main() {
    using K=PlatformKind;
    PlatformCatalog styles;
    assert(styles.parse("\"island stop\" 0 2 Open 0"));
    assert(styles.parse("\"island stop\" 8 1 Brown 1"));
    assert(styles.parse("\"bus\" 47 3 Bus 1"));
    assert(styles.get("island stop",0).sides==2);
    assert(styles.get("island stop",8).sides==1);
    assert(styles.get("island stop",9).kind==K::Default);
    assert(styles.get("bus",47).kind==K::Bus);
    assert(!styles.parse("stop 112 1 Glass 2048"));
    assert(!styles.parse("stop -1 1 Glass 2048"));
    assert(!styles.parse("stop 3 4 Brown 1"));
    assert(!styles.parse("stop 2 1 unknown 0"));
    for (bool ew : {false,true}) {
        Mesh panels;
        platformCanopy(panels,{},1,ew,true,true);
        for (const auto &v : panels) {
            const float u=ew?v.p.z:v.p.x;
            assert(u>.10f && u<=.501f && v.p.y<.04f);
        }
        const auto half=panels.size();
        assert(half>0);
        panels.clear();
        platformCanopy(panels,{},3,ew,true,true);
        assert(panels.size()==2*half);
    }
    for (auto kind : {K::Brown,K::Light}) {
        Mesh m;
        platformDeck(m,{}, {1,kind,0},5,1,false,.083f,false);
        bool found=false;
        for (auto &v:m) if (v.mat.z==Roof && v.n.y>0 && v.p.y>.27f) {
            assert(near(v.c,color(kind==K::Brown?0x926e60:0xc8b7af)));
            found=true;
        }
        assert(found);
    }
    for (int bits : {5,10,3,6,9,12}) {
        for (int side : {1,2}) {
            const PlatformPath path(bits,side);
            const auto edge=path.edge(0);
            for (int k=0;k<4;k++) if(bits&(1<<k)) {
                const auto p=WayGeometry::edge(k);
                assert(near(p,edge.a) || near(p,edge.b));
                // A native diagonal alternates between the two opposite
                // pairs of edges. The rail, coping and stripes must join.
                const PlatformPath next(path.diagonal ? 15^bits : bits,side);
                const auto shift=(p-Vec3{.5f,0,.5f})*2;
                for (float d : {.073f,.102f,.129f,.15f,.3125f,.5f}) {
                    auto a=path.edge(d),b=next.edge(d);
                    assert(near(a.a,b.b+shift) || near(a.b,b.a+shift));
                }
            }
            for (bool paired : {true,false}) for (bool detail : {true,false})
                for (int fit : {0,1,2,4,8,17,34,256,512,1792})
                    for(auto kind : {K::Brown,K::Light,K::Glass,K::Open,K::Bare,K::Goods,K::Slab}) {
                        Mesh m;
                        platformDeck(m,{}, {side,kind,fit},bits,side,paired,.083f,detail);
                        if (m.empty()) assert((fit&1024) && path.narrow());
                        assert(m.size()%3==0);
                        float area=0;
                        for(size_t i=0;i<m.size();i+=3) {
                            const Vec3 a=m[i].p,b=m[i+1].p,c=m[i+2].p;
                            if (m[i].mat.z==Concrete && a.y==.083f && b.y==a.y && c.y==a.y)
                                area+=cross(b-a,c-a).y*.5f;
                        }
                        if (!path.diagonal && kind!=K::Slab && !(fit&1024))
                            assert(std::abs(area-((fit&4 ? .3125f : .5f)-.073f))<1e-5f);
                        for(auto &v:m) {
                            assert(std::isfinite(v.p.x+v.p.y+v.p.z+v.n.x+v.n.y+v.n.z));
                            assert(v.p.x>=-.0001f && v.p.z>=-.0001f);
                            assert(v.p.x<=1.0001f && v.p.z<=1.0001f);
                            if (kind!=K::Slab && !(fit&256))
                                assert(dot(v.p-path.center,path.across) >= .05f);
                        }
                    }
        }
    }
    assert(displayRules().read("tests/fixtures/pak3d/rules/fittings.rules")==0);
    for (int bits : {5,10}) for (int side : {1,2}) for (bool detail : {false,true})
        for (auto id : {"Footbridge","Steps front","Steps back"}) {
            Mesh m;
            platformStairs(m,{},bits,side,.083f,id,0,detail);
            assert(!m.empty());
            for (auto &v:m) {
                assert(std::isfinite(v.n.x+v.n.y+v.n.z));
                assert(v.p.x>=0 && v.p.x<=1 && v.p.z>=0 && v.p.z<=1);
                if (v.p.y<contactWire)
                    assert(std::abs((bits==5?v.p.x:v.p.z)-.5f)>.1f);
            }
        }
    puts("Platform seams, gauge, paired diagonals, floor area and fittings passed");
}
