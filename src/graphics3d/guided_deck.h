#pragma once
#include "viaduct.h"

namespace s3d {
// Both waytypes are also used by purely decorative addons (footways,
// retaining walls, roofs). Only opt in the guideways with these profiles.
inline bool guidedWay(std::string_view id) {
    return !rules("way",id).get("guideway").empty();
}

struct GuidedProfile {
    bool agt, linear, tube, wide, suspended;
    bool front, back, center, portal, noPier, high, tunnel;
    std::string_view body;
    int spacing;
    float radius, coverRadius, coverHeight, coverRise;
    unsigned deck, fascia, wall, armTone, coverTone, top, side;
    explicit GuidedProfile(std::string_view id) {
        const auto &r=rules("way",id);
        const auto type=r.get("guideway");
        agt=type=="tyre";
        linear=type=="linear";
        tube=type=="covered";
        wide=tube || type=="wide";
        suspended=type=="suspended";
        body=r.get("guideBody");
        front=r.is("guideSide","front");
        back=r.is("guideSide","back");
        center=r.is("guideSide","center");
        high=r.has("highGuide");
        portal=r.has("portalPier");
        noPier=r.has("noPier");
        tunnel=r.has("guideTunnel");
        spacing=std::clamp(r.integer("pierSpacing",3),1,256);
        radius=std::clamp(r.num("guideRadius",.038f),.01f,.48f);
        coverRadius=std::clamp(r.num("coverRadius",.184f),.02f,.49f);
        coverHeight=std::clamp(r.num("coverHeight",.167f),0.f,1.f);
        coverRise=std::clamp(r.num("coverRise",.173f),.01f,1.f);
        coverTone=r.color("coverTone",tube?0x87caff:0xbcbcbc);
        armTone=r.color("armTone",0xc3c7c6);
        deck=r.color("guideDeck",0xcececa);
        fascia=r.color("guideFascia",0xaaafae);
        wall=r.color("guideWall",0xc8cece);
        top=r.color("guideTop",wide?0xdce2e8:0xd9dbd8);
        side=r.color("guideSideTone",wide?0xb6c1c9:0xafafac);
    }
    bool outer(bool near) const {
        return !center && (near ? !back : !front);
    }
};

// Linear-motor tracks share a full slab. The two AGT half-decks instead
// stop just beyond the outside guide bar and extend to the common seam.
inline void guidedSlab(Mesh &m,const RailTile &tile,int bits,int first,const GuidedProfile &style,
                       EdgePair guards,bool detail,bool elevated) {
    const Vec3 origin=tile.arm[first].b-WayGeometry::edge(first);
    const Vec3 corner[]={{0,0,0},{1,0,0},{1,0,1},{0,0,1}};
    const bool turn=bits==3 || bits==6 || bits==9 || bits==12;
    // In the vertical diagonal frames AGT assigns the narrow triangle to
    // the opposite side from a linear guideway.
    const bool cut=turn && style.outer(style.agt ? bits==3 || bits==9 : bits==9 || bits==12);
    const Vec3 pivot=corner[(first+1)%4];
    const Vec3 offset=Vec3{0,style.agt?.061f:.012f,0};
    const Vec3 center=origin+(cut ? (pivot+Vec3{1,0,1})*(1.f/3) : Vec3{.5f,0,.5f})+offset;
    const Vec3 drop=offset+Vec3{0,.065f,0};
    auto edge=[&](Vec3 a,Vec3 b,bool outside) {
        const auto side=normalize(cross({0,1,0},b-a));
        const WaySpan wall{b,a,side,side};
        triangle(m,center,b,a,color(style.deck),material(Concrete));
        if (elevated) {
            triangle(m,center-drop,a-drop,b-drop,color(0x727675),material(Concrete));
            if (outside) wall.band(m,0,0,0,-drop.y,style.fascia,Concrete);
        }
        if (!outside) return;
        const int kind=guards.at(side);
        guardSection(m,wall,1,0,kind?kind:Parapet,
                     kind?guards.tint:style.wall,detail,true);
        if (!kind && style.linear) {
            // Horizontal joints and upright posts of the white screen.
            wall.band(m,0,0,.151f,.08f,0xcbd2d2,Concrete);
            wall.band(m,-.017f,-.017f,.08f,.151f,0xbec5c6,Concrete);
            wall.flat(m,-.0085f,.017f,.151f,0xe8eeee,Metal);
            if (detail) for (int n=0;n<5;n++)
                box(m,wall.at((n+.5f)/5,-.008f,.083f),{.022f,.144f,.022f},
                    color(0xe4e8e8),material(Metal));
        }
    };
    for(int k=0;k<4;k++) {
        if (cut && k!=first && k!=(first+1)%4) continue;
        const auto adjust=[&](Vec3 q) {
            if (style.agt && (bits==5 || bits==10)) {
                float &u=bits==5?q.x:q.z;
                if (style.outer(u>.5f)) u=u>.5f?.679f:.321f;
            }
            return origin+q+offset;
        };
        edge(adjust(corner[k]),adjust(corner[(k+1)%4]),
             !turn && !(bits&(1<<k)) && style.outer(k==1 || k==2));
    }
    if (cut) edge(origin+corner[(first+2)%4]+offset,origin+corner[first]+offset,true);
}

inline void guidedSpan(Mesh &m,const WaySpan &path,const GuidedProfile &s,bool detail,
                       bool joint,bool slab,bool guide,EdgePair guards) {
    // The deck of the vehicle is at .09 for monorail/AGT and .075 for
    // maglev. Keep all of the running surfaces at the same height at seams.
    auto girder=[&](float r,float bottom,float top,unsigned rgb,unsigned side,Surface mat) {
        path.flat(m,0,2*r,top,rgb,mat);
        path.band(m,r,-r,bottom,bottom,side,mat);
        for(float sign:{-1.f,1.f}) beamFace(m,path,sign*r,bottom,top,side,mat);
    };
    if (sweepSection(m,path,s.body)) {
        if (!slab) sweepSection(m,path,s.body,"uncovered");
        if (detail) sweepSection(m,path,s.body,"near");
        if (!joint) sweepSection(m,path,s.body,"edge");
        if (!joint && guide) sweepSection(m,path,s.body,"guide");
    } else {
        const bool wide=s.wide;
        const float h=wide?.075f:.090f;
        const float r=s.radius;
        girder(r,-.016f,h,s.top,s.side,Concrete);
        if (detail || wide) {
            path.flat(m,0,2*r+.018f,h-.015f,0xe6e9e9,Metal);
            for(float sign:{-1.f,1.f}) {
                beamFace(m,path,(r+.009f)*sign,h-.025f,h-.015f,0xbabdbd,Metal);
                beamFace(m,path,(r+.001f)*sign,.007f,.016f,0x72797a,Metal);
            }
        }
    }
    if (joint) return;
    if (s.tube || s.tunnel) {
        // A glazed tube may cover the entire guideway.
        // Tunnel entrance sprites show only the rear half of the lining.
        const bool glass=s.tube;
        const int count=detail?12:6;
        const auto offset=[&](float a) { return s.coverRadius*std::cos(a); };
        const auto lift=[&](float a) { return s.coverHeight+s.coverRise*std::sin(a); };
        const float face=EdgePair{1,0}.at(path.side)?-1.f:1.f;
        for (int n=0;n<count;n++) {
            const float a=3.14159265f*(2.f*n/count-.5f);
            const float b=3.14159265f*(2.f*(n+1)/count-.5f);
            if(!glass && face*offset(.5f*(a+b))<0) continue;
            size_t first=m.size();
            path.band(m,offset(b),offset(a),lift(b),lift(a),s.coverTone,glass?Glass:Concrete);
            if (glass) for (size_t i=first;i<m.size();i++) m[i].mat.x=-1.f-m[i].mat.x;
        }
    }
    if (slab) return;
    for(float sign:{-1.f,1.f}) {
        const int kind=guards.at(path.side*sign);
        if (kind || (s.agt && s.high))
            guardSection(m,path,sign,s.agt?.168f:deckProfile().trackHalf,kind?kind:Parapet,
                         kind?guards.tint:s.deck,detail,false,s.agt?.061f:0);
    }
}

// The original foreground and background projections have complementary
// cantilevers. A centre piece spans both sides without a longitudinal wall.
template<class Support>
inline void guidedDeckTile(Mesh &m,const RailTile &tile,int bits,std::string_view name,
                           bool detail,bool elevated,int frame,EdgePair guards,bool guide,Support support) {
    if (!bits) return;
    const GuidedProfile s(name);
    int first=0;
    while (!(bits&(1<<first))) ++first;
    if (bits==9) first=3;
    const int routes=railRoutes(bits,frame,name);
    const bool joint=(routes&(routes-1))!=0;
    const auto &a=tile.arm[first];
    const bool slab=(s.linear && !s.tunnel) || (s.agt && (s.back || s.front));
    bool level=true;
    if (slab) for (int k=0;k<4;k++)
        if ((bits&(1<<k)) && std::abs(tile.arm[k].b.y-a.a.y)>.0001f) level=false;
    if (slab && level) guidedSlab(m,tile,bits,first,s,guards,detail,elevated);
    Vec3 point=a.a, side=a.side;
    auto span=[&](const WaySpan &p){ guidedSpan(m,p,s,detail,joint,slab && level,guide,guards); };
    if (!routes) span(a);
    for(int k=0;k<6;k++) if (routes&(1<<k)) {
        const int i=k%4,j=(i+(k<4?1:2))%4;
        const auto &entry=tile.arm[i], &exit=tile.arm[j];
        if (k>=4) {
            side=exit.side;
            if (tile.joins.turn[i] || tile.joins.turn[j]) {
                railStraightSections(tile,i,detail?6:3,[&](const WaySpan &p,int,int) { span(p); });
            } else if(std::abs(entry.b.y+exit.b.y-2*entry.a.y)>.0001f) {
                span(entry);
                span(exit);
            } else span({entry.b,exit.b,entry.endSide*-1,exit.endSide});
        } else {
            const bool native=dot(entry.side,exit.side)<-.999f;
            const bool chord=tile.joins.diagonal(i,i,native) && tile.joins.diagonal(j,i,native);
            const int count=chord?1:detail?8:4;
            railCornerSections(tile,k,railArm(name),count,[&](const WaySpan &p,int n){
                span(p);
                if (!joint && n==count/2) {
                    point=chord?p.at(.5f,0,0):p.a;
                    side=normalize(p.side);
                }
            });
        }
    }
    if (s.noPier || s.tunnel || (!elevated && !s.suspended)) return;
    const int x=int(point.x), z=int(point.z);
    const bool diagonal=std::abs(side.x*side.z)>.05f;
    if (!joint && !s.suspended && (diagonal || std::abs(side.z)>.5f ? x : z)%s.spacing) return;
    if (s.agt || s.linear || s.portal) {
        support(point,side,s.linear?.45f:s.agt?.18f:.104f,s.portal);
        if (s.portal && !s.agt)
            box(m,point-Vec3{0,.039f,0},{.093f,.052f,.093f},color(0xbabebf),material(Concrete));
        return;
    }
    const auto arm=[&](Vec3 end) {
        const Vec3 axis=normalize(cross(end-point,{0,1,0}));
        const WaySpan p{point,end,axis,axis};
        const float h=s.suspended?.344f:-.015f;
        const unsigned rgb=s.armTone;
        p.flat(m,0,.071f,h,rgb,Metal);
        p.band(m,.0355f,-.0355f,h-.052f,h-.052f,0x787f80,Metal);
        for(float t:{-.0355f,.0355f}) beamFace(m,p,t,h-.052f,h,rgb,Metal);
        if (s.suspended)
            box(m,end+Vec3{0,.138f,0},{.069f,.414f,.069f},color(rgb),material(Metal));
        if (elevated) support(end,side,.084f,false);
    };
    if (!s.front && !s.back && !s.center && !s.suspended) {
        support(point+Vec3{0,.047f,0},side,.108f,false);
        return;
    }
    for(float t:{-1.f,1.f}) {
        const bool near=EdgePair{1,0}.at(side*t);
        if (s.suspended ? !s.outer(near) && !s.center : s.outer(near)) continue;
        arm(point+side*(t*(diagonal?.29f:.43f)));
    }
}
} // namespace s3d
