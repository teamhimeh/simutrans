#pragma once
#include "pak_reconstruction.h"

namespace s3d::pak {
enum class VehicleKind { Rail, Road, Car, Ship, Air };

namespace vehicle {
inline Reconstruction settings(VehicleKind kind, std::string_view name) {
    const auto profile=kind==VehicleKind::Rail ? "vehicle_rail" : kind==VehicleKind::Road ? "vehicle_road" :
                       kind==VehicleKind::Car ? "vehicle_car" : kind==VehicleKind::Air ? "vehicle_air" : "vehicle_ship";
    return Reconstruction(profile,"vehicle",name);
}

// Local +Z is the nose. Looking along the isometric camera's NW ray,
// SW points left on screen and shows the +X side, SE shows the front.
// Offsets inside the 2D tile locate the vehicle on its path, not on its body.
enum Direction { S, W, SW, SE, N, E, NE, NW };
using Views = std::array<Sprite, 8>;
inline bool visible(uint32_t c) { return (c >> 24) >= 108; } // shader cutoff is .42
inline bool present(const Sprite &s) {
    // Couplers, spacers and mail capacity extensions can have a single
    // dummy pixel. It must not turn into a full-length, solid vehicle.
    return s.pixels.size()>1 && std::any_of(s.pixels.begin(), s.pixels.end(), visible);
}
struct Tex {
    Region region;
    float w, h;
    Vec3 uv(float x, float y) const {
        return region.uv(std::clamp(x, 0.f, w), std::clamp(y, 0.f, h));
    }
};
// Alpha has already determined the hull. Extend the nearest painted texel
// beyond its cut line to close hairline gaps between different projections.
inline void bleed(Sprite &s, bool horizontal) {
    auto extend = [&](bool rows) {
        const int count = rows ? s.h : s.w, size = rows ? s.w : s.h;
        bool complete = true;
        for (int i=0; i<count; ++i) {
            auto at = [&](int j) -> uint32_t & { return rows ? s.pixel(j,i) : s.pixel(i,j); };
            int last = -1;
            for (int j=0; j<=size; ++j) {
                if (j<size && !visible(at(j))) continue;
                if (last<0 && j==size) { complete=false; break; }
                for (int k=last+1; k<j; ++k)
                    at(k) = at(last<0 || (j<size && j-k<k-last) ? j : last);
                last = j;
            }
        }
        return complete;
    };
    // Sparse details can leave an entire scan line empty.
    if (!extend(horizontal)) extend(!horizontal);
}
inline Tex texture(Sprite s, const Upload &upload, bool horizontal = false) {
    bleed(s,horizontal);
    return {upload(s), float(s.w), float(s.h)};
}

inline void face(Mesh &m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 ua, Vec3 ub, Vec3 uc, Vec3 ud,
                 float brightness = 1) {
    const Vec3 white{brightness, brightness, brightness}, mat = material(PakSprite);
    auto tri = [&](Vec3 p, Vec3 q, Vec3 r, Vec3 u, Vec3 v, Vec3 w) {
        const Vec3 n = normalize(cross(q-p, r-p));
        if (dot(n,n) < .5f) return;
        m.push_back({p,n,white,mat,u});
        m.push_back({q,n,white,mat,v});
        m.push_back({r,n,white,mat,w});
    };
    tri(a,b,c,ua,ub,uc);
    tri(a,c,d,ua,uc,ud);
}

struct Span { int first, last; }; // half-open
inline Span column(const Sprite &s, float t) {
    const int u = std::clamp(int(float(s.w)*t),0,s.w-1);
    int a = 0, b = s.h;
    while (a < b && !visible(s.at(u,a))) ++a;
    while (a < b && !visible(s.at(u,b-1))) --b;
    return {a,b};
}
inline int rowWidth(const Sprite &s, float y) {
    const int v = std::clamp(int(y),0,s.h-1);
    int a = 0, b = s.w;
    while (a < b && !visible(s.at(a,v))) ++a;
    while (a < b && !visible(s.at(b-1,v))) --b;
    return b-a;
}

// A few paks repeat one diagonal thumbnail in every slot. Unskew the 2:1
// projection into rows before uploading it: nearest-neighbour filtering on
// skewed UVs alone would turn a horizontal stripe into a sawtooth pattern.
inline void splitDiagonal(Sprite s, float length, float width, Sprite &side, Sprite &end) {
    const float sw = float(s.w), sh = float(s.h);
    const float w = sw*width/(width+length), l = sw-w;
    const float slope = std::min(.5f,.8f*sh/sw);
    const float face = sh-slope*sw;
    const int a = std::max(1,int(std::round(w*.707107f)));
    const int b = std::max(1,int(std::round(l*.707107f)));
    const int h = std::max(1,int(std::round(face)));
    const auto p = column(s,.25f), q = column(s,.75f);
    const bool mirror = p.first+p.last < q.first+q.last;
    bleed(s,false);
    auto sample = [&](float x, float z, float y) {
        const float u = x*w+z*l;
        const float v = (x*w+(1-z)*l)*slope+y*face;
        const int col = std::clamp(int(mirror ? sw-u : u),0,s.w-1);
        return s.at(col,std::clamp(int(v),0,s.h-1));
    };
    side = Sprite(2*b,a+h);
    end = Sprite(2*a,b+h);
    for (int v=0; v<side.h; ++v) {
        const float pixel = float(v)+.5f;
        for (int u=0; u<side.w; ++u)
            side.pixel(u,v) = sample(std::min(1.f,pixel/float(a)),(float(u)+.5f)/float(side.w),
                                     std::max(0.f,(pixel-float(a))/float(h)));
    }
    for (int v=0; v<end.h; ++v) {
        const float pixel = float(v)+.5f;
        for (int u=0; u<end.w; ++u)
            end.pixel(u,v) = sample((float(u)+.5f)/float(end.w),std::max(0.f,1-pixel/float(b)),
                                    std::max(0.f,(pixel-float(b))/float(h)));
    }
}

// With only one axis available, rotate the painted roof through a quarter
// turn and carry the edge colours around the unobserved end or side.
inline Sprite otherAxis(Sprite src, int cross) {
    bleed(src,false);
    cross = std::clamp(cross,1,512);
    const int depth = std::clamp(cross/2,0,src.h-1);
    const int roof = std::max(1,src.w/2);
    Sprite dst(cross,roof+src.h-depth);
    for (int y=0; y<dst.h; ++y)
        for (int x=0; x<dst.w; ++x)
            dst.pixel(x,y) = y<roof ? src.at(std::max(0,src.w-1-y*2),x/2)
                                    : src.at(0,y-roof+depth);
    return dst;
}

// At the transition between the roof and the end panel the whole row
// changes colour. The opposite profile predicts its approximate position,
// so a stripe lower down cannot replace the windscreen.
inline float roofCut(const Sprite &s, float faceHeight) {
    const float height = float(s.h);
    const float expected = std::clamp(height-faceHeight,.1f*height,.9f*height);
    float cut = expected, best = 0;
    for (int v = std::max(1, int(expected)-2); v < s.h && float(v) <= expected+2.5f; ++v) {
        float score = 0;
        for (int u = 0; u < s.w; ++u) {
            const auto a = s.at(u,v-1), b = s.at(u,v);
            if (!visible(a) || !visible(b)) continue;
            const auto d = color(a)-color(b);
            score += std::min(.16f, dot(d,d));
        }
        score = score/float(s.w) - .025f*std::abs(float(v)-expected);
        if (score > best) { best = score; cut = float(v); }
    }
    return cut;
}

struct Section { float t, radius, bottom, top; };
struct Hull {
    const Sprite &right, &left, &front, &rear;
    VehicleKind kind;
    float length, width, hPixels, yScale;
    float minBeam, endScale;
    // Track the upper and lower envelopes in the two side views, and
    // measure the beam perpendicular to them in the two end views.
    Section section(float t) const {
        auto extent = [&](const Sprite &s, float u) {
            const auto col = column(s,u);
            // The end column can be just a buffer or coupler. The inboard
            // column distinguishes that from a full-length sloping nose.
            const float rim = std::min(.2f, .35f*float(front.w)/float(s.w));
            const auto inner = column(s,std::clamp(u,rim,1-rim));
            const float slack = hPixels*.065f;
            const float top = std::min(float(col.first), float(inner.first)+slack);
            const float low = std::min(float(s.h-col.last), float(s.h-inner.last)+slack);
            return Vec3{0.f, low, top};
        };
        auto r = extent(right,1-t), l = extent(left,&right==&left ? 1-t : t);
        auto trim = (r+l)*.5f;
        float low = std::min({(kind==VehicleKind::Ship?.55f:.21f)*hPixels,r.y,l.y});
        float high = std::max(low+.22f*hPixels,hPixels-trim.z);
        auto beam = [&](const Sprite &s, float u) {
            return float(rowWidth(s, u*(float(s.h)-hPixels*.65f)))/float(s.w);
        };
        float spread = std::max(beam(front,t),beam(rear,1-t));
        if (kind == VehicleKind::Ship) {
            if (t>.5f) spread = std::max(.08f,std::min(beam(front,t),beam(rear,1-t)));
            else spread = std::max(.35f,spread);
        } else {
            spread = std::max(minBeam,spread);
            // A low tip in both side profiles is usually a sloping cab;
            // do not extrude a single coupler pixel to the full car width.
            spread *= std::min(1.f,.36f+high/hPixels*.84f);
        }
        return {t, .5f*width*spread, low*yScale, high*yScale};
    }
    std::vector<Section> profile() const {
        // Keep an exact midpoint where the front and rear roof UVs meet.
        const int n = std::clamp((std::max(right.w,left.w)+1)&~1,6,128);
        std::vector<Section> rows;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i)/float(n);
            // Each ring is the average of the adjoining pixel columns.
            const float d = .49f/float(n);
            const Section a = section(std::max(t-d,d)), b = section(std::min(t+d,1-d));
            Section r{t, (a.radius+b.radius)*.5f, std::min(a.bottom,b.bottom), (a.top+b.top)*.5f};
            if ((i==0 || i==n) && kind!=VehicleKind::Ship) r.radius *= endScale;
            // Collapse long straight strips without dropping the outline
            // of wheel wells, steps or rooftop equipment.
            if (kind!=VehicleKind::Ship && rows.size()>1) {
                auto &p = rows[rows.size()-2], &q = rows.back();
                if (p.radius==q.radius && q.radius==r.radius && p.bottom==q.bottom &&
                    q.bottom==r.bottom && p.top==q.top && q.top==r.top && q.t!=.5f)
                    rows.pop_back();
            }
            rows.push_back(r);
        }
        float base = rows.front().bottom;
        for (const auto &r : rows) base = std::min(base, r.bottom);
        for (auto &r : rows) { r.bottom -= base; r.top -= base; }
        return rows;
    }
};

