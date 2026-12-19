#pragma once
#include "pak_reconstruction.h"

namespace s3d::pak {
// Native station sprites split at the vehicle, not at the outline of a
// building. Place the two layers across an open running lane. Work in a
// local frame with +X on the foreground platform, +Z along the path.
struct StopArt {
    const Sprite &s;
    Region region;
    float raster;
    bool east;
    Vec3 uv(float x,float z,float lift) const {
        const float u=(1.f+(east ? z-x : x-z))*raster*.5f-float(s.x);
        const float v=(.75f+.25f*(x+z))*raster-lift-float(s.y);
        return region.uv(std::clamp(u,.5f,float(s.w)-.5f),
                         std::clamp(v,.5f,float(s.h)-.5f));
    }
    void panel(Mesh &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 u, Vec3 v, Vec3 w, Vec3 t) const {
        const size_t first = mesh.size();
        quad(mesh,a,b,c,d,{1,1,1},material(PakSprite));
        size_t i = 0;
        for (auto tex : {u,v,w,u,w,t}) mesh[first+i++].tex=tex;
    }
    void roof(Mesh &mesh, float x0, float x1, float z0, float z1, float ya, float yb,
              float lift0, float lift1) const {
        panel(mesh,{x0,ya,z0},{x0,ya,z1},{x1,yb,z1},{x1,yb,z0},
              uv(x0,z0,lift0),uv(x0,z1,lift0),uv(x1,z1,lift1),uv(x1,z0,lift1));
    }

