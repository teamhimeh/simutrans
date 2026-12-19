// Walkway attachments are measured in a local coordinate frame. Coordinates
// use X along the passage, Y up from the paving and Z normal to the facade.
// Keep fixtures at the facade except for the central row of planter modules.
void wayFurniture(Mesh &mesh, const std::string &kind, const char *name, Vec3 p,
                  Vec3 along, unsigned tint, bool detail) {
    const auto &spec=rules("wayobject",name?name:"");
    if (dot(along, along) < .01f)
        along = {1, 0, 0};
    // Pick a consistent foreground side, even where two adjacent tiles
    // enumerate the same straight segment in opposite directions.
    if (along.x < -.001f || (std::abs(along.x) < .001f && along.z > 0))
        along = along * -1.f;
    if (spec.has("reverseFacade"))
        along = along * -1.f;
    const Vec3 out{-along.z, 0, along.x};
    const bool diagonal = std::abs(along.x * along.z) > .1f;
    const float run = diagonal ? spec.num("diagonalLength",.685f) : spec.num("facadeLength",.995f);
    const float edge = diagonal ? spec.num("diagonalEdge",.348f) : spec.num("facadeEdge",.402f);
    const size_t first = mesh.size();
    const auto panel = [&](float x, float y, float z, float w, float h, float d,
                           unsigned rgb, Surface mat = Metal) {
        box(mesh, {x,y,z}, {w,h,d}, color(rgb), material(mat));
    };
    const unsigned post=spec.color("post",0x485458), frame=spec.color("frame",0x818b8e);
    const unsigned pale=spec.color("trim",0xecece5);
    if (kind=="line" || kind=="shade") {
        const bool shade=kind=="shade", groove=spec.has("groove");
        const float y=spec.num("lineHeight",shade?.0018f:.18f);
        const unsigned paint=spec.color("lineColor",shade?0x365864:0x424242);
        for (float s : {-1.f,1.f}) {
            const float side=s*(shade?.319f:edge);
            panel(0,y,side,run,shade?.0024f:groove?.006f:.029f,shade?.065f:.016f,
                  paint,shade?Water:Paint);
            if (!shade && !spec.has("borderless"))
                panel(0,y+(groove?.003f:-.018f),side,run,.007f,.018f,
                      groove?pale:0x527b94,Paint);
        }
    } else if (kind=="plant") {
        const float z=spec.num("plantSide",0)*edge;
        const unsigned shrub=spec.color("shrub",0x628339);
        const unsigned shaded=spec.color("shadedShrub",0x5a7331);
        for(float sign:{-1.f,1.f}) {
            const float cx=sign*run*.222f,w=run*.398f;
            panel(cx,.013f,z,w,.029f,.114f,0x908d80,Concrete);
            panel(cx,.029f,z,w+.005f,.006f,.12f,0xbfbcb2,Concrete);
            if (!detail) {
                panel(cx,.058f,z,w-.017f,.053f,.099f,shrub,Foliage);
                continue;
            }
            panel(cx,.034f,z,w-.008f,.006f,.103f,0x5c4939,Soil);
            const int count=std::clamp(spec.integer(diagonal?"plantDiagonal":"plantCount",diagonal?3:4),1,32);
            for (int i=0;i<count;i++) {
                const float x=cx+((i+.5f)/count-.5f)*w;
                const float h=.05f+.004f*((i*3)%5);
                const Vec3 col=color(i%2?shrub:shaded);
                auto ring = [&](int j, float r, float y) {
                    const float a=j*1.04719755f;
                    return Vec3{x+std::cos(a)*r, .036f+y*h,z+std::sin(a)*r};
                };
                for (int j=0;j<6;j++) {
                    quad(mesh,ring(j,.043f,0),ring(j,.054f,.57f),
                         ring(j+1,.054f,.57f),ring(j+1,.043f,0),col,material(Foliage));
                    triangle(mesh,ring(j,.054f,.57f),ring(j,0,1),
                             ring(j+1,.054f,.57f),col*1.09f,material(Foliage));
                }
            }
        }
    } else if (kind=="clock" || kind=="nameboard") {
        const bool board=kind=="nameboard" || spec.has("showBoard");
        const bool dark=spec.has("darkBoard");
        const float y=spec.num("boardHeight",.139f);
        const float z=edge-.048f;
        const float x=0.f;
        for (int s : {-1,1}) {
            if (!board && s>0) continue;
            const float x0=board?s*.108f:0.f;
            panel(x0,y*.5f,z,.008f,y+.006f,.009f,frame);
            panel(x0,.006f,z,.035f,.014f,.027f,post);
        }
        if (board) {
            panel(0,y,z,.288f,.079f,.013f,post);
            panel(0,y,z,.28f,.071f,.014f,spec.color("boardColor",dark?0x253031:pale),Paint);
            panel(0,y-.016f,z,.277f,.01f,.015f,spec.color("boardAccent",dark?0x66a85a:0x388da1),Paint);
            if (detail)
                for (int s : {-1,1}) {
                    panel(s*.088f,y-.029f,z,.06f,.003f,.016f,dark?pale:post);
                    for (int j=0;j<6;j++)
                        panel(s*(.007f+.012f*j),y+.012f,z,.008f,.015f-(j%3)*.002f,
                              .016f,dark?pale:post,Paint);
                }
        }
        if (kind=="clock") {
            const float clockY=board?y+.091f:y;
            if (board)
                panel(0,y+.049f,z,.009f,.024f,.008f,frame);
            const int count=detail?24:10;
            for (int s : {-1,1}) {
                const auto dial = [&](float u,float r,float d) {
                    return Vec3{x+s*r*std::cos(u),clockY+r*std::sin(u),z+s*d};
                };
                for (int j=0;j<count;j++) {
                    const float a=6.2831853f*j/count,b=6.2831853f*(j+1)/count;
                    triangle(mesh,dial(0,0,.008f),dial(a,.032f,.008f),
                             dial(b,.032f,.008f),color(pale),material(Paint));
                    quad(mesh,dial(a,.032f,.008f),dial(a,.037f,.008f),
                         dial(b,.037f,.008f),dial(b,.032f,.008f),color(post));
                    if (s>0)
                        quad(mesh,dial(a,.037f,.008f),dial(a,.037f,-.008f),
                             dial(b,.037f,-.008f),dial(b,.037f,.008f),color(post));
                    if (detail && !(j%2)) {
                        Vec3 c=dial(a,.027f,.009f);
                        panel(c.x,c.y,c.z,.0026f,.0026f,.0015f,post);
                    }
                }
                for (float angle : {.5236f,2.618f})
                    triangle(mesh,dial(angle-1.57f,.002f,.01f),dial(angle,angle<1?.025f:.018f,.01f),
                             dial(angle+1.57f,.002f,.01f),color(post));
            }
        }
    } else if (kind=="lift") {
        const float z=edge-.038f;
        const float facing=spec.num("liftSide",0);
        panel(0,.146f,z,.211f,.302f,.193f,0x657373,Glass);
        if (facing) {
            panel(.145f*facing,.083f,z,.076f,.168f,.18f,0x99a5a4,Glass);
            panel(.145f*facing,.171f,z,.08f,.009f,.184f,0x717c7d,Metal);
            for(float d:{-.076f,.076f})
                panel(.178f*facing,.083f,z+d,.007f,.171f,.01f,frame);
        }
        panel(0,.3f,z,.222f,.019f,.205f,frame);
        for (float s : {-1.f,1.f}) {
            panel(s*.101f,.15f,z,.015f,.31f,.201f,post);
            panel(s*.033f,.08f,z-.101f,.063f,.16f,.01f,0xb0b7b5);
        }
        panel(0,.178f,z-.103f,.065f,.018f,.009f,post);
        if (detail) {
            for (int j=1;j<=3;j++)
                panel(0,j*.073f,z,.216f,.006f,.197f,frame);
            panel(.083f,.079f,z-.102f,.013f,.028f,.011f,post);
            panel(.083f,.085f,z-.109f,.007f,.007f,.004f,0x79b254,Emissive);
            panel(0,.178f,z-.109f,.019f,.006f,.003f,0xf5c158,Emissive);
        }
    } else if (kind=="shop") {
        const bool tickets=spec.has("counter");
        const float z=edge-.042f, w=run*spec.num("storeWidth",.89f);
        const unsigned jamb=spec.color("storeFrame",0xcdcdc5);
        panel(0,.078f,z,w,.157f,.138f,jamb,Concrete);
        panel(0,.086f,z,w+.002f,.104f,.142f,0x445669,s3d::Window);
        panel(0,.039f,z,w,.009f,.148f,jamb);
        if (!spec.has("plainStore")) {
            const unsigned background=spec.color("awning",0xf6f1ee);
            panel(0,.17f,z,w+.006f,.061f,.158f,background,Paint);
            panel(0,.203f,z,w+.018f,.009f,.169f,0x909096,Roof);
            // An arbitrary number of horizontal colour bands, ordered
            // from back to front. Give each band its own height and width.
            const int bands=std::clamp(spec.integer("bands",0),0,32);
            for (int i=1;i<=bands;++i) {
                const auto key="band"+std::to_string(i);
                panel(0,spec.num(key+"Y",.17f),z,w+.007f,spec.num(key+"H",.01f),
                      .161f,spec.color(key,pale),Paint);
            }
            if (detail && (tickets || spec.has("lettering"))) {
                const unsigned letter=spec.color("letterColor",0x29835a);
                for (int j=-5;j<=5;j++)
                    panel(w*j*.053f,.17f,z,w*.035f,.017f+.004f*(j%2),.164f,letter,Paint);
            }
        }
        if (detail) {
            for (int j=-4;j<=4;j++)
                panel(w*j*.123f,.081f,z,.006f,.127f,.149f,jamb);
            if (tickets)
                panel(0,.056f,z-.072f,w*.951f,.008f,.043f,pale);
            else
                for (int s : {-1,1})
                    panel(0,.069f,z+s*.073f,.077f,.137f,.005f,0x3c535f,Glass);
            panel(0,.136f,z,w-.04f,.005f,.15f,0xffedce,Emissive);
        }
    } else if (kind=="window") {
        // The upper frame does not extend past the lower window module.
        const float z=edge-.02f, w=run, y=spec.num("windowBase",0);
        const float h=spec.num("windowHeight",.203f);
        const int rows=std::clamp(spec.integer("windowRows",1),1,16);
        const int panes=std::clamp(spec.integer("panes",5),1,64);
        const auto glazing=spec.color("windowColor",0x485760);
        const auto border=spec.color("windowFrame",frame);
        const auto mullion=spec.color("mullion",post);
        for (int r=0;r<rows;r++) {
            float base=y+r*spec.num("rowPitch",.137f);
            panel(0,base+h*.5f,z,w,h,.015f,glazing,Glass);
            for(float v:{base,base+h}) panel(0,v,z,w,.008f,.025f,border);
            if (detail) {
                for (int j=0;j<panes;j++)
                    panel(w*(float(j)/panes-.5f),base+h*.5f,z,.008f,h,.023f,
                          mullion);
                if (spec.has("transom"))
                    panel(0,base+h*.52f,z,w,.008f,.026f,frame);
            }
        }
    } else if (kind=="entrance") {
        const bool roofOnly=spec.has("roofOnly"), sideOnly=spec.has("sideOnly");
        const bool bare=spec.has("bare"), glassDoors=spec.has("glassDoors");
        const float z=edge-.031f, w=run*spec.num("doorWidth",.848f);
        const float h=spec.num("doorHeight",.178f), y=spec.num("doorBase",0);
        const auto frameColor=spec.color("doorFrame",spec.has("useTint")?tint:0x434649);
        if (!roofOnly) {
            for(float s:{-1.f,1.f}) {
                panel(s*w*.48f,y+h*.5f,z,w*.04f,h,.105f,frameColor,Concrete);
                if (detail)
                    panel(s*w*.48f,y+h*.5f,z-.055f,w*.035f,h,.01f,s>0?0xececee:0x202023,Metal);
            }
            if (glassDoors) {
                for(float s:{-1.f,1.f}) {
                    panel(s*w*.212f,y+h*.5f,z,w*.414f,h,.017f,0x596068,Glass);
                    panel(s*w*.212f,y+h*.4f,z,w*.414f,.019f,.021f,0xbdbdcd,Metal);
                }
            }
        }
        if (!sideOnly) {
            panel(0,y+h,z,w,.025f,.157f,frameColor,Roof);
            if (!bare && !glassDoors) {
                panel(0,y+h-.012f,z,w,.01f,.163f,0x527b94,Paint);
                if (spec.has("entranceLamp") && !spec.has("reverseFacade"))
                    panel(0,y+h+.005f,z,w*.46f,.014f,.166f,0xefefe7,Emissive);
            }
            if (detail)
                panel(0,y+h-.017f,z,w-.041f,.005f,.074f,0xfff0ce,Emissive);
        }
    }
    // Rotate in-place while retaining the local texture coordinates.
    auto turn = [&](Vec3 v) { return along*v.x + Vec3{0,v.y,0} + out*v.z; };
    for (size_t i=first;i<mesh.size();i++) {
        mesh[i].p=p+turn(mesh[i].p);
        mesh[i].n=turn(mesh[i].n);
    }
}
