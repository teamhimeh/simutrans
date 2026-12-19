#include "../src/graphics3d/preview.h"
#include "../src/graphics3d/traffic.h"
#include "../src/graphics3d/follow.h"
#include "../src/graphics3d/cab_interior.h"
#include "../src/graphics3d/minimap_camera.h"
#include "../src/graphics3d/way_geometry.h"
#include "../src/graphics3d/terrain_geometry.h"
#include "../src/graphics3d/streets.h"
#include "../src/graphics3d/viaduct.h"
#include "../src/graphics3d/airfield.h"
#include "../src/graphics3d/visibility.h"
#include "../src/graphics3d/instance_pose.h"
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

using namespace s3d;
static_assert(stepHeight(1, 1) == .45f && stepHeight(2, 2) == .225f);
static_assert(2 * stepHeight(2, 1) == stepHeight(1, 2)); // Loaded settings take priority.
static_assert(stepHeight(0, 2) == .225f && stepHeight(0, 0) == .45f);
static bool close(float a, float b, float eps=.0001f) { return std::abs(a-b)<eps; }
static bool nearPoint(Vec3 a,Vec3 b) { return dot(a-b,a-b)<1e-9f; }

static void checkRoadStyles() {
    struct Example { const char *name; int speed; bool sidewalks; Surface pavement; bool curb, paint, highway; };
    const Example roads[]={
        {"dirt_road",40,false,DirtRoad,false,false,false},
        {"gavel_road",60,false,GravelRoad,false,false,false}, // native spelling
        {"gravel_road",60,true,GravelRoad,true,false,false},
        {"cobblestone_road",40,true,Pavers,true,false,false},
        {"mip_cobblestone_road",40,false,Pavers,false,false,false},
        {"city_road",50,false,Asphalt,true,true,false},
        {"asphalt",99,false,Asphalt,false,true,false},
        {"asphalt",100,false,Asphalt,false,true,true},
        {"asphalt",120,true,Asphalt,true,true,false}
    };
    assert(roadStyle("cobblestone_road",40,false).tone!=roadStyle("mip_cobblestone_road",40,false).tone);
    // A construction descriptor always selects its own finish, including
    // at a crossing and when the neighbouring tiles become urban.
    for (auto name : {"Garden","Brick","Concrete","Express","Local","Coast"}) {
        const auto key=std::string("S3D_Road")+name;
        for (bool urban : {false,true}) {
            auto style=roadStyle(key,50,urban);
            assert(style.design!=RoadDesign::Standard);
            for (bool crossing:{false,true}) for(bool junction:{false,true}) {
                Mesh road;
                roadSpan(road,{{0,0,0},{.5f,.225f,0},{0,0,1},{0,0,1}},style,junction,crossing,false,true,true);
                assert(!road.empty() && road.front().mat.z==style.pavement);
                for(const auto &v:road) {
                    assert(std::isfinite(v.p.y) && close(dot(v.n,v.n),1));
                    if(crossing)assert(v.mat.z!=Paint);
                }
            }
        }
    }
    const WaySpan path{{3,1,2},{3.5f,1.225f,2},{0,0,1},{0,0,1}};
    for(const auto &r:roads) {
        const auto style=roadStyle(r.name,r.speed,r.sidewalks);
        assert(style.pavement==r.pavement && style.sidewalk==r.curb);
        assert(style.stripe==r.paint && style.highway==r.highway);
        for(bool crossing:{false,true}) {
            Mesh mesh;
            roadSpan(mesh,path,style,false,crossing,false,false,false);
            bool pavement=false,paint=false,curb=false,guardrail=false;
            for(const auto &v:mesh) {
                if(v.mat.z==r.pavement) {
                    pavement=true;
                    assert(close(v.tex.y,v.p.z-2) && close(std::abs(v.tex.y),roadWidth*.5f));
                    assert(close(v.p.y-1,(v.p.x-3)*.45f+roadSurface));
                }
                paint|=v.mat.z==Paint;
                curb|=v.mat.z==Concrete;
                guardrail|=v.mat.z==Metal;
            }
            assert(pavement && curb==r.curb);
            assert(paint==(r.paint&&!crossing) && guardrail==(r.highway&&!crossing));
        }
    }
}

static void checkAirportExpress() {
    const Vec3 east{1,0,0}, south{0,0,1}, center{4,0,7};
    const WaySpan path{center,center+east*.5f,south,south};
    Mesh road;
    roadSpan(road,path,roadStyle("S3D_RoadExpress",120,false),false,false,false,true,false,true);
    bool white=false;
    for(const auto &v:road) if(v.mat.z==Paint && std::abs(v.p.z-center.z)<.02f) {
        assert(v.c.z>.7f && v.p.x>center.x && v.p.x<center.x+.5f);
        white=true;
    }
    assert(white);
    for(auto rearDir : {east, normalize(east+south), south, east*-1.f}) {
        const auto tail=articulatedRear({center,east},rearDir,.93f,.2325f);
        const Vec3 hinge=center-east*(.49f*.93f);
        assert(nearPoint(tail.position+tail.forward*(.45f*.2325f),hinge));
        assert(dot(tail.forward,east)>=0);
    }
    laneArrows(road,path);
    exitBoard(road,path,-1);
    exitBoard(road,path,1);
    // Successive opposite bends have a common position and tangent.
    for(int entry:{0,8}) for(int exit:{0,4}) {
        RoadBend turn{true,entry|exit};
        expressBend(road,turn,center,east,south,0x343638,true);
        for(int i=0;i<=32;++i) {
            const float t=i/32.f;
            const Vec3 chord=center+east*((t-1)*.5f)+south*(t*.5f);
            const auto mid=turn.sample(center,east,south,t);
            const auto bus=roadPose(chord,center,east+south,south,false,0,turn);
            assert(nearPoint(mid.forward,bus.forward));
            assert(nearPoint(mid.position+cross(mid.forward,{0,1,0})*roadLaneOffset,bus.position));
        }
        if(exit) {
            auto a=turn.sample(center,east,south,1.f);
            auto b=RoadBend{true,1}.sample(center+south,south,east,0.f);
            assert(nearPoint(a.position,b.position)&&nearPoint(a.forward,b.forward));
        }
    }
    for(const auto &v:road) assert(close(dot(v.n,v.n),1));
    Mesh runway;
    airfieldSpan(runway,path,true,true,false,false,true);
    float low=center.x,high=center.x;
    for(const auto &v:runway) if(v.mat.z==Asphalt) {
        low=std::min(low,v.p.x);
        high=std::max(high,v.p.x);
    }
    assert(low<center.x-.45f && close(high,center.x+.5f));
    for(const auto &v:runway) if(v.mat.z==Paint) assert(v.p.x>=low && v.p.x<=high);
    AircraftTracking plane;
    plane.reset(center,east);
    plane.update(center+Vec3{.1f,.04f,.1f},.06f,south,1.f);
    assert(plane.pitchSlope>0 && plane.pitchSlope<=.2f && plane.bankSlope<0);
    for(int i=0;i<12;i++) plane.update(center+Vec3{.1f,.04f-.02f*i,.1f+.1f*i},.05f,south,1.f);
    assert(plane.pitchSlope<0 && plane.pitchSlope>=-.105f);
    plane.update(center,.05f,east,0);
    assert(plane.pitchSlope==0 && plane.bankSlope==0);
}

