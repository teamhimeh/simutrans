#pragma once
#include "display_rules.h"
#include "streets.h"
#include "way_geometry.h"

namespace s3d {
enum class PlatformKind { Default, Bare, Open, Slab, Brown, Light, Glass, Footbridge, Yard, Goods, Bus, Canopy };
struct PlatformStyle {
    int sides = 0;  // 1 foreground, 2 background, 3 both.
    PlatformKind kind = PlatformKind::Default;
    int fit = 0; // See the flags in the local pak platform catalogue.
    bool hasFloor() const { return (fit & 1024) == 0; }
};

// Work in tile coordinates. On a diagonal the sprite borders are lines of
// constant x-z or x+z. Clip each section to the tile instead of rotating a
// rectangle: the alternating short and long pieces then share exact edges.
struct PlatformPath {
    Vec3 center, across;
    bool diagonal;
    PlatformPath(int bits, int side) {
        const WayGeometry rail(bits,true);
        center = rail.center;
        diagonal = center.x != .5f;
        if (diagonal)
            across = (bits==3 || bits==12) ? Vec3{1,0,-1} : Vec3{1,0,1};
        else
            across = (bits&5) ? Vec3{1,0,0} : Vec3{0,0,1};
        if (side==2) across = across*-1;
    }
    bool narrow() const { return diagonal && dot(center-Vec3{.5f,0,.5f},across)>0; }
    struct Edge { Vec3 a,b; };
    Edge edge(float u) const {
        const auto mid = center+across*(diagonal ? .5f*u : u);
        const auto tangent = cross(across,{0,1,0});
        const float reach = diagonal ? std::max(0.f,std::min(mid.x,1-mid.x)) : .5f;
        return {mid-tangent*reach,mid+tangent*reach};
    }
};

inline void platformDeck(Mesh &m,Vec3 base,PlatformStyle style,int bits,int side,
                         bool paired,float deck,bool detail,int layout=0,const DisplayRule &design={}) {
    using K = PlatformKind;
    const auto kind = style.kind;
    const PlatformPath path(bits,side);
    const bool slab = kind==K::Slab, yard = kind==K::Yard;
    const bool roof = kind==K::Brown || kind==K::Light || kind==K::Glass ||
                      (slab && (style.fit&192));
    const bool outer = !((style.fit&16 && side==1) || (style.fit&32 && side==2));
    const bool wall = outer && (style.fit&2);
    const bool fence = outer && (style.fit&1);
    const bool gable = roof && !slab && !(style.fit&4) &&
                       (style.fit&8 || kind==K::Brown || kind==K::Light);
    const bool glass = style.fit&2048;
    const float left = slab ? 0.f : design.num("platformSupport",.125f);
    // A fence or wall follows the outer diagonal at constant gauge. The
    // bare artwork fills the far corner unless a second track occupies it.
    const float right = (style.fit&4) ? design.num("platformNarrowWidth",.3125f) :
                        !path.diagonal || path.narrow() || paired || wall || fence ? .5f : 1.5f;
    const Vec3 up{0,1,0};
    auto point = [&](float u,float t,float h) {
        const auto e=path.edge(u);
        return base+e.a+(e.b-e.a)*t+up*h;
    };
    auto face = [&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,unsigned tint,Surface surface) {
        // The narrow piece can end in a single point at the corner.
        if (dot(b-a,b-a)>1e-12f) triangle(m,a,b,c,color(tint),material(surface));
        if (dot(c-d,c-d)>1e-12f) triangle(m,a,c,d,color(tint),material(surface));
    };
    auto strip = [&](float lo,float hi,float h0,float h1,unsigned tint,Surface surface,
                     float t0=0.f,float t1=1.f) {
        auto part=[&](float a,float b,float y,float z) {
            face(point(a,t0,y),point(a,t1,y),point(b,t1,z),point(b,t0,z),tint,surface);
        };
        if (path.diagonal && lo<.5f && hi>.5f) {
            const float h=h0+(h1-h0)*(.5f-lo)/(hi-lo);
            part(lo,.5f,h0,h);
            part(.5f,hi,h,h1);
        } else part(lo,hi,h0,h1);
    };
    auto end = [&](float lo,float hi,float h0,float h1,unsigned tint) {
        for (float t : {0.f,1.f})
            face(point(lo,t,h0),point(hi,t,h0),point(hi,t,h1),point(lo,t,h1),tint,Concrete);
    };
    auto post = [&](float u,float t,float bottom,float top,float width,unsigned tint) {
        box(m, point(u,t,(bottom+top)*.5f), {width,top-bottom,width}, color(tint),material(Metal));
    };
    if (style.fit&256) {
        // The back of an underground platform is on the other side of
        // the train. Leave the platform edge and any neighbouring track free.
        if (!path.diagonal)
            strip(-.487f,-.487f,0,.394f,glass?0x7a9aa9:0xaaa8a0,glass?Glass:Concrete);
    }
    if (style.fit&512 && !path.narrow())
        for (float t : {.23f,.77f})
            post(.278f,t,0,.435f,.031f,0xd6d5ce);
    const bool noFloor = !style.hasFloor();
    if (yard) {
        strip(.109f,.166f,.052f,.052f,0xaaa79c,Concrete);
        strip(.109f,.109f,0,.052f,0x787774,Concrete);
        strip(.166f,.166f,0,.052f,0x787774,Concrete);
        return;
    }
    // The coping overhangs the recessed wall. Leave room for a passing
    // train at the windows and line up the tactile tiles with the pak stripe.
    const float inner = slab ? 0.f : path.diagonal ? design.num("platformDiagonal",.102f)
                                                    : design.num("platformGap",.073f);
    const unsigned paving = design.color("platformColor",style.fit&8 ? 0x9d9686 : 0xbcb8ac);
    if (!noFloor) {
        strip(inner,right,deck,deck,paving,Concrete);
        if (!slab) {
            strip(inner,inner,deck-.016f,deck,0xb1ada5,Concrete);
            strip(inner,left,deck-.016f,deck-.016f,0x686661,Concrete);
            strip(left,left,0,deck-.016f,0x777771,Concrete);
            strip(inner,inner+.016f,deck+.001f,deck+.001f,0xeeeade,Concrete);
            if (kind!=K::Goods) {
                strip(left+.004f,left+.025f,deck+.001f,deck+.001f,design.color("platformStripe",0xe7b643),Paint);
                if (detail)
                    for (int i=1;i<10;i++)
                        strip(left+.004f,left+.025f,deck+.0017f,deck+.0017f,
                              design.color("platformStripeJoint",0xbb8d2e),Paint,float(i)*.1f-.0015f,float(i)*.1f+.0015f);
            }
        }
        strip(right,right,0,deck,0x83827b,Concrete);
        end(left,std::min(.5f,right),0,deck,0x94918a);
        if (right>.5f) end(.5f,right,0,deck,0x94918a);
        // OTRP bits 1/2 are exposed platform ends, independent of side.
        if (!slab && !path.diagonal && (layout&6)) {
            const bool positive=path.across.x>0 || path.across.z<0;
            for (int e : {0,1}) if (layout&(2<<e)) {
                const float t=(positive==bool(e)) ? .991f : .009f;
                const float h=deck+.049f;
                for (float u : {left+.04f,right-.021f}) post(u,t,deck,h,.007f,0xbbbbb6);
                for (float y : {h-.026f,h})
                    strip(left+.04f,right-.021f,y,y,0xe3e1d6,Metal,t-.004f,t+.004f);
            }
        }
    }
    const float soffit=deck+design.num("shelterHeight",.165f);
    if (roof) {
        const unsigned tint = design.color("shelterColor",style.fit&8 ? 0x64483b :
            kind==K::Glass ? 0x7ca3b0 : (kind==K::Light || (style.fit&128)) ? 0xc8b7af : 0x926e60);
        const auto mat = kind==K::Glass ? Glass : Roof;
        const float edge = slab ? 0.f : inner-.018f;
        const float top = soffit+design.num("shelterThickness",.018f);
        if (gable) {
            const float ridge = (edge+std::min(right,.5f))*.5f;
            const float high = top+design.num("ridgeHeight",style.fit&8 ? .057f : .025f);
            strip(edge,ridge,top,high,tint,mat);
            strip(ridge,.5f,high,top,tint,mat);
            if (right>.5f) strip(.5f,right,top,top,tint,mat);
            for (float t : {0.f,1.f})
                triangle(m,point(edge,t,top),point(ridge,t,high),point(.5f,t,top),
                         color(0xaaa6a0),material(Metal));
        } else strip(edge,right,top,top,tint,mat);
        strip(edge,right,soffit,soffit,0xa9a6a2,mat);
        strip(edge,edge,soffit,top,0xadaeaa,Metal);
        strip(right,right,soffit,top,0x979993,Metal);
        end(edge,std::min(.5f,right),soffit,top,0xb4ada6);
        if (right>.5f) end(.5f,right,soffit,top,0xb4ada6);
    }
    if ((wall || fence) && !path.narrow()) {
        const float u=right-.01f;
        const float cap=wall ? soffit : deck+.063f;
        const float low = noFloor ? 0.f : deck;
        if (wall)
            strip(u,u,low,cap-.007f,glass?0x7a9aa9:0xc3c3bd,glass?Glass:Concrete);
        strip(u,u,cap-.007f,cap,0x797e80,Metal);
        strip(u-.006f,u+.006f,cap,cap,0x8b9294,Metal);
        if (detail || !wall)
            for (int i=0;i<5;i++) post(u,(float(i)+.5f)/5,low,cap,.008f,0xa0a7a7);
    }
    if (slab || kind==K::Bare || kind==K::Goods) return;
    // One support line per platform. On the short triangular piece the
    // canopy spans the corner without duplicating the neighbouring mast.
    if (path.narrow()) return;
    const float u = (style.fit&4) ? .254f : .307f;
    if (roof) {
        for (float t : {.25f,.75f}) {
            post(u,t,deck,soffit,.016f,design.color("shelterPost",0x767e7e));
            if (!detail) continue;
            strip(left,right,soffit-.014f,soffit-.014f,0x72797a,Metal,t-.01f,t+.01f);
            strip(left,u,soffit-.017f,soffit-.017f,0xfff1d6,Emissive,t-.006f,t+.006f);
        }
        if (detail && !(style.fit&4)) {
            strip(u-.04f,u+.027f,deck+.036f,deck+.036f,0x537e8c,Paint,.38f,.62f);
            strip(u+.027f,u+.027f,deck+.036f,deck+.081f,0x476879,Paint,.38f,.62f);
            for (float t : {.41f,.59f}) post(u,t,deck,deck+.036f,.013f,0x696e6f);
        }
    } else if (kind==K::Open) {
        post(u,.5f,deck,deck+.201f,.01f,0x8e9393);
        box(m,point(u,.5f,deck+.201f),{.042f,.014f,.042f},color(0xf5ead1),material(Emissive));
    }
}

inline void platformStairs(Mesh &mesh,Vec3 base,int bits,int side,float deck,
                           std::string_view name,int layout,bool detail) {
    const auto &design=rules("building",name);
    const bool bridge=!design.has("stairsOnly");
    const bool backwards=design.has("reverseStairs");
    const Vec3 across=(bits&5 ? Vec3{1,0,0} : Vec3{0,0,1})*(side==1?1.f:-1.f);
    const Vec3 along=(bits&5 ? Vec3{0,0,1} : Vec3{1,0,0})*(backwards?1.f:-1.f);
    const Vec3 origin=base+Vec3{.5f,0,.5f};
    auto block=[&](float u,float h,float t,float w,float height,float d,
                   unsigned rgb,Surface materialKind) {
        box(mesh,origin+across*u+along*t+Vec3{0,h,0},
            (bits&5)?Vec3{w,height,d}:Vec3{d,height,w},color(rgb),material(materialKind));
    };
    const float landing=std::max(deck+.02f,design.num("landingHeight",.298f));
    if (bridge) {
        block(0,landing-.013f,.345f,1,.026f,.306f,0xaca698,Concrete);
        block(0,landing+.152f,.345f,1,.022f,.31f,design.color("landingRoof",0x585966),Roof);
        for (float t : {.202f,.488f}) {
            block(0,landing+.071f,t,1,.132f,.013f,design.color("landingGlass",0x516777),Glass);
            if (detail)
                for (int i=0;i<9;i++)
                    block(float(i-4)*.115f,landing+.071f,t,.009f,.14f,.021f,0xc4bdac,Metal);
        }
        for (float u : {-.24f,.24f}) block(u,landing*.5f+.002f,.345f,.024f,landing+.002f,.024f,0x8b8d88,Metal);
        if ((layout&6)==6) return; // Bridge span without stairs.
    }
    const float end=bridge ? .20f : .49f;
    const float run=end+.49f;
    auto ramp=[&](float u,float t,float h) {
        return origin+across*u+along*(run*t-.49f)+Vec3{0,deck+(landing-deck)*t+h,0};
    };
    // The cover is one sloping sheet even when the distant treads are
    // simplified. The two glazed cheek walls follow the same gradient.
    quad(mesh,ramp(.174f,0,.15f),ramp(.174f,1,.15f),ramp(.452f,1,.15f),
         ramp(.452f,0,.15f),color(design.color("stairRoof",bridge?0x636471:0xc1c1bc)),material(Roof));
    for (float u : {.195f,.431f}) {
        quad(mesh,ramp(u,0,-.021f),ramp(u,1,-.021f),ramp(u,1,.15f),ramp(u,0,.15f),
             color(0x70828a),material(Glass));
        if (detail) for (int i=0;i<=5;i++) {
            const float t=float(i)*.2f;
            block(u,deck+(landing-deck)*t+.065f,run*t-.49f,.016f,.17f,.014f,0xcac9c2,Metal);
        }
    }
    const int steps=std::clamp(detail?design.integer("stairs",18):design.integer("distantStairs",6),1,128);
    const auto tread=design.color("tread",0xb2b0aa);
    for (int i=0;i<steps;i++) {
        const float t=(float(i)+.5f)/float(steps);
        const float h=deck+(landing-deck)*float(i+1)/float(steps);
        const float thick=(landing-deck)/float(steps)+.011f;
        block(.313f,h-thick*.5f,-.49f+t*run,.255f,thick,run/float(steps),tread,Concrete);
    }
}
// A separate roof sprite is carried on a water-way frame one storey above
// the platform. Its two half-width panels leave the centre of the track open.
inline void platformCanopy(Mesh &m, Vec3 base, int sides, bool ew, bool frame, bool detail,
                           const DisplayRule &design={}) {
    const float top=frame ? design.num("frameRoofHeight",.015f) : design.num("canopyHeight",.298f);
    for (int side : {1,2}) if (sides&side) {
        auto panel=[&](float x,float y,float z,float w,float h,float d,unsigned rgb,Surface mat) {
            if (side==2) x=-x;
            if (ew) { std::swap(x,z); std::swap(w,d); }
            box(m,base+Vec3{x,y,z},{w,h,d},color(rgb),material(mat));
        };
        panel(.304f,top,0,.392f,.022f,1,design.color("canopyColor",0x898c85),Roof);
        panel(.115f,top-.008f,0,.015f,.021f,1,0xbdbeb9,Metal);
        if (detail) for (int i=1; i<7; ++i)
            panel(.11f+.055f*float(i),top+.012f,0,.006f,.006f,1,0xa8aea8,Metal);
        if (!frame) for (float z : {-.35f,.35f})
            panel(.33f,top*.5f,z,.02f,top,.02f,0xbabcba,Metal);
    }
}
} // namespace s3d
