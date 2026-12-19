// clang++ -std=c++17 -O2 tests/rail_tracks.cc -o /tmp/rail-tests && /tmp/rail-tests
#include "../src/graphics3d/streets.h"
#include "../src/graphics3d/way_geometry.h"
#include "../src/graphics3d/guided_deck.h"
#include "../src/graphics3d/rail_deck.h"
#include "../src/graphics3d/road_deck.h"
#include "../src/graphics3d/airfield.h"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace s3d;

static RailTile make(int bits,bool diagonal=false,Vec3 base={}) {
    WayGeometry sections(bits,diagonal);
    RailTile tile{};
    for (int k=0;k<4;k++) if (bits&(1<<k)) {
        const auto side=cross(sections.outward(k),{0,1,0});
        tile.arm[k]={base+sections.center,base+WayGeometry::edge(k),side,side};
    }
    return tile;
}

static bool near(Vec3 a, Vec3 b) { return dot(a-b,a-b)<1e-8f; }

static void customPaths() {
    namespace fs=std::filesystem;
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir=fs::temp_directory_path()/("simutrans-paths-"+std::to_string(stamp));
    if (!fs::create_directory(dir)) std::abort();
    const auto file=dir/"sample.rules";
    const WaySpan span{{0,0,0},{1,.125f,0},{0,0,1},{0,0,1}};
    for (auto kind:{"canal","stream","channel"}) {
        Mesh water;
        const auto shape=rules("waterway",kind).get("shape");
        assert(sweepSection(water,span,shape));
        assert(water.size()==24);
        for (auto &v:water) if (v.mat.z==Water) assert(std::abs(v.p.y-.125f*v.p.x-.034f)<1e-6f);
    }
    for (auto kind:{"monorail","maglev"}) {
        Mesh deck;
        const auto shape=rules("profile",kind).get("shape");
        assert(sweepSection(deck,span,shape,"strips",0,1,0,0,0x808070));
        assert(deck.size()==24 && near(deck.front().c,color(0x808070)));
        assert(!near(deck.back().c,color(0x808070)));
    }
    assert(pathPlacement().arrowEvery>0);
    auto load=[&](const char *text) {
        std::ofstream out(file);
        out<<text;
        out.close();
        if (!out || displayRules().load(dir)) std::abort();
    };
    load(R"(
way "Test *" gauge=.022 tiePitch=.031 headShape=chrome deck=elevated deckPiece=single
way "Test street" roadShape=painted stripe=0
way "Test air" runwayProfile=field
profile field width=.88 airShape=painted
section chrome strips=-.002,0,.002,0,metal,876543
section painted strips=.02,.025,.08,.026,pavers,112233,mirror,.25,.75
guard parapet shape=painted
profile viaduct depth=.12
profile road arrowEvery=0
)");
    auto verify=[&](const Mesh &m) {
        assert(m.size()==12);
        for(float s:{-1.f,1.f}) for(float t:{.25f,.75f}) {
            const auto p=span.at(t,s*.08f,.026f);
            assert(std::any_of(m.begin(),m.end(),[&](const Vertex &v){
                return v.mat.z==Pavers && near(v.p,p) && near(v.c,color(0x112233)) && v.n.y>.9f;
            }));
        }
    };
    Mesh road, air, wall;
    roadSpan(road,span,roadStyle("Test street",50,true),false,false,false,true,true);
    verify(road);
    airfieldSpan(air,span,true,false,false,false,true,0,"Test air");
    verify(air);
    guardSection(wall,span,-1,0,Parapet,0x123456,true,false);
    verify(wall);
    assert(deckProfile().depth==.12f);
    assert(pathPlacement().arrowEvery==0);
    assert(railSlab("Test line")==RailSlab::Single);
    {
        auto style=railStyle("Test line",false,false,false,0);
        assert(style.pitch==.031f && style.gauge==.022f);
        Mesh heads;
        railHeads(heads,span,style,false,false);
        assert(heads.size()==12);
        for (auto &v:heads) {
            assert(v.mat.z==Metal && near(v.c,color(0x876543)));
            const float x=std::abs(v.p.z);
            assert(std::abs(std::abs(x-style.gauge)-.002f)<1e-6f);
        }
    }
    // Cached sections and shared viaduct dimensions must both update.
    load(R"(
section painted strips=-.15,.025,.15,.025,brick,123456
profile viaduct depth=.07
way "Test line" gauge=0 tiePitch=-1
)");
    road.clear();
    roadSpan(road,span,roadStyle("Test street",50,true),false,false,false,true,true);
    assert(road.size()==6 && road.front().mat.z==Brick && near(road.front().c,color(0x123456)));
    assert(deckProfile().depth==.07f);
    auto bad=railStyle("Test line",false,false,false,0);
    assert(bad.gauge>0 && bad.pitch>0);
    for (auto text:{"0,0,1,0,stone,ffffff","0,0,1,0,plain,GGGGGG",
                    "0,0,1,0,metal,123456,once,.9,.2","0,0,1,0,plain,123456;2,2,2,2,glass,000000"})
        assert(!PathSection{}.parse(text));
    fs::remove(file);
    fs::remove(dir);
}

