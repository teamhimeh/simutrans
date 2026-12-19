#pragma once
#include "terrain_geometry.h"
#include "viaduct.h"

namespace s3d {
// Narrow viaducts share the railway's route samples, including the tangent
// of the next turnout across an edge. A switch has one deck with a single
// outline, so none of the interior paths acquires a wall.
template<class Support>
inline void railDeckTile(Mesh &mesh,const RailTile &tile,int bits,std::string_view name,
                         bool detail,bool closeUp,int frame,EdgePair guards,unsigned beam,
                         bool elevated,bool truss,Support support) {
    const auto &d=deckProfile(truss);
    const int routes=railRoutes(bits,frame,name);
    const float arm=railArm(name);
    if (!routes || (!elevated && !guards.front && !guards.back)) return;
    const int first=(bits==5 ? 0 : 1);
    const bool transition=(bits==5 || bits==10) && (tile.joins.turn[first] || tile.joins.turn[first+2]);
    if (transition || (!(routes&(routes-1)) && (routes&15))) {
        int k=0;
        while (!(routes&(1<<k))) ++k;
        const int count=transition ? (closeUp?16:detail?12:6) : (closeUp?12:detail?8:4);
        const Vec3 side=transition ? tile.arm[first+2].side : tile.arm[(k+1)%4].side-tile.arm[k].side;
        auto emit=[&](const WaySpan &span,int i,int steps) {
            if (elevated) {
                if (i==count/2) support(span.a,span.side);
                deckSpan(mesh,span,d.trackHalf,beam,truss,float(i)/float(count),float(i+steps)/float(count));
            }
            for (float sign:{-1.f,1.f})
                guardSection(mesh,span,sign,d.trackHalf,guards.at(side*sign),guards.tint,
                             detail,i==count/2);
        };
        if (transition) railStraightSections(tile,first,count/2,emit);
        else railCornerSections(tile,k,arm,count,[&](const WaySpan &span,int i) { emit(span,i,1); });
        return;
    }
    bool pier=false;
    int posts=0;
    railJunctionOutline(tile,bits,routes,arm,detail,
        [&](int k,int j,Vec3 center,Vec3 a,Vec3 sa,Vec3 b,Vec3 sb,bool open) {
            if (elevated) {
                if (!pier) {
                    support(center,tile.arm[k].side);
                    pier=true;
                }
                const Vec3 drop{0,d.depth,0};
                const float bottom=d.trackHalf-d.bevel;
                triangle(mesh,center,b+sb*d.trackHalf,a+sa*d.trackHalf,color(d.top),material(Concrete));
                triangle(mesh,center-drop,a+sa*bottom-drop,b+sb*bottom-drop,
                         color(d.underside),material(Concrete));
            }
            if (open) return;
            // Walk the edge in reverse so the positive side faces out.
            const WaySpan wall{b,a,sb,sa};
            const auto axis=tile.arm[k].b-tile.arm[j].b;
            auto phase=[&](Vec3 p) {
                return std::clamp(dot(p-tile.arm[j].b,axis)/dot(axis,axis),0.f,1.f);
            };
            if (elevated) deckEdge(mesh,wall,1,d.trackHalf,beam,truss,
                                   truss?phase(b):0.f,truss?phase(a):1.f);
            const auto outside=tile.arm[k].side-tile.arm[j].side;
            guardSection(mesh,wall,1,d.trackHalf,guards.at(outside),guards.tint,detail,!(posts&(1<<k)));
            posts|=1<<k;
        });
}

// Full-tile slabs are independent from the running rails. A centre
// piece has its own floor, even without neighbouring tracks.
enum class RailSlab { None, Front, Back, Center, Single };
inline RailSlab railSlab(std::string_view name,bool ground=false) {
    const auto &r=rules("way",name);
    if (!r.is("deck",ground?"ground":"elevated")) return RailSlab::None;
    const auto part=r.get("deckPiece");
    return part=="front"?RailSlab::Front:part=="back"?RailSlab::Back:
           part=="center"?RailSlab::Center:part=="single"?RailSlab::Single:RailSlab::None;
}
inline bool railYardWay(std::string_view name) { return railSlab(name)!=RailSlab::None; }
inline bool railYardGround(std::string_view name) { return railSlab(name,true)!=RailSlab::None; }

// Straight tile edges supplied by a slab. A bend has its own diagonal face.
inline int railSlabWalls(RailSlab piece, int bits) {
    if (bits == 3 || bits == 6 || bits == 9 || bits == 12) return 0;
    const bool back = piece == RailSlab::Single || piece == RailSlab::Back;
    const bool front = piece == RailSlab::Single || piece == RailSlab::Front;
    const int ends = (bits & (bits - 1)) == 0 ? ((bits << 2) | (bits >> 2)) & 15 : 0;
    return ((back ? 9 : 0) | (front ? 6 : 0) | ends) & ~bits;
}

template<class Support>
inline void railYardDeck(Mesh &mesh,const RailTile &tile,int bits,std::string_view name,
                         bool detail,int adjacent,EdgePair guards,unsigned beam,unsigned tone,
                         Support support,bool ground=false) {
    if (!bits) return;
    const auto piece=railSlab(name,ground);
    const auto &r=rules("way",name);
    const bool single=piece==RailSlab::Single;
    const bool front=single || piece==RailSlab::Front, back=single || piece==RailSlab::Back;
    const bool concrete=r.has("concreteDeck");
    const auto wallShape=r.get("wallShape",r.has("tunnel_wall")?
                               rules("profile","rail").get("gallery"):std::string_view{});
    const int wallKind=r.is("deckWall","fence")?Fence:r.is("deckWall","low")?LowWall:Parapet;
    const unsigned wallTint=r.color("wallTone",0xbabfba);
    const Vec3 fill=color(tone?tone:railStyle(name,false,false,false,0).ballast);
    const Vec3 mat=material(concrete?Concrete:Gravel);
    int k=0;
    while (!(bits&(1<<k))) ++k;
    if (bits==9) k=3;
    const int j=(k+1)%4;
    const Vec3 origin=tile.arm[k].b-WayGeometry::edge(k)+Vec3{0,ground?.002f:0.f,0};
    const Vec3 corner[]={{0,0,0},{1,0,0},{1,0,1},{0,0,1}};
    const bool turn=bits==3 || bits==6 || bits==9 || bits==12;
    // A pack may use the opposite layer for an isometric diagonal.
    const bool cut=turn && ((r.has("deckSwap") ? (bits==3 || bits==6) : (bits==6 || bits==12)) ? back : front);
    const bool curved=cut && r.has("deckCurve") && single && dot(tile.arm[k].side,tile.arm[j].side)>-.999f;
    const Vec3 center=origin+(cut ? corner[j]*(1.f/3)+Vec3{1.f/3,0,1.f/3} : Vec3{.5f,0,.5f});
    const Vec3 drop{0,std::clamp(r.num("slabDepth",deckProfile().depth),.01f,.35f),0};
    if (!ground) support(center,tile.arm[k].side);
    auto section=[&](Vec3 a,Vec3 b,Vec3 sa,Vec3 sb,bool exposed,bool wall,bool post) {
        triangle(mesh,center,b,a,fill,mat);
        const WaySpan edge{b,a,sb,sa};
        if (ground) {
            if (!r.has("groundWall")) return;
        } else {
            triangle(mesh,center-drop,a-drop,b-drop,color(deckProfile().underside),material(Concrete));
            if (exposed) edge.band(mesh,0,0,0,-drop.y,beam,Concrete);
        }
        if (!wall) return;
        if (sweepSection(mesh,edge,wallShape)) {
            if (detail) sweepSection(mesh,edge,wallShape,"near");
            return;
        }
        const int kind=guards.at(sa+sb);
        const bool overrideWall=kind!=NoEdge && kind!=LowWall;
        guardSection(mesh,edge,1,0,overrideWall?kind:wallKind,
                     overrideWall?guards.tint:wallTint,detail,post);
    };
    // Only omit the hidden vertical face at a neighbouring slab. The
    // original descriptor controls both the footprint and the wall mask.
    const int walls=railSlabWalls(piece,bits);
    for (int d=0;d<4;d++) {
        if (cut && d!=k && d!=j) continue;
        const auto a=origin+corner[d],b=origin+corner[(d+1)%4];
        const Vec3 outward=cross({0,1,0},b-a);
        section(a,b,outward,outward,!(adjacent&(1<<d)),walls&(1<<d),true);
    }
    if (!cut) return;
    const Vec3 a=origin+corner[(k+2)%4], b=origin+corner[k];
    if (!curved) {
        const auto side=normalize(cross({0,1,0},b-a));
        section(a,b,side,side,true,true,true);
        return;
    }
    // The single track has a round outer parapet in its ordinary
    // curve frame. Its dedicated diagonal instead has a straight seam.
    const Vec3 pivot=origin+corner[j];
    const RailBend bend{a,b,a+(b-pivot)*.5522848f,b+(a-pivot)*.5522848f};
    const int count=detail?10:5;
    Vec3 last=a,normal=a-pivot;
    for (int i=1;i<=count;i++) {
        const auto pose=bend.sample(float(i)/count);
        const auto next=cross({0,1,0},pose.forward);
        section(last,pose.position,normal,next,true,true,i==count/2);
        last=pose.position;
        normal=next;
    }
}
} // namespace s3d