static void checkViaducts() {
    const Vec3 up{0,1,0}, center{4.5f,2,7.5f};
    auto contains=[](const Mesh &m, Vec3 p, Surface kind) {
        return std::any_of(m.begin(),m.end(),[&](const Vertex &v) {
            return v.mat.z==kind && nearPoint(v.p,p);
        });
    };
    // The two tiles are tessellated independently, including in different LODs.
    // Require the actual asphalt, coping, glass and underside to meet, not just
    // the centerline of the curve.
    const EdgePair edges{NoiseScreen,Parapet};
    for(int k=0;k<4;k++) for(int turn:{1,3}) {
        const auto axis=[](int n){return (WayGeometry::edge(n%4)-Vec3{.5f,0,.5f})*2;};
        const auto in=axis(k), out=axis(k+turn), tangent=normalize(in+out);
        const auto join=center+out*.5f, normal=cross(tangent,up);
        assert(edges.at(normal)!=edges.at(normal*-1));
        Mesh decks[2], guards[2], roads[2];
        for(int tile=0;tile<2;tile++) {
            const auto origin=tile ? center+out : center;
            const int diagonal=1<<((k+turn+(tile?2:0))%4);
            curvedRoad(roads[tile],{true,diagonal},origin,tile?out:in,tile?in:out,
                       0x343638,tile==0,true,true,[&](const WaySpan &span,int,int) {
                deckSpan(decks[tile],span,roadDeck,0x383839);
                for(float side:{-1.f,1.f})
                    guardSection(guards[tile],span,side,roadDeck,edges.at(normal*side),
                                 edges.tint,tile==0,false);
            });
            for(float side:{-1.f,1.f}) {
                const auto outward=normal*side;
                assert(contains(roads[tile],join+outward*(roadWidth*.5f)+up*roadSurface,Asphalt));
                assert(contains(decks[tile],join+outward*roadDeck,Concrete));
                assert(contains(decks[tile],join+outward*(roadDeck-.026f)-up*.065f,Concrete));
                const auto outer=join+outward*(roadDeck-.002f);
                assert(contains(guards[tile],outer,Concrete));
                assert(contains(guards[tile],outer+up*.081f,Concrete));
                const auto screen=outer-outward*.009f+up*.157f;
                assert(contains(guards[tile],screen,Glass)==(edges.at(outward)==NoiseScreen));
            }
            // Explicit parapets replace the default steel crash barrier.
            for(const auto &v:roads[tile]) assert(v.mat.z!=Metal);
        }
    }
    // Height comes from the caller. A half tile shares its boundary with a
    // level deck while both parapets and the carriageway follow the ramp.
    for(float grade:{-.45f,-.225f,.225f,.45f}) for(bool rail:{false,true}) {
        const auto dir=normalize(Vec3{1,0,-1}), side=cross(dir,up);
        const auto join=center+(dir+up*grade)*.5f;
        const float width=rail ? trackDeck : roadDeck;
        const WaySpan ramp{center,join,side,side}, flat{join,join+dir*.5f,side,side};
        for(const auto &path:{ramp,flat}) {
            Mesh deck, wall, way;
            deckSpan(deck,path,width,0x504030);
            if(rail) trackSpan(way,path,false,false,true,"slab",false,false);
            else roadSpan(way,path,roadStyle("S3D_RoadExpress",120,false),
                          false,false,false,false,false,true,true);
            for(float s:{-1.f,1.f}) {
                guardSection(wall,path,s,width,Parapet,0x878787,true,false);
                for(auto p:{path.a,path.b}) {
                    assert(contains(deck,p+side*(s*width),Concrete));
                    assert(contains(wall,p+side*(s*(width-.002f))+up*.081f,Concrete));
                    if(rail) assert(contains(way,p+side*(s*.0223f)+up*railSurface,Metal));
                    else assert(contains(way,p+side*(s*roadWidth*.5f)+up*roadSurface,Asphalt));
                }
            }
            for(const auto &v:wall) {
                const auto delta=v.p-path.a;
                const float lift=delta.y-dot(delta,dir)*2*(path.b.y-path.a.y);
                assert(lift>=-.0001f && lift<=.0811f);
                assert(std::abs(dot(delta,side))> (rail?.083f:roadWidth*.5f));
            }
        }
    }
}

static void checkTrainLamps() {
    assert(surfaceKind("rail-lamp")==RailLamp && surfaceKind("rail-head")==RailHead &&
           surfaceKind("rail-tail")==RailTail && surfaceKind("rail-warm")==RailWarm);
    // Each row gives the light on local -Z and +Z. Cover coupled intermediate
    // cabs, separate end cars and a single vehicle in both orientations.
    const char *expected[]={"--","-H","T-","TH","--","H-","-T","HT"};
    for(unsigned mask=0;mask<8;mask++) for(int end:{0,1})
    for(auto kind:{RailLamp,RailHead,RailTail,RailWarm,Emissive}) {
        Vertex lens{};
        lens.tex.z=end?.4f:-.4f;
        lens.p.z=17; // Only local coordinates identify the physical end.
        lens.c=color(0xffc384);
        lens.mat=material(kind);
        resolveTrainLamp(lens,mask);
        if(kind==Emissive) {
            assert(nearPoint(lens.c,color(0xffc384)) && lens.mat.z==Emissive);
            continue;
        }
        const char light=expected[mask][end];
        const bool head=light=='H' && kind!=RailTail, tail=light=='T' && kind!=RailHead && kind!=RailWarm;
        assert(nearPoint(lens.mat,material(head||tail?Emissive:Glass)));
        assert(nearPoint(lens.c,color(head?(kind==RailWarm?0xffb635:0xfff5d8):tail?0xff2011:0x363c3e)));
    }
}

static void checkGradedTracks() {
    assert(close(railSurface,.042f) && close(contactWire-railSurface,.180f));
    for(float rise:{-.45f,.45f}) for(bool narrow:{false,true})
    for(int bed=0;bed<3;bed++) for(int detail=0;detail<3;detail++) {
        const WaySpan path{{2,3,4},{2.5f,3+rise*.5f,4},{0,0,1},{0,0,1}};
        Mesh mesh;
        trackSpan(mesh,path,narrow,bed==1,bed==2,"steel",detail>0,detail==2);
        // Identify the running surfaces by elevation, independently of the
        // order in which sleepers, clips, webs and rail heads are emitted.
        Mesh heads;
        for(size_t i=0;i<mesh.size();i+=3) {
            bool onTop=true;
            for(size_t j=i;j<i+3;j++) {
                const auto &p=mesh.at(j).p;
                const float lift=p.y-3-rise*(p.x-2);
                assert(lift<=.0421f);
                onTop&=close(lift,.042f);
            }
            if(onTop) for(size_t j=i;j<i+3;j++) {
                assert(mesh[j].mat.z==Metal);
                assert(nearPoint(mesh[j].n,normalize({-rise,1,0})));
                heads.push_back(mesh[j]);
            }
        }
        assert(heads.size()==12);
        // Both sides of both rails must meet their neighbours at both ends.
        const float halfGauge=narrow?.015f:.020f, halfHead=detail?.00145f:.0023f;
        for(float t:{0.f,.5f}) for(float axis:{-halfGauge,halfGauge}) for(float edge:{-halfHead,halfHead}) {
            Vec3 target{2+t,3+rise*t+.042f,4+axis+edge};
            assert(std::any_of(heads.begin(),heads.end(),[&](const Vertex &v){return nearPoint(v.p,target);}));
        }
    }
}

