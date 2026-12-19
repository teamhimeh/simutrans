#pragma once
#include "streets.h"

namespace s3d {
inline const DisplayRule &taxiwayProfile(std::string_view name) {
    return rules("profile",rules("way",name).get("taxiProfile","taxiway"));
}
inline float taxiwayWidth(const DisplayRule &r) {
    return std::clamp(r.num("width",.76f),.1f,1.f);
}
// Each path points from the tile centre towards its neighbouring way.
// Light fittings stay inside their own half tile, including at a hold line.
inline void airfieldSpan(Mesh &mesh, const WaySpan &path, bool runway, bool endpoint,
                         bool junction, bool taxiExit, bool detail, unsigned tone=0,
                         std::string_view name={}) {
    const auto &way=rules("way",name);
    const auto &strip=rules("profile",way.get("runwayProfile","runway"));
    const auto &taxi=taxiwayProfile(name);
    const auto &r=runway && !taxiExit?strip:taxi;
    const auto paint=r.color("paint",0xf4f1df);
    const float width=std::clamp(strip.num("width",.96f),.1f,1.f);
    const float apron=taxiwayWidth(taxi);
    const float extension=std::clamp(r.num("extension",.96f),0.f,1.f);
    const float start=taxiExit?width:(!runway && junction)?apron:endpoint?-extension:0.f;
    // A taxiway joining the runway only covers its remaining margin.
    if (start>=1.f) return;
    const auto shape=r.get("airShape");
    if (sweepSection(mesh,path,shape,"strips",start)) {
        if (endpoint) sweepSection(mesh,path,shape,"threshold",start);
        if (detail) sweepSection(mesh,path,shape,"near",start);
        return;
    }
    path.flat(mesh,0,runway&&!taxiExit?width:apron,roadSurface,tone?tone:r.color("pavement",0x484a4d),
              runway&&!taxiExit?Asphalt:Concrete,start);
    if (taxiExit) return;
    const float lampOffset=std::clamp(r.num("lampOffset",.372f),0.f,.49f);
    const float lampAt=std::clamp(r.num("lampAt",.53f),.02f,.98f);
    const float lampSize=std::clamp(r.num("lampSize",.016f),.001f,.04f);
    const auto lamp=r.color("lamp",0xffefd4);
    const float line=std::clamp(r.num("lineWidth",.011f),0.f,.1f);
    const float edge=std::clamp(r.num("edge",.338f),0.f,.5f);
    const float edgeWidth=std::clamp(r.num("edgeWidth",.005f),0.f,.1f);
    if (runway) {
        const int count=std::clamp(r.integer("thresholds",5),0,32);
        const float first=std::clamp(r.num("first",.07f),0.f,.5f);
        const float step=std::clamp(r.num("pitch",.075f),.001f,.5f);
        const float stripe=std::clamp(r.num("stripeWidth",.042f),.001f,.2f);
        for (float side : {-1.f, 1.f}) {
            if (edgeWidth>0) path.flat(mesh,side*edge,edgeWidth,.027f,paint,Paint,start);
            if (!junction && r.has("lights")) {
                auto pos=path.at(lampAt,side*lampOffset,.037f);
                if (detail)
                    box(mesh,pos-Vec3{0,.007f,0},{lampSize+.002f,.012f,lampSize+.002f},
                        color(r.color("fitting",0x6d7270)),material(Metal));
                box(mesh,pos,{lampSize,.008f,lampSize},color(lamp),material(Emissive));
            }
            if (endpoint) {
                for (int i=0;i<count;++i) {
                    const float offset=side*(first+i*step);
                    if (std::abs(offset)+stripe*.5f>width*.5f) break;
                    path.flat(mesh,offset,stripe,.028f,paint,Paint,std::max(start,-.72f),.26f);
                    if (r.has("lights") && start<-.87f)
                        path.flat(mesh,offset,.029f,.029f,r.color("thresholdLamp",0x48ec87),Emissive,
                                  std::max(start,-.91f),-.87f);
                }
            }
        }
        if (line>0) path.flat(mesh,0,line,.028f,paint,Paint,endpoint?.54f:.15f,.85f);
    } else {
        const float gap=std::clamp(r.num("gap",.016f),.001f,.1f);
        if (line>0) path.flat(mesh,0,line,.027f,paint,Paint);
        for (float side : {-1.f, 1.f}) {
            if (edgeWidth>0) for (float offset:{edge,edge+gap})
                path.flat(mesh,side*offset,edgeWidth,.027f,paint,Paint,junction?apron:0.f);
            if (!junction && !endpoint && r.has("lights"))
                box(mesh,path.at(lampAt,side*lampOffset,.036f),{lampSize,.018f,lampSize},
                    color(lamp),material(Emissive));
        }
        if (detail && !junction)
            path.flat(mesh,0,apron,.0256f,r.color("seam",0x515150),Concrete,.32f,.325f);
    }
}
} // namespace s3d
