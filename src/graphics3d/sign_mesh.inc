// Industrial fields are separate ground objects. In particular the plantation
// must use instanced tree meshes rather than tessellating a forest into a block.
bool fieldMesh(Mesh &mesh, field_t *field, grund_t *g, Vec3 center, bool nearView) {
    if (!field->get_desc())
        return false;
    const auto &spec = rules("field",field->get_desc()->get_name());
    const auto crop = spec.get("crop");
    const auto pos = g->get_pos();
    auto at = [&](float u, float v, float h) {
        return Vec3{pos.x + u, surface(g, u, v) + h, pos.y + v};
    };
    if (crop == "forest") {
        quad(mesh, at(0,0,.004f), at(0,1,.004f), at(1,1,.004f), at(1,0,.004f),
             color(spec.color("soil",0x646845)), material(Soil));
        if (env_t::hide_trees)
            return true;
        const std::string mainTree(spec.get("tree","@pine")), otherTree(spec.get("otherTree","@tree"));
        const int frequency=std::max(1,spec.integer("otherEvery",7));
        const float scale=spec.num("treeScale",1.49f), variation=spec.num("treeVariation",.046f);
        for (int i=0; i<4; ++i) {
            auto seed = hash(pos.x*2+(i&1), pos.y*2+(i>>1));
            float u=.212f+.5f*(i&1)+float(seed%9)*.009f;
            float v=.212f+.5f*(i>>1)+float((seed>>9)%9)*.009f;
            float s=scale + float((seed>>5)%13)*variation;
            asset(mesh, "", seed%frequency ? mainTree : otherTree, at(u,v,0), {s,s,s}, float(seed%63)*.1f);
        }
        return true;
    }
    if (crop == "rows") {
        const int rows=std::clamp(spec.integer("rows",8),1,32);
        const float start=spec.num("rowStart",.079f), step=spec.num("rowStep",.12f);
        const float height=spec.num("rowHeight",.063f), half=spec.num("rowWidth",.102f)*.5f;
        const unsigned leaf=spec.color("leaf",0xc8aa5b), accent=spec.color("accent",leaf);
        const unsigned bloom=spec.color("bloom",0xeae6d9);
        const bool flowering=spec.has("flowers");
        quad(mesh, at(.01f,.01f,.007f), at(.01f,.99f,.007f), at(.99f,.99f,.007f), at(.99f,.01f,.007f),
             color(spec.color("soil",0xb99856)), material(Soil));
        for (int i=0; i<rows; ++i) {
            float u=start+step*i;
            unsigned shade = i%3 ? leaf : accent;
            for (float side : {-1.f, 1.f})
                quad(mesh, at(u,.042f,height), at(u,.956f,height), at(u+half*side,.956f,.008f),
                     at(u+half*side,.042f,.008f), color(shade), material(Foliage));
            if (flowering)
                for (int k=0; k<(nearView ? 7 : 3); ++k)
                    cone(mesh, at(u,.10f+k*(nearView?.129f:.35f),height-.004f),.025f,.024f,color(bloom),5);
        }
        return true;
    }
    if (crop != "dish")
        return false;
    auto metal = color(spec.color("metal",0xb8bcb8));
    const float radius=spec.num("dishRadius",.315f), ring=spec.num("dishRing",.153f);
    const float feed=spec.num("dishFeed",.25f);
    auto rim=color(spec.color("dishColor",0xe3e3da));
    box(mesh,center+Vec3{0,.03f,0},{.48f,.06f,.41f},color(spec.color("foundation",0x898a87)),material(Concrete));
    box(mesh,center+Vec3{0,.215f,0},{.089f,.396f,.089f},metal,material(Metal));
    // Tilted paraboloid, with rim struts converging on a feed at the focus.
    Vec3 axis{0,.8f,.6f}, origin=center+Vec3{0,spec.num("dishHeight",.442f),0};
    auto dish = [&](float r,int i) {
        float a=i*.39269908f;
        return origin + Vec3{std::cos(a)*r,-.6f*std::sin(a)*r,.8f*std::sin(a)*r} + axis*(r*r);
    };
    for (int i=0;i<16;++i) {
        triangle(mesh,origin,dish(ring,i+1),dish(ring,i),metal,material(Metal));
        quad(mesh,dish(ring,i),dish(ring,i+1),dish(radius,i+1),dish(radius,i),
             rim,material(Metal));
        if (i%4==0)
            cable(mesh,dish(radius,i),origin+axis*feed,.009f,color(spec.color("struts",0x484f58)));
    }
    box(mesh,origin+axis*feed,{.046f,.055f,.056f},color(spec.color("receiver",0x474b53)),material(Metal));
    return true;
}