// The outer silhouette of a ship includes masts, funnels, hatches and
// deckhouses. Use its median to separate the hull from these upper levels.
// Each continuous run above a level forms a separate, narrower solid.
inline std::vector<std::vector<Section>> decks(const Hull &h, const std::vector<Section> &outline) {
    std::vector<float> heights;
    for (const auto &r : outline) heights.push_back(r.top);
    std::sort(heights.begin(),heights.end());
    const float cabin = heights[heights.size()/2], deck = cabin*.60f;
    const size_t n = outline.size();
    std::vector<std::vector<Section>> layers(1);
    auto &bottom = layers.front();
    for (size_t i=0; i<n; ++i) {
        // Average the beam only, so stepped pixel edges make a fair bow
        // without undulating the deck or the waterline.
        float radius = 0;
        for (int d=-2; d<=2; ++d)
            radius += outline[size_t(std::clamp(int(i)+d,0,int(n)-1))].radius*float(3-std::abs(d))/9;
        const float keel = std::min(deck*.74f,outline[i].bottom);
        bottom.push_back({outline[i].t,radius,keel,deck});
    }
    for (int floor : {1,2}) {
        const float threshold = floor==1 ? (deck+cabin)*.5f : cabin+std::max(1.5f*h.yScale,.12f*cabin);
        for (size_t i=0; i<n;) {
            if (outline[i].top<threshold) { ++i; continue; }
            size_t start=i;
            float high=cabin;
            while (i<n && outline[i].top>=threshold) {
                high = std::max(high,outline[i].top);
                ++i;
                // Bridge a short dip in an otherwise continuous cabin.
                // The same gap between funnels must remain open.
                if (floor==1) {
                    size_t next=i;
                    while (next<n && next-i<n/24 && outline[next].top<threshold) ++next;
                    if (next<n && outline[next].top>=threshold) i=next;
                }
            }
            if (i-start<2 || (floor==2 && float(i-start)<.018f*float(n))) continue;
            const float beam = floor==1 ? .79f*h.width :
                std::clamp((float(i-start))*h.length/float(n)*1.18f, .14f*h.width,.65f*h.width);
            const float base = floor==1 ? deck : cabin;
            const float roof = floor==1 ? cabin : high;
            auto &row = layers.emplace_back();
            for (size_t j=start; j<i; ++j) {
                const auto &r=layers.front()[j];
                const float edge = (j==start || j==i-1) ? .88f : 1.f;
                row.push_back({r.t,std::min(.5f*beam,r.radius*.88f)*edge,base*.975f,roof});
            }
        }
    }
    for (auto &row : layers) {
        size_t used=0;
        for (const auto r : row) {
            if (used>=2 && row[used-2].radius==r.radius && row[used-1].radius==r.radius &&
                row[used-2].bottom==r.bottom && row[used-1].bottom==r.bottom &&
                row[used-1].t!=.5f) --used;
            row[used++]=r;
        }
        row.resize(used);
    }
    return layers;
}

