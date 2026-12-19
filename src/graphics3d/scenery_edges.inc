// The graphic's orientation is map-relative and independent of camera yaw.
void scenicSlope(Mesh &mesh,const grund_t *g,std::string_view name,int bits,bool detail) {
    const auto &spec=rules("way",name);
    const bool back=spec.has("edgeBack")!=spec.has("invertSlope");
    const bool straight=spec.has("straightSlope"), diagonal=spec.has("diagonalSlope");
    const bool half=spec.has("halfSlope");
    const float h=crossingHeight*spec.num("slopeHeight",1.f);
    // Elevated graphics start one clearance below their invisible way.
    Vec3 base[4];
    corners(g,base,true);
    if(!g->ist_karten_boden()) for(auto &v:base) v.y-=crossingHeight;
    if (!straight && !spec.has("straightEnds")) {
        // Some end slots repeat the corresponding corner
        // graphic, not a half length straight. Order is N, E, S, W.
        if(bits==1) bits=back?3:9;
        else if(bits==2) bits=back?6:3;
        else if(bits==4) bits=back?6:12;
        else if(bits==8) bits=back?12:9;
    }
    const bool corner=!straight && (bits==3 || bits==6 || bits==9 || bits==12);
    const bool ns=(bits&5)!=0;
    // Mirrored halves of an alternating diagonal share a constant-height
    // ridge. Ordinary elbows instead fold along the other diagonal.
    auto level=[&](float x,float z) {
        float lift=ns ? x:z;
        if(corner) {
            const float dx=(bits&2)?1-x:x, dz=(bits&4)?1-z:z;
            lift=diagonal ? std::min(1.f,dx+dz) : std::max(dx,dz);
            if(bits&4) lift=1-lift;
        }
        if(!back) lift=1-lift;
        return half ? std::max(0.f,2*lift-1) : lift;
    };
    auto point=[&](float x,float z) {
        const float a=base[0].y*(1-x)+base[1].y*x, b=base[3].y*(1-x)+base[2].y*x;
        return Vec3{base[0].x+x,a*(1-z)+b*z+.005f+level(x,z)*h,base[0].z+z};
    };
    const bool green=spec.has("vegetatedSlope"), grooves=spec.has("grooves");
    const bool anchors=spec.has("anchors");
    const int n=half ? 2:1;
    const float step=1.f/float(n);
    const bool flip=corner && ((bits==6 || bits==9)==diagonal);
    const unsigned face=spec.color("slopeColor",0xa3a49e);
    for(int i=0;i<n;i++) for(int j=0;j<n;j++) {
        const float x=float(i)*step,z=float(j)*step,x1=x+step,z1=z+step;
        const Vec3 a=point(x,z),b=point(x,z1),c=point(x1,z1),d=point(x1,z);
        auto panel=[&](Vec3 u,Vec3 v,Vec3 w) {
            const bool cap=corner && diagonal && std::abs(u.y-v.y)+std::abs(v.y-w.y)<.0001f;
            if(cap && std::abs(u.y-base[0].y)<.006f) return;
            triangle(mesh,u,v,w,color(cap?spec.color("slopeCap",0x778564):face),material(cap||green?Grass:Concrete));
        };
        if(flip) { panel(a,b,d); panel(d,b,c); }
        else { panel(a,b,c); panel(a,c,d); }
    }
    // Close exposed ends without a second wall on the common edge between
    // neighbouring tiles in the same run.
    for(int k=0;k<4;k++) {
        if(bits&(1<<k)) continue;
        auto edge=[&](float t) {
            return k==0 ? point(t,0):k==1 ? point(1,t):k==2 ? point(1-t,1):point(0,1-t);
        };
        auto foot=[&](float t){return base[k].y*(1-t)+base[(k+1)%4].y*t;};
        for(int i=0;i<n;i++) {
            const float a=float(i)*step,b=a+step;
            retainingWall(mesh,edge(a),edge(b),foot(a),foot(b),color(0x868b84));
        }
    }
    if(!detail) return;
    // Trace the grid on the same piecewise planar surface. Split the
    // joints at each fold so that none bridge over a concave corner.
    const int cells=std::clamp(spec.integer("slopeCells",4),1,32);
    const unsigned seam=spec.color("jointColor",0xc4c4b9);
    const float w=spec.num("jointWidth",.008f);
    for(int axis=0;axis<2;axis++) {
        if(grooves && !corner && bool(axis)!=ns) continue;
        for(int i=1;i<cells;i++) {
            const float u=float(i)/float(cells);
            const int steps=corner?cells:1;
            for(int j=0;j<steps;j++) {
                const float a=float(j)/float(steps),b=float(j+1)/float(steps);
                auto at=[&](float s,float t){return (axis?point(s,t):point(t,s))+Vec3{0,.002f,0};};
                const Vec3 p=at(u-w,a),q=at(u+w,a),r=at(u+w,b),s=at(u-w,b);
                if(std::abs(p.y-r.y)+std::abs(q.y-s.y)<.0001f && (corner || half)) continue;
                if(axis) quad(mesh,p,s,r,q,color(seam),material(Concrete));
                else quad(mesh,p,q,r,s,color(seam),material(Concrete));
            }
        }
    }
    if(anchors) for(int i=0;i<4;i++) for(int j=0;j<4;j++) {
        const float x=(float(i)+.5f)*.25f,z=(float(j)+.5f)*.25f;
        if(level(x,z)>0 && level(x,z)<1)
            box(mesh,point(x,z),{.052f,.04f,.052f},color(0x757873),material(Metal));
    }
}