static void checkIncline() {
    const Vec3 origin{3,2,-8}, up{0,1,0};
    for(Vec3 dir:{Vec3{1,0,0},Vec3{0,0,-1},normalize({-1,0,1})})
    for(float rise:{-.45f,0.f,.45f}) {
        const Vec3 side=cross(dir,up);
        Mesh mesh;
        triangle(mesh,{0,0,0},{1,0,0},{0,0,-1},{1,1,1});
        const size_t begin=mesh.size();
        triangle(mesh,origin,origin+side,origin+dir,{.5f,.6f,.7f},material(Metal));
        const Mesh original=mesh;
        incline(mesh,begin,origin,dir,rise);
        assert(nearPoint(mesh[begin].p,origin) && nearPoint(mesh[begin+1].p,origin+side));
        assert(nearPoint(mesh[begin+2].p-origin,normalize(dir+up*rise)));
        for(size_t i=0;i<mesh.size();i++) {
            if(i<begin) assert(nearPoint(mesh[i].p,original[i].p) && nearPoint(mesh[i].n,original[i].n));
            else assert(nearPoint(mesh[i].n,normalize(up-dir*rise)));
            assert(nearPoint(mesh[i].tex,original[i].tex));
        }
    }
}

static void checkInstancePose() {
    Livery paint;
    paint.body.parse("-");
    assert(!paint.active());
    paint.body.parse("ffffff:C2C6C6");
    paint.stripe.parse("000000:f56212");
    assert(paint.active());
    assert(nearPoint(paint.apply(color(0xffffff)), color(0xc2c6c6)));
    assert(nearPoint(paint.apply(color(0)), color(0xf56212)));
    assert(nearPoint(paint.apply(color(0xfffffe)), color(0xfffffe)));
    for (auto bad : {"fff:aaa", "aaaaaa:ff::ff", "-12345:FFFFFF", "000000:GGGGGG"}) {
        bool rejected = false;
        try { paint.stripe.parse(bad); } catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
    }
    Mesh model;
    box(model,{.13f,.21f,-.18f},{.8f,.6f,1.45f},{});
    // An oblique normal distinguishes inverse scale from position scale.
    triangle(model,{0,0,0},{.3f,.1f,0},{0,.2f,-.5f},{});
    const MeshRange local(model,0);
    const Vec3 pos{23.5f,4.2f,-7.75f}, up{0,1,0};
    for (Vec3 scale : {Vec3{1,1,1},Vec3{.82f,1.2f,2.4f}})
    for (float yaw : {0.f,1.5707963f,-.73f})
    for (float bank : {0.f,-.31f,.21f})
    for (float rise : {-.45f,0.f,.18f}) {
        InstancePose pose(pos,scale,yaw);
        Mesh reference;
        append(reference,model,pos,scale,yaw);
        const Vec3 dir{std::sin(yaw),0,std::cos(yaw)};
        const Vec3 pivot=bank==0 ? pos : pos+up*.08f;
        auto tilt=[&](Vec3 axis,float slope) {
            incline(reference,0,pivot,axis,slope);
            pose.tilt(pivot,axis,slope);
        };
        if (bank!=0) tilt(cross(dir,up),bank);
        if (rise!=0) tilt(dir,rise);
        const auto bounds=pose.bounds(local);
        for (size_t i=0;i<model.size();++i) {
            const Vec3 n=model[i].n, p=reference[i].p;
            const Vec3 normal=normalize(pose.x*(n.x/pose.sx)+pose.y*(n.y/pose.sy)+pose.z*(n.z/pose.sz));
            assert(nearPoint(pose.point(model[i].p),p) && nearPoint(normal,reference[i].n));
            constexpr float eps=.00002f;
            assert(bounds.low.x-eps<=p.x && p.x<=bounds.high.x+eps);
            assert(bounds.low.y-eps<=p.y && p.y<=bounds.high.y+eps);
            assert(bounds.low.z-eps<=p.z && p.z<=bounds.high.z+eps);
        }
    }
}

static void checkVisibility() {
    auto visible=[](Vec3 center,Vec3 size,const Mat4 &vp) {
        Mesh mesh;
        box(mesh,{0,0,0},{1,1,1},{});
        const auto start=mesh.size();
        box(mesh,center,size,{});
        MeshRange range(mesh,start);
        assert(range.first==int(start) && range.count==int(mesh.size()-start));
        assert(nearPoint(range.low,center-size*.5f) && nearPoint(range.high,center+size*.5f));
        return range.visible(vp);
    };
    const Vec3 unit{1,1,1};
    assert(visible({},unit,identity()));
    assert(visible({},unit*4,identity())); // frustum entirely enclosed
    for(Vec3 axis:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}}) for(float sign:{-1.f,1.f}) {
        assert(visible(axis*(1.2f*sign),unit,identity()));  // intersects
        assert(visible(axis*(1.5f*sign),unit,identity()));  // just touches
        assert(!visible(axis*(1.6f*sign),unit,identity()));
    }
    const auto vp=mul(perspective(1.5707963f,1,1,10),lookAt({3,4,5},{4,4,5},{0,1,0}));
    assert(visible({7,4,5},unit,vp));
    assert(visible({4,4,5},unit,vp) && visible({13,4,5},unit,vp));
    assert(!visible({2,4,5},unit,vp) && !visible({14,4,5},unit,vp));
    assert(visible({7,10,5},{1,6,1},vp) && !visible({7,10,5},unit,vp));
}

static void checkAircraftFollow() {
    // Airliners cover multiple tiles per second. Vary the render cadence
    // while climbing, then descend and reverse on the runway.
    const Vec3 start{31,.96f,20.5f}, velocity{9,4,0};
    AircraftTracking plane;
    plane.reset(start,{1,0,0});
    float time=0;
    Vec3 last=start;
    for (int i=0;i<100;i++) {
        const float dt=i%2?.018f:.057f;
        time+=dt;
        const Vec3 raw=start+velocity*time;
        const auto shown=plane.update(raw,dt,{1,0,0});
        assert(shown.x>=last.x && shown.x<=raw.x && shown.y>=last.y && shown.y<=raw.y);
        if (time>1) assert(nearPoint(shown,raw-velocity*.055f));
        Camera cam;
        cam.pitch=-.5f;
        cam.yaw=2.1f;
        const Vec3 aim{0,.12f,0};
        FollowCamera chase;
        chase.target=shown+aim;
        chase.apply(cam);
        const auto q=project(plane.position()+aim,cam.vp(1.6f));
        assert(close(q.x,0) && close(q.y,0));
        last=shown;
    }
    const Vec3 descent{68.f,10.96f,20.5f};
    plane.reset(descent,{1,0,0});
    last=descent;
    for(int i=1;i<=120;i++) {
        const Vec3 raw=descent+Vec3{.1f*i,-std::min(.1f*i,10.f),0};
        const auto shown=plane.update(raw,.04f,{1,0,0});
        assert(shown.y>=raw.y && shown.y<=last.y && shown.x>last.x);
        last=shown;
    }
    assert(close(last.y,.96f));
    // A one-tile reversal must not snap by pi, including near the yaw wrap.
    plane.reset(start,{1,0,0});
    for(Vec3 dir : {Vec3{-1,0,0},Vec3{-.01f,0,-1},Vec3{.01f,0,-1}}) {
        for (int i=0;i<60;i++) {
            const auto prior=plane.heading;
            plane.update(start,.04f,dir);
            assert(close(dot(plane.heading,plane.heading),1));
            assert(dot(prior,plane.heading)>=std::cos(.2f)-.00001f);
        }
        assert(close(dot(plane.heading,normalize(dir)),1));
    }
    const Vec3 remote{142,.96f,20};
    assert(nearPoint(plane.update(remote,.04f,{1,0,0}),remote));
    assert(nearPoint(plane.heading,{1,0,0}));
}

