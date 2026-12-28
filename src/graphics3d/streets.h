#pragma once
#include "display_rules.h"
#include "mesh.h"
#include <locale>
#include "traffic.h"
#include <string_view>

namespace s3d {
constexpr float roadSurface = .025f;
constexpr float railSurface = .042f;
constexpr float contactWire = railSurface + .180f;

// Distances and placement frequencies shared by all connections. Resolve
// them once when the pack changes, including an F4 hot reload.
struct PathPlacement {
    float detail2, close2, lamp2, cornerLamp2, furniture2, plant2, board2;
    float decorationLift, plantX, plantY, plantWidth, cornerY;
    unsigned cornerTone;
    int arrowEvery, furnitureEvery, bridgeSpeed;
};
inline const PathPlacement &pathPlacement() {
    static PathPlacement style{};
    static uint64_t revision=0;
    if (revision && revision==rulesRevision()) return style;
    const auto &way=rules("profile","way");
    auto distance2=[&](const char *key,float fallback) {
        const float d=std::clamp(way.num(key,fallback),0.f,4096.f);
        return d*d;
    };
    style.detail2=distance2("detailRange",9);
    style.close2=distance2("closeRange",3);
    style.lamp2=distance2("lampRange",50);
    style.cornerLamp2=distance2("cornerLampRange",40);
    style.furniture2=distance2("furnitureRange",14);
    style.plant2=distance2("plantRange",36);
    style.board2=distance2("boardRange",50);
    style.decorationLift=std::clamp(way.num("decorationLift",.04f),-1.f,1.f);
    const auto &road=rules("profile","road");
    style.plantX=std::clamp(road.num("plantX",.447f),0.f,.5f);
    style.plantY=std::clamp(road.num("plantY",.033f),-.5f,1.f);
    style.plantWidth=std::clamp(road.num("plantWidth",.75f),.01f,4.f);
    style.cornerY=std::clamp(road.num("cornerY",.034f),0.f,.2f);
    style.cornerTone=road.color("cornerTone",0xaaa69a);
    style.arrowEvery=std::clamp(road.integer("arrowEvery",6),0,1024);
    style.furnitureEvery=std::clamp(road.integer("furnitureEvery",3),0,1024);
    style.bridgeSpeed=road.integer("bridgeSpeed",80);
    revision=rulesRevision();
    return style;
}

enum class RoadDesign { Standard, Garden, Brick, ConcreteSlab, Express, Local, Coast, Imported };
enum class RoadLine { Auto, Edges, Dashed, Amber, Four };
enum class JunctionPaint { Auto, Guide, Zebra, Fork, Plain, EastWest, NorthSouth, Colour };
struct RoadStyle {
    Surface pavement;
    unsigned tone;
    bool sidewalk, stripe, highway;
    RoadDesign design = RoadDesign::Standard;
    RoadLine line = RoadLine::Auto;
    JunctionPaint junction = JunctionPaint::Auto;
    std::string_view verge{}, shape{}, sidewalkShape{}, shoulderShape{}, barrier{}, apron{}, joint{};
    unsigned paint=0xedece0, shoulder=0xd5d1bf, amber=0xee912a;
    float lineWidth=.0065f, laneSpacing=.089f;
    int dashCount=0;
    int plantPeriod=5, plantCount=2;
    float plantScale=.53f;
    bool terminalEdges=false;
};

// A default street adapts to local sidewalks and speed. A supplied design
// can instead select a particular surface, guide paint and cross section.
inline RoadStyle readRoadStyle(const DisplayRule &r, int speed, bool sidewalks) {
    const auto &base=rules("profile","road");
    const auto type=r.get("road");
    const bool urban=r.get("sidewalks").empty()?sidewalks:r.has("sidewalks");
    const bool highway=type.empty() && r.get("highway").empty() ?
        !urban && speed>=base.integer("highwaySpeed",100) : r.has("highway");
    unsigned tone=urban?base.color("urbanTone",0x505051):
                  highway?base.color("highwayTone",0x373b3e):base.color("ruralTone",0x424448);
    const auto mat=r.get("pavement");
    const auto surface=mat=="concrete"?Concrete:mat=="dirt-road"?DirtRoad:
                       mat=="gravel-road"?GravelRoad:mat=="pavers"?Pavers:Asphalt;
    RoadStyle style{surface,r.color("roadTone",tone),urban,r.get("stripe").empty()||r.has("stripe"),highway};
    using D=RoadDesign;
    style.design=type=="garden"?D::Garden:type=="brick"?D::Brick:type=="slab"?D::ConcreteSlab:
                 type=="express"?D::Express:type=="local"?D::Local:type=="coast"?D::Coast:
                 type=="imported"?D::Imported:D::Standard;
    const auto line=r.get("line");
    using L=RoadLine;
    style.line=line=="edges"?L::Edges:line=="dashed"?L::Dashed:line=="amber"?L::Amber:
               line=="four"?L::Four:L::Auto;
    const auto junction=r.get("junction");
    using J=JunctionPaint;
    style.junction=junction=="guide"?J::Guide:junction=="zebra"?J::Zebra:junction=="fork"?J::Fork:
                   junction=="plain"?J::Plain:junction=="northSouth"?J::NorthSouth:
                   junction=="eastWest"?J::EastWest:junction=="colour"?J::Colour:J::Auto;
    style.verge=r.get("verge");
    style.shape=r.get("roadShape");
    style.sidewalkShape=r.get("sidewalkShape",base.get("sidewalkShape"));
    style.shoulderShape=r.get("shoulderShape",base.get("shoulderShape"));
    style.barrier=r.get("barrier",base.get("barrier"));
    style.apron=r.get("apronShape");
    style.joint=r.get("jointShape");
    style.paint=r.color("lineTone",style.paint);
    style.shoulder=r.color("edgeTone",style.shoulder);
    style.amber=r.color("amberTone",style.amber);
    style.dashCount=std::clamp(r.integer("dashCount"),0,64);
    style.lineWidth=std::clamp(r.num("lineWidth",style.lineWidth),.0001f,.1f);
    style.laneSpacing=std::clamp(r.num("laneSpacing",style.laneSpacing),.001f,.2f);
    style.plantPeriod=std::clamp(r.integer("plantPeriod",base.integer("plantPeriod",5)),1,1024);
    style.plantCount=std::clamp(r.integer("plantCount",base.integer("plantCount",2)),0,style.plantPeriod);
    style.plantScale=std::clamp(r.num("plantScale",base.num("plantScale",.53f)),.01f,3.f);
    style.terminalEdges=base.has("terminalEdges");
    return style;
}
inline RoadStyle roadStyle(std::string_view name, int speed, bool sidewalks) {
    return readRoadStyle(rules("way",name),speed,sidewalks);
}
inline RoadStyle expressRoadStyle() {
    return readRoadStyle(rules("profile","express"),120,false);
}

// One strip spans a half tile. Using both cross-sections keeps the gauge
// constant through mitres and gives rails, ties and road edges the same grade.
struct WaySpan {
    Vec3 a, b, side, endSide;
    Vec3 at(float t, float offset, float lift) const {
        return (a + side * offset) * (1 - t) + (b + endSide * offset) * t + Vec3{0, lift, 0};
    }
    void band(Mesh &m, float lo, float hi, float h0, float h1, unsigned tone, Surface kind,
              float start = 0, float end = 1) const {
        const size_t first = m.size();
        quad(m, at(start, hi, h1), at(end, hi, h1), at(end, lo, h0), at(start, lo, h0), color(tone),
             material(kind));
        if (kind == Asphalt || kind == GravelRoad || kind == Pavers || kind == DirtRoad) {
            // Elevation is already stored in world position. Keep lateral
            // distance in tex.y for shader tyre wear on both sloping lanes.
            const float offsets[] = {hi, hi, lo, hi, lo, lo};
            for (int i = 0; i < 6; i++)
                m[first + i].tex.y = offsets[i];
        }
    }
    void flat(Mesh &m, float center, float width, float h, unsigned tone, Surface kind,
              float start = 0, float end = 1) const {
        band(m, center - width * .5f, center + width * .5f, h, h, tone, kind, start, end);
    }
};

// A curved strip can meet a grade break diagonally. Split at the same
// world-space line for the asphalt, paint, pavement, deck and railings.
// Lifting only the corners would stretch the road over its markings.
inline void gradeRoad(Mesh &mesh,size_t first,Vec3 border,Vec3 axis,float offset,float rise) {
    const Mesh flat(mesh.begin()+Mesh::difference_type(first),mesh.end());
    mesh.resize(first);
    auto depth=[&](const Vertex &v){return dot(v.p-border,axis);};
    auto emit=[&](Vertex v,bool slope) {
        v.p.y+=offset;
        if (slope) {
            v.p.y+=rise*depth(v);
            v.n=normalize(v.n-axis*(v.n.y*rise));
        }
        mesh.push_back(v);
    };
    for (size_t i=0;i<flat.size();i+=3) {
        const auto v=flat.data()+i;
        const float d[]={depth(v[0]),depth(v[1]),depth(v[2])};
        const bool pos=d[0]>0 || d[1]>0 || d[2]>0;
        const bool neg=d[0]<0 || d[1]<0 || d[2]<0;
        if (!pos || !neg) {
            for (int j=0;j<3;j++) emit(v[j],pos);
            continue;
        }
        for (bool slope:{false,true}) {
            Vertex part[4];
            int count=0;
            for (int j=0;j<3;++j) {
                const int k=(j+1)%3;
                if (slope ? d[j]>=0 : d[j]<=0) part[count++]=v[j];
                if (d[j]*d[k]>=0) continue;
                // Always interpolate from the lower half of the axis so
                // adjacent triangles with opposite windings agree exactly.
                const int a=d[j]<0 ? j:k, b=d[j]<0 ? k:j;
                const float t=d[a]/(d[a]-d[b]);
                auto cut=v[a];
                cut.p=cut.p+(v[b].p-cut.p)*t;
                cut.p=cut.p-axis*depth(cut);
                cut.tex=cut.tex+(v[b].tex-cut.tex)*t;
                cut.c=cut.c+(v[b].c-cut.c)*t;
                cut.n=normalize(cut.n+(v[b].n-cut.n)*t);
                part[count++]=cut;
            }
            for (int j=2;j<count;++j) {
                emit(part[0],slope);
                emit(part[j-1],slope);
                emit(part[j],slope);
            }
        }
    }
}

// A cross section consists of independent coloured edges in transverse
// offset/height coordinates. Sweep each edge along the exact route sampled
// by the vehicle and its deck. Shared declarations are parsed once per
// reload. A malformed section falls back as a whole, never half a bridge.
struct PathSection {
    struct Strip {
        float a, y, b, z;
        unsigned tone;
        Surface surface;
        bool mirror, translucent, tinted;
        float from=0, to=1;
    };
    std::vector<Strip> strips;
    bool parse(std::string_view text) {
        if (text.empty() || text.size()>8192) return false;
        while (!text.empty()) {
            const auto end=text.find(';');
            auto part=std::string(text.substr(0,end));
            std::replace(part.begin(),part.end(),',',' ');
            std::istringstream in(part);
            in.imbue(std::locale::classic());
            Strip v{};
            std::string mat, colour, side;
            if (!(in>>v.a>>v.y>>v.b>>v.z>>mat>>colour) || strips.size()>=96 ||
                !std::isfinite(v.a+v.b+v.y+v.z) ||
                std::max({std::abs(v.a),std::abs(v.b),std::abs(v.y),std::abs(v.z)})>2 ||
                (v.a==v.b && v.y==v.z)) return false;
            v.translucent=mat=="screen";
            v.surface=v.translucent?Glass:surfaceKind(mat);
            if (v.surface==Plain && mat!="plain") return false;
            v.tinted=colour.front()=='@';
            if (v.tinted) colour.erase(0,1);
            if (colour.size()!=6) return false;
            const auto last=colour.data()+colour.size();
            const auto result=std::from_chars(colour.data(),last,v.tone,16);
            if (result.ptr!=last || result.ec!=std::errc()) return false;
            int repeat=1;
            float pitch=0;
            if (in>>side) {
                if (side!="mirror" && side!="once") return false;
                v.mirror=side=="mirror";
                if ((in>>std::ws) && in.peek()!=EOF) {
                    if (!(in>>v.from>>v.to) || !(0<=v.from && v.from<v.to && v.to<=1)) return false;
                    if ((in>>std::ws) && in.peek()!=EOF) {
                        if (!(in>>repeat>>pitch) || repeat<1 || repeat>96 || !std::isfinite(pitch) || pitch<=0 ||
                            v.to+(repeat-1)*pitch>1 || in>>side) return false;
                    }
                }
            }
            if (strips.size()+repeat>96) return false;
            for(int i=0;i<repeat;i++) {
                strips.push_back(v);
                strips.back().from+=i*pitch;
                strips.back().to+=i*pitch;
            }
            if (end==text.npos) break;
            text.remove_prefix(end+1);
        }
        return true;
    }
    void emit(Mesh &mesh,const WaySpan &span,float start,float end,float offset,float height,
              unsigned tint=0) const {
        for (const auto &v:strips) {
            const float a=v.from==0 ? start : start+(end-start)*v.from;
            const float b=v.to==1 ? end : start+(end-start)*v.to;
            const auto first=mesh.size();
            const auto tone=v.tinted && tint?tint:v.tone;
            span.band(mesh,offset+v.a,offset+v.b,height+v.y,height+v.z,tone,v.surface,a,b);
            if (v.mirror) span.band(mesh,offset-v.b,offset-v.a,height+v.z,height+v.y,tone,v.surface,a,b);
            // The same dither convention as the glass panels in models.
            if (v.translucent)
                for (auto i=first;i<mesh.size();++i) mesh[i].mat.x=-1.f-mesh[i].mat.x;
        }
    }
};

inline const PathSection *pathSection(std::string_view name,std::string_view group="strips") {
    if (name.empty()) return nullptr;
    const auto text=rules("section",name).get(group);
    if (text.empty()) return nullptr;
    static uint64_t revision=0;
    static std::map<std::string,PathSection,std::less<>> cache;
    if (revision!=rulesRevision()) {
        cache.clear();
        revision=rulesRevision();
    }
    auto it=cache.find(text);
    if (it==cache.end()) {
        it=cache.try_emplace(std::string(text)).first;
        if (!it->second.parse(text)) {
            it->second.strips.clear();
            std::fprintf(stderr,"pak3d: invalid section %.*s, %.*s\n",int(name.size()),name.data(),
                         int(group.size()),group.data());
        }
    }
    return it->second.strips.empty()?nullptr:&it->second;
}
inline bool sweepSection(Mesh &mesh,const WaySpan &span,std::string_view name,
                         std::string_view group="strips", float start=0, float end=1,
                         float offset=0,float height=0,unsigned tint=0) {
    auto section=pathSection(name,group);
    if (!section) return false;
    section->emit(mesh,span,start,end,offset,height,tint);
    return true;
}

// Paint on a single straight or curved strip. The parameter interval is
// measured on the whole tile, so a change of LOD never shifts a broken line.
inline void roadLine(Mesh &m,const WaySpan &path,const RoadStyle &style,bool oneWay,
                     float start,float end) {
    if (!style.stripe || style.line==RoadLine::Edges) return;
    if (style.line==RoadLine::Amber) {
        path.flat(m,0,.008f,.026f,style.amber,Paint);
        return;
    }
    if (style.line==RoadLine::Auto && !oneWay && style.highway) {
        for(float side:{-1.f,1.f}) path.flat(m,side*.006f,.004f,.026f,0xe5b259,Paint);
        return;
    }
    const int count=style.dashCount ? style.dashCount : style.highway ? 2 : 4;
    const int extra=style.line==RoadLine::Four ? 1 : 0;
    for(int i=0;i<count;i++) {
        const float a=std::max(start,(i+.22f)/count);
        const float b=std::min(end,(i+.78f)/count);
        if (b>a) for(int lane=-extra;lane<=extra;lane++)
            path.flat(m,style.laneSpacing*lane,style.lineWidth,.026f,style.paint,Paint,
                      (a-start)/(end-start),(b-start)/(end-start));
    }
}

inline Vec3 roadAxis(int k) {
    const Vec3 axes[]={{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}};
    return axes[k&3];
}
inline void roadStroke(Mesh &m,Vec3 a,Vec3 b,float width,unsigned rgb,float y=.0262f) {
    const Vec3 side=normalize(cross(b-a,{0,1,0}));
    WaySpan{a,b,side,side}.flat(m,0,width,y,rgb,Paint);
}

// The chevrons widen toward the nose of the splitter. Mirroring the base
// vectors handles either side and a merge uses the same markings in reverse.
inline void roadGore(Mesh &m,Vec3 tip,Vec3 end,Vec3 side,float width,bool detail,float y) {
    constexpr unsigned white=0xf2efe1;
    for(float s:{-1.f,1.f}) roadStroke(m,tip,end+side*(s*width),.006f,white,y);
    const int n=detail ? 6 : 3;
    for(int i=1;i<=n;i++) {
        float t=float(i)/(n+1);
        const auto mid=tip+(end-tip)*t;
        for(float s:{-1.f,1.f})
            roadStroke(m,mid+(tip-end)*(.08f*t),mid+side*(s*t*width),.008f,white,y+.00025f);
    }
}

inline void roadJunction(Mesh &m,Vec3 p,const RoadStyle &style,int bits,int exits,
                         bool detail,bool oneWay) {
    using J=JunctionPaint;
    if (!style.stripe || !(bits&5) || !(bits&10)) return;
    constexpr unsigned white=0xeceadd;
    const auto kind=style.junction;
    const bool fork=style.highway && kind!=J::Plain;
    if (kind==J::Zebra || (kind==J::Auto && style.sidewalk)) return;
    // Radius chosen so the paint stays inside the paved corner. Connect to
    // the edge lines on each open arm, including T and offset intersections.
    for(int k=0;k<4;k++) {
        if (!(bits&(1<<k)) || !(bits&(1<<((k+1)&3)))) continue;
        const Vec3 a=roadAxis(k), b=roadAxis(k+1);
        const Vec3 center=p+(a+b)*.254f;
        const int n=detail?6:3;
        Vec3 last=center-b*.08f;
        for(int i=1;i<=n;i++) {
            const float theta=1.57079633f*i/n;
            const Vec3 next=center-(a*std::sin(theta)+b*std::cos(theta))*.08f;
            roadStroke(m,last,next,.005f,white);
            last=next;
        }
    }
    if (bits==15 && kind==J::Guide) {
        for(int k:{0,1}) roadStroke(m,p-roadAxis(k)*.04f,p+roadAxis(k)*.04f,.009f,white,.0263f+k*.0002f);
    }
    const bool ns=(bits&5)==5;
    if (bits!=15 && (ns || (bits&10)==10)) {
        // A through road keeps its outside edge alongside the closed arm.
        const int branch=ns ? (bits&2?1:3) : (bits&1?0:2);
        const Vec3 normal=roadAxis(branch);
        Vec3 dir=roadAxis(branch+1);
        if (oneWay && !(exits & (1<<((branch+1)&3)))) dir=dir*-1;
        const auto right=cross(dir,{0,1,0});
        WaySpan run{p-dir*.254f,p+dir*.254f,right,right};
        const float hand=dot(right,normal);
        run.flat(m,-.174f*hand,.005f,.026f,white,Paint);
        if (fork) {
            // Dotted edge line across an entry or exit, with a tapered gore
            // at the downstream corner of a split or upstream of a merge.
            const float sign=(exits&(1<<branch)) ? 1.f:-1.f;
            for (int i=0;i<5;i++) run.flat(m,.174f*hand,.011f,.026f,white,Paint,.17f+i*.14f,.23f+i*.14f);
            if (style.line!=RoadLine::Edges) {
                run.flat(m,0,.006f,.026f,white,Paint,.29f,.71f);
                // The branch guide bends between the two lane dividers.
                // At a merge the ramp approaches the opposite end of the
                // through carriageway, so mirror the tangent, not the paint.
                const RoadBend bend{true,0};
                for(int i=0;i<6;i++) {
                    const float t=.157f+i*.124f;
                    const auto a=bend.sample(p,dir*sign,normal,t);
                    const auto b=bend.sample(p,dir*sign,normal,t+.066f);
                    roadStroke(m,a.position,b.position,.006f,white,.02635f);
                }
            }
            roadGore(m,p+normal*.143f-dir*(sign*.123f),
                     p+normal*.143f+dir*(sign*.19f),normal,.028f,detail,.0265f);
            if (kind==J::Colour) {
                run.flat(m,0,.275f,.02535f,0xcd7222,Paint);
                const auto across=cross(normal,{0,1,0});
                WaySpan spur{p,p+normal*.43f,across,across};
                spur.flat(m,0,.25f,.0256f,0x166cbe,Paint);
            }
        }
    }
}


// Legacy generated markings for packs without a native decal.
inline bool roadOverlay(Mesh &m,Vec3 center,int bits,std::string_view name,bool detail) {
    const auto &r=rules("way",name);
    const auto kind=r.get("marking");
    const bool city=kind=="urban", line=kind=="line", split=kind=="split";
    if (!(city||line||split||kind=="apron") || !bits) return false;
    const unsigned white=r.color("markingWhite",0xecece2), orange=r.color("markingOrange",0xf19124);
    constexpr float lift=.0276f;
    const bool both=r.has("markingDouble"), four=r.has("markingFour");
    const bool right=r.has("markingRight"), merge=r.has("markingMerge");
    const unsigned tone=r.color("markingTone",0x26292e);
    const bool ns=(bits&5)==5 || ((bits&5) && (bits&10)!=10);
    auto paint=[&](const WaySpan &path,bool dashed) {
        if (line) {
            path.flat(m,0,.008f,lift,both ? white : orange,Paint);
            if (both) for(float s:{-1.f,1.f}) path.flat(m,s*.017f,.006f,lift,orange,Paint);
            return;
        }
        if (!dashed) return;
        if (city || four) {
            for(float s:{-1.f,1.f}) path.flat(m,s*(city?.065f:.10f),.006f,lift,white,Paint);
            if (city) return;
        }
        path.flat(m,0,.007f,lift,white,Paint);
    };
    if (bits==3 || bits==6 || bits==9 || bits==12) {
        RoadBend bend{true,0};
        const Vec3 in=roadAxis((bits&1)?2:0),out=roadAxis((bits&2)?1:3);
        auto prev=bend.sample(center,in,out,0);
        const int n=detail?16:8;
        for(int i=0;i<n;i++) {
            const auto next=bend.sample(center,in,out,float(i+1)/n);
            WaySpan path{prev.position,next.position,cross(prev.forward,{0,1,0}),
                         cross(next.forward,{0,1,0})};
            if(!line) path.flat(m,0,.46f,.024f,tone,Asphalt);
            paint(path,i%(n/4)<n/8);
            if(!line) for(float s:{-1.f,1.f}) path.flat(m,s*.185f,.006f,lift,white,Paint);
            prev=next;
        }
        return true;
    }
    Vec3 dir=roadAxis(ns?2:1);
    if(merge) dir=dir*-1.f;
    const Vec3 side=cross(dir,{0,1,0});
    const WaySpan path{center-dir*.5f,center+dir*.5f,side,side};
    if (!line) path.flat(m,0,split ? 1.f : .58f,.024f,tone,Asphalt);
    if (line) paint(path,true);
    else {
        for(int j=0;j<4;j++) {
            const float t=j*.25f;
            paint({path.at(t+.044f,0,0),path.at(t+.171f,0,0),side,side},true);
        }
        if (city) {
            const bool back=r.is("markingSide","back"),front=r.is("markingSide","front");
            if (back||front) {
                const float edge=(front==ns?-1.f:1.f)*.193f;
                path.flat(m,edge,.006f,lift,white,Paint);
            }
        } else if (split) {
            float hand=right?1.f:-1.f;
            if ((bits&5) && (bits&10)) {
                const int spur=ns ? (bits&2 ? 1:3) : (bits&1 ? 0:2);
                hand=dot(side,roadAxis(spur));
            }
            const bool twin=r.has("markingTwin");
            if(!twin) path.flat(m,-hand*.18f,.006f,lift,white,Paint);
            for(float s:{-1.f,1.f}) if(twin || s==hand) {
                for(int i=0;i<5;i++)
                    path.flat(m,s*.16f,.011f,lift,white,Paint,i*.09f,i*.09f+.043f);
                const float offset=std::clamp(r.num("markingOffset",.25f),0.f,.5f);
                roadGore(m,path.at(.46f,s*.16f,0),path.at(.99f,s*offset,0),side,.067f,detail,lift);
            }
        }
    }
    return true;
}

// Optional rows of square posts along both sides of the same section.
// Spacing is measured on a half tile. Curves request one post per chosen
// span so the spacing follows the tessellation of the road surface.
inline void edgePosts(Mesh &mesh,const WaySpan &path,std::string_view section,bool curve=false) {
    if (section.empty()) return;
    const auto &r=rules("section",section);
    const int n=std::clamp(r.integer("posts"),0,64);
    if (!n) return;
    const int count=curve?1:n;
    const float phase=curve?.5f:std::clamp(r.num("postPhase",.5f),0.f,1.f);
    const float offset=std::clamp(r.num("postX"),-.5f,.5f);
    const float y=std::clamp(r.num("postY"),-.5f,1.f);
    const float d=std::clamp(r.num("postWidth",.004f),.001f,.1f);
    const float h=std::clamp(r.num("postHeight",.056f),.001f,1.f);
    const float cap=curve?0:std::clamp(r.num("postCap"),0.f,.1f);
    const auto mat=material(r.is("postMaterial","plain")?Plain:Metal);
    const auto col=color(r.color("postTone",0x666966)), capCol=color(r.color("capTone",0xe0ad4d));
    for (float sign:{-1.f,1.f}) for (int i=0;i<count;++i) {
        auto p=path.at((i+phase)/count,sign*offset,y);
        box(mesh,p,{d,h,d},col,mat);
        if (cap>0) box(mesh,p+Vec3{0,(h+cap)*.5f+.001f,0},{d+.001f,cap,d+.001f},capCol);
    }
}

inline void roadSpan(Mesh &mesh, const WaySpan &path, const RoadStyle &style, bool junction,
                     bool crossing, bool driveLeft, bool detail, bool planted, bool oneWay = false,
                     bool builtEdge = false, int bits = 0, int k = 0, int exits = 0,
                     bool shortArm = false) {
    const float extent = shortArm ? RoadBend::junctionStart : .5f;
    const float start = junction ? .5f*roadWidth/extent : 0.f;
    const auto paint=style.junction;
    const bool zebra=junction && (paint==JunctionPaint::Zebra ||
                     (paint==JunctionPaint::Auto && style.sidewalk));
    if (sweepSection(mesh,path,style.shape,"strips",start)) {
        if (!crossing && !junction) roadLine(mesh,path,style,oneWay,0,.5f);
        return;
    }
    path.flat(mesh, 0, roadWidth, roadSurface, style.tone, style.pavement, start);
    const auto design = style.design;
    if (!crossing) sweepSection(mesh,path,style.joint,junction?"junction":"strips");
    const auto edge=style.sidewalk?style.sidewalkShape:style.shoulderShape;
    // An isolated end has the same square pavement cap as a junction,
    // but no opposing arm to complete the kerb. Extend just its edges to
    // the far side of the cap, preserving all crossings and through paths.
    const bool terminal=style.terminalEdges && junction && bits && !(bits&(bits-1));
    const float edgeStart=terminal ? -.5f*roadWidth/extent : start;
    sweepSection(mesh,path,edge,"strips",edgeStart);
    if (style.sidewalk) {
        if (!sweepSection(mesh,path,style.verge,"walk",edgeStart))
            sweepSection(mesh,path,edge,"walk",edgeStart);
        sweepSection(mesh,path,edge,planted?"green":"outer",edgeStart);
        if (!junction && !crossing) {
            sweepSection(mesh,path,style.verge);
            edgePosts(mesh,path,style.verge);
        }
        if (detail) {
            // The junction section is authored on a half-tile arm. Keep
            // grates and joints outside the square when the arm is shorter.
            const float trim=shortArm && junction ? (start-roadWidth)/(1-roadWidth) : 0.f;
            sweepSection(mesh,path,edge,junction?"junction":"near",trim);
        }
    } else if (!junction && !crossing) {
        sweepSection(mesh,path,style.apron);
        if (detail) sweepSection(mesh,path,style.apron,"near");
        if (style.highway && !builtEdge) {
            sweepSection(mesh,path,style.barrier);
            if (detail) edgePosts(mesh,path,style.barrier);
        }
    }
    if (style.stripe && !crossing)
        for (float sign:{-1.f,1.f})
            path.flat(mesh,sign*.174f,.005f,.026f,style.shoulder,Paint,
                      zebra?(shortArm?.96f:.84f):junction?(shortArm?.73f:.508f):0.f);
    if (!style.stripe || crossing)
        return;
    if (zebra) {
        for (int i = -4; i <= 4; i++)
            path.flat(mesh, float(i) * .040f, .021f, .0264f, 0xd9d6ca, Paint,
                      shortArm?.63f:.54f, shortArm?.84f:.73f);
        if (!oneWay || !(exits&(1<<k)))
            path.flat(mesh, oneWay ? 0.f : (driveLeft ? 1.f : -1.f)*.095f,
                      oneWay ? .34f : .155f,.0264f,0xdfdccc,Paint,
                      shortArm?.902f:.795f,shortArm?.935f:.818f);
    } else if (junction && (paint==JunctionPaint::NorthSouth || paint==JunctionPaint::EastWest)) {
        const int priority=paint==JunctionPaint::NorthSouth ? 5 : 10;
        if (!(priority&(1<<k)) && (bits&priority))
            path.flat(mesh,(driveLeft ? 1.f:-1.f)*.095f,.155f,.0264f,0xdfdccc,Paint,.56f,.59f);
    } else if (junction && style.highway && style.line!=RoadLine::Edges) {
        path.flat(mesh,0,.006f,.026f,0xf1f0df,Paint,.67f,.90f);
    } else if (!junction && style.line!=RoadLine::Auto) {
        roadLine(mesh,path,style,oneWay,0,.5f);
    } else if (!junction) {
        if (oneWay) {
            // Two lanes travelling the same way share a broken white line.
            path.flat(mesh, 0, .007f, .026f, 0xf1f0df, Paint, .21f, .68f);
        } else if (design == RoadDesign::Coast) {
            path.flat(mesh, 0, .006f, .026f, 0xe2a246, Paint);
        } else if (style.highway) {
            for (float offset : {-.006f, .006f})
                path.flat(mesh, offset, .004f, .026f, 0xe5b259, Paint);
        } else {
            for (float startDash : {.1f, .6f})
                path.flat(mesh, 0, .006f, .026f, 0xdedbcf, Paint, startDash, startDash + .21f);
        }
    }
}

// Add the horizontal origin only after applying the full lateral offset.
// At the limit of a large map adjacent inner vertices can still coincide.
// Drop the zero-area triangle, keeping the other half of its quad intact.
inline void placeRoadSurface(Mesh &m,size_t first,Vec3 origin) {
    size_t out=first;
    for (size_t i=first;i<m.size();i+=3) {
        for (size_t j=i;j<i+3;j++) {
            m[j].p=m[j].p+origin;
            m[j].tex=m[j].tex+origin;
        }
        const auto area=cross(m[i+1].p-m[i].p,m[i+2].p-m[i].p);
        if (dot(area,area)==0) continue;
        if (out!=i) for (size_t j=0;j<3;j++) m[out+j]=m[i+j];
        out+=3;
    }
    m.resize(out);
}

// Tessellate the same cubic used to place traffic. The shoulder, striping
// and rail share cross sections, including on a run of diagonal tiles.
template<class Sample,class Structure>
inline void roadSections(Mesh &m,RoadStyle style,bool detail,bool builtEdge,bool oneWay,
                         bool half,Sample sample,Structure structure,Vec3 origin={}) {
    // Keep the existing surface heights and longitudinal texture coordinates.
    const float height=origin.y;
    origin.y=0;
    const bool local=origin.x!=0 || origin.z!=0;
    RoadPose prev=sample(0);
    prev.position.y+=height;
    const int count=(detail ? 16 : 8)/(half ? 2 : 1);
    const float phase=(half ? .5f : 1.f)/float(count);
    for (int i=0;i<count;++i) {
        auto next=sample(float(i+1)/float(count));
        next.position.y+=height;
        WaySpan path{prev.position, next.position, cross(prev.forward, {0, 1, 0}),
                     cross(next.forward, {0, 1, 0})};
        const size_t first=m.size();
        const bool custom=sweepSection(m,path,style.shape);
        if (!custom) path.flat(m, 0, roadWidth, roadSurface, style.tone, style.pavement);
        if (local) placeRoadSurface(m,first,origin);
        structure(WaySpan{path.a+origin,path.b+origin,path.side,path.endSide},i,count);
        const size_t edges=m.size();
        roadLine(m,path,style,oneWay,float(i)*phase,float(i+1)*phase);
        if (!custom) {
            if (style.stripe) for (float side:{-1.f,1.f})
                path.flat(m,side*.174f,.005f,.026f,style.shoulder,Paint);
            // A full half-tile sidewalk would fold across itself inside
            // a tight turn. The bend can therefore have a narrower section.
            if (style.sidewalk && !builtEdge)
                sweepSection(m,path,style.sidewalkShape,"curve");
            else if (!style.highway)
                sweepSection(m,path,style.shoulderShape,builtEdge?"bridge":"strips");
            else {
                sweepSection(m,path,style.shoulderShape,"curve");
                if (!builtEdge) {
                    sweepSection(m,path,style.barrier);
                    if (detail && i%2==0) edgePosts(m,path,style.barrier,true);
                }
            }
        }
        if (local) placeRoadSurface(m,edges,origin);
        prev = next;
    }
}

template<class Structure>
inline void curvedRoad(Mesh &m, RoadBend bend, Vec3 center, Vec3 in, Vec3 out, RoadStyle style,
                       bool detail, bool builtEdge, bool oneWay, Structure structure) {
    auto sample=[&](float t){return bend.localSample(in,out,t);};
    roadSections(m,style,detail,builtEdge,oneWay,false,sample,structure,center);
}

template<class Structure>
inline void curvedRoad(Mesh &m,RoadBend bend,Vec3 center,Vec3 in,Vec3 out,unsigned tone,
                       bool detail,bool builtEdge,bool oneWay,Structure structure) {
    auto style=expressRoadStyle();
    style.tone=tone;
    curvedRoad(m,bend,center,in,out,style,detail,builtEdge,oneWay,structure);
}

inline void expressBend(Mesh &m, RoadBend bend, Vec3 center, Vec3 in, Vec3 out, unsigned tone,
                        bool detail) {
    curvedRoad(m,bend,center,in,out,tone,detail,false,true,[](const WaySpan &,int,int){});
}

// An advance direction board on the last straight before a real fork.
// The white diagram faces oncoming traffic. Its branch mirrors the exit.
inline void exitBoard(Mesh &m, const WaySpan &path, float side) {
    auto pos = [&](float x, float y, float t) { return path.at(t, x * side, y); };
    auto panel = [&](float x, float y, float w, float h, float t, unsigned tone) {
        quad(m, pos(x-w,y-h,t), pos(x+w,y-h,t), pos(x+w,y+h,t), pos(x-w,y+h,t),
             color(tone), material(Paint));
    };
    for (float x : {-.249f, .249f})
        box(m, pos(x,.144f,.40f), {.012f,.265f,.012f}, color(0x879196), material(Metal));
    const Vec3 across{std::abs(path.side.x), 0, std::abs(path.side.z)};
    box(m, pos(0,.263f,.40f), across * .50f + Vec3{.012f,.012f,.012f},
        color(0x838b8b), material(Metal));
    for (float x : {-.096f,.096f}) {
        panel(x,.278f,.085f,.046f,.379f,0xe7e5cb);
        panel(x,.278f,.081f,.042f,.377f,0x146647);
        panel(x,.278f,.085f,.046f,.410f,0x747c78);
        const Vec3 white = color(0xeeeedd);
        float shift = x < 0 ? 0 : .039f;
        auto at = [&](float dx, float dy) {
            return pos(x+dx+shift*(dy/.048f), .278f+dy, .373f);
        };
        quad(m, at(-.005f,-.028f), at(.005f,-.028f), at(.005f,.009f), at(-.005f,.009f),
             white, material(Paint));
        triangle(m, at(-.018f,.009f), at(.018f,.009f), at(0,.03f), white, material(Paint));
    }
}

inline void laneArrows(Mesh &mesh, const WaySpan &path) {
    for (float offset : {-roadLaneOffset, roadLaneOffset}) {
        constexpr unsigned white = 0xedece0;
        path.flat(mesh, offset, .013f, .026f, white, Paint, .15f, .49f);
        triangle(mesh, path.at(.49f, offset + .037f, .026f), path.at(.77f, offset, .026f),
                 path.at(.49f, offset - .037f, .026f), color(white), material(Paint));
    }
}

#include "rail_tracks.inc"
} // namespace s3d