static void seams(const RailTile &tile,int bits,int frame,bool narrow,bool detail,bool close,
                  std::string_view id) {
    Mesh m;
    trackTile(m,tile,bits,narrow,false,false,id,detail,close,frame);
    assert(!m.empty() && !(m.size()%3));
    for (auto &v:m) {
        assert(std::isfinite(v.p.x+v.p.y+v.p.z));
        assert(std::isfinite(v.n.x+v.n.y+v.n.z));
    }
    const float gauge=narrow?.015f:.020f, head=detail?.00145f:.0023f;
    for (int k=0;k<4;k++) if (bits&(1<<k))
        for (float sign:{-1.f,1.f}) for (float edge:{-head,head}) {
            const auto p=tile.arm[k].at(1,sign*gauge+edge,railSurface);
            assert(std::any_of(m.begin(),m.end(),[&](const Vertex &v) {
                return v.mat.z==Metal && near(p,v.p) && v.n.y>.5f;
            }));
        }
}

static void checkTransitions() {
    // A cardinal track followed by two opposing corners. A tangent that
    // ever passes 45 degrees and then turns back is the old S-shaped kink.
    const auto id="Main line";
    const Vec3 up{0,1,0};
    for (int entry=0;entry<4;entry++) for (int step:{1,3}) {
        const int turn=(entry+step)%4,corner=step==1 ? entry : turn,edge=(entry+2)%4;
        const int straightBits=entry%2 ? 10 : 5, bendBits=(1<<entry)|(1<<turn);
        const Vec3 in=railAxis(edge),out=railAxis(turn),diagonal=normalize(in+out);
        auto a=make(straightBits),b=make(bendBits,true,in);
        a.joins.neighbor[edge]=1<<corner;
        b.joins.neighbor[entry]=straightBits==5 ? 16 : 32;
        b.joins.neighbor[turn]=1<<((corner+2)%4);
        a.joins.turn[edge]=b.joins.turn[entry]=turn+1;
        const Vec3 center=a.arm[edge].a, boundary=a.arm[edge].b;
        const Vec3 nextCenter=center+in;
        RoadPose seam{};
        for (float length:{0.f,.75f}) {
            float prev=0;
            RoadPose last{};
            for (bool bend:{false,true}) for (int n=0;n<=64;n++) {
                const float t=float(n)/64;
                const Vec3 p=bend ? boundary+(in+out)*(.5f*t) : center+in*(.5f*t);
                const auto f=bend ? railBendPose(p,nextCenter,in+out,out,true,id,length,b.joins) :
                                    railStraightPose(p,center,in,turn+1,length);
                const auto r=bend ? railBendPose(p,nextCenter,(in+out)*-1,in*-1,true,id,length,b.joins) :
                                    railStraightPose(p,center,in*-1,turn+1,length);
                assert(near(f.position,r.position) && near(f.forward,r.forward*-1));
                const float angle=dot(f.forward,out);
                assert(angle>=prev-.00001f && angle<=.70711f);
                prev=angle;
                if (!n && bend)
                    assert(near(last.position,f.position) && near(last.forward,f.forward));
                else if (n) assert(dot(f.position-last.position,in)>0);
                else assert(near(f.position,center) && near(f.forward,in));
                if (n==64 && !bend && length==0) seam=f;
                last=f;
            }
            assert(near(last.position,b.arm[turn].b) && near(last.forward,diagonal));
        }
        const auto wireA=railFittingSpan(a,straightBits,edge);
        const auto wireB=railFittingSpan(b,bendBits,entry);
        const auto wireC=railFittingSpan(b,bendBits,turn);
        assert(near(wireA.a,center) && near(wireA.b,seam.position));
        assert(near(wireA.b,wireB.b) && near(wireA.endSide,wireB.endSide*-1));
        assert(near(wireB.a,wireC.a) && near(wireB.side,wireC.side*-1));
        assert(near(wireC.b,b.arm[turn].b) && near(wireC.endSide,cross(diagonal,up)));
        // A single straight tile may ease into unrelated curves at both ends.
        a.joins.turn[entry]=(turn+2)%4+1;
        assert(near(railFittingSpan(a,straightBits,entry).a,wireA.a));
        assert(near(railFittingSpan(a,straightBits,entry).side,wireA.side*-1));
        for (int lod=0;lod<3;lod++) {
            const bool detail=lod!=0,close=lod==2;
            for (const auto *tile:{&a,&b}) {
                const int bits=tile==&a ? straightBits : bendBits;
                Mesh m;
                trackTile(m,*tile,bits,false,false,false,id,detail,close,0);
                railDeckTile(m,*tile,bits,id,detail,close,0,{},0,true,false,[](Vec3,Vec3){});
                for (float sign:{-1.f,1.f}) for (float offset:{trackDeck,.068f,.020f+(detail?.00145f:.0023f)}) {
                    const float h=offset==trackDeck?0.f:offset==.068f?.029f:railSurface;
                    const auto p=seam.position+cross(seam.forward,up)*(offset*sign)+up*h;
                    assert(std::any_of(m.begin(),m.end(),[&](const Vertex &v){return near(v.p,p);}));
                }
            }
        }
    }
}

