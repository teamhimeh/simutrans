// Render actual smoke events, including the simulation's emission timing,
// wind, pause and expiry. A pack opts in with an @smoke/<descriptor> mesh
// and a smokeSource rule for each chimney or vehicle, in tile units.
InstanceList plumes;
void emitPlume(const wolke_t *cloud,grund_t *g) {
    const char *id=cloud->get_render_cloud();
    if (!id) return;
    auto it=assets.find(std::string("@smoke/")+id);
    if (it==assets.end()) return;
    const auto &cloudStyle=rules("smoke",id);
    const auto p=cloud->get_pos();
    Vec3 origin{p.x+.5f,0,p.y+.5f};
    Vec3 forward{};
    const char *emitter=nullptr;
    float rotation=0;
    const auto &source=cloud->get_render_source();
    if (auto desc=source.vehicle) {
        emitter=desc->get_name();
        const auto way=desc->get_waytype();
        const auto dir=ribi_t::ribi(source.direction);
        const auto exit=ribi_t::is_single(dir)?dir:ribi_t::ribi(source.exit);
        const auto entry=dir==exit?dir:ribi_t::ribi(dir&~exit);
        if (!ribi_t::is_single(exit) || !ribi_t::is_single(entry)) return;
        const auto heading=travelDirection(dir);
        const auto a=origin-travelDirection(entry)*.5f;
        origin=roadProgress(a,heading,source.steps,VEHICLE_STEPS_PER_TILE,
                            vehicle_base_t::get_diagonal_vehicle_steps_per_tile());
        forward=normalize(heading);
        float deck=.035f;
        if (railVehicleType(way)) {
            const float length=modelLength(desc);
            const auto pose=railCourse(g,way,dir,exit,origin,length);
            forward=normalize(pose.forward);
            origin=pose.position+forward*(.25f-length*.5f);
            deck=way==monorail_wt?.09f:way==maglev_wt?.075f:railSurface;
        }
        if (way==road_wt) {
            const auto pose=roadPose(origin,{p.x+.5f,0,p.y+.5f},heading,travelDirection(exit),
                                     map->get_settings().is_drive_left(),0,roadBend(g,g->get_weg(road_wt,exit)));
            origin=pose.position;
            forward=pose.forward;
            deck=roadSurface;
        }
        origin.y=seatSurface(g,way,origin)+deck;
        rotation=std::atan2(forward.x,forward.z)+(source.reverse?3.14159265f:0.f);
    } else {
        const auto b=g->find<gebaeude_t>();
        if (!b || !b->get_tile()) return;
        const auto tile=b->get_tile();
        const auto factory=tile->get_desc();
        if (hiddenBuilding(g,b,factory->get_area()>1 && buildingModel(tile).whole)) return;
        emitter=factory->get_name();
        const auto size=factory->get_size(tile->get_layout());
        const auto offset=tile->get_offset();
        origin.x+=(size.x-1)*.5f-offset.x;
        origin.z+=(size.y-1)*.5f-offset.y;
        origin.y=buildingGround(g,factory,true)+.01f;
        rotation=(tile->get_layout()%4)*1.57079633f;
    }
    const auto &style=rules("smokeSource",emitter);
    if (style.get("height").empty()) return;
    const auto &asset=it->second;
    const auto &shape=*asset.geometry;
    const auto age=std::clamp(cloud->get_render_age(),0.f,1.f);
    const float growth=1+age*(std::clamp(cloudStyle.num("growth",2.f),.25f,8.f)-1);
    const float first=cloudStyle.num("opacity",.9f),last=cloudStyle.num("endOpacity",.18f);
    const float fraction=cloudStyle.is("thin","dark") ? age*age : age;
    const float alpha=std::clamp(first+(last-first)*fraction,0.f,1.f)*std::min(1.f,10*(1-age));
    const auto scale=asset.fit({growth,growth,growth},0,shape.width,shape.depth);
    const float drift=(cloud->get_xoff()-source.xoff)/64.f;
    // In the isometric projection one tile of height spans 64*sqrt(3/8) pixels.
    origin=origin+Vec3{drift,cloud->get_render_lift()*.02551552f,-drift};
    InstancePose root(origin,{1,1,1},rotation);
    if (source.vehicle && source.vehicle->get_waytype()!=water_wt &&
        source.vehicle->get_waytype()!=air_wt)
        root.tilt(origin,forward,vehicleGrade(g,forward));
    const int count=style.has("twin")?2:1;
    for (int i=0;i<count;++i) {
        const Vec3 pos=root.point({style.num("x")*(i?-1.f:1.f),style.num("height"),style.num("z")});
        const bool farModel=dot(pos-camera.eye,pos-camera.eye)>100 && shape.lod && !shape.lod->empty();
        const auto &mesh=farModel?*shape.lod:*shape.mesh;
        if (mesh.empty()) continue;
        InstancePose pose(pos,scale,asset.rotation+float(hash(p.x,p.y)&255)*.02454f+age*.82f);
        pose.tintWeight=-alpha; // negative denotes a translucent volume in the instance shader
        if (alpha>0) instances.place(plumes,mesh,pose);
    }
}

void drawPlumes(const Mat4 &vp) {
    plumes.erase(std::remove_if(plumes.begin(),plumes.end(),
        [&](const Placement &p){return !p.bounds.visible(vp);}),plumes.end());
    if (plumes.empty()) return;
    const auto forward=camera.forward();
    std::sort(plumes.begin(),plumes.end(),[&](const Placement &a,const Placement &b) {
        return dot(a.pose.offset-camera.eye,forward)>dot(b.pose.offset-camera.eye,forward);
    });
    // Blend only radiance; leave the opaque scene's normals and depth intact.
    const GLenum targets[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
    glDrawBuffers(1,targets);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    instances.flush(sceneProgram,&plumes);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDrawBuffers(2,targets);
}