// S, W, N and E see the four corners head on. Cut a narrow vertical
// strip at the nearest point of each projection. Their pixels carry the
// wraparound livery across the joints between the side and end images.
struct Corners {
    std::array<int,4> height{};
    Region region;
    Corners(const Views &views, const Hull &h, const Upload &upload, unsigned mask) {
        if (!mask || h.kind==VehicleKind::Ship) return;
        const int rows = std::clamp(int(std::ceil(h.hPixels)),1,256);
        Sprite pixels(4,rows);
        bool any = false;
        int i=0;
        for (Direction dir : {S,W,N,E}) {
            const auto &src = views[dir];
            if ((mask&(1u<<dir)) && src.pixels.size()>1) {
                const float f = float(h.front.w)/float(h.front.w+h.right.w);
                const float t = i%2 ? 1-f : f;
                const auto span = column(src,t);
                const int size = std::min(span.last-span.first,rows);
                if (size>0) {
                    for (int y=0; y<size; ++y)
                        pixels.pixel(i,y) = src.at(int(t*float(src.w)),span.last-size+y);
                    height[size_t(i)] = size;
                    any = true;
                }
            }
            ++i;
        }
        if (any) region = upload(pixels);
    }
};

inline Mesh loft(const Hull &h, const Views &views, const Upload &upload,
                 const Reconstruction &spec, unsigned cornersMask) {
    const auto outline = h.profile();
    const bool ship = h.kind==VehicleKind::Ship;
    const Tex plus = texture(h.right,upload,ship);
    const Tex minus = &h.left == &h.right ? plus : texture(h.left,upload,ship);
    const Tex nose = texture(h.front,upload);
    const Tex tail = &h.rear == &h.front ? nose : texture(h.rear,upload);
    const Corners corners(views,h,upload,cornersMask);
    const float cut=spec.number("spriteRoofCut",-1,-1,1);
    const float frontCut = cut<0 ? roofCut(h.front, outline.back().top/h.yScale) : cut*h.front.h;
    const float backCut = cut<0 ? roofCut(h.rear, outline.front().top/h.yScale) : cut*h.rear.h;
    const auto roofSource=spec.get("spriteRoof");
    const float bevelWidth=spec.number("spriteBevel",.16f,0,.9f);
    const float keelScale=spec.number("spriteKeel",.86f,.05f,1);
    auto deckUV = [&](const Tex &s, Vec3 p, float t, bool forward) {
        return s.uv(s.w*(.5f+(forward?p.x:-p.x)/h.width),
                    s.h-(forward ? 1-t : t)*float(h.right.w)*.5f-p.y/h.yScale);
    };
    using Ring = std::array<Vec3,6>;
    auto ring = [&](const Section &r) {
        const float z = h.length*(r.t-.5f);
        const float x = r.radius, y = r.top, bevel = std::min(x*bevelWidth,(y-r.bottom)*.15f);
        const float keel = ship ? x*keelScale : x;
        return Ring{{{keel,r.bottom,z}, {x,y-bevel,z}, {x-bevel,y,z},
                     {-x+bevel,y,z}, {-x,y-bevel,z}, {-keel,r.bottom,z}}};
    };
    Mesh out;
    out.reserve(outline.size()*36+24);
    auto emit = [&](const std::vector<Section> &profile) {
        Ring a = ring(profile.front());
        for (size_t i=1; i < profile.size(); ++i) {
            const auto &prev = profile[i-1], &next = profile[i];
            const Ring b = ring(next);
            const bool forward = roofSource=="front" || (roofSource!="rear" &&
                                 (&h.front==&h.rear || prev.t+next.t >= 1));
            const Tex &roof = forward ? nose : tail;
            for (size_t j=0; j<6; ++j) {
                const size_t k = (j+1)%6;
                auto uv = [&](Vec3 p, float t) {
                    if (j==0 || j==4 || j==5) {
                        const Tex &s = j==4 ? minus : plus;
                        if (j!=5 && (i==1 || i+1==profile.size())) {
                            const size_t corner = j==0 ? (i==1 ? 1 : 0) : (i==1 ? 2 : 3);
                            const float rows = float(corners.height[corner]);
                            if (rows>0) return corners.region.uv(float(corner)+.5f,
                                std::clamp(rows-p.y/h.yScale,.5f,rows-.5f));
                        }
                        return s.uv((j==4 && &h.left!=&h.right ? t : 1-t)*s.w,
                                    j==5 ? s.h-.5f : s.h-p.y/h.yScale);
                    }
                    if (ship) return deckUV(roof,p,t,forward);
                    return roof.uv(roof.w*(.5f+(forward ? p.x : -p.x)/h.width),
                                   forward ? t*frontCut : (1-t)*backCut);
                };
                face(out, a[j],a[k],b[k],b[j], uv(a[j],prev.t),uv(a[k],prev.t),
                     uv(b[k],next.t),uv(b[j],next.t), j==5 ? .58f : 1.f);
            }
            a = b;
        }
        auto close = [&](const Section &r, const Tex &tex, float cut, int sign) {
            const Ring pts = ring(r);
            auto uv = [&](size_t i) {
                if (ship) return deckUV(tex,pts[i],r.t,sign>0);
                return tex.uv(tex.w*(.5f+float(sign)*pts[i].x/(2*r.radius)),
                              tex.h-(tex.h-cut)*(pts[i].y-r.bottom)/(r.top-r.bottom));
            };
            for (size_t j=1; j<=3; j+=2) {
                const size_t a = sign>0 ? j : j+2, b = sign>0 ? j+2 : j;
                face(out,pts[0],pts[a],pts[j+1],pts[b],uv(0),uv(a),uv(j+1),uv(b));
            }
        };
        close(profile.back(),nose,frontCut,1);
        close(profile.front(),tail,backCut,-1);
    };
    if (ship && spec.enabled("spriteDecks")) {
        for (const auto &row : decks(h,outline)) emit(row);
    } else emit(outline);
    return out;
}
// Aircraft: the widest pixels in a head-on view describe the wing plan,
// not the width of the fuselage. Separate the three silhouettes before
// projecting colours so that a bank reveals the thin wing and upright fin.
inline Mesh aircraft(const Sprite &right, const Sprite &left, const Sprite &front,
                     const Sprite &rear, float length, const Upload &upload) {
    const float width = float(front.w);
    std::vector<int> widths;
    int widest = 0, peak = 0;
    for (int v=0; v<front.h; ++v) {
        const int span = rowWidth(front,float(v));
        if (span>widest) { widest=span; peak=v; }
        if (float(span) >= .045f*width && float(span) <= .30f*width) widths.push_back(span);
    }
    if (widths.empty() || front.w<8 || front.h<8 || right.w<8) return {};
    std::sort(widths.begin(),widths.end());
    const float diameter = float(widths[widths.size()/2]);
    const float px = length/float(right.w), body = diameter*px;
    int start = 0;
    while (start < peak && float(rowWidth(front,float(start))) < diameter*.45f) ++start;
    const float run = float(front.h-start), offset = float(start);
    int split = peak;
    while (split>start && float(rowWidth(front,float(split))) > diameter*1.45f) --split;

    // The forward quarter of the side silhouette is clear of the wing.
    // Its median upper and lower edges give a robust centreline on both sides.
    auto section = [&](const Sprite &s, bool flip) {
        std::vector<int> top,bottom;
        for (int i=0; i<11; ++i) {
            const float x = .12f+.012f*float(i);
            auto col = column(s,flip ? 1-x : x);
            top.push_back(col.first); bottom.push_back(col.last);
        }
        std::sort(top.begin(),top.end());
        std::sort(bottom.begin(),bottom.end());
        return Span{top[5],bottom[5]};
    };
    const bool mirror = &left==&right;
    const Span a = section(right,false), b = mirror ? a : section(left,true);
    if (a.first==a.last || b.first==b.last) return {};
    const Tex top = texture(front,upload), aft = &front==&rear ? top : texture(rear,upload);
    const Tex plus = texture(right,upload), minus = mirror ? plus : texture(left,upload);
    Mesh out;
    struct Point { Vec3 p, uv; };
    auto patch = [&](Point p, Point q, Point r, Point s, float light = 1) {
        face(out,p.p,q.p,r.p,s.p,p.uv,q.uv,r.uv,s.uv,light);
    };
    auto bodyRing = [&](float t, bool flip) {
        const Tex &s = flip ? minus : plus;
        const Span ref = flip ? b : a;
        const float u = (flip && !mirror ? t : 1-t)*s.w;
        // Share the geometry between the two halves even when their
        // artwork has small differences in the cockpit or tail outline.
        const auto r = column(right,1-t), l = mirror ? r : column(left,t);
        const float y0 = std::max(0.f, float(a.last-r.last+b.last-l.last)*.5f*px);
        const float y1 = std::max(0.f, float(r.first-a.first+l.first-b.first)*.5f*px);
        // Insulate the cross-section from the projected wing and tail.
        float taper = std::clamp(1.f-(y0+y1)/body,.18f,1.f);
        if (t<.28f) taper = std::min(taper,.16f+3*t);
        if (t>.94f) taper = std::min(taper,.16f+14*(1-t));
        const float cy = .5f*body+std::clamp(.5f*(y0-y1),-.2f*body,.25f*body);
        std::array<Point,7> arc;
        for (size_t k=0; k<=6; ++k) {
            const float angle = (float(k)-3)*.523598776f;
            const float x = k==0 || k==6 ? 0 : .5f*body*std::cos(angle)*taper;
            const float y = cy+.5f*body*std::sin(angle)*taper;
            arc[k] = {{flip ? -x : x,y,(t-.5f)*length},
                      s.uv(u,float(ref.last)-(float(ref.last-ref.first))*y/body)};
        }
        return arc;
    };
    const int n = std::clamp(right.w/2,20,48);
    for (bool flip : {false,true}) {
        auto prev = bodyRing(0,flip);
        for (int i=1; i<=n; ++i) {
            auto next = bodyRing(float(i)/float(n),flip);
            for (size_t j=0; j<6; ++j) {
                Point p=prev[j], q=prev[j+1], r=next[j+1], s=next[j];
                // The dorsal strip, cockpit and underside use the front
                // and back projections in their own pixel coordinates.
                if (j==5 || j==0) {
                    for (auto *v : {&p,&q,&r,&s}) {
                        const float t = v->p.z/length+.5f;
                        v->uv = j==5 ? top.uv(width*.5f+v->p.x/px,offset+t*run)
                                     : aft.uv(aft.w*.5f-v->p.x/px,(&front==&rear?t:1-t)*aft.h);
                    }
                }
                if (flip) patch(q,p,s,r,j==0?.7f:1.f);
                else patch(p,q,r,s,j==0?.7f:1.f);
            }
            if (i==1 || i==n) {
                const auto &ring = i==1 ? prev : next;
                for (size_t j=1; j<6; ++j) {
                    if ((i==1)!=flip) patch(ring[0],ring[j+1],ring[j],ring[0]);
                    else patch(ring[0],ring[j],ring[j+1],ring[0]);
                }
            }
            prev = next;
        }
    }

    // Sample the leading and trailing edge at each point along the span.
    // The main wing and horizontal stabilizer are distinct bands, separated
    // where the head-on mask narrows back down to the fuselage.
    struct Band { float u, x, back, nose, tip; };
    auto along = [&](float v) { return ((v-offset)/run-.5f)*length; };
    for (bool tail : {false,true}) for (int sign : {-1,1}) {
        const int lo = tail ? start : split+1, hi = tail ? split : front.h;
        auto altitude = [&](float x) { return body*(tail?.78f:.38f)+.045f*x*px; };
        std::vector<Band> wing;
        for (int x=int(.5f*diameter)+1; x<=front.w/2; ++x) {
            const int u = std::clamp(int(width*.5f+float(sign)*(float(x)-.5f)),0,front.w-1);
            int back=lo, tip=hi;
            while (back<tip && !visible(front.at(u,back))) ++back;
            while (back<tip && !visible(front.at(u,tip-1))) --tip;
            if (back==tip) continue;
            int nose=back;
            while (nose<tip && visible(front.at(u,nose))) ++nose;
            wing.push_back({float(u)+.5f,float(x),float(back),float(nose),float(tip)});
        }
        if (wing.empty()) continue;

        // A second band, or a narrow protrusion from the leading edge,
        // usually belongs to an engine. Tracing the entire band into the
        // wing would turn its supporting pylon into a long spike.
        const size_t count = wing.size(), span = std::max(size_t(2),size_t(.55f*diameter));
        auto engine = [&](size_t i) {
            auto w = wing[i];
            const float rim = std::max(wing[i>span ? i-span : 0].tip,
                                       wing[std::min(count-1,i+span)].tip);
            return w.tip-w.nose>=std::max(2.f,.23f*diameter) ||
                   (w.tip>rim+.35f*diameter && w.tip>rim+1);
        };
        if (!tail) for (size_t i=0; i<count;) {
            if (!engine(i)) { ++i; continue; }
            size_t begin=i;
            while (i<count && engine(i)) ++i;
            if (i-begin<2 || float(i-begin)>diameter || begin==0 || i==count) continue;
            const float inner = wing[begin-1].nose, outer = wing[i].nose;
            float bottom=0;
            for (size_t j=begin; j<i; ++j) {
                const float line = inner+(outer-inner)*float(j-begin+1)/float(i-begin+1);
                wing[j].nose = std::clamp(line,wing[j].back+1,wing[j].nose);
                bottom=std::max(bottom,wing[j].tip);
            }
            const float r = std::min({.33f*body,float(i-begin)*px*.5f,.12f*length});
            const float u = (wing[begin].u+wing[i-1].u)*.5f;
            const float x = (wing[begin].x+wing[i-1].x)*.5f;
            const float y = std::max(r,altitude(x)-r*.82f);
            const float z = std::clamp(along(.5f*(inner+outer)),r-.5f*length,.5f*length-1.5f*r);
            auto ring = [&](float scale, float dist) {
                std::array<Point,8> arc;
                for (size_t j=0; j<8; ++j) {
                    const float c=std::cos(float(j)*.785398163f), s=std::sin(float(j)*.785398163f);
                    arc[j] = {{float(sign)*x*px+r*scale*c,y+r*scale*s,z+r*dist},
                              top.uv(u+c*r/px,bottom+(dist-2.5f-s)*r/px)};
                }
                return arc;
            };
            auto back=ring(.64f,-1), nose=ring(1,1.5f);
            for (size_t j=0; j<8; ++j) {
                const size_t k=(j+1)%8;
                patch(back[j],back[k],nose[k],nose[j]);
                if (j>0 && j<7) {
                    patch(back[0],back[k],back[j],back[0],.75f);
                    patch(nose[0],nose[j],nose[k],nose[0]);
                }
            }
        }
        using Chord = std::array<Point,4>;
        auto cap = [&](const Chord &c, int dir) {
            if (dir>0) patch(c[0],c[1],c[2],c[3]);
            else patch(c[3],c[2],c[1],c[0]);
        };
        Chord prev;
        const size_t steps = std::min(size_t(64),count);
        for (size_t i=0; i<=steps; ++i) {
            const auto &w=wing[i ? (i*count-1)/steps : 0];
            const float x = i ? w.x : .035f*diameter;
            const float y = i ? altitude(x) : bodyRing((w.nose+w.back-2*offset)/run*.5f,false)[3].p.y;
            const float thick = body*(.06f-.043f*float(i)/float(steps));
            auto p = [&](float v, float dy) -> Point {
                return {{float(sign)*x*px,y+dy,along(v)},top.uv(w.u,v)};
            };
            Chord next = {p(w.back,thick),p(w.nose,thick),p(w.nose,-thick),p(w.back,-thick)};
            if (!i) cap(next,-sign);
            else for (size_t j=0; j<4; ++j) {
                const size_t k = (j+1)%4;
                if (sign>0) patch(prev[j],prev[k],next[k],next[j],j==2?.7f:1.f);
                else patch(prev[k],prev[j],next[j],next[k],j==2?.7f:1.f);
            }
            prev=next;
        }
        cap(prev,sign);
    }
    // Vertical stabilizer, reconstructed independently from the side.
    const int finSteps = std::max(3,n/3);
    std::array<Point,4> prev;
    for (int i=0; i<=finSteps; ++i) {
        const float t = .25f*float(i)/float(finSteps);
        const auto col = column(right,1-t);
        const float y = std::clamp((float(a.first-col.first))*px,0.f,2*body)+body*.89f;
        const float base = bodyRing(t,false)[3].p.y;
        auto p = [&](int sign, float height) -> Point {
            const Tex &tex = sign>0 ? plus : minus;
            const auto &ref = sign>0 ? a : b;
            return {{float(sign)*.045f*body,height,(t-.5f)*length},
                    tex.uv(tex.w*(sign>0 || mirror ? 1-t : t),float(ref.first)+(body*.89f-height)/px)};
        };
        std::array<Point,4> next = {p(1,base),p(1,y),p(-1,y),p(-1,base)};
        if (i) for (size_t j=0; j<4; ++j) {
            const size_t k = (j+1)%4;
            // The two thin edge strips use a single side's atlas layer.
            auto q = prev[k], r = next[k];
            if (j==1 || j==3) { q.uv=prev[j].uv; r.uv=next[j].uv; }
            patch(prev[j],q,r,next[j]);
        }
        if (i==0 || i==finSteps) {
            auto cap = next;
            cap[2].uv=cap[1].uv;
            cap[3].uv=cap[0].uv;
            if (i==0) patch(cap[3],cap[2],cap[1],cap[0]);
            else patch(cap[0],cap[1],cap[2],cap[3]);
        }
        prev=next;
    }
    return out;
}
} // namespace vehicle

