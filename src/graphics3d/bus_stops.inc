// Roadside sprites have independent front/back layers. Construct the
// stop in a local frame with +X on the foreground side of the street.
bool busStopMesh(Mesh &mesh, grund_t *g, const building_tile_desc_t *tile, Vec3 pos, float yaw) {
    const auto desc = tile->get_desc();
    if (desc->get_type()!=building_desc_t::generic_stop || desc->get_extra()!=road_wt)
        return false;
    const auto layout = tile->get_layout();
    const auto spec = platformStyle(desc->get_name(),layout);
    if (spec.kind!=PlatformKind::Bus) return false;
    const auto &design=rules("building",desc->get_name());
    const bool diagonal = gebaeude_t::get_diagonal_layout_ribi(layout)!=ribi_t::none;
    const bool detail = !allowLod || dot(pos-camera.eye,pos-camera.eye)<144;
    const bool arcade = spec.fit>=3 && spec.fit<=5;
    auto road = g->get_weg(road_wt);
    if (diagonal && road && !road->is_close_diagonal() && !g->has_two_same_waytype_ways()) {
        // At the ends of a diagonal the road curves into the next tile.
        const int bits = road->get_ribi_unmasked();
        if (ribi_t::is_bend(road->get_ribi_unmasked())) {
            const Vec3 centre{float(g->get_pos().x)+.5f,pos.y,float(g->get_pos().y)+.5f};
            const auto pose = roadBend(g,road).sample(centre,{0,0,bits&1 ? 1.f : -1.f},
                                                      {bits&2 ? 1.f : -1.f,0,0},.5f);
            pos = pose.position;
        }
    }
    Mesh local;
    auto part = [&](float x,float y,float z,float w,float h,float d,unsigned rgb,Surface mat=Concrete) {
        box(local,{x,y,z},{w,h,d},color(rgb),material(mat));
    };
    if (arcade) {
        part(0,.326f,0,1,.027f,1,design.color("shelterColor",spec.fit==4 ? 0x858782 : 0xc0bec4),Roof);
        for (float side : {-1.f,1.f})
            part(.489f*side,.341f,0,.022f,.026f,1,0xe1e0e6);
    }
    for (int side : {1,2}) if (spec.sides & side) {
        const float s = side==1 ? 1.f : -1.f;
        if (arcade) {
            part(s*.352f,.028f,0,.295f,.052f,1,design.color("platformColor",0xbab9b8));
            part(s*.489f,.183f,0,.021f,.267f,1,0xb5b3b9);
            part(s*.44f,.193f,0,.091f,.238f,1,0x525761,Window);
            if (spec.fit==5) part(s*.339f,.269f,0,.219f,.087f,1,0x666576,Glass);
            if (spec.fit==4) part(s*.391f,.194f,0,.014f,.041f,1,0x385383,Paint);
            for (int k=-2;k<=2;k++)
                part(s*.394f,.182f,.245f*float(k),.025f,.274f,.016f,0xe2dfe4);
            if (spec.fit==3) for (float end : {-.475f,.475f})
                part(s*.352f,.178f,end,.29f,.275f,.048f,0xd2cfd4);
            continue;
        }
        const float x = s*(diagonal ? design.num("busDiagonalOffset",.283f) : design.num("busOffset",.321f));
        const float length = diagonal ? design.num("busDiagonalLength",.31f) :
                                       design.num("busLength",spec.fit==2 ? .91f : .48f);
        part(x,.024f,0,design.num("busWidth",.147f),.029f,length,design.color("platformColor",0xb6b5ac));
        if (spec.fit==1 || spec.fit==2 || spec.fit==6) {
            part(x,.076f,0,.062f,.014f,.205f,design.color("seat",0x517582),Paint);
            part(x+s*.028f,.099f,0,.008f,.044f,.205f,design.color("backrest",0x547888),Paint);
            for (float z : {-.075f,.075f}) part(x,.054f,z,.034f,.032f,.014f,0x777875,Metal);
        }
        if (spec.fit==2) continue;
        if (spec.fit==1) {
            for (float z : {-.103f,.103f}) part(x+s*.054f,.125f,z,.009f,.182f,.009f,design.color("shelterPost",0x514223),Metal);
            part(x,.211f,0,.16f,.014f,.264f,0x413108,Metal);
            part(x,.221f,0,.165f,.007f,.267f,design.color("shelterColor",0x82611e),Roof);
        }
        if (spec.fit==6) part(x,.089f,.16f*s,.045f,.103f,.045f,0xc62f29,Paint);
        const float z = (spec.fit==0 ? -.042f : -.137f)*s;
        const float pole = x-s*design.num("stopPoleInset",.043f);
        part(pole,.107f,z,.007f,.142f,.007f,0xf3f3ed,Metal);
        part(pole,.111f,z,.009f,.059f,.036f,0xe2e4e1,Paint);
        if (!detail) {
            part(pole,.184f,z,.009f,.047f,.047f,design.color("stopSign",0x3678b0),Paint);
            continue;
        }
        for (float face : {-.005f,.005f}) {
            Vec3 c{pole+face,.184f,z};
            auto rim=[&](int i) {
                float a=float(i)*.523598776f;
                return c+Vec3{0,.024f*std::cos(a),.024f*std::sin(a)};
            };
            for(int i=0;i<12;++i)
                triangle(local,c,rim(face>0?i:i+1),rim(face>0?i+1:i),color(design.color("stopSign",0x377ac1)),material(Paint));
            part(pole+face*1.2f,.184f,z,.001f,.005f,.028f,0xf3f5f3,Paint);
        }
    }
    append(mesh,local,pos,{1,design.num("busHeightScale",1),1},yaw);
    return true;
}
