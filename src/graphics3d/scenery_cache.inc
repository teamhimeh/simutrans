// A tile may be edited while paused. Compare its ground, static objects,
// native way images and signal aspects on the usual rolling refresh. A train
// entering or leaving the block must not cause a new mesh upload.
uint64_t blockSignature(int x0,int z0,int x1,int z1) {
    uint64_t h=14695981039346656037ull;
    auto add=[&](uint64_t n){ h=(h^n)*1099511628211ull; };
    for (int z=z0; z<z1; ++z) for (int x=x0; x<x1; ++x) {
        auto plan=map->access(koord(x,z));
        add(plan->get_climate());
        for (unsigned i=0;i<plan->get_boden_count();++i) {
            auto g=plan->get_boden_bei(i);
            add(uintptr_t(g));
            add(g->get_image()); add(g->get_hoehe());
            add(g->get_grund_hang()); add(g->get_weg_hang());
            add(g->is_halt());
            for (int k=0;k<g->get_top();++k) {
                auto o=g->obj_bei(k);
                if (!o || o->get_typ()>=64 || o->get_typ()==obj_t::zeiger) continue;
                add(uintptr_t(o));
                // Animated 2D building sprites share their 3D shape. Track
                // both building tiles below instead of the sprite frame.
                if (o->get_typ()!=obj_t::gebaeude) add(o->get_image());
                switch(o->get_typ()) {
                case obj_t::bahndepot: case obj_t::strassendepot: case obj_t::schiffdepot:
                case obj_t::airdepot: case obj_t::monoraildepot: case obj_t::tramdepot:
                case obj_t::maglevdepot: case obj_t::narrowgaugedepot:
                case obj_t::gebaeude: {
                    auto b=static_cast<gebaeude_t *>(o);
                    add(uintptr_t(b->get_tile()));
                    add(uintptr_t(b->get_tile2()));
                    if (pakSprites) {
                        add(b->get_season());
                        add(display_get_player_ramps(b->get_owner_nr()));
                    }
                    break;
                }
                case obj_t::way: {
                    auto w=static_cast<weg_t *>(o);
                    add(uintptr_t(w->get_desc())); add(w->get_ribi_unmasked());
                    add(w->get_ribi()); add(w->get_switch_image_nr()); add(w->hat_gehweg());
                    break;
                }
                case obj_t::wayobj: add(static_cast<wayobj_t *>(o)->get_dir()); break;
                case obj_t::roadsign:
                case obj_t::signal: {
                    auto sign=static_cast<roadsign_t *>(o);
                    add(sign->get_state()); add(sign->get_dir());
                    break;
                }
                case obj_t::crossing: {
                    auto c=static_cast<crossing_t *>(o);
                    if (c->get_logic()) add(c->get_state());
                    break;
                }
                default: break;
                }
            }
        }
    }
    return h;
}
