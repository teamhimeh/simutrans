#pragma once
#include "pak_reconstruction.h"

namespace s3d::pak {
// A way sprite already contains the foreshortening of the incline.
// Inverting the flat diamond shifts both grid coordinates by the same
// amount. Undo that shift before placing the sprite on the 3D slope.
struct WayProjection {
    float origin, dx, dz;
    WayProjection(float pixelsPerStep, int raster, int nw, int ne, int sw) {
        const float scale = raster > 0 ? 2.f*pixelsPerStep/float(raster) : 0.f;
        origin = float(nw)*scale;
        dx = float(ne-nw)*scale;
        dz = float(sw-nw)*scale;
    }
    bool visible() const { return 1.f-dx-dz > .05f; }
    Vec3 onSlope(Vec3 p) const {
        if (!visible()) return p;
        const float d = (origin + p.x*dx + p.z*dz)/(1.f-dx-dz);
        return {p.x+d,p.y,p.z+d};
    }
};

// Road markings can extend beyond the base diamond (e.g. the start
// of a merge lane). Keep the complete trimmed sprite, including its
// signed offset. Pixel row centres lie on integer isometric coordinates.
inline Mesh roadMark(const Sprite &s, int raster, const Upload &upload, bool raised=false,
                     std::string_view name={}) {
    Mesh m;
    if (s.empty() || raster<4) return m;
    const auto r=upload(s);
    if (r.layer<0) return m;
    auto point=[&](int u,int v) {
        const float a=float(s.x+u)/float(raster)-.5f;
        const float b=(2.f*float(s.y+v)-1.f)/float(raster)-1.f;
        return Vec3{a+b,0,b-a};
    };
    const float w=float(s.w), h=float(s.h);
    const Vec3 uv[]={r.uv(0,0),r.uv(0,h),r.uv(w,h),r.uv(0,0),r.uv(w,h),r.uv(w,0)};
    quad(m,point(0,0),point(0,s.h),point(s.w,s.h),point(s.w,0),{1,1,1},material(PakSprite));
    for (size_t i=0;i<6;++i) m[i].tex=uv[i];
    if (!raised) return m;

    // An elevated merge has asphalt outside the normal road slab. Follow
    // the opaque outline of its sprite to give that overhang a fascia.
    // Only these few ramp images need an underside, never bare stripes.
    const Reconstruction spec("roadmark","way",name);
    const Vec3 depth{0,spec.number("spriteFasciaDepth",.092f,.001f,2),0};
    const auto edge=color(spec.color("spriteFasciaColor",0x919591));
    for (int i=5;i>=0;--i) {
        auto v=m[size_t(i)];
        v.p=v.p-depth;
        v.n={0,-1,0};
        v.c={.52f,.52f,.52f};
        m.push_back(v);
    }
    auto solid=[&](int x,int y){return (s.at(x,y)>>24)>=108;};
    for (bool transpose:{false,true}) {
        const int rows=transpose?s.w:s.h, cols=transpose?s.h:s.w;
        auto pos=[&](int x,int y){return transpose?point(y,x):point(x,y);};
        auto filled=[&](int x,int y){return transpose?solid(y,x):solid(x,y);};
        for (int y=0;y<=rows;++y) for (int x=0;x<cols;) {
            const bool inside=filled(x,y);
            if (inside==filled(x,y-1)) { ++x; continue; }
            const int start=x++;
            while (x<cols && filled(x,y)==inside && filled(x,y-1)!=inside) ++x;
            auto a=pos(start,y), b=pos(x,y);
            if (inside!=transpose) std::swap(a,b);
            quad(m,a,b,b-depth,a-depth,edge,material(Concrete));
        }
    }
    return m;
}

// On roads with raised lane markings a second, isometric dash in the
// pavement becomes a white zigzag. Replace only small bright neutral
// strokes surrounded by asphalt. Leave snow, colour and alpha intact.
inline void removeDuplicatePaint(Sprite &s) {
    if (s.empty() || s.w>512 || s.h>512) return;
    const Sprite src = s;
    for (int y=0; y<s.h; ++y) for (int x=0; x<s.w; ++x) {
        const auto p = src.at(x,y);
        int r = int(p>>16&255), g = int(p>>8&255), b = int(p&255);
        if ((p>>24)!=255 || std::min({r,g,b})<134 ||
            std::max({r,g,b})-std::min({r,g,b})>38) continue;
        int count=0, dark=0, red=0, green=0, blue=0;
        for (int j=y-2; j<=y+2; ++j) for (int i=x-2; i<=x+2; ++i) {
            const auto q = src.at(i,j);
            if ((q>>24)!=255) continue;
            ++count;
            int qr = int(q>>16&255), qg = int(q>>8&255), qb = int(q&255);
            if (qr+qg+qb>std::min(364,r+g+b-117) || std::max({qr,qg,qb})-std::min({qr,qg,qb})>39)
                continue;
            red+=qr; green+=qg; blue+=qb;
            ++dark;
        }
        if (dark>=6 && 2*dark>count)
            s.pixel(x,y)=0xff000000u | (unsigned(red/dark)<<16) | (unsigned(green/dark)<<8) | unsigned(blue/dark);
    }
}

// Invert the 2:1 diamond projection at texel centres. Offsets refer to
// the uncropped source square, whose base diamond occupies its lower half.
// Supplying the flat climate sprite lets a steep hillside keep a valid UV
// area even where its 2D slope would be seen exactly edge-on.
inline Sprite unprojectTile(const Sprite &s, int raster, bool solid) {
    if (s.empty() || raster < 4 || raster > 2048) return {};
    const int size = std::min(256, raster);
    Sprite out(size, size);
    std::vector<int> edge;
    for (int z = 0; z < size; ++z) for (int x = 0; x < size; ++x) {
        int u = (size+x-z)*raster/(2*size)-s.x;
        int v = (size*2+x+z+1)*raster/(4*size)-s.y;
        const auto sample = s.at(u,v);
        if ((sample>>24) >= 96) {
            out.pixel(x,z) = sample | 0xff000000u;
            edge.push_back(z*size+x);
        }
    }
    if (edge.empty()) return {};
    // Fill the half-pixel holes on the diamond's outline. For roads the
    // raised mesh already supplies the outline of the pavement.
    if (solid) for (size_t i = 0; i < edge.size(); ++i) {
        int here = edge[i], x = here%size, z = here/size;
        auto spread = [&](int to) {
            if (out.pixels[size_t(to)]) return;
            out.pixels[size_t(to)] = out.pixels[size_t(here)];
            edge.push_back(to);
        };
        if (x) spread(here-1);
        if (x+1<size) spread(here+1);
        if (z) spread(here-size);
        if (z+1<size) spread(here+size);
    }
    return out;
}

// Loft a series of rings along the measured silhouette. Texture each
// half of the crown from the original image. A missing reverse view is
// mirrored, so there is no camera-dependent flip or paper-thin edge.
inline Mesh revolve(const Sprite &s, float width, float height, const Upload &upload,
                    int bands = 10, float thickness = .87f, int facets=8, float textureWidth=.92f) {
    Mesh mesh;
    if (s.empty() || width <= 0 || height <= 0) return mesh;
    bands = std::clamp(bands, 1, s.h);
    struct Row { int left, right; };
    std::vector<Row> rows(size_t(s.h), {s.w,0});
    bool visible = false;
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x)
            if ((s.at(x,y) >> 24) >= 96) {
                auto &r=rows[size_t(y)];
                r.left = std::min(r.left,x);
                r.right = x+1;
                visible = true;
            }
    if (!visible) return {};
    // Side strips touch the horizontal extremes of the crown. Keeping the
    // original transparent margin here would turn those strips into ladders.
    Sprite texture = s;
    for (int y = 0; y < s.h; ++y) {
        const auto row = rows[size_t(y)];
        if (row.left >= row.right) continue;
        int previous = row.left;
        for (int x = 0; x < s.w; ++x) {
            if ((s.at(x,y) >> 24) >= 96) previous = x;
            else if (x < row.left || x >= row.right || x-previous <= 2 || row.right-row.left < 6)
                texture.pixel(x,y) = s.at(previous,y);
        }
    }
    auto region = upload(texture);
    const size_t sides = size_t(std::clamp(facets,3,32));
    const float w = float(s.w), h = float(s.h);
    std::array<Vertex,32> prev{}, ring{};
    for (int i = 0; i <= bands; ++i) {
        const float v = float(i)*h/float(bands);
        const int spread = std::max(1,s.h/(bands*3));
        int left = s.w, right = 0;
        for (int j = std::max(0,int(v)-spread); j < std::min(s.h,int(v)+spread); ++j) {
            left = std::min(left,rows[size_t(j)].left);
            right = std::max(right,rows[size_t(j)].right);
        }
        if (right <= left) { left = s.w/2; right = left+1; }
        const float mid = .5f*float(left+right);
        const float radius = .5f*float(right-left)*(i == 0 ? 0.f : 1.f);
        for (size_t k = 0; k < sides; ++k) {
            float angle = float(k)*6.2831853f/sides;
            const float dx = std::cos(angle), dz = std::sin(angle);
            const float u = mid+dx*radius;
            const float texU = mid + dx*std::max(0.f,radius-.5f)*textureWidth;
            ring[k] = {{(u/w-.5f)*width, (1-v/h)*height, dz*radius*width*thickness/w},
                       normalize({dx,.55f-.58f*v/h,dz}), {1,1,1}, material(PakSprite),
                       region.uv(std::clamp(texU,.5f,w-.5f),std::clamp(v,.5f,h-.5f))};
        }
        if (i) for (size_t k = 0; k < sides; ++k) {
            const size_t j = (k+1)%sides;
            if (i>1) mesh.insert(mesh.end(),{prev[k],prev[j],ring[j]});
            mesh.insert(mesh.end(),{prev[k],ring[j],ring[k]});
        }
        std::copy_n(ring.begin(),sides,prev.begin());
    }
    return mesh;
}

