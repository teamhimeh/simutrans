#pragma once
#include "pak_sprite.h"

namespace s3d::pak {
// Tile-local bridge coordinates. "across" increases towards the viewer
// of the original isometric sprite, "along" follows the axis of the span.
// stepPixels is the actual pak's vertical spacing at its unzoomed raster.
struct BridgeProjection {
    float raster, stepPixels, step;
    bool ns;
    Vec3 point(float across, float along, float y) const {
        return ns ? Vec3{across,y,along} : Vec3{along,y,across};
    }
    Vec3 project(Vec3 p) const {
        return {(.5f+.5f*(p.x-p.z))*raster,
                (.5f+.25f*(p.x+p.z))*raster-p.y*stepPixels/step,0};
    }
    Vec3 upright(float across, float u, float v) const {
        const float along=across+(ns?1.f:-1.f)*(1.f-2.f*u/raster);
        return point(across,along,((.5f+.25f*(across+along))*raster-v)*step/stepPixels);
    }
    // Preserve signed anchor offsets and overhangs. In particular a bridge
    // side may be several tiles wide, split between multiple way sprites.
    void side(Mesh &m, const Sprite &s, Region r, float across) const {
        if (s.empty() || r.layer<0) return;
        const float x=float(s.x), y=float(s.y), w=float(s.w), h=float(s.h);
        const size_t start=m.size();
        quad(m,upright(across,x,y),upright(across,x,y+h),upright(across,x+w,y+h),
             upright(across,x+w,y),{1,1,1},material(PakSprite));
        size_t i=start;
        for (auto tex:{r.uv(0,0),r.uv(0,h),r.uv(w,h),r.uv(0,0),r.uv(w,h),r.uv(w,0)})
            m[i++].tex=tex;
    }
    // Project a face into the original image. Clip against its *cropped*
    // rectangle instead of extending edge texels over transparent margins
    // or sampling unrelated sprites in the atlas. A clipped quad has <=8
    // vertices. Coordinates on the two sides of a ramp share one gradient.
    void face(Mesh &m, const Sprite &s, Region r, Vec3 a, Vec3 b, Vec3 c, Vec3 d) const {
        if (s.empty() || r.layer<0) return;
        std::array<Vec3,8> p={a,b,c,d}, q;
        size_t n=4;
        for (int edge=0; edge<4; ++edge) {
            auto dist=[&](Vec3 v) {
                auto t=project(v);
                switch(edge) {
                    case 0: return t.x-float(s.x);
                    case 1: return float(s.x+s.w)-t.x;
                    case 2: return t.y-float(s.y);
                    default: return float(s.y+s.h)-t.y;
                }
            };
            size_t count=0;
            for (size_t i=0;i<n;++i) {
                const Vec3 u=p[i], v=p[(i+1)%n];
                const float from=dist(u), to=dist(v);
                if (from>=0) {
                    if (count==q.size()) return;
                    q[count++]=u;
                }
                if ((from>0 && to<0) || (from<0 && to>0)) {
                    if (count==q.size()) return;
                    q[count++]=u+(v-u)*(from/(from-to));
                }
            }
            if (count<3) return;
            n=count;
            std::copy_n(q.begin(),n,p.begin());
        }
        const size_t start=m.size();
        for (size_t i=2;i<n;++i)
            triangle(m,p[0],p[i-1],p[i],{1,1,1},material(PakSprite));
        for (size_t i=start;i<m.size();++i) {
            const auto t=project(m[i].p);
            m[i].tex=r.uv(t.x-float(s.x),t.y-float(s.y));
        }
    }
    // A straight bridge is one tile long. Its projected width is half
    // the sum of the longitudinal length and the transverse deck width.
    // The rear railing lies above the far edge in the back image, the
    // apron below the near edge. Keep the vehicle corridor between them.
    void span(Mesh &m, const Sprite &back, const Sprite &front,
              float start, float end, const Upload &upload) const {
        const float half=back.empty()?0:std::clamp(float(back.w)/raster-.5f,0.f,.5f);
        const float farEdge=.5f-half, nearEdge=.5f+half;
        if (!back.empty()) {
            auto r=upload(back);
            if (half>0) {
                const auto a=point(farEdge,0,start), b=point(farEdge,1,end);
                const auto c=point(nearEdge,1,end), d=point(nearEdge,0,start);
                if (ns) face(m,back,r,a,b,c,d);
                else face(m,back,r,a,d,c,b);
                // Project only the pixels outside the deck onto its faces.
                const float up=std::max(0.f,(std::max(project(a).y,project(b).y)-float(back.y))*step/stepPixels);
                const float down=std::max(0.f,(float(back.y+back.h)-std::min(project(c).y,project(d).y))*step/stepPixels);
                if (up>0) face(m,back,r,a,b,b+Vec3{0,up,0},a+Vec3{0,up,0});
                if (down>0) {
                    const size_t first=m.size();
                    face(m,back,r,c,d,d-Vec3{0,down,0},c-Vec3{0,down,0});
                    const size_t last=m.size();
                    // The hidden reverse fascia shares the visible artwork.
                    for (size_t i=first;i<last;++i) {
                        auto v=m[i];
                        v.p=v.p-point(2*half,0,0);
                        v.n=v.n*-1;
                        m.push_back(v);
                    }
                }
            } else side(m,back,r,farEdge);
        }
        if (!front.empty()) side(m,front,upload(front),nearEdge+.001f);
    }
    // A decorative bent is a transverse sprite. Its original top may be
    // far above the nominal tile. Fit the *opaque* silhouette under the
    // actual carriageway, retaining openings and signed image offsets.
    void bent(Mesh &m, const Sprite &s, Region r, float across) const {
        if (s.empty() || r.layer<0) return;
        float low=1e6f, high=-1e6f;
        for (int j=0;j<s.h;++j) for (int i=0;i<s.w;++i) if (s.at(i,j)>>24) {
            const auto y=upright(across,float(s.x+i)+.5f,float(s.y+j)+.5f).y;
            low=std::min(low,y);
            high=std::max(high,y);
        }
        if (high<=low) return;
        const size_t first=m.size();
        side(m,s,r,across);
        const auto center=upright(across,float(s.x)+.5f*float(s.w),0);
        const float mid=ns?center.z:center.x;
        const float width=std::min(1.f,.5f*raster/float(s.w));
        const auto fullDepth=point(std::min(.2f,float(s.w)/raster*.2f),0,0);
        for (size_t i=first;i<first+6;++i) {
            auto &p=m[i].p;
            auto &along=ns?p.z:p.x;
            along=.5f+(along-mid)*width;
            p.y=(p.y-low)/(high-low);
            p=p-fullDepth*.5f;
            auto v=m[i];
            v.p=v.p+fullDepth;
            v.n=v.n*-1;
            m.push_back(v);
        }
        // Close the outer edges of the cutout using its alpha silhouette.
        const Vec3 origin=m[first].p, du=(m[first+5].p-origin)*(1.f/float(s.w)),
                   dv=(m[first+1].p-origin)*(1.f/float(s.h));
        for (bool vertical:{false,true}) for (bool reverse:{false,true}) {
            const int rows=vertical?s.h:s.w, cols=vertical?s.w:s.h;
            Vec3 prev;
            bool found=false;
            for (int i=0;i<rows;i+=std::max(1,rows/32)) {
                bool solid=false;
                for (int j=0;j<cols;++j) {
                    const int k=reverse?cols-1-j:j;
                    const int u=vertical?k:i, v=vertical?i:k;
                    const auto tone=s.at(u,v);
                    if (!(tone>>24)) continue;
                    const auto q=origin+du*(float(u)+.5f)+dv*(float(v)+.5f);
                    if (found) quad(m,prev,q,q+fullDepth,prev+fullDepth,color(tone),material(Concrete));
                    prev=q;
                    solid=true;
                    break;
                }
                found=solid;
            }
        }
    }
    // A pillar object represents one vertical step, repeated by Simutrans
    // for a taller crossing. Infer its footprint from the bottom corner.
    void pillar(Mesh &m, const Sprite &s, const Upload &upload) const {
        if (s.empty()) return;
        int l=0, r=s.w-1;
        while (l<r && !(s.at(l,s.h-1)>>24)) ++l;
        while (l<r && !(s.at(r,s.h-1)>>24)) --r;
        const float x=float(l+r+1)/raster, z=2.f*float(s.w)/raster-x;
        const float u=(float(s.x)+.5f*float(s.w))/raster-.5f, v=(float(s.y+s.h)-.25f*float(s.w))/raster-.75f;
        const float cx=.5f+u+2*v, cz=.5f-u+2*v;
        const Vec3 a{cx+.5f*x,0,cz-.5f*z}, b{cx+.5f*x,0,cz+.5f*z}, c{cx-.5f*x,0,cz+.5f*z};
        const Vec3 lift{0,step,0};
        const auto tex=upload(s);
        const size_t begin=m.size();
        face(m,s,tex,a,b,b+lift,a+lift);
        face(m,s,tex,b,c,c+lift,b+lift);
        const size_t last=m.size();
        for (size_t i=begin;i<last;++i) {
            auto p=m[i];
            p.p.x=2*cx-p.p.x;
            p.p.z=2*cz-p.p.z;
            p.n=p.n*-1;
            m.push_back(p);
        }
    }
};

// Adjacent decorative panels can overlap by a whole tile. Assemble each
// side in elevation first so a hanger or brace crossing a tile stays whole.
struct BridgeRib {
    Sprite image;
    int floor;
    explicit BridgeRib(int length, int raster)
        : image(length*raster/2,3*raster), floor(raster/2) {}
    void add(const BridgeProjection &p, const Sprite &s, int panel, int level, bool front) {
        for (int j=0;j<s.h;++j) for (int i=0;i<s.w;++i) {
            const auto c=s.at(i,j);
            if (!(c>>24)) continue;
            const auto q=p.upright(front?0.f:1.f,float(s.x+i)+.5f,float(s.y+j)+.5f);
            const int x=int(std::floor((float(panel)+(p.ns?q.z:q.x))*.5f*p.raster));
            const int y=floor+int(std::round(q.y*p.stepPixels/p.step+float(level)*p.stepPixels));
            if (x>=0 && x<image.w && y>=0 && y<image.h) image.pixel(x,y)=c;
        }
    }
    // The height used to select a panel need not be the road's height.
    // A chord spanning most of the image identifies the actual road edge.
    int baseline() const {
        int strongest=image.w/2, row=floor;
        for (int y=0;y<2*floor;++y) {
            int weight=0;
            for (int x=0;x<image.w;++x) if ((image.at(x,y)>>24)>96) ++weight;
            if (weight>strongest) { strongest=weight; row=y; }
        }
        return row;
    }
    // Find the continuous thick chord of the arch. A raw top-pixel scan
    // would mistake the projecting ends of transverse beams for its crest.
    std::vector<int> crest(int radius) const {
        const auto n=size_t(image.h);
        std::vector<int> score(n), next(n), path(image.pixels.size());
        auto visible=[&](int x,int y){return int((image.at(x,y)>>24)>96);};
        for (int x=0;x<image.w;++x) {
            int count=0;
            for (int y=0;y<radius;++y) count+=visible(x,y);
            for (int y=0;y<image.h;++y) {
                count+=visible(x,y+radius)-visible(x,y-radius-1);
                int best=score[size_t(y)], prev=y;
                for (int k=std::max(0,y-4);k<=std::min(image.h-1,y+4);++k) {
                    const int cost=score[size_t(k)]-(y-k)*(y-k)*2;
                    if (cost>best) { best=cost; prev=k; }
                }
                path[image.index(x,y)]=prev;
                next[size_t(y)]=best+count*6+y/std::max(1,2*radius);
            }
            score.swap(next);
        }
        std::vector<int> top(size_t(image.w));
        int y=int(std::max_element(score.begin(),score.end())-score.begin());
        for (int x=image.w-1;x>=0;--x) {
            top[size_t(x)]=y;
            y=path[image.index(x,y)];
        }
        return top;
    }
};

// Both ribs share the unobstructed foreground silhouette. The rear view
// supplies the foreshortened height. Pixels protruding above the front
// identify the ends of crossbars. Span, colour and strut positions are
// taken from actual pixel runs, independent of a named bridge design.
inline Mesh bridgeRibs(const BridgeProjection &p, BridgeRib &front, const BridgeRib &back,
                       const Upload &upload) {
    auto &s=front.image;
    if (s.empty() || std::none_of(s.pixels.begin(),s.pixels.end(),[](auto c){return c>>24;}))
        return {};
    const int floor=front.baseline(), rearFloor=back.baseline();
    const int radius=std::max(1,int(p.raster/20.f));
    auto top=front.crest(radius);
    const int peak=*std::max_element(top.begin(),top.end());
    if (peak<=floor+radius) return {};
    int rear=rearFloor;
    for (int x=0;x<s.w;++x) for (int y=s.h-1;y>rear;--y)
        if (back.image.at(x,y)>>24) { rear=y; break; }
    const float dy=.5f*(1.f+float(rear-rearFloor)/float(peak-floor))*p.step/p.stepPixels;
    const float dx=2.f/p.raster;
    Mesh m;
    int run=0;
    for (int x=0;x<s.w;++x) {
        int count=0;
        unsigned tone=0;
        const int cut=top[size_t(x)]+radius+2;
        for (int y=cut;y<s.h;++y) if (auto &pixel=s.pixel(x,y); (pixel>>24)>96) {
            tone=pixel;
            pixel=0;
            ++count;
        }
        if (count>=radius) {
            if (++run==radius) {
                const float width=float(radius)*dx;
                const float high=float(top[size_t(x)]-floor)*dy;
                const auto size=p.ns?Vec3{1,width,width}:Vec3{width,width,1};
                box(m,p.point(.5f,float(x)*dx,high),size,color(tone),material(Metal));
            }
        } else run=0;
    }
    const auto tex=upload(s);
    if (tex.layer<0) return {};
    const float l=float(s.w)*dx, h=float(s.h-floor)*dy, b=-float(floor)*dy;
    for (float side:{0.f,1.f}) {
        // Give the top of the rib its measured thickness even when seen
        // edge-on. A sampled strip carries the colour of each chord segment.
        const float inner=side+(side==0?1:-1)*float(radius)*dx*.5f;
        for (int x=0;x<s.w-1;x+=radius) {
            const int next=std::min(x+radius,s.w-1);
            auto cap=[&](float across,int i) {
                return p.point(across,float(i)*dx,float(top[size_t(i)]+radius-floor)*dy);
            };
            const auto tone=s.at(x,top[size_t(x)]);
            if (tone>>24)
                quad(m,cap(side,x),cap(side,next),cap(inner,next),cap(inner,x),color(tone),material(Metal));
        }
        const auto first=m.size();
        quad(m,p.point(side,0,b),p.point(side,l,b),p.point(side,l,h),p.point(side,0,h),
             {1,1,1},material(PakSprite));
        for (size_t i=first;i<m.size();++i) {
            auto &v=m[i];
            v.tex=tex.uv((p.ns?v.p.z:v.p.x)/dx,(v.p.y-b)/dy);
        }
    }
    return m;
}
} // namespace s3d::pak