static void checkMinimapPan() {
    for (float yaw : {-2.3f, 0.f, .65f, 1.6f})
    for (float pitch : {-Camera::pitchLimit, -.7f, -.19f})
    for (float range : {.45f, 2.6f, 19.f, 45.f}) {
        Camera camera;
        camera.yaw=yaw;
        camera.pitch=pitch;
        camera.eye=Vec3{48.5f,3,52.5f}-camera.forward()*range;
        MinimapPan pan;
        pan.begin(camera,range,3);
        // Drag over high ground, then below sea level. Even close vehicle
        // follow distances must survive the change in terrain elevation.
        for (Vec3 target : {Vec3{70.5f,12,62.5f}, Vec3{50.5f,-1,58.5f}}) {
            camera.eye=pan.eyeAt(camera,target,128,128);
            assert(camera.yaw==yaw && camera.pitch==pitch);
            assert(close(dot(target-camera.eye,camera.forward()),range));
            Vec3 q=project(target,camera.vp(1.6f));
            assert(close(q.x,0) && close(q.y,0) && q.z>-1 && q.z<1);
        }
    }
    Camera camera;
    camera.eye={48,15,70};
    camera.yaw=.4f;
    camera.pitch=-.5f;
    MinimapPan pan;
    pan.begin(camera,40,2);
    const Vec3 edge={.5f,3,20.5f}, middle={61.5f,3,61.5f};
    camera.eye=pan.eyeAt(camera,edge,128,128);
    assert(close(camera.eye.x,-Camera::mapMargin));
    const auto q=project(edge,camera.vp(1.6f));
    assert(close(q.x,0) && close(q.y,0));
    camera.eye=pan.eyeAt(camera,middle,128,128);
    assert(close(dot(middle-camera.eye,camera.forward()),40));
    // No terrain under the centre ray. Do not snap back to a default pitch,
    // divide by zero, or plunge from a high observation point to ground level.
    for (float pitch : {-.8f,-.00001f,0.f,.3f,Camera::pitchLimit}) {
        camera.pitch=pitch;
        camera.eye={32,8,18};
        pan.begin(camera,0,2);
        camera.eye=pan.eyeAt(camera,middle,128,128);
        assert(close(camera.eye.y,middle.y+6));
        assert(std::isfinite(camera.eye.x) && std::isfinite(camera.eye.z));
        assert(camera.pitch==pitch && camera.yaw==.4f);
    }
}

static void checkLensZoom() {
    for (float pitch : {0.f, -.61f, -Camera::pitchLimit, .27f}) {
        Camera c;
        c.yaw = 1.3f;
        c.pitch = pitch;
        Camera split = c;
        const auto eye = c.eye, aim = c.forward();
        auto pixel = c.ray(760, 340, 1280, 800);
        const Vec3 landmark = pixel.origin + pixel.dir * 15;
        c.zoom(7.f);
        for (int i=0; i<56; ++i) split.zoom(.125f);
        assert(close(c.verticalFov, split.verticalFov) && c.verticalFov < Camera::fov);
        assert(nearPoint(eye, c.eye) && nearPoint(c.ray(640,400,1280,800).dir, aim));
        auto q = project(landmark, c.vp(1.6f));
        assert(close(q.x, .375f) && close(q.y, .3f));
        c.zoom(-7.f);
        assert(close(c.verticalFov, Camera::fov));
        c.zoom(10000);
        assert(close(c.verticalFov, Camera::minFov));
        c.zoom(-10000);
        assert(close(c.verticalFov, Camera::maxFov));
        c.zoom(0);
        assert(nearPoint(eye, c.eye) && nearPoint(aim, c.forward()));
    }
}

static void checkCab() {
    Camera camera;
    camera.yaw = 1.4f;
    camera.pitch = -.44f;
    FollowCamera exterior;
    exterior.distance = 5.7f;
    CabCamera cab;
    cab.enter(camera, {-1, 0, .001f}, .02f, .09f);
    cab.body.eye = {12, 3, 15};
    cab.look(.54f, -.11f);
    cab.zoom(1000);
    for (float dt : {1.f/120, 1.f/30, .1f}) {
        for (Vec3 heading : {Vec3{-1, 0, -.001f}, {1, 0, 0}, {0, 0, -1}}) {
            for (int i = 0; i < 200; ++i) {
                const float yaw = cab.body.yaw;
                cab.update(heading, .12f, -.17f, dt);
                assert(std::abs(cab.body.yaw - yaw) <= 3.8f * dt + .00001f);
                cab.apply(camera);
                assert(nearPoint(camera.eye, cab.body.eye));
                assert(close(camera.yaw - cab.body.yaw, .54f));
            }
            assert(dot(cab.body.horizontalForward(), normalize(heading)) > .9999f);
        }
    }
    // The ray used to select the world must agree with the sky and the
    // geometry at both zoom limits, including while banking.
    for (float amount : {100.f, -100.f}) {
        cab.zoom(amount);
        cab.apply(camera);
        assert(close(camera.verticalFov, amount > 0 ? .56f : 1.4f));
        const auto ray = camera.ray(1040, 200, 1280, 800);
        auto point = project(ray.origin + ray.dir * 12, camera.vp(1.6f));
        assert(close(point.x, .625f) && close(point.y, .5f));
    }
    cab.center();
    cab.apply(camera);
    assert(close(camera.yaw, cab.body.yaw) && close(camera.verticalFov, CabCamera::defaultFov));
    assert(close(camera.roll, -.17f));
    exterior.target = {8, 6, 9};
    cab.leave(camera, exterior);
    assert(close(camera.yaw, 1.4f) && close(camera.pitch, -.44f));
    assert(close(camera.roll, 0) && close(camera.verticalFov, Camera::fov));
    assert(nearPoint(camera.eye, exterior.target - camera.forward() * 5.7f));

    for (auto kind : {CabKind::Road, CabKind::Rail, CabKind::Aircraft, CabKind::Ship}) {
        const auto checkPart = [](const Mesh &m) {
            assert(!m.empty() && m.size() % 3 == 0);
            for (size_t i = 0; i < m.size(); ++i) {
                const auto &v = m[i];
                assert(std::isfinite(dot(v.p, v.p)) && close(dot(v.n, v.n), 1));
                if (i % 3 == 0) {
                    // Both the shell and the live pointers must leave the view ahead clear.
                    assert(rayTriangle({{}, {0, -.2f, -1}}, v.p, m[i + 1].p, m[i + 2].p) < 0);
                }
            }
        };
        Mesh structure;
        cabInteriorPart(structure, kind, 0, 0, 0, 0, false);
        checkPart(structure);
        for (int kmh : {0, 52, 325, 1000}) {
            Mesh readings;
            cabInteriorPart(readings, kind, kmh, .15f, -.32f, 1.3f, true);
            checkPart(readings);
            // Moving the compass or changing speed must not rebuild the cab.
            assert(readings.size() < structure.size() / 10);
            for (const auto &v : readings)
                assert(int(v.mat.z) == Emissive);
        }
    }
}

static void checkTerrainRays() {
    // Compare candidate rows with a complete terrain scan, including edge
    // and corner ties, horizontal rays, map margins and a vertical camera.
    for (float x : {-.75f, 6.f, 10.4f, 18.f})
    for (float z : {-1.f, 7.5f, 8.f, 18.3f})
    for (float dx : {-1.f, -.37f, 0.f, .75f, 1.f})
    for (float dz : {-1.f, -.01f, 0.f, .000001f, 1.f})
    for (float dy : {0.f, -.44f, -1.f}) {
        Ray ray{{x, dy ? 2.f : .15f, z}, normalize({dx,dy,dz})};
        int visited = 0;
        for (int row = 0; row < 18; ++row) {
            int first=0, end=18;
            const bool pass = rayTileRow(ray, row, first, end);
            if (pass) visited += end-first;
            for (int col = 0; col < 18; ++col) {
                const Vec3 a{float(col),0,float(row)}, b=a+Vec3{1,.3f,0},
                           c=a+Vec3{1,.3f,1}, d=a+Vec3{0,0,1};
                if (rayTriangle(ray,a,b,c)>0 || rayTriangle(ray,a,c,d)>0)
                    assert(pass && first<=col && col<end);
            }
        }
        assert(visited<=54);
    }
}