static void checkLadder() {
    // Facing 7/13 turnouts in a yard. Test both inclinations and all rotations.
    const auto id="Raised center";
    const float arm=railArm(id);
    const Vec3 up{0,1,0};
    for(int k=0;k<4;k++) {
        const int j=(k+1)%4, next=(k+2)%4, reverse=(j+2)%4;
        const auto delta=(WayGeometry::edge(j)-Vec3{.5f,0,.5f})*2;
        const int trunk=(k%2)?10:5;
        const int ra=(1<<k)|(trunk==5?16:32);
        const int rb=(1<<next)|(trunk==5?16:32);
        const auto bitsA=trunk|(1<<j),bitsB=trunk|(1<<reverse);
        RailTile a=make(bitsA),b=make(bitsB,false,delta);
        a.joins.neighbor[j]=rb;
        b.joins.neighbor[reverse]=ra;
        const auto curveA=railCorner(a,k,arm),curveB=railCorner(b,next,arm);
        // Both curves have their final edge on the same seam. Traversal
        // of the second tile therefore reverses its local parameter.
        const auto last=curveA.sample(1),first=curveB.sample(1);
        const auto diagonal=normalize(a.arm[j].b-a.arm[k].b);
        assert(near(last.position,first.position));
        assert(near(last.forward,diagonal));
        assert(near(last.forward,first.forward*-1));
        assert(near(curveA.sample(0).forward,(a.arm[k].a-a.arm[k].b)*2));
        assert(near(railCornerSide(a,k,j),railCornerSide(b,next,reverse)*-1));
        // Check actual rail head and ballast section vertices on each side
        // of the joint, not only the spine's tangent.
        for (bool detail:{false,true}) {
            Mesh ma,mb;
            const int frame=k%2?21:16;
            trackTile(ma,a,bitsA,false,false,false,id,detail,detail,frame);
            trackTile(mb,b,bitsB,false,false,false,id,detail,detail,frame);
            for (float sign:{-1.f,1.f}) for (float off:{.068f,.02f+(detail?.00145f:.0023f)}) {
                const auto p=last.position+up*(off==.068f?.029f:railSurface)+cross(diagonal,up)*(off*sign);
                for(const auto *mesh:{&ma,&mb})
                    assert(std::any_of(mesh->begin(),mesh->end(),[&](const Vertex &v){return near(p,v.p);}));
            }
        }
        const auto entry=(a.arm[k].a-a.arm[k].b)*2,exit=delta;
        for(int n=0;n<=12;n++) {
            const float t=float(n)/12;
            auto p=a.arm[k].b+(a.arm[j].b-a.arm[k].b)*t;
            const auto f=railBendPose(p,a.arm[k].a,entry+exit,exit,false,id,0,a.joins);
            assert(near(f.position,curveA.sample(t).position));
            assert(near(f.forward,curveA.sample(t).forward));
            const auto r=railBendPose(p,a.arm[k].a,(entry+exit)*-1,entry*-1,false,id,0,a.joins);
            assert(near(f.position,r.position) && near(f.forward,r.forward*-1));
        }
        // An isolated corner or a branch facing the wrong switch remains
        // perpendicular. Two linked boundaries emit a true diagonal.
        a.joins.neighbor[j]=ra;
        assert(near(railCorner(a,k,arm).sample(1).forward,exit));
        a.joins.neighbor[k]=a.joins.neighbor[j]=rb;
        const auto chain=railCorner(a,k,arm);
        for(int n=0;n<=12;n++) assert(near(chain.sample(n/12.f).forward,diagonal));

        // With frame -1, both diagonals are open on the
        // branch edge, while only one continues through the next turnout.
        a.joins.neighbor[k]=a.joins.neighbor[j]=railRoutes(bitsB,-1,id);
        assert(near(railCorner(a,k,arm).sample(.5f).forward,diagonal));
        const auto other=railCorner(a,j,arm);
        assert(near(other.sample(0).forward,normalize(a.arm[next].b-a.arm[j].b)));
        assert(near(other.sample(1).forward,entry));
        Mesh points;
        railPoints(points,a,railStyle(id,false,false,false,0),railRoutes(bitsA,-1,id),
                   bitsA,arm,true);
        for(const auto &v:points) assert(dot(v.p-a.arm[j].b,delta)<-.25f);
    }
}