bool signMesh(Mesh &mesh, obj_t *obj, grund_t *g) {
    const auto type = obj->get_typ();
    if (type!=obj_t::signal && type!=obj_t::roadsign && type!=obj_t::field && type!=obj_t::crossing)
        return false;
    auto tile = g->get_pos();
    Vec3 center{tile.x+.5f,surface(g,.5f,.5f,true),tile.y+.5f};
    bool nearView = !allowLod || dot(camera.eye-center,camera.eye-center)<100;
    if (type==obj_t::field)
        return fieldMesh(mesh,static_cast<field_t*>(obj),g,center,nearView);

    auto crossing=type==obj_t::crossing ? static_cast<crossing_t*>(obj) : nullptr;
    auto sign=crossing ? nullptr : static_cast<roadsign_t*>(obj);
    if (crossing ? (!crossing->get_desc() || !crossing->get_logic()) : !sign->get_desc())
        return false;
    const auto &spec=crossing ? rules("crossing",crossing->get_desc()->get_name())
                              : rules("roadsign",sign->get_desc()->get_name());
    const auto shape=spec.get("sign");
    const Vec3 size{spec.num("signWidth",1),spec.num("signHeight",1),spec.num("signLength",1)};
    // Build tiny fittings at the way centreline, then rotate the complete
    // assembly. This keeps boards perpendicular even on diagonal railway legs.
    Mesh parts;
    float yaw=0;
    bool mirrored=false, pavement=false;
    const unsigned steel=spec.color("steel",0x858b88), black=spec.color("black",0x252b2e);
    const unsigned white=spec.color("white",0xedece2), yellow=spec.color("yellow",0xe8b321);
    auto panel = [&](float x,float y,float z,float w,float h,float d,unsigned rgb, Surface mat=Paint) {
        box(parts,{x,y,z},{w,h,d},color(rgb),material(mat));
    };
    auto finish = [&]() {
        size_t start=mesh.size();
        append(mesh,parts,center,size,yaw);
        if (mirrored) append(mesh,parts,center,size,yaw+3.14159265f);
        if (pavement && g->get_weg_hang()!=slope_t::flat) {
            for (size_t i=start;i<mesh.size();++i) {
                auto &v=mesh[i].p;
                v.y+=surface(g,v.x-tile.x,v.z-tile.y,true)-center.y;
            }
        }
        return true;
    };
    auto mark = [&](float x,float z,float w,float d,unsigned rgb) {
        pavement=true;
        quad(parts,{x-w/2,.030f,z-d/2},{x-w/2,.030f,z+d/2},{x+w/2,.030f,z+d/2},
             {x+w/2,.030f,z-d/2},color(rgb),material(Paint));
    };
    if (crossing) {
        auto road=g->get_weg(road_wt);
        if (road)
            yaw=(road->get_ribi_unmasked() & 5) ? 0.f : 1.5707963f;
        else
            yaw=crossing->get_dir() ? 1.5707963f : 0.f;
        bool stopped=crossing->get_state()==crossing_logic_t::CROSSING_CLOSED;
        for (float s : {-1.f,1.f}) {
            float x=s*spec.num("gateOffset",.234f),z=s*spec.num("gateSetback",.168f);
            panel(x,.12f,z,.012f,.236f,.012f,black);
            if (g->hat_weg(water_wt) || !road) {
                panel(x,.219f,z,.067f,.055f,.014f,spec.color("board",0x257390));
                panel(x,.233f,z,.013f,.012f,.019f,stopped?spec.color("red",0xd13526):spec.color("green",0x65d7a2),Emissive);
                continue;
            }
            for (int i=0;i<5;++i)
                panel(x,.042f+.026f*i,z,.014f,.013f,.014f,yellow);
            for (float q : {-1.f,1.f}) {
                cable(parts,{x-.036f,.217f-q*.036f,z},{x+.036f,.217f+q*.036f,z},.012f,color(yellow));
                panel(x+q*.019f,.166f,z,.029f,.033f,.024f,black);
                panel(x+q*.019f,.166f,z,.018f,.018f,.026f,stopped?spec.color("lampOn",0xff3223):spec.color("lampOff",0x5d2d29),
                      stopped?Emissive:Paint);
            }
            const int stripes=std::clamp(spec.integer("stripes",8),1,32);
            const float segment=spec.num("gateLength",.424f)/stripes;
            for(int k=0;k<stripes;++k) {
                float length=(k+.5f)*segment;
                panel(x-(stopped?s*length:0),.087f+(stopped?0:length),z+s*.036f,
                      stopped?segment:.008f,stopped?.008f:segment,.009f,k%2?black:yellow);
            }
            mark(0,z+s*.096f,.344f,.012f,white);
        }
        return finish();
    }
    auto desc=sign->get_desc();
    int dir=sign->get_dir();
    const bool roadSign=sign->get_governed_waytype()==road_wt;
    const bool left=roadSign?map->get_settings().is_drive_left():map->get_settings().is_signals_left();
    const float roadside=left?-1.f:1.f;
    auto way=g->get_weg(sign->get_governed_waytype(),sign->get_dir());
    if (!way) way=g->get_weg(sign->get_governed_waytype());
    if (way) {
        int leg=0;
        if (auto state=way->is_close_diagonal())
            leg=(closeDiagonalLeg(state,1)&dir)?1:2;
        auto geo=wayGeometry(g,way,leg);
        if (!(dir & geo.bits))
            dir=geo.bits;
        else
            dir&=geo.bits;
        int edge=0;
        while(edge<3 && !(dir&(1<<edge))) ++edge;
        auto forward=geo.outward(edge);
        if (roadSign && (geo.bits&5) && (geo.bits&10)) {
            auto bend=roadBend(g,way);
            if (bend.express) {
                auto pose=bend.sample(geo.center,geo.outward(geo.bits&1?0:2)*-1.f,
                                      geo.outward(geo.bits&2?1:3),.5f);
                geo.center=pose.position;
                forward=pose.forward*((edge&1)?1.f:-1.f);
            }
        }
        yaw=std::atan2(forward.x,forward.z);
        center={tile.x+geo.center.x,surface(g,geo.center.x,geo.center.z,true),tile.y+geo.center.z};
    }
    if (pakSprites && pakHasModel(desc->get_name()))
        return asset(mesh,desc->get_name(),"@signal",center,{1,1,1},yaw);
    const bool groundSignal=spec.has("groundSignal");
    auto disc=[&](float x,float y,float z,float radius,unsigned rgb,Surface mat=Paint,int count=12) {
        auto point=[&](int i) {
            const float t=6.2831853f*i/count;
            return Vec3{x+radius*std::cos(t),y+radius*std::sin(t),z};
        };
        for (int i=0;i<count;i++) triangle(parts,{x,y,z},point(i),point(i+1),color(rgb),material(mat));
    };
    if (shape=="truss") {
        // SIGN contains the upper lattice. The BRDG asset owns the deck
        // and side trusses. Each paired half reaches the track midpoint.
        const unsigned rgb=spec.color("trussColor",0xcbcdd0);
        const float height=spec.num("trussHeight",.286f);
        const bool single=spec.has("single");
        float out=(std::cos(yaw)-std::sin(yaw)>0?1.f:-1.f)*(spec.has("reverse")?-1.f:1.f);
        float outer=out*(trackDeck-spec.num("inset",.011f)),inner=single?-outer:-out*.5f;
        panel((outer+inner)*.5f,height,0,std::abs(outer-inner),.019f,.019f,rgb,Metal);
        for(float s:{-.5f,.5f}) {
            cable(parts,{outer,height,0},{inner,height,s},.012f,color(rgb));
            if (single) cable(parts,{inner,height,0},{outer,height,s},.012f,color(rgb));
        }
        return finish();
    }
    if (shape=="pier") {
        auto ground=map->lookup_kartenboden(tile.get_2d());
        float deep=ground?center.y-surface(ground,.5f,.5f):0.f;
        if (deep<.11f) {deep=spec.num("pierHeight",.45f);center.y+=deep;}
        panel(.16f,-.042f,0,.72f,.073f,.317f,spec.color("deckColor",0xcbcac4),Concrete);
        const unsigned rgb=spec.color("pierColor",0xaaa8a1);
        if (spec.has("inclined")) {
            for(float z:{-.049f,.049f})
                cable(parts,{.34f,-deep,z},{.14f,-.069f,z},.103f,color(rgb));
        } else panel(.34f,-deep*.5f,0,.152f,deep,.216f,rgb,Concrete);
        return finish();
    }
    if (shape=="steps") {
        const int count=std::clamp(spec.integer("steps",10),1,64);
        const float width=spec.num("stepWidth",.52f), rise=spec.num("rise",.012f), run=spec.num("run",.07f);
        const unsigned rgb=spec.color("stepColor",0xbdb9b3);
        for(int i=0;i<count;i++) panel(0,.036f+rise*i,.32f-run*i,width,.018f,run+.004f,rgb,Concrete);
        return finish();
    }
    if (shape=="rotor") {
        panel(0,.15f,0,.012f,.3f,.012f,steel,Metal);
        const float radius=spec.num("bladeLength",.081f);
        const int blades=std::clamp(spec.integer("blades",3),1,24);
        for(int i=0;i<blades;i++) {
            float a=i*6.2831853f/blades;
            cable(parts,{0,.3f,.016f},{radius*std::cos(a),.3f+radius*std::sin(a),.016f},.013f,color(white));
        }
        return finish();
    }
    if (shape=="asset") {
        if (spec.has("tree") && env_t::hide_trees) return true;
        const std::string model(spec.get("model"));
        if (model.empty()) return false;
        asset(mesh,"",model,center,size,yaw);
        if (spec.has("paired"))
            asset(mesh,"",model,center,size,yaw+3.14159265f);
        return true;
    }
    if (shape=="runway") {
        bool aim=spec.has("aim");
        int bars=std::clamp(spec.integer("bars",3),1,16);
        for (float s : {-1.f,1.f}) {
            if (aim)
                mark(s*.194f,0,.106f,.511f,white);
            else
                for(int k=0;k<bars;++k)
                    mark(s*(.141f+.054f*k),0,.027f,.314f,white);
        }
        return finish();
    }
    if (shape=="diagonal" || shape=="stripe") {
        float side=spec.has("reverse")?-1.f:1.f;
        if (shape=="stripe") mark(0,0,.687f,.095f,white);
        else for(int i=0;i<8;i++) {
            float t=i*.125f-.5f;
            cable(parts,{side*t*.33f,.032f,t},{side*(t+.125f)*.33f,.032f,t+.125f},.011f,color(white));
            if (spec.has("hatching"))
                mark(side*(.08f+t*.13f),t,.128f,.012f,white);
        }
        return finish();
    }
    if (shape=="diamond") {
        for(float s:{-.10f,.10f}) for(float u:{-.036f,.036f}) for(float v:{-.078f,.078f})
            cable(parts,{s+u,.032f,0},{s,.032f,v},.009f,color(white));
        return finish();
    }
    if (shape=="zebra") {
        for (int i=-4; i<=4; ++i)
            mark(i*.041f,0,.022f,.151f,white);
        if (spec.has("stopLine")) mark(0,spec.num("lineOffset",-.111f),.363f,.023f,white);
        return finish();
    }
    if (shape=="speed") {
        // Seven-segment numerals on the paving or the blue roadside disc.
        const bool upright=spec.has("upright");
        const auto digits=std::to_string(spec.integer("speed",speed_to_kmh(desc->get_min_speed())));
        constexpr int strokes[]={63,6,91,79,102,109,125,7,127,111};
        float scale=spec.num("digitScale",upright?.01f:.039f);
        if (upright) {
            panel(.244f*roadside,.1f,0,.009f,.2f,.009f,steel,Metal);
            disc(.244f*roadside,.2f,.007f,.041f,spec.color("board",0x1b64be));
        }
        for (size_t i=0;i<digits.size();i++) {
            int n=digits[i]-'0';
            if (n<0 || n>9) continue;
            float x=(i-(digits.size()-1)*.5f)*scale*1.72f;
            for(int k=0;k<7;k++) if (strokes[n]&(1<<k)) {
                constexpr float dx[]={0,.64f,.64f,0,-.64f,-.64f,0},dy[]={1.7f,.85f,-.85f,-1.7f,-.85f,.85f,0};
                float w=dx[k]?.235f:1.44f,h=dx[k]?1.8f:.25f;
                if (upright) panel(.244f*roadside+x+dx[k]*scale,.2f+dy[k]*scale,.009f,w*scale,h*scale,.002f,white);
                else mark(x+dx[k]*scale,-dy[k]*scale,w*scale,h*scale,spec.color("digits",0xea941a));
            }
        }
        return finish();
    }
    if (shape=="arrow") {
        yaw+=3.14159265f;
        unsigned paint=white;
        for (float s : {-1.f,1.f}) {
            float x=s*.102f;
            mark(x,-.04f,.012f,.215f,paint);
            if (!spec.has("turnOnly"))
                triangle(parts,{x-.041f,.03f,.066f},{x,.03f,.156f},{x+.041f,.03f,.066f},color(paint),material(Paint));
            if ((s<0 && spec.has("left")) || (s>0 && spec.has("right"))) {
                mark(x+s*.031f,-.013f,.05f,.012f,white);
                triangle(parts,{x+s*.057f,.03f,-.013f+s*.034f},{x+s*.112f,.03f,-.013f},
                         {x+s*.057f,.03f,-.013f-s*.034f},color(white));
            }
        }
        return finish();
    }
    if (shape=="bollards") {
        bool raised=(sign->get_player_mask()&(1ULL<<map->get_active_player_nr()))==0;
        for (int i=-2; i<=2; ++i) {
            float x=i*.074f;
            panel(x,raised?.06f:.026f,0,.016f,raised?.071f:.005f,.016f,steel,Metal);
            if (raised)
                panel(x,.082f,0,.017f,.008f,.017f,spec.color("reflector",0xd43c26));
        }
        return finish();
    }
    if (shape=="accessory") {
        float x=spec.num("offset",.231f),y=spec.num("boardHeight",.235f);
        panel(x,y*.5f,0,.009f,y,.009f,steel,Metal);
        if (spec.has("nameBoard")) {
            panel(x,y,0,.167f,.065f,.007f,white);
            panel(x,y-.013f,0,.167f,.009f,.009f,spec.color("lineColor",0x4e884c));
            for(int i=-2;i<=2;++i)
                panel(x+.019f*i,y+.008f,0,.013f,.011f,.009f,black);
            y+=.079f;
        }
        if (spec.has("clock")) {
            for(int i=0;i<16;++i) {
                auto edge=[&](int k) {
                    return Vec3{x+.039f*std::cos(k*.39269908f), y+.039f*std::sin(k*.39269908f),.009f};
                };
                triangle(parts,{x,y,.009f},edge(i),edge(i+1),color(white));
                cable(parts,edge(i),edge(i+1),.004f,color(black));
            }
            cable(parts,{x-.018f,y+.012f,.012f},{x,y,.012f},.005f,color(black));
            cable(parts,{x,y,.012f},{x+.013f,y+.024f,.012f},.003f,color(black));
        }
        return finish();
    }
    if (shape=="warning") {
        float x=roadside*.238f;
        panel(x,.113f,0,.009f,.208f,.009f,steel,Metal);
        disc(x,.213f,.006f,.043f,black,Paint,4);
        disc(x,.213f,.007f,.039f,yellow,Paint,4);
        panel(x,.214f,.009f,.005f,.04f,.002f,black);
        cable(parts,{x,.221f,.009f},{x+.017f,.211f,.009f},.005f,color(black));
        return finish();
    }
    if (shape=="guide") {
        const bool truss=spec.has("truss"), gantry=truss || spec.has("gantry");
        const bool electronic=spec.has("electronic");
        float mid=gantry?0.f:roadside*spec.num("offset",.132f);
        for(float s : {-1.f,1.f}) {
            if (!gantry && s!=roadside) continue;
            const float x=s*.24f;
            panel(x,.15f,0,.012f,.283f,.012f,steel,Metal);
            if (truss) {
                panel(x,.15f,.033f,.012f,.283f,.012f,steel,Metal);
                if (nearView) for(int j=0;j<6;j++)
                    cable(parts,{x,.05f+.04f*j,j%2?.033f:0},{x,.09f+.04f*j,j%2?0:.033f},.005f,color(steel));
            }
        }
        panel(mid,.286f,0,gantry?.493f:.22f,.014f,.014f,steel,Metal);
        if (truss) {
            panel(0,.335f,0,.493f,.009f,.012f,steel,Metal);
            if (nearView) for(int j=0;j<12;j++)
                cable(parts,{-.24f+.04f*j,.286f,0},{-.20f+.04f*j,.335f,0},.005f,color(steel));
            if (spec.has("cameras")) {
                for(float x:{-.105f,.105f}) {
                    panel(x,.304f,.021f,.048f,.038f,.035f,spec.color("cameraColor",0xcdc8b7));
                    disc(x,.304f,.04f,.012f,black);
                }
                return finish();
            }
        }
        const float w=spec.num("boardWidth",gantry?.395f:.198f);
        panel(mid,.326f,.012f,w,.107f,.012f,steel,Metal);
        panel(mid,.326f,.02f,w-.009f,.098f,.005f,spec.color("board",0x146a48));
        for(float s : {-1.f,1.f}) {
            float x=mid+w*.181f*s;
            if (electronic) {
                for(int i=0;i<3;i++)
                    panel(x,.30f+i*.025f,.024f,w*.29f,.006f,.002f,i==0?spec.color("green",0x58bd6b):spec.color("amber",0xea9d38),Emissive);
            } else {
                panel(x,.311f,.024f,.006f,.042f,.002f,white);
                triangle(parts,{x-.013f,.331f,.025f},{x+.013f,.331f,.025f},{x,.353f,.025f},color(white));
                for(int k=0;k<3;++k)
                    panel(x+s*w*.162f,.304f+.022f*k,.024f,w*.164f,.006f,.002f,white);
            }
        }
        return finish();
    }
    if ((roadSign && desc->get_count()>4) || shape=="lights") {
        for(int k=0;k<4;++k) {
            if (way && !(way->get_ribi_unmasked()&(1<<k))) continue;
            yaw=(2-k)*1.5707963f;
            float x=roadside*spec.num("offset",.26f);
            panel(x,.129f,.254f,.011f,.25f,.011f,steel,Metal);
            panel(roadside*.18f,.25f,.254f,.167f,.009f,.009f,steel,Metal);
            panel(roadside*.092f,.242f,.254f,.111f,.041f,.018f,black);
            int phase=int(sign->get_state());
            int lit=(phase&1)!=(k&1)?2:phase>=2?1:0;
            for (int i=0;i<3;++i) {
                bool on=i==lit;
                disc(roadside*.092f+(i-1)*.034f,.242f,.264f,.012f,
                     on?(i==0?spec.color("green",0x34d394):i==1?yellow:spec.color("red",0xf13422))
                        :spec.color("dark",0x324040),on?Emissive:Paint,8);
            }
            finish();
            parts.clear();
        }
        return true;
    }
    bool end=desc->is_end_choose_signal() || spec.has("end");
    mirrored=!roadSign && sign->is_bidirectional();
    if (!end && (type==obj_t::signal || desc->is_signal_type() || groundSignal)) {
        const auto state=sign->get_state();
        const unsigned light=state==roadsign_t::STATE_GREEN?spec.color("green",0x59ee93):
                             state==roadsign_t::STATE_RED?spec.color("red",0xff3929):spec.color("amber",0xf6c92c);
        float x=roadside*spec.num("offset",sign->get_waytype()==narrowgauge_wt?.111f:.136f);
        if (groundSignal || spec.has("shortSignal")) {
            // A small ground marker keeps the actual signal aspect visible.
            panel(x,.057f,0,.015f,.069f,.012f,steel,Metal);
            panel(x,.088f,0,.025f,.026f,.014f,black);
            panel(x,.088f,.008f,.014f,.014f,.003f,light,Emissive);
            if (desc->is_choose_sign() || desc->is_pre_signal())
                panel(x,.066f,.003f,.021f,.009f,.01f,desc->is_choose_sign()?white:yellow);
            return finish();
        }
        if (spec.has("semaphore")) {
            panel(x,.146f,0,.009f,.25f,.009f,steel,Metal);
            float dy=state==roadsign_t::STATE_GREEN?-.038f:0;
            cable(parts,{x,.25f,.006f},{x+.064f*roadside,.25f+dy,.006f},.014f,color(spec.color("arm",0xd93822)));
            panel(x+.052f*roadside,.25f+.81f*dy,.008f,.009f,.016f,.005f,white);
            disc(x,.232f,.007f,.008f,light,Emissive,8);
            return finish();
        }
        bool three=desc->is_priority_signal() || desc->is_pre_signal() || desc->is_longblock_signal();
        panel(x,.126f,0,.008f,.229f,.008f,steel,Metal);
        panel(x,.227f,0,.035f,three?.093f:.069f,.024f,black);
        if (nearView) {
            panel(x,.049f,0,.026f,.037f,.026f,spec.color("foundation",0x9d9f99),Concrete);
            if (spec.has("ladder")) {
                panel(x+.024f*roadside,.106f,0,.004f,.154f,.005f,steel,Metal);
                for (int i=0;i<6;i++) panel(x+.012f*roadside,.057f+i*.019f,0,.025f,.003f,.005f,steel,Metal);
            }
            for (int i=0;i<(three?3:2);++i) {
                float y=.227f+(i-(three?1.f:.5f))*.025f;
                panel(x,y,0,.021f,.021f,.026f,spec.color("dark",0x394241));
                panel(x,y+.011f,0,.022f,.003f,.045f,black);
            }
        }
        float y=.227f;
        if (state!=roadsign_t::STATE_YELLOW)
            y+=(state==roadsign_t::STATE_GREEN ? 1.f : -1.f)*(three?.025f:.0125f);
        if (nearView) disc(x,y,.014f,.0085f,light,Emissive,8);
        else panel(x,y,.013f,.015f,.015f,.004f,light,Emissive);
        if (desc->is_choose_sign() || desc->is_longblock_signal() || desc->is_pre_signal())
            panel(x,.157f,0,.034f,.018f,.012f,desc->is_pre_signal()?yellow:desc->is_longblock_signal()?spec.color("longBlock",0x158971):white);
        return finish();
    }
    const bool parking=shape=="parking", barred=shape=="barred";
    if (!end && !parking && !barred && !desc->is_choose_sign() && !desc->is_single_way())
        return false;
    float x=roadside*spec.num("offset",roadSign?.244f:.133f);
    if (groundSignal && end) {
        panel(x,.057f,0,.016f,.069f,.012f,steel,Metal);
        panel(x,.088f,0,.025f,.025f,.016f,white);
        return finish();
    }
    panel(x,.106f,0,.009f,.191f,.009f,steel,Metal);
    if (barred) {
        disc(x,.189f,.007f,.036f,spec.color("board",0xc02420));
        panel(x,.189f,.009f,.048f,.012f,.003f,white);
        return finish();
    }
    panel(x,.189f,0,.065f,.066f,.008f,spec.color("board",end?0x333638:0x1762a2));
    if (parking) {
        panel(x-.014f,.189f,0,.008f,.047f,.011f,white);
        for(float y : {.19f,.208f})
            panel(x,y,0,.026f,.007f,.011f,white);
        panel(x+.014f,.199f,0,.008f,.022f,.011f,white);
    } else {
        for(float s : {-1.f,1.f})
            cable(parts,{x+s*.021f,.209f,.008f},{x-(end?s*.021f:0),.169f,.008f},.008f,color(white));
    }
    return finish();
}
