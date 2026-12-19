// Fittings use the same sections as the underlying road or rail. For
// instance, "front" is a side of the isometric sprite, not the camera.
void pathDecoration(Mesh &m, const WaySpan &path, const Structure &form, bool detail,
                    float width, int k, const WayGeometry &geo, const char *name, bool posts=true) {
    const auto &kind=form.kind;
    if (kind=="edge" || kind=="wirepole" || kind=="wire" || kind=="empty" || kind.empty()) return;
    const auto &spec=rules("wayobject",name?name:"");
    const float sign=EdgePair{1,0,0}.at(path.side) ? 1.f : -1.f;
    const float outer=width-spec.num("edgeInset",.027f);
    const bool first=posts && (geo.bits & ((1<<k)-1))==0;
    const Vec3 up{0,1,0};
    // A section aligned with the actual span also works on a sloping
    // diagonal. Posts stay upright and horizontal trusses follow the grade.
    auto beam=[&](Vec3 a,Vec3 b,float w,unsigned rgb,Surface mat=Metal) {
        const Vec3 dir=normalize(b-a);
        const Vec3 side=normalize(cross(dir,std::abs(dir.y)>.98f ? path.side : up))*(w*.5f);
        const Vec3 normal=cross(dir,side);
        const auto c=color(rgb), materialKind=material(mat);
        if (!detail) {
            quad(m,a-side,b-side,b+side,a+side,c,materialKind);
            quad(m,a-normal,b-normal,b+normal,a+normal,c,materialKind);
            return;
        }
        quad(m,a-side+normal,b-side+normal,b+side+normal,a+side+normal,c,materialKind);
        quad(m,a+side-normal,b+side-normal,b-side-normal,a-side-normal,c,materialKind);
        quad(m,a+side+normal,b+side+normal,b+side-normal,a+side-normal,c*.93f,materialKind);
        quad(m,a-side-normal,b-side-normal,b-side+normal,a-side+normal,c*.93f,materialKind);
    };
    auto overhead=[&](bool rigid) {
        path.flat(m,0,rigid?.007f:.0016f,contactWire,0x393939,Metal);
        if (!detail) return;
        path.band(m,0,0,contactWire,contactWire+(rigid?.006f:.0016f),0x525252,Metal);
        if (rigid) return;
        Vec3 a=path.at(0,0,contactWire+.036f);
        for(int j=1;j<=3;j++) {
            float t=j/3.f;
            const Vec3 b=path.at(t,0,contactWire+.018f+.018f*(1-t)*(1-t));
            quad(m,a,b,b+up*.0013f,a+up*.0013f,color(0x525252),material(Metal));
            if (j<3) {
                const Vec3 p=path.at(t,0,contactWire), d=(path.b-path.a)*.0025f;
                quad(m,p,p+d,b+d,b,color(0x45494a),material(Metal));
            }
            a=b;
        }
    };

    if (kind=="third") {
        if (spec.is("collector","center")) {
            // The APS collector runs between the running rails in short,
            // electrically isolated strips. It has no raised side cover.
            path.flat(m,0,.012f,.0388f,0x413931,Metal);
            path.flat(m,0,.006f,.0405f,0xdecda4,Metal,.012f,.988f);
            return;
        }
        const bool wood=spec.is("railCover","wood"), cover=wood || spec.is("railCover","plastic");
        const float x=spec.num("collectorOffset",.059f)*sign;
        path.flat(m,x,cover?.013f:.006f,.055f,spec.color("collectorColor",0xac9c83),
                  wood?Bark:Metal);
        path.band(m,x,x,.043f,.054f,0x483b32,Metal);
        if (cover) path.band(m,x+sign*.0065f,x+sign*.0065f,.055f,.05f,
                             spec.color("railCoverEdge",0x7096b2),wood?Bark:Metal);
        if (detail) {
            path.flat(m,x,.006f,.0505f,0x9b8978,Metal);
            for(float t:{.18f,.57f,.89f}) {
                box(m,path.at(t,x,.038f),{.011f,.018f,.011f},color(0x373635),material(Metal));
                path.flat(m,x,.014f,.0554f,0x635447,Metal,t-.006f,t+.006f);
            }
        }
        return;
    }
    if (kind=="railfence" || kind=="railpost") {
        // Continuous wire spans may omit the pole or the acoustic wall.
        overhead(false);
        const bool front=spec.has("postFront");
        float x=(front?sign:-sign)*outer;
        if (spec.has("postWall")) {
            const float wall=x;
            path.band(m,wall,wall,.019f,.139f,spec.color("postWallColor",front?0xb5b4b2:0x999a97),Concrete);
            path.flat(m,wall,.012f,.139f,0xc5c5c5,Concrete);
            if (detail) {
                for(float dy:{.052f,.093f}) for(float s:{-1.f,1.f})
                    path.band(m,wall+s*.001f,wall+s*.001f,dy,dy+.002f,0x81827f,Concrete);
                for(float t:{.25f,.75f})
                    box(m,path.at(t,wall,.078f),{.008f,.127f,.013f},color(0x777b7d),material(Metal));
            }
            x*=.84f;
        }
        if (!first || spec.has("omitPost")) return;
        const bool compound=spec.has("doubleArm");
        const float reach=spec.num("armReach",.1f);
        const unsigned pole=spec.color("postColor",0x9998a9);
        const auto at=[&](float offset,float y) {return path.at(.02f,offset,y);};
        box(m,at(x,.176f),{.011f,.352f,.011f},color(pole),material(Metal));
        beam(at(x,.287f),at(-reach*x,.262f),.006f,
             spec.color("armColor",0xb6b5c6));
        if (detail) {
            box(m,at(x,.021f),{.023f,.042f,.023f},color(0x717570),material(Concrete));
            beam(at(x,.178f),at(.23f*x,.264f),.004f,pole);
            beam(at(x,.341f),at(.57f*x,.341f),.004f,0xd6d7df);
            beam(at(.58f*x,.34f),at(.58f*x,.313f),.007f,0xf1efe6);
            if (compound) {
                beam(at(x,.319f),at(.58f*x,.337f),.003f,0x317977);
                beam(at(x,.319f),at(.78f*x,.34f),.003f,0x317977);
                beam(at(x,.302f),at(spec.num("upperArmEnd",.08f)*x,.302f),.007f,0xe5e5ef);
            }
            for (float offset : {.34f,.39f,.44f})
                box(m,at(x*offset,.263f+.024f*offset),{.005f,.011f,.009f},
                    color(0xeeeeda),material(Concrete));
        }
        return;
    }
    if (kind=="screen") {
        const bool mono=spec.has("unwiredScreen");
        if (!mono) overhead(true);
        float x=(spec.has("screenFront")?sign:-sign)*spec.num("screenOffset",.094f);
        const float h=spec.num("screenBottom",.045f);
        path.flat(m,x,.013f,h+.068f,0xd1d5d7,Metal);
        path.band(m,x,x,h,h+.068f,0xb4b9ba,Metal);
        for (float t:{.17f,.67f}) {
            for(float side:{-1.f,1.f}) {
                const float z=x+.002f*side;
                path.band(m,z,z,h+.005f,h+.065f,0x56798d,Glass,t,t+.16f);
                if (detail) {
                    path.band(m,z+side*.001f,z+side*.001f,h+.006f,h+.065f,0x304957,
                              Metal,t+.075f,t+.085f);
                    path.band(m,z+side*.002f,z+side*.002f,h+.043f,h+.049f,
                              spec.color("screenStripe",0x80a1bc),Paint,t,t+.16f);
                }
            }
        }
        if (detail && first && !mono)
            beam(path.at(0,-.125f,.264f),path.at(0,.125f,.264f),.007f,0x706964);
        return;
    }
    if (kind=="markings") {
        // The four end sprites each have a pair of broad blocks and a pair
        // of narrower continuation stripes, inset from the runway edges.
        for (float s:{-.235f,.235f}) {
            path.flat(m,s,.111f,.029f,0xe6e6e6,Paint,-.79f,-.21f);
            path.flat(m,s,.029f,.029f,0xe6e6e6,Paint,.21f,.79f);
        }
        return;
    }
    if (kind=="lights") {
        const bool alternating=spec.has("alternateLights");
        const int count=std::clamp(spec.integer("lights",2),1,32);
        const unsigned firstColor=spec.color("lightColor",0x19b34d);
        const unsigned alternate=spec.color("alternateColor",0xe84b20);
        for (int j=0;j<count;j++) {
            const float t=(j+.5f)/count;
            const bool other=alternating && ((j+(sign>0))%2)==0;
            const Vec3 p=path.at(t,0,.052f);
            box(m,p,{.009f,.055f,.009f},color(other?alternate:firstColor),material(Paint));
            if (detail)
                for(float y:{.006f,.019f})
                    box(m,p+up*y,{.0097f,.005f,.0097f},color(0xf6f0ec),material(Emissive));
        }
        if (spec.has("lightDashes"))
            for(int j=0;j<4;j++) path.flat(m,0,.01f,.0268f,0xfcfcfc,Paint,j*.25f,j*.25f+.143f);
        return;
    }
    if (kind=="canopy") {
        const float h=spec.num("canopyHeight",.322f);
        // Twin blue roof sections, a central slot and a pale transverse
        // bridge beam. Sweeping both strips keeps the exposed lips joined.
        for(float s:{-1.f,1.f}) {
            path.flat(m,s*.153f,.228f,h,spec.color("canopyColor",0x83b4de),Metal);
            for(float x:{.039f,.267f})
                path.band(m,s*x,s*x,h-.011f,h,0x4a5a73,Metal);
            if(detail)
                for(float x:{.074f,.159f,.241f})
                    path.flat(m,s*x,.009f,h-.011f,0x617994,Metal);
        }
        if (first || (posts && (geo.bits&5) && (geo.bits&10))) {
            const float x=sign*spec.num("canopySupport",.285f);
            beam(path.at(0,x,0),path.at(0,x,h+.026f),.039f,0xbbbdce,Concrete);
            beam(path.at(0,x,h+.026f),path.at(0,-x,h+.026f),.046f,0xe5e5f4);
        }
        return;
    }
    if (kind!="fence" && kind!="pier") return;
    const auto brace=spec.get("bridgeFitting","");
    if (!brace.empty()) {
        if (brace=="guard") {
            const float edge=-sign*outer;
            path.band(m,edge,edge,.014f,.016f,0x393939,Metal);
            path.band(m,edge,edge,.061f,.063f,0x525252,Metal);
            if (detail)
                for(float t:{.25f,.75f})
                    box(m,path.at(t,edge,.038f),{.003f,.047f,.003f},color(0x525252),material(Metal));
        } else if (brace=="cross") {
            beam(path.at(0,0,.045f),path.at(1,.186f,.045f),.029f,0xb3b3c3);
            beam(path.at(0,0,.045f),path.at(1,-.186f,.045f),.029f,0x999aab);
            if (first) beam(path.at(0,.19f,.045f),path.at(0,-.19f,.045f),.037f,0xbcbccc);
        } else if (first) {
            for(float s:{-.171f,.171f})
                beam(path.at(0,s,.005f),path.at(0,s,.274f),.014f,0x573d34);
            beam(path.at(0,-.18f,.274f),path.at(0,.18f,.274f),.019f,0x624139);
            box(m,path.at(0,0,.236f),{.027f,.066f,.027f},color(0xf4eada),material(Emissive));
        }
        return;
    }
    if (spec.has("glassRail")) {
        for(float s:{-sign,sign}) {
            if ((spec.has("glassFront") && s<0) || (spec.has("glassBack") && s>0)) continue;
            float x=sign*s*.418f;
            path.band(m,x,x,.052f,.132f,0x5b9fd8,Glass);
            for(float y:{.045f,.081f,.132f})
                path.flat(m,x,.016f,y,0xcacaca,Metal);
            if (spec.has("glassPost"))
                box(m,path.at(.88f,x,.067f),{.022f,.14f,.022f},color(0x9d9fa0),material(Concrete));
        }
        return;
    }
    const bool pedestrian=spec.has("walkwayPier");
    const bool hPier=spec.has("portalPier");
    const float h=spec.num("pierHeight",.417f), x=spec.num("pierOffset",outer);
    if (!pedestrian) overhead(false);
    if (hPier) {
        path.band(m,x,x,.02f,.11f,0xadaeaf,Concrete);
        path.band(m,-x,-x,.02f,.11f,0xadaeaf,Concrete);
    }
    if (hPier || pedestrian || spec.has("pierBeams"))
        for(float s:{-x,x}) beam(path.at(0,s,h),path.at(1,s,h),.032f,0xbec2c2,Concrete);
    if (!first) return;
    for (float t:{-.8f,.8f}) {
        if (hPier && t>0) continue;
        float u=hPier?0:t;
        for(float s:{-x,x})
            box(m,path.at(u,s,h*.5f),{.037f,h,.037f},color(0xa2a5a7),material(Concrete));
        beam(path.at(u,-x,h),path.at(u,x,h),.04f,0xe1e5e5,Concrete);
    }
}
