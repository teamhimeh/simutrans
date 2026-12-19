#pragma once
#include "viaduct.h"

namespace s3d {
// F/B select the camera-independent isometric layer. The middle has a
// complete surface, with no longitudinal edge even when built by itself.
// A missing half on one diagonal belongs to the opposite sprite.
inline bool splitRoadSlab(int bits,int piece,bool swapDiagonal) {
    if (bits!=3 && bits!=6 && bits!=9 && bits!=12) return false;
    const bool back=swapDiagonal ? bits==3 || bits==6 : bits==6 || bits==12;
    return piece==4 || piece==(back?2:1);
}
template<class Height>
inline void pavedRoadTile(Mesh &mesh,Vec3 origin,int bits,int piece,int layer,unsigned tone,
                          bool swapDiagonal,bool elevated,bool panels,bool detail,EdgePair guards,
                          bool wideTurn,Height height) {
    const auto &r=rules("profile","roadSlab");
    const float thickness=std::clamp(r.num("depth",.09f),.01f,.35f);
    const bool cut=splitRoadSlab(bits,piece,swapDiagonal);
    int k=bits==3?0:bits==6?1:bits==12?2:3;
    const Vec3 corners[4]={{0,0,0},{1,0,0},{1,0,1},{0,0,1}};
    auto point=[&](Vec3 v) { return origin+Vec3{v.x,height(v.x,v.z),v.z}; };
    auto paint=[&](Vec3 a,Vec3 b,Vec3 c) {
        const size_t first=mesh.size();
        triangle(mesh,a,b,c,color(tone),material(layer<0?Asphalt:PakPaving));
        for (size_t n=first;n<mesh.size();++n) {
            auto &v=mesh[n];
            v.tex={v.p.x-origin.x,float(layer),v.p.z-origin.z};
        }
        if (elevated) {
            Vec3 depth{0,thickness,0};
            triangle(mesh,a-depth,c-depth,b-depth,color(r.color("underside",0x646967)),material(Concrete));
        }
    };
    // Closed edges may carry the builtin wall, a separate wayobj, or both
    // an unadorned fascia and a painted stripe. Never put a wall across a lane.
    auto edge=[&](Vec3 a, Vec3 b, bool front, bool post) {
        Vec3 outside=normalize(cross({0,1,0},b-a));
        const WaySpan side{b,a,outside,outside};
        if (elevated) side.band(mesh,0,0,0,-thickness,r.color("fascia",0x919591),Concrete);
        const int attached=guards.at(outside);
        if (attached) {
            guardSection(mesh,side,1,0,attached,guards.tint,detail,post);
        } else if (panels && (piece==4 || piece==(front?1:2))) {
            // White acoustic panels and the narrow charcoal backing visible
            // above the concrete toe of an expressway.
            guardSection(mesh,side,1,0,Parapet,r.color("panel",0xe1e2e0),detail,false);
            side.flat(mesh,-.011f,.018f,.082f,r.color("panelBacking",0x544c4f),Metal);
            if (detail && post)
                for (float t:{.01f,.34f,.67f})
                    box(mesh,side.at(t,-.011f,.046f),{.021f,.073f,.021f},
                        color(r.color("post",0x797373)),material(Metal));
        }
    };
    if (!cut) {
        paint(point(corners[0]),point(corners[3]),point(corners[2]));
        paint(point(corners[0]),point(corners[2]),point(corners[1]));
        for (int i=0;i<4;++i) if (!(bits&(1<<i)))
            edge(point(corners[i]),point(corners[(i+1)%4]),i==1 || i==2,true);
        return;
    }
    const Vec3 a=corners[(k+2)%4], b=corners[k], pivot=corners[(k+1)%4];
    const bool front=swapDiagonal ? bits==12 || bits==9 : bits==3 || bits==9;
    if (!wideTurn) {
        paint(point(pivot),point(b),point(a));
        edge(point(a),point(b),front,true);
        return;
    }
    const RailBend arc{a,b,a+(b-pivot)*.5522848f,b+(a-pivot)*.5522848f};
    const int steps=detail?12:5;
    Vec3 prev=point(a);
    for(int i=1;i<=steps;++i) {
        Vec3 next=point(arc.sample(float(i)/steps).position);
        paint(point(pivot),next,prev);
        edge(prev,next,front,false);
        prev=next;
    }
}
} // namespace s3d
