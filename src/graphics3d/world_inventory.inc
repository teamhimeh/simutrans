// Opt-in diagnostics for a local conversion. A normal session never walks the
// whole world. Count the resolved descriptors, including hidden layers, after
// native replacement/compatibility and before any camera-dependent culling.
void writeWorldInventory() {
    if (!std::getenv("SIM3D_WORLD_INVENTORY"))
        return;
    struct Used {
        uint32 count = 0;
        koord3d sample;
    };
    std::map<std::string, std::map<std::string, Used>> entries;
    struct GeometryCount {
        uint32 count=0,diagonal=0,close=0,junction=0,special=0;
        koord3d example, fork;
    };
    std::map<std::pair<std::string,std::string>, GeometryCount> usage;
    auto shape = [&](const char *kind,const char *id,weg_t *w,ribi_t::ribi bits,koord3d pos) {
        auto &r=usage[{kind,id}];
        ++r.count;
        if (!w) return;
        const bool close=w->is_close_diagonal();
        if (close) ++r.close;
        if (close || w->calc_diagonal()) {
            if (!r.diagonal++) r.example=pos;
        }
        if (ribi_t::is_threeway(bits) || bits==15) {
            if (!r.junction++ || (w->get_switch_image_nr() && !r.special)) r.fork=pos;
            if (w->get_switch_image_nr()) ++r.special;
        }
    };
    auto record = [&](const char *kind, const char *id, koord3d p) {
        auto &used = entries[kind][id ? id : ""];
        if (!used.count++)
            used.sample = p;
    };
    for (auto c : map->convoys()) {
        if (!c.is_bound())
            continue;
        for (int i = 0; i < c->get_vehicle_count(); ++i) {
            auto v = c->get_vehikel(i);
            record("vehicle", v->get_desc()->get_name(), v->get_pos());
        }
    }
    for (int z = 0; z < knownY; ++z)
        for (int x = 0; x < knownX; ++x) {
            auto plan = map->access(koord(x, z));
            for (int layer = 0; layer < plan->get_boden_count(); ++layer) {
                auto g = plan->get_boden_bei(layer);
                const auto p = g->get_pos();
                auto add = [&](const char *kind, auto d) {
                    if (d) record(kind, d->get_name(), p);
                };
                for (int i = 0; i < g->get_top(); ++i) {
                    auto obj = g->obj_bei(i);
                    if (!obj) continue;
                    auto type = obj->get_typ();
                    switch (type) {
                    case obj_t::way: {
                        auto w=static_cast<weg_t *>(obj);
                        add("way",w->get_desc());
                        if (w->get_desc()) shape("way",w->get_desc()->get_name(),w,w->get_ribi_unmasked(),p);
                        break;
                    }
                    case obj_t::wayobj: {
                        auto wo=static_cast<wayobj_t *>(obj);
                        add("wayobject",wo->get_desc());
                        auto wt=wo->get_waytype();
                        auto w=g->get_weg(wt==tram_wt?track_wt:wt,wo->get_dir());
                        if (wo->get_desc()) shape("wayobject",wo->get_desc()->get_name(),w,wo->get_dir(),p);
                        break;
                    }
                    case obj_t::signal:
                    case obj_t::roadsign: add("roadsign", static_cast<roadsign_t *>(obj)->get_desc()); break;
                    case obj_t::bruecke: add("bridge", static_cast<bruecke_t *>(obj)->get_desc()); break;
                    case obj_t::pillar: add("pillar", static_cast<pillar_t *>(obj)->get_desc()); break;
                    case obj_t::tunnel: add("tunnel", static_cast<tunnel_t *>(obj)->get_desc()); break;
                    case obj_t::baum: add("tree", static_cast<baum_t *>(obj)->get_desc()); break;
                    case obj_t::leitung:
                    case obj_t::pumpe:
                    case obj_t::senke: add("power", static_cast<leitung_t *>(obj)->get_desc()); break;
                    case obj_t::crossing: add("crossing", static_cast<crossing_t *>(obj)->get_desc()); break;
                    case obj_t::field: add("field", static_cast<field_t *>(obj)->get_desc()); break;
                    case obj_t::groundobj: add("groundobj", static_cast<groundobj_t *>(obj)->get_desc()); break;
                    case obj_t::pedestrian: add("pedestrian", static_cast<pedestrian_t *>(obj)->get_desc()); break;
                    case obj_t::road_user:
                        if (auto car = dynamic_cast<private_car_t *>(obj))
                            add("citycar", car->get_desc());
                        break;
                    case obj_t::movingobj: add("movingobj", static_cast<movingobj_t *>(obj)->get_desc()); break;
                    default:
                        if (auto b = dynamic_cast<gebaeude_t *>(obj)) {
                            if (b->get_tile()) add("building", b->get_tile()->get_desc());
                        } else if (type < 64 && type != obj_t::label && type != obj_t::zeiger &&
                                   type != obj_t::wolke && type != obj_t::sync_wolke && type != obj_t::async_wolke) {
                            record("other", obj->get_name(), p);
                        }
                    }
                }
            }
        }
    std::ofstream log(std::filesystem::u8path(env_t::user_dir) / "way-check.tsv");
    log << "type\tname\tcount\tdiagonal\tclose\tjunction\tspecial\tdiag_sample\tjunction_sample\n";
    for (const auto &[key,r]:usage) {
        log << key.first << '\t' << key.second << '\t' << r.count << '\t' << r.diagonal
            << '\t' << r.close << '\t' << r.junction << '\t' << r.special << '\t';
        if (r.diagonal) log << r.example.x << ',' << r.example.y << ',' << int(r.example.z);
        log << '\t';
        if (r.junction) log << r.fork.x << ',' << r.fork.y << ',' << int(r.fork.z);
        log << '\n';
    }
    std::ofstream file(std::filesystem::u8path(env_t::user_dir) / "world-inventory.tsv");
    file << "type\tname\tcount\tx\ty\tz\n";
    for (const auto &[kind, names] : entries)
        for (const auto &[id, used] : names)
            file << kind << '\t' << id << '\t' << used.count << '\t' << used.sample.x << '\t'
                 << used.sample.y << '\t' << int(used.sample.z) << '\n';
}
