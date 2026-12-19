#pragma once
#include "mesh.h"
#include "display_rules.h"
#include <locale>
#include <sstream>

namespace s3d {
// Stays use the same panel-local frame as the arch and a single central
// pylon per rib. Cable distances are measured from that pylon in tiles.
template<class Beam>
void stayedPanel(Mesh &mesh, const DisplayRule &style, int length, int panel, float rib,
                 float bottom, bool painted, bool detail, Beam beam) {
    if (length<3 || panel<0 || panel>=length) return;
    const float inward=std::copysign(1.f,rib);
    const float edge=rib+style.num("rim",.01f)*inward;
    const float mast=edge-style.num("mastOffset",.1f)*inward;
    const float station=float(panel-length/2);
    auto block=[&](Vec3 p,Vec3 size,unsigned rgb,Surface mat=Concrete) {
        box(mesh,p,size,color(rgb),material(mat));
    };
    const unsigned trim=style.color("trim",0xcccccc);
    block({0,style.num("trimY",-.03f),edge},
          {1,style.num("trimHeight",.08f),style.num("trimWidth",.1f)},trim);
    block({0,style.num("kerbY",.03f),rib},
          {1,style.num("kerbHeight",.06f),style.num("kerbWidth",.03f)},style.color("kerb",trim));
    // The fascia deepens over the bearing and at the ends.
    const float webBase=style.num("webDepth",.17f), webExtra=style.num("haunch",.1f);
    auto depth=[&](float x) {
        const float t=std::abs(station+x)*4.f/float(length)-1.f;
        return webBase+webExtra*t*t;
    };
    const float web=edge+style.num("webOffset",.01f)*inward;
    const float webWidth=style.num("webWidth",.06f);
    const float webTop=style.num("webTop",-.06f);
    const float flangeWidth=style.num("flangeWidth",.08f);
    const auto tint=color(style.color(painted?"paint":"web",trim));
    const auto finish=material(painted?Paint:Concrete);
    const int segments=std::clamp(style.integer("segments",4),1,32);
    for (int i=0;i<segments;++i) {
        float x=float(i)/float(segments)-.5f, end=float(i+1)/float(segments)-.5f;
        Vec3 a{x,-depth(x),web}, b{end,-depth(end),web};
        for (float s : {1.f,-1.f}) {
            const Vec3 d{0,0,s*webWidth*.5f};
            Vec3 u=a+d,v=b+d;
            if (s<0) std::swap(u,v);
            quad(mesh,u,v,{v.x,webTop,v.z},{u.x,webTop,u.z},tint,finish);
        }
        Vec3 d{0,0,flangeWidth*.5f}, h{0,style.num("flangeHeight",.015f),0};
        quad(mesh,a-d,b-d,b+d,a+d,color(trim),material(Concrete));
        for (float s : {1.f,-1.f}) {
            Vec3 u=a+d*s, v=b+d*s;
            if (s<0) std::swap(u,v);
            quad(mesh,u,v,v+h,u+h,color(trim),material(Concrete));
        }
    }
    const int ribs=std::clamp(style.integer("stiffeners",0),0,64);
    if (painted && detail) for (int j=0;j<ribs;++j) {
        float x=(float(j)+.5f)/float(ribs)-.5f, h=depth(x)+webTop-.01f;
        block({x,webTop-.004f-h*.5f,web},
              {style.num("stiffenerWidth",.01f),h,style.num("stiffenerDepth",flangeWidth)},
              style.color("stiffener",trim),Paint);
    }
    if (!panel || panel==length-1) {
        const float s=panel==0?-1.f:1.f;
        const float post=style.num("endPostWidth",.04f);
        const float bearing=style.num("bearingDepth",.15f);
        const float seat=style.num("seatDepth",.21f);
        const float seatY=style.num("seatY",-.3f);
        const float top=style.num("bearingTop",webTop);
        block({s*(1.f-post)*.5f,style.num("endPostY",-.17f),web},
              {post,style.num("endPostHeight",.2f),style.num("endPostDepth",flangeWidth)},
              style.color("endPost",trim));
        if (bottom<seatY+.01f) {
            block({s*(1.f-bearing)*.5f,(bottom+top)*.5f,edge+style.num("bearingOffset",.12f)*inward},
                  {bearing,top-bottom,style.num("bearingWidth",.21f)},style.color("bearing",trim));
            block({s*(1.f-seat)*.5f,seatY,edge+style.num("seatOffset",.1f)*inward},
                  {seat,style.num("seatHeight",.06f),style.num("seatWidth",.28f)},style.color("seat",trim));
        }
    }

    if (panel==length/2) {
        // Cross sections are (half-length, height, half-width).
        auto taper=[&](Vec3 a,float from,Vec3 b,float to,unsigned rgb,bool closedTop) {
            auto rim=[&](int k,Vec3 r,float z) {
                return Vec3{k==1 || k==2?r.x:-r.x,r.y,z+(k<2?-r.z:r.z)};
            };
            for (int k=0;k<4;++k) {
                int j=(k+1)%4;
                quad(mesh,rim(k,a,from),rim(k,b,to),rim(j,b,to),rim(j,a,from),color(rgb),material(Concrete));
            }
            if (closedTop) quad(mesh,rim(0,b,to),rim(3,b,to),rim(2,b,to),rim(1,b,to),color(trim),material(Concrete));
        };
        taper({style.num("mastDepth",.24f)*.5f,style.num("mastBase",-.06f),style.num("mastWidth",.12f)*.5f},mast,
              {style.num("tipDepth",.17f)*.5f,style.num("height",1.5f),style.num("tipWidth",.1f)*.5f},mast,
              style.color("mast",trim),true);
        const float pedestal=edge+style.num("capOffset",.04f)*inward;
        const float capDepth=style.num("capDepth",.31f), capWidth=style.num("capWidth",.44f);
        const float top=style.num("stemTop",-.25f);
        block({0,style.num("capY",-.14f),pedestal},
              {capDepth,style.num("capHeight",.22f),capWidth},style.color("cap",trim));
        if (bottom<top) {
            const float leg=edge+style.num("stemOffset",.12f)*inward;
            const float shoulder=std::max(bottom,style.num("shoulderY",-.49f));
            const float legDepth=style.num("stemDepth",.24f), legWidth=style.num("stemWidth",.2f);
            if (bottom<shoulder)
                block({0,(bottom+shoulder)*.5f,leg},{legDepth,shoulder-bottom,legWidth},style.color("stem",trim));
            taper({legDepth*.5f,shoulder,legWidth*.5f},leg,{capDepth*.5f,top,capWidth*.5f},pedestal,
                  style.color("shoulder",trim),false);
        }
    }
    // Clip each stay at panel boundaries so that a visible section
    // never depends on the tower's chunk being drawn.
    std::istringstream list{std::string(style.get("anchors",""))};
    list.imbue(std::locale::classic());
    const float start=std::clamp(style.num("socketX",.08f),.01f,.49f);
    const float wire=style.num("cableWidth",.01f);
    const float rise=style.num("cableRise",1.f), step=style.num("cableStep",.08f);
    const float low=style.num("anchorY",-.04f), across=style.num("anchorOffset",.03f);
    float reach;
    for (int j=0;j<64 && list>>reach;++j) {
        if (list.peek()==',') list.get();
        if (!std::isfinite(reach) || reach<=start) continue;
        for (float s : {-1.f,1.f}) {
            if (reach>float(s<0?length/2:length-1-length/2)+.5f) continue;
            float lo=std::max(start,s*station-.5f), hi=std::min(reach,s*station+.5f);
            if (lo>=hi) continue;
            auto point=[&](float x) {
                const float u=(reach-x)/(reach-start);
                return Vec3{s*x-station,low+u*(rise+float(j)*step),mast+inward*across*(1-u)};
            };
            beam(point(lo),point(hi),wire,style.color("cable",trim));
            if (hi==reach) {
                Vec3 foot=point(hi);
                const Vec3 axis=normalize(point(hi-.1f)-foot);
                const Vec3 up=normalize(cross({0,0,s},axis));
                const Vec3 lateral=cross(axis,up);
                auto rotate=[&](Vec3 v) { return axis*v.x+up*v.y+lateral*v.z; };
                const size_t first=mesh.size();
                block({},{style.num("blockDepth",.09f),style.num("blockHeight",.1f),style.num("blockWidth",.14f)},trim);
                for (size_t i=first;i<mesh.size();++i) {
                    mesh[i].p=foot+rotate(mesh[i].p);
                    mesh[i].n=rotate(mesh[i].n);
                }
                if (detail) beam(foot,foot+axis*style.num("sleeveLength",.11f),
                                 style.num("sleeveWidth",.04f),style.color("sleeve",trim));
            }
        }
    }
}
} // namespace s3d