// A thin cutout uses the original alpha channel. Keep both sides textured
// when the camera moves behind it. Each plane stays fixed in local space.
inline Mesh upright(const Sprite &s, float width, float height, const Upload &upload,
                    const Reconstruction &spec, int bands=10, float thickness=.87f) {
    if (s.empty()) return {};
    const auto shape=spec.get("spriteShape");
    if (shape!="board" && shape!="cross") {
        return revolve(s,width,height,upload,spec.integer("spriteBands",bands,1,128),
                       spec.number("spriteThickness",thickness,.01f,4),
                       spec.integer("spriteSides",8,3,32),spec.number("spriteUVWidth",.92f,.01f,2));
    }
    Mesh mesh;
    const auto region=upload(s);
    const Vec3 up{0,height,0};
    const float w=float(s.w), h=float(s.h);
    const Vec3 tex[]{region.uv(0,h),region.uv(w,h),region.uv(w,0),
                     region.uv(0,h),region.uv(w,0),region.uv(0,0)};
    for (int i=0;i<(shape=="cross"?2:1);++i) {
        const Vec3 axis=i ? Vec3{0,0,width*.5f} : Vec3{width*.5f,0,0};
        for (float side : {-1.f,1.f}) {
            auto a=axis*side, b=axis*(-side);
            auto first=mesh.size();
            quad(mesh,a,b,b+up,a+up,{1,1,1},material(PakSprite));
            for (auto uv:tex) mesh[first++].tex=uv;
        }
    }
    return mesh;
}

