#pragma once
#include "streets.h"
#include "way_geometry.h"

namespace s3d {
// Profiles correspond to the foreground/background layers in infrastructure.tab.
enum EdgeKind { NoEdge, Parapet, Divider, NoiseScreen, Hedge, Fence, LowWall, LightWall };
struct EdgePair {
    int front = 0, back = 0;
    unsigned tint = 0xaeb6b5;
    int at(Vec3 outward) const {
        // Camera-independent isometric front. Break ties consistently along
        // a NW-SE diagonal, whose normal is perpendicular to the viewing ray.
        const float sum = outward.x + outward.z;
        return (std::abs(sum) < .001f ? outward.x : sum) > 0 ? front : back;
    }
};
constexpr float roadDeck = .277f, trackDeck = .195f;
inline void beamFace(Mesh &mesh, const WaySpan &span, float offset, float bottom, float top,
                     unsigned rgb, Surface materialType = Concrete) {
    // Positive side of the path faces right. Flip the opposite side.
    span.band(mesh, offset, offset, offset > 0 ? top : bottom, offset > 0 ? bottom : top, rgb, materialType);
}
inline void guardSection(Mesh &mesh, const WaySpan &span, float side, float extent, int kind,
                         unsigned tint, bool detail, bool post, float base = 0) {
    const char *names[]={"","parapet","divider","noise","hedge","fence","low","light"};
    if (kind<=0 || kind>LightWall) return;
    const auto &r=rules("guard",names[kind]);
    // Work in a right-handed frame anchored at the outside edge. The
    // opposite side needs its winding reversed as well as its offset.
    const WaySpan edge=side>0?span:WaySpan{span.b,span.a,span.endSide*-1,span.side*-1};
    const float outer=extent-std::clamp(r.num("inset",.002f),0.f,.2f);
    const float inner=outer-std::clamp(r.num("width",.018f),.001f,.3f);
    const float mid=(outer+inner)*.5f;
    const float top=std::clamp(r.num("height",.081f),.001f,.8f);
    const auto shape=r.get("shape");
    if (!sweepSection(mesh,edge,shape,"strips",0,1,extent,base)) {
        const unsigned wall=r.color("wall",tint);
        const float toe=std::clamp(r.num("toe"),0.f,.06f);
        // Continuous faces with no overlapping end plates at the joins.
        float foot=0;
        if (detail && toe>0) {
            const float step=std::clamp(r.num("step",.024f),0.f,top);
            foot=std::clamp(r.num("shoulder",.035f),step,top);
            edge.band(mesh,inner-toe,inner-toe,base,base+step,r.color("toeTone",0x777f7e),Concrete);
            edge.band(mesh,inner-toe,inner,base+step,base+foot,r.color("slopeTone",0x9da2a0),Concrete);
        }
        if (foot<top) edge.band(mesh,inner,inner,base+foot,base+top,wall,Concrete);
        edge.flat(mesh,mid,outer-inner,base+top,r.color("cap",0xd0cfbf),Concrete);
        edge.band(mesh,outer,outer,base+top,base,wall,Concrete);
    }
    if (detail) sweepSection(mesh,edge,shape,"near",0,1,extent,base);
    sweepSection(mesh,edge,r.get("panel"),"strips",0,1,mid,base);
    if (!post) return;
    if (detail) sweepSection(mesh,edge,shape,"post",0,1,extent,base);
    auto at=[&](float x,float y) { return edge.at(.5f,x,base+y); };
    const float lamp=std::clamp(r.num("lamp"),0.f,1.f);
    if (lamp>0) {
        const float shaft=std::clamp(r.num("mast",.24f),.01f,lamp+.01f);
        const float head=std::clamp(r.num("head",.034f),.001f,.2f);
        box(mesh,at(mid,lamp-shaft*.5f),{.007f,shaft,.007f},color(r.color("mastTone",0x808788)),material(Metal));
        box(mesh,at(mid-std::clamp(r.num("overhang",.012f),-.2f,.2f),lamp),{head,.008f,head},
            color(r.color("lightTone",0xfaf3d2)),material(Emissive));
    }
    if (!detail) return;
    const float end=std::clamp(r.num("postHeight"),0.f,1.f);
    if (end>top) {
        const float width=std::clamp(r.num("postWidth",.005f),.001f,.1f);
        box(mesh,at(mid,(top+end)*.5f),{width,end-top,width},color(r.color("postTone",0x626d71)),material(Metal));
    }
    if (r.has("reflector"))
        box(mesh,at(inner-.001f,top-.008f),{.006f,.009f,.006f},color(r.color("reflectorTone",0xf5c463)),material(Paint));
}

struct DeckProfile {
    float roadHalf, trackHalf, waterHalf;
    unsigned beam, guard;
    float depth, bevel, rim, shoulder, trussInset, trussHeight, braceRise, girderWidth, girderHeight;
    unsigned top, underside, fascia, slope;
    DeckProfile(const DisplayRule &r,bool truss) {
        roadHalf=std::clamp(r.num("roadHalf",roadDeck),roadWidth*.5f,.49f);
        trackHalf=std::clamp(r.num("trackHalf",trackDeck),.16f,.49f);
        waterHalf=std::clamp(r.num("waterHalf",.46f),.16f,.49f);
        beam=r.color("beam",0x818a88);
        guard=r.color("guard",0xbac0bc);
        depth=std::clamp(truss?r.num("trussDepth",.081f):r.num("depth",.065f),.01f,.4f);
        bevel=std::clamp(r.num("bevel",.026f),0.f,.15f);
        rim=std::clamp(r.num("rim",.026f),.001f,depth-.002f);
        shoulder=std::clamp(r.num("shoulder",.042f),rim+.001f,depth-.001f);
        trussInset=std::clamp(r.num("trussInset",.011f),0.f,.15f);
        trussHeight=std::clamp(r.num("trussHeight",.286f),.02f,2.f);
        braceRise=std::clamp(r.num("braceRise",.24f),0.f,trussHeight);
        girderWidth=std::clamp(r.num("girderWidth",.016f),.001f,.2f);
        girderHeight=std::clamp(r.num("girderHeight",.014f),.001f,trussHeight);
        top=r.color("top",0xa9afab);
        underside=r.color("underside",0x656e70);
        fascia=r.color("fascia",0xa1a59f);
        slope=r.color("slope",0x818785);
    }
};
inline const DeckProfile &deckProfile(bool truss=false) {
    // Shared across the spans, junctions and exposed sides of turnouts.
    static uint64_t revision=0;
    static std::vector<DeckProfile> profiles;
    if (profiles.empty() || revision!=rulesRevision()) {
        profiles.clear();
        const auto &r=rules("profile","viaduct");
        profiles.emplace_back(r,false);
        profiles.emplace_back(r,true);
        revision=rulesRevision();
    }
    return profiles[truss?1:0];
}
// Also used by the exposed portions of a turnout. A truss panel can span
// several short curved sections; its diagonals continue through their seams.
inline void deckEdge(Mesh &mesh,const WaySpan &span,float s,float half,unsigned beam,
                     bool truss,float start=0,float end=1) {
    const auto &d=deckProfile(truss);
    const float bottom=half-d.bevel;
    beamFace(mesh,span,s*half,-d.rim,0,d.fascia);
    if (s>0) span.band(mesh,half,bottom,-d.rim,-d.shoulder,d.slope,Concrete);
    else span.band(mesh,-bottom,-half,-d.shoulder,-d.rim,d.slope,Concrete);
    beamFace(mesh,span,s*bottom,-d.depth,-d.shoulder,beam,Metal);
    if (!truss) return;
    const float edge=s*(half-d.trussInset);
    span.band(mesh,edge,edge,d.trussHeight-d.girderHeight,d.trussHeight,beam,Metal);
    span.flat(mesh,edge,d.girderWidth,d.trussHeight,beam,Metal);
    auto brace=[&](float a,float b) {
        auto height=[&](float t) {
            return d.trussHeight-.006f-2*d.braceRise*std::abs(start+t*(end-start)-.5f);
        };
        const float y=height(a), y2=height(b);
        quad(mesh,span.at(a,edge,y),span.at(b,edge,y2),span.at(b,edge,y2+d.girderHeight),
             span.at(a,edge,y+d.girderHeight),color(beam),material(Metal));
    };
    if (start<.5f && end>.5f) {
        const float peak=(.5f-start)/(end-start);
        brace(0,peak);
        brace(peak,1);
    } else brace(0,1);
}
inline void deckSpan(Mesh &mesh, const WaySpan &span, float half, unsigned beam, bool truss=false,
                     float start=0,float end=1) {
    // A single shared cross section carries both sides and the underside,
    // including sloping abutments. The bevel reduces the apparent slab depth.
    const auto &d=deckProfile(truss);
    span.flat(mesh,0,half*2,0,d.top,Concrete);
    const float bottom=half-d.bevel;
    for (float s : {-1.f,1.f}) deckEdge(mesh,span,s,half,beam,truss,start,end);
    span.band(mesh,bottom,-bottom,-d.depth,-d.depth,d.underside,Concrete);
}
// Trim connecting arms against the hub on junctions. A barrier on the closed
// side of a T must never continue across a through lane.
inline void deckHub(Mesh &mesh, Vec3 center, int bits, float extent, EdgePair edges,
                    unsigned beam, bool elevated, bool detail) {
    const auto &d=deckProfile();
    if (elevated) {
        WaySpan hub{center-Vec3{extent,0,0},center+Vec3{extent,0,0},{0,0,1},{0,0,1}};
        hub.flat(mesh,0,extent*2,0,d.top,Concrete);
        hub.band(mesh,extent,-extent,-d.depth,-d.depth,d.underside,Concrete);
    }
    for (int k=0;k<4;++k) {
        if (bits & (1<<k)) continue;
        Vec3 normal=(WayGeometry::edge(k)-Vec3{.5f,0,.5f})*2;
        Vec3 tangent=cross({0,1,0},normal);
        WaySpan wall{center-tangent*extent,center+tangent*extent,normal,normal};
        if (elevated) beamFace(mesh,wall,extent,-d.depth,0,beam);
        guardSection(mesh,wall,1,extent,edges.at(normal),edges.tint,detail,true);
    }
}
} // namespace s3d

#include "rail_deck.h"