static void checkGuidedDecks() {
    assert(!guidedWay("Footpath level"));
    assert(!guidedWay("Boundary front"));
    for(int bits:{5,10}) {
        const auto tile=make(bits);
        const auto front=bits==5?Vec3{1,0,0}:Vec3{0,0,1};
        const auto midpoint=Vec3{.5f,0,.5f};
        for(auto name:{"Beam front","Beam center",
                       "Beam back","Linear center",
                       "Linear front","Linear back",
                       "Tyre front","Tyre back"}) {
            assert(guidedWay(name));
            const GuidedProfile style(name);
            Mesh mesh;
            bool before=false,after=false;
            int posts=0;
            guidedDeckTile(mesh,tile,bits,name,true,true,-1,{},false,
                [&](Vec3 p,Vec3,float,bool) {
                    const auto offset=dot(p-midpoint,front);
                    before|=offset<-.2f;
                    after|=offset>.2f;
                    ++posts;
                });
            assert((posts==0)==style.noPier);
            if (style.agt || style.linear) {
                // Only the external side of the slab carries a barrier.
                for (const auto &v:mesh) if(v.p.y>.125f) {
                    before|=dot(v.p-midpoint,front)<0;
                    after|=dot(v.p-midpoint,front)>0;
                }
                assert(before==style.back && after==style.front);
            } else {
                // A straddle beam is supported from the shared inside edge.
                assert(before==!style.back && after==!style.front);
            }
        }
    }
}