static void checkUnderDeckBuildings() {
    // Check a shop at z=1 with an elevated platform slab at z=3.
    const float step = stepHeight(2, 2);
    Vec3 deck[4] = {{0,3*step,0}, {1,3*step,0}, {1,3*step,1}, {0,3*step,1}};
    const float origin = step + .01f;
    const float room = deckHeadroom(deck, origin, .065f);
    assert(close(room, .374f));
    assert(fitRoofScale(1, .228f, room) == 1); // c_Doutor already fits.
    for (float top : {.45f, .45f * 2, .291f * 3.093f, .569f * 2}) {
        assert(close(top * fitRoofScale(1, top, room), room));
        assert(fitRoofScale(1, top, 2) == 1);
    }
    assert(close(fitRoofScale(1, .45f, crossingHeight), 1)); // Open frame, no slab.
    assert(close(fitRoofScale(.6f, .45f, room), .6f));
    assert(fitRoofScale(1, .45f, -.02f) == 0);
    assert(fitRoofScale(1, 0, room) == 1);
    for (int i=0; i<4; ++i) {
        deck[i].y -= step;
        assert(close(deckHeadroom(deck, origin, .081f), room - step - .016f));
        deck[i].y += step;
    }
}

static void checkTunnelLining() {
    // All orientations of flat, half-height and full-height grades. A wall
    // must meet both the way and the roof at each end of the tile.
    for (int edge = 0; edge < 4; ++edge) {
        for (float rise : {0.f, stepHeight(2, 2), stepHeight(1, 1)}) {
            Vec3 floor[4] = {{0, -1, 0}, {1, -1, 0}, {1, -1, 1}, {0, -1, 1}};
            floor[edge].y += rise;
            floor[(edge + 1) % 4].y += rise;
            Vec3 neighbor[4]{};
            const int side = (edge + 1) % 4;
            neighbor[(side+3)%4].y = floor[side].y;
            neighbor[(side+2)%4].y = floor[(side+1)%4].y;
            assert(sharedTunnelEdge(floor, side, neighbor));
            neighbor[(side+2)%4].y += .225f;
            assert(!sharedTunnelEdge(floor, side, neighbor));
            const int sides = edge % 2 ? 5 : 10;
            for (bool ceiling : {false, true}) {
                Mesh mesh;
                tunnelLining(mesh, floor, sides, ceiling, color(0x65706b));
                assert(mesh.size() == (ceiling ? 24u : 18u));
                for (int i = 0; i < 4; ++i) {
                    const Vec3 top = floor[i] + Vec3{0, crossingHeight - .01f, 0};
                    bool base = false, foot = false, head = false, roof = false;
                    for (const auto &v : mesh) {
                        if (v.n.y > .5f) base |= nearPoint(v.p, floor[i]);
                        else if (v.n.y < -.5f) roof |= nearPoint(v.p, top);
                        else {
                            foot |= nearPoint(v.p, floor[i]);
                            head |= nearPoint(v.p, top);
                        }
                    }
                    assert(base && foot && head && roof == ceiling);
                }
            }
        }
    }
    Mesh shared;
    Vec3 flat[4] = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}};
    tunnelLining(shared, flat, 0, true, color(0x65706b));
    assert(shared.size() == 12); // A shared bore with its own side walls.
}

