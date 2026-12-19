#pragma once
#include "display_rules.h"
#include "mesh.h"

namespace s3d {
// Qualify fittings by category. A custom model of the road itself must
// never be used as a lamp mounted on the road, even when IDs coincide.
inline std::string supportKey(const std::string &type,const std::string &name) {
    if (name.empty() || type==name) return type;
    if (name.compare(0,type.size(),type)==0 && name.size()>type.size() && name[type.size()]==':')
        return name;
    return type+":"+name;
}
struct SupportStyle {
    std::string key;
    const DisplayRule &common, &local;
    SupportStyle(const std::string &type,const std::string &name)
        :key(supportKey(type,name)),common(rules("support",type)),local(rules("support",key)) {}
    float num(std::string_view name,float base=0) const {
        return local.num(name,common.num(name,base));
    }
    unsigned tint(std::string_view name) const {
        return local.color(name,common.color(name,0xffffff));
    }
};
inline std::string_view supportShape(const std::string &category,const std::string &name) {
    const SupportStyle style(category,name);
    return style.local.get("shape",style.common.get("shape"));
}

// Local X crosses the road, Y is height and Z follows the way. A placed
// fixture may be mirrored to face the opposite way without inverting normals.
struct PartFrame {
    Vec3 origin{};
    float height=1, width=1, wire=0, sign=1, depth=1;
    unsigned tint=0xffffff;
    bool east=false, detail=true, elevated=false;
};
inline void drawParts(Mesh &mesh,std::string_view shape,const DisplayRule &object,const PartFrame &f) {
    if (shape.empty()) return;
    auto parts=rules("shape",shape).get("parts");
    const std::string prefix=std::string(shape)+".";
    unsigned boxes=0;
    for (int i=0;!parts.empty() && i<256;++i) {
        const auto sep=parts.find(',');
        const auto id=parts.substr(0,sep);
        parts.remove_prefix(sep==parts.npos?parts.size():sep+1);
        if (id.empty()) continue;
        const auto &p=rules("part",prefix+std::string(id));
        if ((p.has("near")&&!f.detail) || (p.has("raised")&&!f.elevated) ||
            (!p.get("if").empty()&&!object.has(p.get("if"))) ||
            (!p.get("unless").empty()&&object.has(p.get("unless")))) continue;
        Vec3 size{object.num(p.get("sxKey"),p.num("sx")),p.num("sy"),object.num(p.get("szKey"),p.num("sz"))};
        Vec3 pos{p.num("x"),p.num("y"),p.num("z")};
        Vec3 delta{p.num("dx"),p.num("dy"),p.num("dz")};
        if (p.has("scaleY")) { size.y*=f.height; pos.y*=f.height; delta.y*=f.height; }
        if (p.has("scaleX")) size.x*=f.width;
        if (p.has("scaleZ")) { size.z*=f.depth; pos.z*=f.depth; delta.z*=f.depth; }
        if (p.has("across")) { pos.x*=f.width; delta.x*=f.width; }
        if (p.is("anchor","wire")) pos.y+=f.wire;
        if (p.is("anchor","top")) pos.y+=f.height;
        if (size.x<=0 || size.y<=0 || size.z<=0 || std::max({size.x,size.y,size.z})>64) continue;
        const Vec3 tint=color(p.color("color",f.tint));
        const auto surface=material(surfaceKind(std::string(p.get("material"))));
        const int count=std::clamp(p.integer("count",1),0,64);
        const bool mx=p.has("mirrorX"), mz=p.has("mirrorZ");
        if (f.east) std::swap(size.x,size.z);
        for (int j=0;j<count;++j) {
            Vec3 q=pos+delta*float(j);
            if (!(std::abs(q.x)<=64 && std::abs(q.y)<=64 && std::abs(q.z)<=64)) continue;
            for(int x=0;x<=int(mx&&q.x!=0);++x) for(int z=0;z<=int(mz&&q.z!=0);++z) {
                if (++boxes>512) return;
                Vec3 c{(x?-q.x:q.x)*f.sign,q.y,z?-q.z:q.z};
                if (f.east) std::swap(c.x,c.z);
                box(mesh,f.origin+c,size,tint,surface);
            }
        }
    }
}
inline Mesh supportMesh(std::string_view shape,float wireHeight) {
    Mesh mesh;
    PartFrame f;
    f.wire=wireHeight;
    drawParts(mesh,shape,{},f);
    return mesh;
}

// Automatic piers depend on the space under the deck. Keep the placement
// calculation separate so both rendered and standalone meshes use the
// same rules for a single post, a portal, or a pair of joined portals.
struct DeckPier {
    float height, halfDeck;
    bool portal=false, traffic=false, raised=false, corners=false;
    float shift=0, across=0;

    void build(Mesh &mesh,const DisplayRule &style) const {
        auto dim=[&](std::string_view key) { return style.num(key); };
        auto part=[&](Vec3 q,Vec3 size,std::string_view key) {
            if (size.x>0 && size.y>0 && size.z>0)
                box(mesh,q,size,color(style.color(key,0xaaaaaa)),material(Concrete));
        };
        const float depth=std::min(dim("capHeight"),height*dim("capLimit"));
        const float h=height-depth;
        const float postHeight=h+dim("overlap");
        if (!traffic && !portal) {
            part({0,h*.5f,0},{dim("stemDepth"),postHeight,dim("stemWidth")},"stem");
            part({0,h+depth*.5f,0},{dim("capDepth"),depth,halfDeck*dim("capSpread")},"cap");
            part({0,dim("footY"),0},{dim("footDepth"),dim("footHeight"),dim("footWidth")},"foot");
            return;
        }
        const float reach=std::max(0.f,dim("maxShift"));
        const float station=std::clamp(shift,-reach,reach);
        const float r=dim(traffic?"clear":"portalHalf");
        const float low=std::min(-r-dim("headMargin"),across-dim("seatMargin"));
        const float high=std::max(r+dim("headMargin"),across+dim("seatMargin"));
        const float width=dim("postWidth"),pitch=dim("cornerPitch");
        for (int k=0;k<(corners?2:1);++k) {
            const float at=corners?(k?pitch:-pitch):station;
            for (float t:{-r,r}) {
                part({at,h*.5f,t},{width,postHeight,width},"post");
                part({at,h-dim("collarDrop"),t},
                     {dim("collarDepth"),dim("collarHeight"),dim("collarWidth")},"collar");
            }
            part({at,h+depth*.5f,(low+high)*.5f},{dim("headDepth"),depth,high-low},"head");
            // On an elevated lower crossing, carry both feet on a sill.
            if (raised)
                part({at,dim("sillY"),0},{dim("sillDepth"),dim("sillHeight"),2*r+dim("sillMargin")},"sill");
        }
        if (corners) for (float t:{-r,r})
            part({0,height-depth*dim("braceDrop"),t},
                 {dim("braceLength"),depth*dim("braceRatio"),dim("braceWidth")},"brace");
    }
};
} // namespace s3d