// Way-shaped decorations share the rail/road edge midpoints. A normal
// elbow uses two legs, a true diagonal uses one chord, and a T has three legs.
void scenicEdge(Mesh &mesh,const grund_t *g,const WayGeometry &geo,Vec3 center,
                std::string_view kind,std::string_view name,bool detail) {
    const auto &spec=rules("way",name);
    const bool block=spec.has("blockWall");
    if (kind=="retaining" && !block) {
        scenicSlope(mesh,g,name,geo.bits,detail);
        return;
    }
    const bool posts=kind=="median", noise=kind=="noise", cage=spec.has("meshFence");
    const bool back=spec.has("edgeBack");
    auto point=[&](Vec3 local) {
        return Vec3{float(g->get_pos().x)+local.x,surface(g,local.x,local.z,true),
                    float(g->get_pos().y)+local.z};
    };
    if(noise || cage) {
        quad(mesh,point({0,0,0})+Vec3{0,.01f,0},point({0,0,1})+Vec3{0,.01f,0},
             point({1,0,1})+Vec3{0,.01f,0},point({1,0,0})+Vec3{0,.01f,0},
             color(noise?0x658849:0xb9ac97),material(noise?Grass:Gravel));
    }
    const bool diagonal=geo.center.x!=.5f;
    const bool elbow=geo.bits==3 || geo.bits==6 || geo.bits==9 || geo.bits==12;
    int first=0;
    while(first<3 && !(geo.bits&(1<<first))) ++first;
    for(int k=0;k<4;k++) if(geo.bits&(1<<k)) {
        const auto dir=geo.outward(k), side=cross(dir,{0,1,0});
        const auto end=point(WayGeometry::edge(k));
        WaySpan path{center,end,side,side};
        const float sign=float(EdgePair{1,-1}.at(side));
        if(posts) {
            const int count=std::clamp(spec.integer("postsPerArm",2),1,16);
            const float height=spec.num("postHeight",.042f);
            const float offset=(back?-1.f:1.f)*sign*spec.num("postOffset",.094f);
            const auto postColor=spec.color("postColor",0xd94e27);
            for(int i=0;i<count;++i) {
                const Vec3 p=path.at((float(i)+.5f)/float(count),offset,roadSurface);
                box(mesh,p+Vec3{0,height*.5f,0},{.009f,height,.009f},color(postColor),material(Paint));
                if(detail) for(float y:{.024f,.035f})
                    box(mesh,p+Vec3{0,y*height/.042f,0},{.0096f,.005f,.0096f},color(0xfff6e2),material(Paint));
            }
            continue;
        }
        if(noise) {
            // In a bend the panel turns into the middle of the lawn. Avoid
            // displacing the inside of a diagonal through an adjacent lot.
            const float offset=elbow ? (diagonal?spec.num("noiseDiagonal",.134f):.0f) :
                                       spec.num("noiseOffset",.416f);
            const float wall=-sign*offset;
            for(float edge:{-.01f,.01f})
                path.band(mesh,wall+edge,wall+edge,.01f,.193f,edge<0?spec.color("noiseBack",0x878888):spec.color("noiseFront",0xb2b3ae),Concrete);
            path.flat(mesh,wall,.022f,.193f,0xc3c5bd,Concrete);
            if(detail) for(float y:{.057f,.102f,.147f})
                path.band(mesh,wall+sign*.011f,wall+sign*.011f,y,y+.006f,0x6e7778,Metal);
            box(mesh,path.at(.5f,wall,.105f),{.026f,.19f,.026f},color(0xb4b7b1),material(Metal));
            const float fence=sign*(elbow?.19f:.47f);
            for(float y:{.053f,.091f}) path.band(mesh,fence,fence,y,y+.008f,0xb8c2ab,Metal);
            box(mesh,path.at(.5f,fence,.055f),{.011f,.097f,.011f},color(0xb8c2ab),material(Metal));
            for(float t:{.25f,.75f}) {
                auto p=path.at(t,wall+sign*.125f,.012f);
                cone(mesh,p,.073f,.089f,color(t<.5f?0x365b27:0x517534),detail?8:5);
            }
            continue;
        }
        if(block) {
            for(float s:{-1.f,1.f}) {
                path.band(mesh,s*.012f,s*.012f,0,.116f,spec.color("wallColor",0x9da09c),Concrete);
                if(detail) for(float y:{.029f,.058f,.087f})
                    path.band(mesh,s*.0125f,s*.0125f,y,y+.002f,0x767772,Concrete);
            }
            path.flat(mesh,0,.029f,.117f,0xbabcb7,Concrete);
        } else {
            // Mesh screens use the same dithered coverage as transparent noise walls.
            const float offset=cage ? sign*(back?-1.f:1.f)*spec.num("fenceOffset",.472f):0;
            const auto start=mesh.size();
            path.band(mesh,offset,offset,.014f,.131f,spec.color("fenceColor",0x33764a),Metal);
            for(auto i=start;i<mesh.size();i++) mesh[i].mat.x=-1.f-mesh[i].mat.x;
            for(float y:{.014f,.127f}) path.flat(mesh,offset,.008f,y,0x395c49,Metal);
            for(float t:{.25f,.75f})
                box(mesh,path.at(t,offset,.066f),{.008f,.132f,.008f},color(0x3a6046),material(Metal));
            if (cage && k==first && !spec.has("fenceBox")) {
                const bool deck=spec.has("fenceDeck");
                const auto axis=normalize(cross(side,{0,1,0}));
                const Vec3 pos=center+side*(sign*(back?-.28f:.28f));
                const float h=spec.num("fenceSupportHeight",.234f);
                box(mesh,pos+Vec3{0,h*.5f,0},{.118f,h,.118f},color(0xc1c1bc),material(Concrete));
                if (deck) {
                    const WaySpan span{pos-axis*.5f,pos+axis*.5f,side,side};
                    span.flat(mesh,0,.43f,h+.049f,0xdadad8,Concrete);
                    for (float t:{-.215f,.215f})
                        beamFace(mesh,span,t,h,h+.049f,0xc3c3c1,Concrete);
                } else box(mesh,pos+Vec3{0,h,0},{.126f,.012f,.126f},color(0x444443),material(Metal));
            } else if(cage && k==first) {
                const auto mid=path.at(.4f,offset,.108f);
                box(mesh,mid,{.12f,.202f,.12f},color(0x378477),material(Metal));
                box(mesh,mid+Vec3{0,.101f,0},{.106f,.006f,.106f},color(0x28423d));
            }
        }
    }
}