int main() {
    assert(s3d::displayRules().load("assets/pak3d/rules")==0);
    assert(s3d::displayRules().load("assets/starter/pak3d/rules")==0);
    checkTerrainRays();
    checkUnderDeckBuildings();
    checkTunnelLining();
    checkLensZoom();
    checkCab();
    checkAircraftFollow();
    checkMinimapPan();
    checkRoadStyles();
    checkAirportExpress();
    checkViaducts();
    checkTrainLamps();
    checkGradedTracks();
    checkIncline();
    checkInstancePose();
    checkVisibility();
    // Off-screen casters whose shadows reach the camera must remain in
    // both cascades. Points beyond the sun-facing receiver plane may go.
    const ShadowClip shadows(identity(),-2);
    assert(!shadows.visible({1,{3,0,0},{4,1,1}}));
    for(float y=0; y<17; y+=.25f) {
        Vec3 p={-.65f*y,y,.40f*y};
        assert(shadows.visible({1,p,p}));
    }
    // Every combination of shared-edge endpoint heights: flat steps, tapered
    // sides, crossing slopes, negative elevations, and equal continuous ground.
    // Area and winding tests detect holes, overlap, and back-face-only walls.
    int wallCases=0;
    const Vec3 tileCorners[]={{0,0,0},{1,0,0},{1,0,1},{0,0,1}};
    const Vec3 wallNormals[]={{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}};
    for(int edge=0;edge<4;edge++)
    for(int ah=-2;ah<=2;ah++)for(int bh=-2;bh<=2;bh++)
    for(int al=-2;al<=2;al++)for(int bl=-2;bl<=2;bl++) {
        Vec3 a=tileCorners[edge], b=tileCorners[(edge+1)%4];
        a.y=ah*.45f; b.y=bh*.45f;
        Mesh walls;
        retainingWall(walls,a,b,al*.45f,bl*.45f);
        assert(walls.size()<=6 && walls.size()%3==0);
        const float da=(ah-al)*.45f,db=(bh-bl)*.45f;
        float expected=0;
        if(da>=0 && db>=0) expected=(da+db)*.5f;
        else if(da>0) expected=da*da/(2*(da-db));
        else if(db>0) expected=db*db/(2*(db-da));
        float area=0;
        for(size_t i=0;i<walls.size();i+=3) {
            auto crossArea=cross(walls[i+1].p-walls[i].p,walls[i+2].p-walls[i].p);
            area+=std::sqrt(dot(crossArea,crossArea))*.5f;
            for(int j=0;j<3;j++) {
                const auto &v=walls[i+j];
                assert(close(dot(v.n,wallNormals[edge]),1));
                assert(v.mat.z==Concrete);
                const float t=dot(v.p-a,Vec3{b.x-a.x,0,b.z-a.z});
                const float top=a.y+(b.y-a.y)*t,bottom=(al+(bl-al)*t)*.45f;
                assert(t>=-.0001f && t<=1.0001f);
                assert(v.p.y>=bottom-.0001f && v.p.y<=top+.0001f);
            }
        }
        assert(close(area,expected));
        wallCases++;
    }
    // Native alternating bends must form one straight diagonal, at every
    // rotation, including equal rail/ballast endpoints on shared boundaries.
    const Vec3 centers[]={{.75f,0,.25f},{.75f,0,.75f},{.25f,0,.75f},{.25f,0,.25f}};
    const int bends[]={3,6,12,9};
    // The two native close-diagonal states pair opposite corners differently.
    assert(closeDiagonalLeg(1,1)==9 && closeDiagonalLeg(1,2)==6);  // NW, SE
    assert(closeDiagonalLeg(2,1)==3 && closeDiagonalLeg(2,2)==12); // NE, SW
    for(int rotation=0;rotation<4;rotation++) {
        const int bits=bends[rotation];
        WayGeometry diagonal(bits,true), corner(bits,false);
        assert(nearPoint(diagonal.center,centers[rotation]));
        assert(nearPoint(corner.center,{.5f,0,.5f}));
        for(int k=0;k<4;k++)if(bits&(1<<k)) {
            const Vec3 dir=diagonal.outward(k),edge=WayGeometry::edge(k);
            assert(close(std::abs(dir.x),std::sqrt(.5f)) && close(std::abs(dir.z),std::sqrt(.5f)));
            // A continuation by the opposite bend, or a cardinal transition.
            for(int neighborBits:{15^bits,k%2==0?5:10}) {
                const WayGeometry next(neighborBits,true);
                const int back=(k+2)%4;
                const Vec3 shift=(edge-Vec3{.5f,0,.5f})*2;
                const Vec3 nextDir=next.outward(back);
                const Vec3 side=wayJoinSide(dir,nextDir*-1);
                const Vec3 nextSide=wayJoinSide(nextDir,dir*-1);
                assert(close(dot(side,cross(dir,{0,1,0})),1));
                for(float offset:{-.11f,-.027f,0.f,.027f,.11f}) {
                    assert(nearPoint(edge+side*offset,shift+WayGeometry::edge(back)-nextSide*offset));
                }
                // The adjacent tile emits its half span in the opposite direction.
                // The same isometric face must receive the same wall on both.
                const EdgePair walls{Parapet,NoEdge};
                const Vec3 up{0,1,0};
                const WaySpan a{diagonal.center,edge,cross(dir,up),side};
                const WaySpan b{shift+next.center,shift+WayGeometry::edge(back),
                                cross(nextDir,up),nextSide};
                const float sign=walls.at(side)==Parapet ? 1.f : -1.f;
                for(const auto &span:{a,b}) {
                    Mesh guard;
                    for(float s:{-1.f,1.f})
                        guardSection(guard,span,s,trackDeck,walls.at(span.endSide*s),
                                     walls.tint,false,false);
                    const Vec3 join=edge+side*(sign*(trackDeck-.002f))+up*.081f;
                    assert(std::any_of(guard.begin(),guard.end(),[&](const Vertex &v){
                        return nearPoint(v.p,join);
                    }));
                }
                if(neighborBits==(15^bits)) {
                    assert(nearPoint(dir,nextDir*-1));
                    assert(nearPoint(diagonal.center+dir*std::sqrt(.5f),shift+next.center));
                }
            }
        }
    }
    // End pieces, straights and junctions never become diagonals even if a
    // caller passes a stale flag from an earlier topology.
    for(int bits:{0,1,2,4,8,5,10,7,11,13,14,15})
        assert(nearPoint(WayGeometry(bits,true).center,{.5f,0,.5f}));
    // Following must settle without overshoot, independent of frame rate;
    // orbiting changes only the camera, never the sampled vehicle target.
    FollowCamera slow, fast;
    const Vec3 destination{1, 2, 3};
    for (int n=0;n<30;n++) slow.update(destination, 1.f/30);
    for (int n=0;n<120;n++) fast.update(destination, 1.f/120);
    assert(close(slow.target.x,fast.target.x));
    assert(close(slow.target.y,fast.target.y));
    assert(close(slow.target.z,fast.target.z));
    FollowCamera chase;
    for (int n=0;n<100;n++) {
        auto previous=chase.target;
        chase.update({float(n)/100,0,0},1.f/60);
        assert(chase.target.x>=previous.x && chase.target.x<=float(n)/100);
        assert(chase.target.x-previous.x<.011f);
    }
    // A native train reverses its formation at a terminus: the leading
    // position changes by more than a tile even though the train is stopped.
    for (float dt : {1.f/60, 1.f/30, .1f}) {
        FollowCamera terminus;
        terminus.reset({0,0,0});
        for (int n=0;n<120;n++) {
            const float before=terminus.target.x;
            terminus.update({1.44f,0,0},dt);
            assert(terminus.target.x-before<.7f);
            assert(terminus.target.x>=before && terminus.target.x<=1.44001f);
        }
        assert(close(terminus.target.x,1.44f));
        terminus.reset({5,0,0});
        assert(close(terminus.velocity.x,0) && close(terminus.target.x,5));
    }
    Camera orbit;
    chase.target={10,20,30};
    // Stop names and bars follow a circular range around the vehicle, even
    // at the maximum exterior camera distance or looking away from travel.
    for (float zoom : {-50.f, 50.f}) {
        chase.zoom(zoom);
        assert(chase.stopInRange(18,30,true));
        assert(!chase.stopInRange(18.01f,30,true));
        assert(!chase.stopInRange(4,24,true));
        assert(chase.stopInRange(4,24,false));
        assert(chase.stopInRange(10,18,false));
        assert(!chase.stopInRange(10,17.99f,false));
        assert(!chase.stopInRange(19,39,false));
    }
    chase.distance=2.6f;
    for(float yaw:{-3.f,0.f,2.f})for(float pitch:{-Camera::pitchLimit,0.f,Camera::pitchLimit}) {
        orbit.yaw=yaw;orbit.pitch=pitch;chase.apply(orbit);
        auto delta=orbit.eye-chase.target;
        assert(close(dot(delta,delta),chase.distance*chase.distance,.0001f));
        auto centre=project(chase.target,orbit.vp(1.6f));
        assert(close(centre.x,0) && close(centre.y,0));
    }
    chase.zoom(1000); assert(close(chase.distance,.45f));
    chase.zoom(-1000); assert(close(chase.distance,32.f));
    // Explicit compass expectations catch swapped handedness and the missing
    // baseline lane offset which used to be embedded in the 2D sprites.
    int laneCases=0;
    const Vec3 cardinal[]={{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}};
    // The 2D sprite raster used to collapse each run of 16 steps to a single
    // pose. Each simulation step must move the 3D bus, also at a tile seam.
    for (auto d : cardinal) {
        const Vec3 entry{53, .9f, 72};
        Vec3 last = entry;
        for(unsigned step = 1; step <= 256; ++step) {
            const auto pos = roadProgress(entry,d,step,256,181);
            assert(nearPoint(pos-last,d*(1.f/256)));
            last=pos;
        }
        assert(nearPoint(last,roadProgress(entry+d,d,0,256,181)));
        const Vec3 side=cross(d,{0,1,0});
        for(auto length : {128u,181u,200u}) {
            const Vec3 center = entry+d*.5f;
            for(float sign : {-1.f,1.f}) {
                const Vec3 out = side*sign;
                const Vec3 chord = roadProgress(entry,d+out,length,256,length);
                assert(nearPoint(chord,center+out*.5f));
                const auto pose=roadPose(chord,center,d+out,out,false,0);
                assert(nearPoint(pose.position,roadPose(chord,center+out,out,out,false,0).position));
            }
        }
    }
    // Vary the frame cadence, then stop, accelerate and teleport. The
    // rendered bus and the chase camera share exactly one displacement.
    RoadTracking motion;
    const Vec3 beginning{50,.925f,72.6f};
    motion.reset(beginning);
    Vec3 previous=beginning;
    Vec3 aim{0,.12f,0};
    for(int i=1;i<500;i++) {
        const float dt=i%3==0 ? .067f : .018f;
        const Vec3 raw=beginning+Vec3{std::min(i,400)/256.f,0,0};
        const Vec3 shown=motion.update(raw,dt,{1,0,0});
        assert(shown.x>=previous.x && shown.x<=raw.x);
        assert(nearPoint(raw+motion.offset,shown));
        for(float yaw:{.72f,1.56f,3.14f}) {
            Camera cam;cam.yaw=yaw;cam.pitch=-.5f;
            FollowCamera camera;camera.target=shown+aim;camera.apply(cam);
            const auto projected=project(raw+motion.offset+aim,cam.vp(1.6f));
            assert(std::abs(projected.x)<.0001f && std::abs(projected.y)<.0001f);
        }
        previous=shown;
    }
    assert(nearPoint(previous,beginning+Vec3{400.f/256,0,0}));
    motion.update(previous+Vec3{.4f,0,0},.02f,{1,0,0});
    assert(dot(motion.offset,motion.offset)<=.003601f);
    assert(nearPoint(motion.update(beginning,.02f,{1,0,0}),beginning));
    assert(nearPoint(motion.offset,{}));
    // Starter Valley terminus. The native bus changes lanes and heads
    // back by 15/256 of a tile as soon as it leaves the stop.
    const Vec3 departure=beginning+Vec3{.2f,0,-15.f/256};
    previous=motion.update(departure,.02f,{0,0,-1});
    assert(previous.x>beginning.x && previous.x<beginning.x+.04f);
    assert(motion.heading.z==-1 && nearPoint(motion.position(),previous));
    for(int i=0;i<40;i++) {
        const Vec3 shown=motion.update(departure,.02f,{0,0,-1});
        assert(shown.x>=previous.x && shown.x<=departure.x && shown.z<=previous.z);
        previous=shown;
    }
    assert(nearPoint(motion.position(),departure));
    const Vec3 rightSides[]={{1,0,0},{0,0,1},{-1,0,0},{0,0,-1}};
    auto same=[](Vec3 a,Vec3 b){return close(a.x,b.x)&&close(a.y,b.y)&&close(a.z,b.z);};
    for(int d=0;d<4;d++)for(bool left:{false,true})for(int passing:{-1,0,1}) {
        const Vec3 center{12.5f,7,19.5f};
        const auto pose=roadPose(center,center,cardinal[d],cardinal[d],left,passing);
        const float side=(left?-1.f:1.f)*(passing>0?-1.f:passing<0?1.2f:1.f);
        assert(same(pose.position,center+rightSides[d]*(.1f*side)));
        assert(same(pose.forward,cardinal[d]));
        const auto opposing=roadPose(center,center,cardinal[(d+2)%4],cardinal[(d+2)%4],left,passing);
        assert(same((pose.position+opposing.position)*.5f,center));
        assert(pose.position.y==center.y);
        laneCases++;
        for(int turn:{1,3}) {
            const Vec3 incoming=cardinal[d],outgoing=cardinal[(d+turn)%4];
            const Vec3 entry=center-incoming*.5f,exit=center+outgoing*.5f;
            const auto start=roadPose(entry,center,incoming+outgoing,outgoing,left,passing);
            const auto end=roadPose(exit,center,incoming+outgoing,outgoing,left,passing);
            assert(same(start.position,roadPose(entry,center,incoming,incoming,left,passing).position));
            assert(same(end.position,roadPose(exit,center,outgoing,outgoing,left,passing).position));
            assert(same(start.forward,incoming)&&same(end.forward,outgoing));
            Vec3 previous=start.position;
            for(int step=0;step<=100;step++) {
                const float t=step/100.f;
                const auto point=entry*(1-t)+exit*t;
                const auto pose=roadPose(point,center,incoming+outgoing,outgoing,left,passing);
                assert(pose.position.y==point.y);
                assert(close(dot(pose.forward,pose.forward),1));
                assert(dot(pose.forward,incoming)>=0&&dot(pose.forward,outgoing)>=0);
                assert(dot(pose.position-previous,pose.position-previous)<.0004f);
                const auto local=pose.position-center;
                assert(std::min(std::abs(local.x),std::abs(local.z))<roadWidth*.5f);
                const auto reverse=roadPose(point,center,(incoming+outgoing)*-1,incoming*-1,left,passing);
                assert(close(std::sqrt(dot(pose.position-reverse.position,pose.position-reverse.position)),.2f*std::abs(side)));
                previous=pose.position;
                laneCases++;
            }
        }
    }
    // Screen projection and construction rays must agree at arbitrary yaw/pitch,
    // including exact poles, on both landscape and portrait windows.
    int cameraCases=0;
    for(float yaw: {-3.f,-1.2f,0.f,1.4f,4.f}) for(float pitch:{-Camera::pitchLimit,-1.53f,-.7f,0.f,.9f,1.53f,Camera::pitchLimit}) {
        Camera c;c.eye={31,9,17};c.yaw=yaw;c.pitch=pitch;
        assert(close(dot(c.forward(),c.right()),0));
        // WASD has the same world bearing and speed at every pitch, including
        // +/-90 degrees. In particular, the tiny cosine at the poles must not
        // erase or reverse the movement direction.
        const Vec3 forward=c.horizontalForward(),right=c.right();
        assert(forward.y==0 && right.y==0);
        assert(close(dot(forward,forward),1) && close(dot(right,right),1));
        assert(close(dot(forward,right),0));
        Camera level=c;level.pitch=0;
        assert(close(dot(forward,level.forward()),1));
        assert(close(dot(right,normalize(cross(level.forward(),{0,1,0}))),1));
        for(float f:{-1.f,0.f,1.f})for(float r:{-1.f,0.f,1.f}) {
            const auto moved=c.eye+(forward*f+right*r)*3.f;
            assert(moved.y==c.eye.y);
            assert(close(dot(moved-c.eye,forward),f*3));
            assert(close(dot(moved-c.eye,right),r*3));
        }
        for(auto size: {std::pair<float,float>{1512,949},{800,1200}}) {
            for(auto point: {std::pair<float,float>{.05f,.1f},{.5f,.5f},{.9f,.8f}}) {
                auto ray=c.ray(point.first*size.first,point.second*size.second,size.first,size.second);
                auto projected=s3d::project(ray.origin+ray.dir*23,c.vp(size.first/size.second));
                assert(close(projected.x,point.first*2-1));
                assert(close(projected.y,1-point.second*2));
                assert(projected.z>-1 && projected.z<1);
                cameraCases++;
            }
        }
    }
    Ray down{{.25f,4,.25f},{0,-1,0}};
    assert(close(rayTriangle(down,{0,0,0},{1,0,0},{0,0,1}),4));
    assert(rayTriangle({{2,4,2},{0,-1,0}},{0,0,0},{1,0,0},{0,0,1})<0);
    assert(rayTriangle({{.2f,4,.2f},{1,0,0}},{0,0,0},{1,0,0},{0,0,1})<0);
    assert(close(rayTriangle(down,{0,0,0},{1,1,0},{0,0,1}),3.75f));
    // Aircraft query volumes: parallel rays, inside origins, edges and misses.
    assert(close(rayBox({{0,4,0},{0,-1,0}},{-1,1,-1},{1,2,1}),2));
    assert(rayBox({{2,4,0},{0,-1,0}},{-1,1,-1},{1,2,1})<0);
    assert(close(rayBox({{0,1.5f,0},{1,0,0}},{-1,1,-1},{1,2,1}),1));
    assert(rayBox({{0,4,0},{0,1,0}},{-1,1,-1},{1,2,1})<0);
    assert(close(rayBox({{1,4,1},{0,-1,0}},{-1,1,-1},{1,2,1}),2));
    // All shipped external meshes load with finite unit normals and colors.
    int previewCases=0;
    auto checkPreview=[&](const Mesh &mesh) {
        for(float aspect:{.35f,1.f,1.3333f,4.f,8.f})
        for(float yaw:{-3.f,0.f,.75f,2.9f}) for(float pitch:{-1.3f,0.f,.4f,1.3f}) {
            const auto vp=previewProjection(mesh,aspect,yaw,pitch);
            for(const auto &v:mesh) {
                const auto p=project(v.p,vp);
                assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
                assert(std::abs(p.x)<.9f && std::abs(p.y)<.9f && std::abs(p.z)<1.f);
            }
            ++previewCases;
        }
    };
    // Extreme third-party model dimensions, far from the world origin.
    for(Vec3 size: {Vec3{.1f,30,.1f},Vec3{40,.01f,40},Vec3{.5f,1,120}}) {
        Mesh unusual;box(unusual,{300,40,-800},size,{1,1,1});checkPreview(unusual);
    }
    const std::filesystem::path starter="assets/pak3d/starter";
    std::ifstream manifest(starter/"models.tab");
    assert(manifest);
    std::unordered_map<std::string,std::string> mappings;
    std::unordered_set<std::string> models;
    for(std::string line;std::getline(manifest,line);) {
        if(line.empty() || line.front()=='#') continue;
        std::istringstream row(line);
        std::string name,file;
        float scale,yaw;
        row>>std::quoted(name)>>std::quoted(file)>>scale>>yaw;
        assert(row);
        assert(!name.empty() && !file.empty() && scale>0 && scale<=100 && std::isfinite(yaw));
        assert(std::filesystem::is_regular_file(childAsset(starter,file)));
        const bool inserted=mappings.emplace(name,file).second;
        assert(inserted);
        if(name=="@materials") continue;
        assert(std::filesystem::path(file).extension()==".obj");
        models.insert(file);
    }
    const auto materials=mappings.erase("@materials");
    assert(materials==1);
    assert(mappings.size()>=367 && models.size()>=181);
    assert(mappings.at("JRE-Tcf233")=="emu-e233-leading.obj");
    assert(mappings.at("JRE-Mp233")=="emu-e233-motor.obj");
    assert(mappings.at("JRE-T233cb")=="emu-e233-trailing.obj");
    assert(mappings.at("Crampton 80 Tender")=="wagon-tender.obj");
    assert(mappings.at("The General")=="loco-steam.obj");
    assert(mappings.at("FDA_01 Embraer170")=="air-regional.obj");
    assert(mappings.at("@airborne/FDA_01 Embraer170")=="air-regional-flying.obj");
    for(const auto &entry:std::filesystem::directory_iterator(starter)) {
        if(entry.path().extension()==".obj") assert(models.count(entry.path().filename().string()));
    }
    auto checkModel=[](const Mesh &mesh) {
        assert(!mesh.empty() && mesh.size()%3==0);
        for(const auto &v:mesh) {
            assert(close(dot(v.n,v.n),1,.001f));
            for(float p:{v.p.x,v.p.y,v.p.z}) assert(std::isfinite(p));
            for(float c:{v.c.x,v.c.y,v.c.z}) assert(c>=0 && c<=1);
        }
    };
    for(const auto &file:models) {
        const auto mesh=loadObj((starter/file).string());
        const auto lodPath=starter/"lod"/file;
        assert(std::filesystem::is_regular_file(lodPath));
        const auto lod=loadObj(lodPath.string());
        checkModel(mesh);
        checkModel(lod);
        assert(lod.size()<=mesh.size());
        checkPreview(mesh);
    }
    auto path=std::filesystem::path("build/test-model.obj");
    auto invalid=[&](const char* data){std::ofstream(path)<<data;bool rejected=false;try{loadObj(path.string());}catch(const std::exception&){rejected=true;}assert(rejected);};
    invalid("v 0 0 0\nf 1 2 3\n");
    invalid("v nan 0 0\nf 1 1 1\n");
    invalid("# no mesh\n");
    const char *points="v 0 0 0\nv 1 0 0\nv 0 1 0\n";
    for (const char *bad : {"v 0 0 1xyz", "v 0 0 -inf", "v 1e99 0 0", "v 0 0 0x1",
                            "f +-1 2 3", "f 1 2 0", "f 1 2 2147483648", "f 1 2 -2147483648"}) {
        invalid((std::string(points)+bad+"\nf 1 2 3\n").c_str());
    }
    std::ofstream(path)<<"\tv +0 -0 .0\r\nv 1.0e+0\t0 0\r\nv 0 10e-1 0\r\n"
                         "vn 0 0 1\r\nf +1//+1\t2//1 -1//-1\r\n";
    const auto signedMesh=loadObj(path);
    assert(signedMesh.size()==3 && signedMesh[1].p.x==1 && signedMesh[2].p.y==1 && signedMesh[0].n.z==1);
    std::ofstream(path)<<"v 0 0 0 1 0 0\nv 1 0 0 0 1 0\nv 0 1 0 0 0 1\nvn 0 0 1\nf -3/1/1 -2/2/1 -1/3/1\n";
    auto mesh=loadObj(path.string());assert(mesh.size()==3);assert(mesh[0].c.x==1);assert(mesh[2].c.z==1);
    // Authored normals must survive import and the inverse-transpose model transform.
    // Material color is used only when a vertex has no RGB override.
    const auto mtl=std::filesystem::path("build/test-material.mtl");
    std::ofstream(mtl)<<"newmtl glazing\nKd 0.2 0.4 0.6\nPr 0.17\nPm 0.25\ns3d_surface glass\n";
    const std::string materialObj="mtllib test-material.mtl\nusemtl glazing\nv 0 0 0\nv 1 0 0 1 0 0\nv 0 1 0\nvn 0 1 1\nf 1//1 2//1 3//1\n";
    std::ofstream(path)<<materialObj;
    mesh=loadObj(path.string());
    assert(close(mesh[0].c.x,.2f)&&close(mesh[0].c.z,.6f)&&close(mesh[1].c.x,1));
    assert(close(mesh[0].mat.x,.17f)&&close(mesh[0].mat.y,.25f)&&mesh[0].mat.z==Glass);
    assert(close(mesh[0].n.y,std::sqrt(.5f))&&close(mesh[0].n.z,std::sqrt(.5f)));
    Mesh transformed;append(transformed,mesh,{8,9,10},{2,3,4},1.5707963f);
    assert(close(transformed[0].n.x,.6f)&&close(transformed[0].n.y,.8f));
    assert(close(transformed[2].tex.y,1)&&close(transformed[2].p.y,12));
    for(const auto *bad:{"newmtl glazing\nPr nan\n","newmtl glazing\nKd .2 .3\n","newmtl glazing\nPm nope\n"}) {
        std::ofstream(mtl)<<bad;
        invalid(materialObj.c_str());
    }
    invalid("mtllib ../outside.mtl\nv 0 0 0\n");
    invalid("mtllib /tmp/outside.mtl\nv 0 0 0\n");
    invalid("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1bad 2 3\n");
    invalid("v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 0\nf 1//1 2//1 3//1\n");
    std::filesystem::remove(mtl);
    std::filesystem::remove(path);
    std::cout<<"PASS: "<<wallCases<<" retaining wall cases, diagonal rail joins in 4 rotations, close diagonals, "
             <<"road styles, graded tracks and viaducts, under-deck water stops, train lamp masks, vehicle incline, "
             <<"instance transforms and bounds, frustum culling, lens zoom, minimap pan, "
             <<"aircraft climb/descent/turns, first-person cab/zoom/bank, follow smoothing/orbit/zoom, "
             <<laneCases<<" road lane/turn cases, "<<cameraCases<<" camera projections, terrain picking, "
             <<mappings.size()<<" model mappings, "<<models.size()<<" meshes with LOD, "
             <<previewCases<<" preview framing cases, invalid OBJ rejection\n";
}