// Test the floor in isolation: neighbouring ways cannot close an edge or
// force a slab to appear. Bits 5 and 10 must agree after a quarter turn.
static void parallelDecks() {
    assert(railSlab("Viaduct front")==RailSlab::Front);
    assert(railSlab("Raised bank")==RailSlab::None);
    assert(railSlab("Cutting back",true)==RailSlab::Back);
    assert(railSlab("Gallery center")==RailSlab::Center);
    auto support=[](Vec3,Vec3){};
    for (int bits:{5,10}) for (bool detail:{false,true}) {
        auto check=[&](const Mesh &m,int piece,float height) {
            bool front=false,back=false;
            float area=0;
            for (auto &v:m) {
                assert(std::isfinite(v.p.x+v.p.y+v.p.z+v.n.x+v.n.y+v.n.z));
                const float u=bits==5?v.p.x:v.p.z;
                if (v.p.y>height+.015f) {
                    front|=u>.95f;
                    back|=u<.05f;
                }
            }
            for (size_t i=0;i<m.size();i+=3) {
                const auto a=m[i].p,b=m[i+1].p,c=m[i+2].p;
                if (a.y==height && b.y==height && c.y==height)
                    area+=cross(b-a,c-a).y*.5f;
            }
            assert(std::abs(area-1.f)<.001f);
            assert(front==(piece==1 || piece==4));
            assert(back==(piece==2 || piece==4));
        };
        for (auto name:{"Raised front","Raised back","Raised center",
                        "Raised single","Viaduct center","Gallery front","Gallery back",
                        "Gallery center","Gallery open center","Gallery open back"}) {
            Mesh m;
            railYardDeck(m,make(bits),bits,name,detail,0,{},0,0,support);
            check(m,int(railSlab(name)),0);
        }
        for (int piece=1;piece<=4;++piece) {
            Mesh m;
            pavedRoadTile(m,{},bits,piece,42,0x313131,true,true,true,detail,{},false,
                          [](float,float){return roadSurface;});
            check(m,piece,roadSurface);
        }
    }
    for (int bits:{3,6,9,12}) for (bool swap:{false,true}) {
        assert(!splitRoadSlab(bits,3,swap) && splitRoadSlab(bits,4,swap));
        assert(splitRoadSlab(bits,1,swap)!=splitRoadSlab(bits,2,swap));
        assert(splitRoadSlab(bits,2,swap)==(swap?(bits==3 || bits==6):(bits==6 || bits==12)));
    }
}