inline Mesh detailMesh(const Sprite &s, int raster, const Upload &upload, const Reconstruction &spec,
                       bool pedestrian=false) {
    if (s.empty() || raster<=0) return {};
    const float pixel=1.f/float(raster);
    const float width=std::min(spec.number("spriteMaxWidth",pedestrian?.08f:64,.001f,64),
                               float(s.w)*pixel*spec.number("spriteWidthFactor",pedestrian?.78f:1,.01f,16));
    const float height=std::min(spec.number("spriteMaxHeight",pedestrian?.15f:64,.001f,64),
                                float(s.h)*pixel*spec.number("spriteHeightFactor",pedestrian?.8f:1,.01f,16));
    auto mesh=upright(s,width,height,upload,spec,pedestrian?6:10,pedestrian?.58f:.87f);
    spec.scale(mesh);
    return mesh;
}

inline std::string_view coverShape(const Sprite &s, int raster, bool field, const Reconstruction &spec) {
    const auto shape=spec.get("spriteShape");
    if (!shape.empty() && shape!="auto") return shape;
    const float top=spec.number("spriteTop",field?.375f:.5f,-2,2);
    if (s.y<int(float(raster)*top)) {
        if (field && s.w>int(float(raster)*spec.number("spriteMinWidth",.5f,0,4))) return "building";
        if (!field && s.h>int(float(s.w)*spec.number("spriteMinAspect",.5f,0,8))) return "revolve";
    }
    return "ground";
}

// Older trees have the shadow baked into the image as a dark dithered
// patch. It is on the ground, and must not turn into a second crown.
inline Mesh treeMesh(Sprite s, int raster, const Upload &upload, std::string_view name={}) {
    if (s.empty() || raster<=0) return {};
    const Reconstruction spec("tree","tree",name);
    const int shadow=spec.integer("spriteShadowCutoff",40,-1,255);
    int bottom=0;
    for (int y=s.h/3; y<s.h; ++y) for (int x=0; x<s.w; ++x) {
        auto &pixel = s.pixel(x,y);
        if (!(pixel >> 24)) continue;
        auto r = (pixel>>16)&255, g=(pixel>>8)&255, b=pixel&255;
        if (r==g && g==b && int(g)<=shadow &&
            (!(s.at(x-1,y)>>24) || !(s.at(x+1,y)>>24) ||
             !(s.at(x,y-1)>>24) || !(s.at(x,y+1)>>24))) {
            pixel=0;
        } else if ((pixel>>24)>=96) bottom=y+1;
    }
    if (!bottom) return {};
    s.h=bottom;
    s.pixels.resize(size_t(s.w)*size_t(s.h));
    // Place the trunk at the tree's native sub-tile position, even for
    // images cropped around an asymmetric crown.
    int left=s.w, right=0;
    for (int y=bottom-1; y>=std::max(0,bottom-2); --y) {
        for (int x=0; x<s.w; ++x) if ((s.at(x,y)>>24)>=96) {
            left=std::min(left,x);
            right=std::max(right,x+1);
        }
    }
    const float pixel=spec.number("spriteWidthFactor",1.18f,.01f,16)/float(raster);
    const float height=float(s.h)*pixel*spec.number("spriteHeightFactor",1.16f,.01f,16);
    auto mesh=upright(s,float(s.w)*pixel,height,upload,spec,16);
    const float offset=.5f*float(left+right-s.w)*pixel;
    for (auto &v:mesh) v.p.x-=offset;
    spec.scale(mesh);
    return mesh;
}
} // namespace s3d::pak
