// Included by sim3d.cc. The simulation advances an anchor by the preceding
// car's length. In physical coordinates this anchor is a quarter tile behind
// the leading end. Follow the route in either direction from that point.
bool railBogie(vehicle_t *v, float offset, Vec3 &sample) {
    auto direction=v->get_direction();
    auto exit=ribi_t::is_single(direction) ? direction : v->get_90direction();
    if (!ribi_t::is_single(exit) || !(direction&exit)) return false;
    auto entry=direction==exit ? exit : ribi_t::ribi(direction&~exit);
    if (!ribi_t::is_single(entry)) return false;
    auto p=v->get_pos();
    const auto route=v->get_convoi()->get_route();
    // route_t::at takes a 16-bit index, while get_count is 32-bit.
    if (route->get_count()>65536u) return false;
    int index=int(v->get_route_index())-1;
    const int count=int(route->get_count());
    const auto at=[route](int n) { return route->at(uint16(n)); };
    const auto steps=[&]() -> float {
        return entry==exit ? VEHICLE_STEPS_PER_TILE : vehicle_base_t::get_diagonal_vehicle_steps_per_tile();
    };
    float s=v->get_steps()+offset*VEHICLE_STEPS_PER_TILE;
    // Sample the actual leg of a slip or turnout, even when an axle
    // crosses onto a different tile. Don't follow a stale reroute.
    while (s<0 || s>steps()) {
        if (index<0 || index>=count || at(index)!=p) break;
        const bool ahead=s>0;
        const int i=index+(ahead?1:-1);
        if (i<0 || i>=count) break;
        auto in=i>0 ? ribi_type(at(i-1),at(i)) : entry;
        auto out=i+1<count ? ribi_type(at(i),at(i+1)) : exit;
        if (!ribi_t::is_single(in) || !ribi_t::is_single(out) ||
            in==ribi_t::backward(out) || (ahead ? in!=exit : out!=entry)) break;
        if (ahead) s-=steps();
        entry=in;
        exit=out;
        index=i;
        p=at(i);
        if (!ahead) s+=steps();
    }
    const auto wt=v->get_waytype();
    auto g=map->lookup(p);
    if (!g || !g->get_weg(wt==tram_wt ? track_wt : wt,exit)) return false;
    const float progress=std::clamp(s,0.f,steps());
    const auto a=travelDirection(entry), b=travelDirection(exit);
    const Vec3 center{p.x+.5f,0,p.y+.5f};
    const auto pos=center-a*.5f+(a+b)*(.5f*progress/steps());
    const auto pose=railCourse(g,wt,ribi_t::ribi(entry|exit),exit,pos,0.f);
    // Beyond a terminus continue along the final tangent.
    sample=pose.position+normalize(pose.forward)*((s-progress)/VEHICLE_STEPS_PER_TILE);
    const float deck=wt==monorail_wt ? .09f : wt==maglev_wt ? .075f : railSurface;
    sample.y=surface(g,std::clamp(sample.x-p.x,0.f,1.f),std::clamp(sample.z-p.y,0.f,1.f),true)+deck;
    return true;
}

// Opt in per registered vehicle. A mixed consist, an absent route or a train
// still entering the world keeps the existing sprite-compatible placement.
bool coupledFrame(convoi_t *cnv,RailFrame &frame) {
    const auto count=cnv->get_vehicle_count();
    std::vector<RailCoupled> train;
    train.reserve(count);
    for (uint16 i=0;i<count;++i) {
        auto v=cnv->get_vehikel(i);
        const auto desc=v->get_desc();
        const auto name=desc->get_name();
        const auto &style=rules("vehicle",name);
        const float front=style.num("railFront",-1.f);
        const float length=modelLength(desc);
        if (front<0 || front>2 || !pakHasModel(name)) return false;
        const float half=length*std::clamp(style.num("bogieInset",.34f),.05f,.49f);
        Vec3 a,b;
        const float center=.25f-.5f*length;
        if (!railBogie(v,center-half,a) || !railBogie(v,center+half,b)) return false;
        const Vec3 base{b.x-a.x,0,b.z-a.z};
        const float span=std::sqrt(dot(base,base));
        if (span<.01f) return false;
        train.push_back({{(a+b)*.5f,normalize(base),(b.y-a.y)/span},length,front});
    }
    if (!coupleRail(train,cnv->is_reversed())) return false;
    for (uint16 i=0;i<count;++i) {
        const auto &pose=train[i].body;
        frame.cars.push_back({cnv->get_vehikel(i),pose.position,pose.forward,pose.rise});
    }
    return true;
}
using RailFrames=std::unordered_map<convoi_t *,RailFrame>;