    // Project a small, cropped roadside shelter back into the side of
    // the tile. A separate narrow column of pixels is the roadside sign.
    void shelter(Mesh &m, float side, const Reconstruction &spec) const {
        int left = 0, right = 0, start = 0;
        for (int x = 0; x <= s.w; ++x) {
            bool visible = false;
            for (int y = 0; y < s.h && !visible; ++y) visible = (s.at(x,y)>>24) >= 96;
            if (visible) continue;
            if (x-start > right-left) { left=start; right=x; }
            start=x+1;
        }
        if (left == right) return;
        const float x = spec.number("spriteStopOffset",.333f,0,.5f)*side;
        const float length=spec.number("spriteStopLength",2.f*float(right-left)/raster-.16f,.08f,.95f);
        const float along = x - (east ? -1.f : 1.f)*(float(2*s.x+left+right)/raster-1);
        const float centre = std::clamp(along,-.49f+length*.5f,.49f-length*.5f);
        const float z0 = centre-length*.5f, z1 = centre+length*.5f;
        const float half=.5f*spec.number("spriteStopWidth",.158f,.01f,.5f);
        const float a = x-half, b = x+half;
        int top = s.h, bottom = 0;
        for (int i=left; i<right; ++i) for (int y=0; y<s.h; ++y)
            if ((s.at(i,y)>>24)>=96) { top=std::min(top,y); bottom=std::max(bottom,y+1); }
        const float lift = std::max(1.f, (.75f+.25f*(a+z0))*raster - float(s.y+top));
        const float base=spec.number("spriteStopBase",.032f,0,.5f);
        const float ceiling=base+spec.number("spriteStopHeight",1.6f*lift/raster,.16f,.278f);
        const Vec3 metal = color(spec.color("spriteStopFrame",0x7c858a));
        if (float(bottom-top) > float(right-left)*.5f+raster*.069f && length > .14f) {
            const auto tint = s.at((left+right)/2,top+std::min(3,(bottom-top)/4));
            const Vec3 trim = (tint>>24) >= 96 ? color(tint) : metal;
            box(m,{x,ceiling-.006f,centre},{b-a,.011f,length},trim,material(Metal));
            roof(m,a,b,z0,z1,ceiling,ceiling,lift,lift);
            box(m,{x+side*.033f,base+.042f,centre},{.057f,.014f,length*.84f},trim);
            for (float z : {z0+.013f,z1-.013f}) {
                box(m,{x+side*.062f,(base+ceiling)*.5f,z},{.011f,ceiling-base,.012f},metal);
                panel(m,{a,base,z},{b,base,z},{b,ceiling,z},{a,ceiling,z},
                      uv(a,z1,0),uv(b,z1,0),uv(b,z1,lift),uv(a,z1,lift));
            }
            const float edge=x+side*.073f;
            panel(m,{edge,base,z1},{edge,base,z0},{edge,ceiling,z0},{edge,ceiling,z1},
                  uv(b,z1,0),uv(b,z0,0),uv(b,z0,lift),uv(b,z1,lift));
        } else {
            roof(m,a,b,z0,z1,base+.006f,base+.006f,lift*.25f,lift*.25f);
        }
        if (left>0 || right<s.w) {
            const float pole = std::clamp((left>0) != east ? z1+.054f : z0-.054f,-.46f,.46f);
            const float px = x-side*.063f;
            box(m,{px,.125f,pole},{.007f,.20f,.007f},metal);
            float lo=left>0 ? 0.f : float(right), hi=left>0 ? float(left) : float(s.w);
            const float v = std::min(float(s.h),hi-lo+1);
            panel(m,{px-.03f,.181f,pole},{px+.03f,.181f,pole},{px+.03f,.238f,pole},{px-.03f,.238f,pole},
                  region.uv(lo,v),region.uv(hi,v),region.uv(hi,0),region.uv(lo,0));
        }
    }
};

inline Mesh stopMesh(const Sprite &background, const Sprite &foreground, bool east, bool road,
                     int raster, const Upload &upload, std::string_view name={}) {
    Mesh m;
    const Reconstruction spec(road?"stop_road":"stop_rail","building",name);
    const auto layers=spec.get("spriteLayers"), shape=spec.get("spriteShape");
    const Sprite empty;
    const auto &back=layers=="foreground"?empty:background;
    const auto &front=layers=="background"?empty:foreground;
    if (raster<4 || (front.empty() && back.empty())) return m;
    const float r = float(raster);
    const auto art = [&](const Sprite &s) { return StopArt{s, s.empty()?Region{}:upload(s), r,east}; };
    const auto rear=art(back), fore=art(front);
    if (shape=="shelter" || (shape!="platform" && road &&
        float(std::max(back.w,front.w)) < spec.number("spriteShelterLimit",.72f,0,2)*r)) {
        if (!back.empty()) rear.shelter(m,-1.f,spec);
        if (!front.empty()) fore.shelter(m,1.f,spec);
        spec.scale(m);
        return m;
    }
    const auto roof=spec.get("spriteCanopy");
    const bool canopy = !front.empty() && roof!="none" && (roof=="open" || roof=="roof" ||
                        (float(front.w) > r*.74f && float(front.y) < .45f*r));
    // Some older stations have only a wireframe as the foreground.
    // A projected image of the posts would leave isolated strips in midair.
    int painted=0;
    Vec3 frameColor{};
    if (canopy) {
        for (int y=0; y<front.h/2; ++y) for (int x=0; x<front.w; ++x) {
            auto p=front.at(x,y);
            if ((p>>24)<96) continue;
            ++painted;
            frameColor=frameColor+color(p);
        }
    }
    const bool open = canopy && (roof=="open" || (roof!="roof" && painted*6 < front.w*front.h));
    frameColor=painted ? frameColor*(1.f/float(painted)) : color(0x84868a);
    const float floor=spec.number("spritePlatformHeight",road?.035f:.082f,.005f,.5f);
    const float top=spec.number("spriteCanopyHeight",road?.30f:.335f,floor+.01f,2);
    const float inner=spec.number("spritePlatformInner",road?.244f:.117f,0,.49f);
    const float outer=spec.number("spritePlatformOuter",.455f,inner+.005f,.5f);
    const auto concrete=color(spec.color("spritePlatformColor",0x8e8b83));
    for (float side : {-1.f,1.f}) {
        const auto &surface = !back.empty() && (side<0 || canopy || float(back.w)>r*.85f) ? rear : fore;
        if (surface.s.empty()) continue;
        float left = side*inner, right = side*outer;
        if (left > right) std::swap(left,right);
        const float deck = floor - .002f;
        box(m,{(left+right)*.5f,deck*.5f,0},{right-left,deck,1},concrete,material(Concrete));
        const float lift = std::clamp(r*.5f-float(surface.s.y),0.f,.07f*r);
        surface.roof(m,left,right,-.5f,.5f,floor,floor,lift,lift);
        if (canopy) {
            if (!open) {
                const float rise = std::max(1.f,.5f*r-float(front.y));
                fore.roof(m,side<0?-.475f:0,side<0?0:.475f,-.5f,.5f,
                          top+(side<0?0:.043f),top+(side<0?.043f:0),rise,rise);
            }
            box(m,{side*.387f,top,0},{.023f,.019f,1},frameColor,material(Metal));
            for (float z : {-.385f,0.f,.385f})
                box(m,{side*.387f,(floor+top)*.5f,z},{.016f,top-floor,.016f},frameColor,material(Metal));
        }
    }
    if (open) for (float z : {-.385f,0.f,.385f})
        box(m,{0,top,z},{.93f,.018f,.02f},frameColor,material(Metal));
    spec.scale(m);
    return m;
}
} // namespace s3d::pak