int main() {
    assert(s3d::displayRules().load("assets/pak3d/rules")==0);
    assert(s3d::displayRules().read("tests/fixtures/pak3d/rules/rail.rules")==0);
    parallelDecks();
    checkTransitions();
    checkLadder();
    checkGuidedDecks();
    const auto main="Main line";
    // Switch rows 16..25 alternate NW-SE and NE-SW, the next ten
    // are Y turnouts and three-way switches in way_desc_t image order.
    assert(railRoutes(7,0,main)==(16|1|2));
    assert(railRoutes(7,16,main)==(16|1));
    assert(railRoutes(7,21,main)==(16|2));
    assert(railRoutes(7,26,main)==(1|2));
    assert(railRoutes(15,20,main)==(16|32|1|4));
    assert(railRoutes(15,25,main)==(16|32|2|8));
    assert(railRoutes(15,31,main)==(32|1|2));
    assert(railRoutes(15,0,"Level crossing")==48);
    assert(railRoutes(15,0,main)==63);
    for(int bits=1;bits<16;bits++) for(int frame=0;frame<=35;frame++) {
        if (frame && frame<16) continue;
        for(bool narrow:{false,true}) for(int lod=0;lod<3;lod++) {
            auto tile=make(bits);
            seams(tile,bits,frame,narrow,lod>0,lod==2,main);
        }
    }
    for(int state:{1,2}) for(int leg:{1,2}) {
        const int bits=closeDiagonalLeg(state,leg);
        auto tile=make(bits,true);
        seams(tile,bits,0,true,true,true,main);
        for(int k=0;k<4;k++) if(bits&(1<<k)) {
            const auto outward=WayGeometry(bits,true).outward(k);
            const auto next=WayGeometry(5|((k&1)?10:0),false).outward(k);
            tile.arm[k].endSide=wayJoinSide(outward,next);
        }
        seams(tile,bits,0,false,true,true,main);
        seams(tile,bits,0,false,false,false,main);
    }
    // Rail seats on each turnout curve must agree with the sampled train.
    for (int k=0;k<4;k++) for (auto name:{main,"Fast line","Tram square"}) {
        int j=(k+1)%4, bits=(1<<j)|(1<<k);
        auto tile=make(bits);
        Mesh m;
        trackTile(m,tile,bits,false,false,false,name,true,true,0);
        auto a=tile.arm[k].b,b=tile.arm[j].b,center=tile.arm[k].a;
        auto in=(center-a)*2, out=(b-center)*2;
        for (int n=0;n<=12;n++) {
            float t=n/12.f;
            auto pose=railBendPose(a+(b-a)*t,center,in+out,out,false,name);
            auto reverse=railBendPose(a+(b-a)*t,center,(in+out)*-1,in*-1,false,name);
            for(float length:{.15f,.5f,.9f}) {
                auto forwardCar=railBendPose(a+(b-a)*t,center,in+out,out,false,name,length);
                auto reverseCar=railBendPose(a+(b-a)*t,center,(in+out)*-1,in*-1,false,name,length);
                assert(near(forwardCar.position,reverseCar.position));
                assert(near(forwardCar.forward,reverseCar.forward*-1));
                if(n==0 || n==12) assert(near(forwardCar.position,pose.position));
            }
            assert(near(pose.position,reverse.position));
            assert(near(pose.forward,reverse.forward*-1));
            Vec3 edge=pose.position+cross(pose.forward,{0,1,0})*.02145f+Vec3{0,railSurface,0};
            assert(std::any_of(m.begin(),m.end(),[&](const Vertex &v) {
                return v.mat.z==Metal && near(edge,v.p) && v.n.y>.5f;
            }));
        }
    }
    // The unused south-east quadrant of a north-east turnout has no
    // ballast triangle extending halfway into the adjacent field.
    Mesh fork;
    auto style=railStyle(main,false,false,false,0);
    railJunctionBed(fork,make(7),7,style,railRoutes(7,16,main),railArm(main),true);
    bool notch=false;
    for (auto &v:fork) notch |= near(v.p,{.5f+style.bed,.029f,.5f+style.bed});
    assert(notch && style.tie==0xdecdac);
    Mesh far;
    trackTile(far,make(5),5,false,false,false,main,false,false,0,0x332211);
    assert(far.size()<=30 && near(far.front().c,color(0x332211)));
    assert(railStyle("Ladder",false,false,false,0).ladder);
    assert(railStyle("Slab",false,false,false,0).paved);
    assert(railStyle("Tram green",false,false,true,0).surface==Grass);
    assert(railStyle("Tram square",false,false,true,0).surface==Pavers);
    assert(railStyle("Narrow gauge",true,false,false,0).ties==Bark);
    for (auto name:{"Ladder","Slab",
                    "Tram square","Tram green","Siding"}) {
        for (int bits:{1,5,7,15}) for (bool shared:{true,false}) {
            Mesh m;
            trackTile(m,make(bits,false,{1794,2,880}),bits,false,shared,
                      name[0]=='T',name,true,true,0);
            assert(!m.empty() && !(m.size()%3));
            for (auto &v:m) assert(std::isfinite(v.p.x+v.p.y+v.p.z));
        }
    }
    customPaths();
    std::puts("Rail junctions, curves, diagonal seams, add-on styles, path rules, reload and LOD passed");
}
