// Included in the presentation adapter after wayGeometry and pak style lookup.
int platformBits(const grund_t *g, const weg_t *way, uint8 layout) {
    const auto leg = gebaeude_t::get_diagonal_layout_ribi(layout);
    const int bits = leg ? int(leg) : wayGeometry(g,way).bits;
    return bits==15 || !bits ? ((layout&1) ? 10 : 5) : bits;
}

unsigned boardingSides(const vehicle_t *v, Vec3 modelX) {
    const auto wt = v->get_waytype();
    // Only one side of a bus has movable door faces. That side depends
    // on the vehicle's country of origin, not on the current lane.
    if (wt==road_wt) return 3;
    auto g = map->lookup(v->get_pos());
    if (!g || !v->get_convoi()->is_staying_at(g->get_halt())) return 0;
    if (wt==air_wt) return 2; // The passenger boarding door is on the left.
    if (wt==water_wt) {
        Quay quay;
        // Evaluate the adjoining shore once on arrival, not per frame.
        const auto pos = g->get_pos().get_2d();
        for (int dx=-2; dx<=2; ++dx) for (int dz=-2; dz<=2; ++dz) {
            if (!dx && !dz) continue;
            auto bank = map->lookup_kartenboden(pos+koord(sint16(dx),sint16(dz)));
            if (!bank || bank->is_water()) continue;
            quay.consider({float(dx),0,float(dz)},modelX,bank->get_halt()==g->get_halt());
        }
        return quay.side();
    }
    const auto leg = v->get_current_corner_set();
    const auto building = g->find<gebaeude_t>();
    const auto tile = building ? building->get_tile_toward(leg) : nullptr;
    if (!tile) return 0;
    const auto layout = tile->get_layout();
    const auto style = platformStyle(tile->get_desc()->get_name(),layout);
    if (!boardingPlatform(style, gebaeude_t::get_diagonal_layout_ribi(layout), leg,
                          tile->get_desc()->get_enabled() & 1)) return 0;
    const auto way = g->get_weg(wt==tram_wt ? track_wt : wt,leg);
    if (!way) return 0;
    if (!style.sides) return 3;
    return doorSides(style.sides, platformBits(g, way, layout), modelX);
}

bool railPlatformMesh(Mesh &mesh, grund_t *g, const building_tile_desc_t *tile) {
    if (!tile || tile->get_desc()->get_type()!=building_desc_t::generic_stop)
        return false;
    const auto layout = tile->get_layout();
    const auto style = platformStyle(tile->get_desc()->get_name(),layout);
    if (style.kind==PlatformKind::Default || style.kind==PlatformKind::Bus)
        return false;
    const auto &design=rules("building",tile->get_desc()->get_name());
    auto way = g->get_weg_nr(0);
    if (style.kind==PlatformKind::Canopy) {
        const auto p = g->get_pos();
        const Vec3 mid{float(p.x)+.5f, surface(g,.5f,.5f,true), float(p.y)+.5f};
        const bool frame = way && raisedWay(g) &&
            rules("way",way->get_desc()->get_name()).has("frameSupport");
        platformCanopy(mesh, mid, style.sides, layout&1, frame,
                       !allowLod || dot(mid-camera.eye,mid-camera.eye)<81, design);
        return true;
    }
    if (!way || !railGeometry(way))
        way=g->get_weg_nr(1);
    if (!way || !railGeometry(way))
        return false;
    const auto pos = g->get_pos();
    const Vec3 base{float(pos.x),surface(g,.5f,.5f,true),float(pos.y)};
    const auto delta=base+Vec3{.5f,0,.5f}-camera.eye;
    const bool detail = !allowLod || dot(delta,delta)<81;
    const int bits = platformBits(g,way,layout);
    const bool paired=way->is_close_diagonal() || g->has_two_same_waytype_ways();
    const auto wt=way->get_waytype();
    const float deck = design.num("platformHeight",wt==monorail_wt ? .133f : wt==maglev_wt ? .118f : .083f);
    for (int side : {1,2}) if (style.sides&side) {
        platformDeck(mesh,base,style,bits,side,paired,deck,detail,layout,design);
        if (style.kind==PlatformKind::Footbridge)
            platformStairs(mesh,base,bits,side,deck,tile->get_desc()->get_name(),layout,detail);
    }
    return true;
}