inline Mesh vehicleMesh(const std::array<Sprite,8> &views, VehicleKind kind,
                        float length, int raster, const Upload &upload, std::string_view name={}) {
    using namespace vehicle;
    const auto spec=settings(kind,name);
    const auto mask=spec.views(255);
    std::array<const Sprite*,8> pic{};
    const Sprite *first = nullptr;
    bool unique = true;
    for (size_t i=0; i<8; ++i) if ((mask&(1u<<i)) && present(views[i])) {
        if (!first) first = &views[i];
        else if (first->w!=views[i].w || first->h!=views[i].h || first->pixels!=views[i].pixels)
            unique = false;
        pic[i] = &views[i];
    }
    if (!first) return {};
    // A lone NE frame points to the right on screen. Put its nose on
    // the left before using the same painting on both sides.
    Sprite mirrored;
    if (!pic[SW] && pic[NE]) {
        mirrored = *pic[NE];
        for (int y=0; y<mirrored.h; ++y) {
            auto row = &mirrored.pixel(0,y);
            std::reverse(row,row+mirrored.w);
        }
        pic[SW]=pic[NE]=&mirrored;
    }
    for (size_t i=0; i<4; ++i) {
        if (!pic[i]) pic[i] = pic[i+4];
        if (!pic[i+4] || (pic[i]->w==pic[i+4]->w && pic[i]->pixels==pic[i+4]->pixels))
            pic[i+4] = pic[i];
    }
    const float sourceLength = float(pic[SW] ? pic[SW]->w : std::max(first->w,first->h));
    const float pixel = 1.f / float(std::max(1,raster));
    const bool ship = kind==VehicleKind::Ship, plane = kind==VehicleKind::Air;
    const bool rail = kind==VehicleKind::Rail, car = kind==VehicleKind::Car;
    // Air and water sprites often extend far beyond one cell. Preserve
    // their relative proportions within the scale of the runways and piers.
    if (!(length>0)) {
        const float factor=spec.number("spriteLengthFactor",car?.7f:plane?.75f:1.1f,.01f,16);
        const float extra=spec.number("spriteLengthExtra",plane?.35f:0,-8,8);
        const float lo=spec.number("spriteMinLength",car?.125f:plane?.36f:.26f,.01f,16);
        const float hi=spec.number("spriteMaxLength",car?.26f:plane?1.12f:1.3f,lo,16);
        length=std::clamp(sourceLength*pixel*factor+extra,lo,hi);
    }
    const float guess=spec.number("spriteGuessWidth",rail?.106f:car?.073f:.092f,.01f,4);
    Sprite flat, across;
    if (unique && pic[SW] && pic[SE]) {
        const auto a = column(*first,.25f), b = column(*first,.75f);
        if (float(std::abs((a.first+a.last)-(b.first+b.last))) < float(first->w)*.20f) {
            if (first->h>first->w) pic[SW]=nullptr;
            else pic[SE]=nullptr;
        } else pic[SW] = pic[SE] = nullptr;
    }
    if (!pic[SW] || !pic[SE]) {
        if ((!unique && (pic[S] || pic[W])) || (!pic[SW] && !pic[SE])) {
            splitDiagonal(pic[S] ? *pic[S] : pic[W] ? *pic[W] : *first,length,guess,flat,across);
        } else if (pic[SW]) {
            across = otherAxis(*pic[SW], std::clamp(int(guess/pixel),1,2*pic[SW]->h));
        } else {
            flat = otherAxis(*pic[SE], std::max(1,2*(pic[SE]->h-pic[SE]->w)));
        }
        if (!pic[SW]) pic[SW] = pic[NE] = &flat;
        if (!pic[SE]) pic[SE] = pic[NW] = &across;
    }
    const Sprite &side = *pic[SW], &end = *pic[SE];
    const float endWidth = float(std::min(end.w,pic[NW]->w));
    if (plane && spec.enabled("spriteWings") &&
        endWidth>spec.number("spriteWingRatio",.55f,0,8)*float(side.w)) {
        auto mesh = aircraft(side,*pic[NE],end,*pic[NW],length,upload);
        if (!mesh.empty()) {
            spec.scale(mesh);
            return mesh;
        }
    }
    const bool wide=ship || plane;
    const float lo=spec.number("spriteMinWidth",wide?.09f:car?.055f:rail?.085f:.061f,.01f,4);
    const float hi=spec.number("spriteMaxWidth",wide?.42f:car?.101f:rail?.132f:.125f,lo,4);
    const float factor=spec.number("spriteWidthFactor",car?.8f:rail?1.1f:1,.01f,16);
    const float measured=wide ? length*endWidth/float(side.w) : endWidth*pixel;
    const float width = unique ? guess : std::clamp(measured*factor,lo,hi);
    const float depth = endWidth*spec.number("spriteDepthRatio",ship?.27f:.5f,0,2);
    const float pixels = std::max(1.f,.5f*float(side.h+pic[NE]->h)-depth);
    const float low=spec.number("spriteMinHeight",unique && rail?.12f:width*.27f,.001f,8);
    const float high=spec.number("spriteMaxHeight",wide?.8f:.181f,low,8);
    const float height=std::clamp(width*pixels/endWidth*spec.number("spriteHeightFactor",1.08f,.01f,16),low,high);
    const Hull hull{side,*pic[NE],end,*pic[NW],kind,length,width,pixels,height/pixels,
                    spec.number("spriteMinBeam",.76f,.05f,1),spec.number("spriteEndScale",.86f,.05f,1)};
    const unsigned cornersMask=unique || !spec.enabled("spriteCorners") ? 0 : mask;
    auto mesh=loft(hull,views,upload,spec,cornersMask);
    spec.scale(mesh);
    return mesh;
}
} // namespace s3d::pak
