// bruecke_t::calc_image puts the background on the first way. The front
// stays on the bridge itself. Using those IDs also respects old pak image
// fallback, seasons, start tiles, double-height pieces and map rotation.
void pakBridgeArt(Mesh &mesh, const grund_t *g, PakCache::BridgePart part,
                  image_id back, image_id front, int player, bool ns, int frame, float base,
                  float scale=1) {
    if (back==IMG_EMPTY && front==IMG_EMPTY) return;
    const int raster=get_base_tile_raster_width();
    const int stepPixels=tile_raster_scale_y(TILE_HEIGHT_STEP,raster);
    if (raster<4 || stepPixels<=0) return;
    auto [it,fresh]=pakCache.bridgeArt.try_emplace(PakCache::BridgeKey{
        part,back,front,display_get_player_ramps(player),ns,frame});
    if (fresh) {
        auto &m=it->second;
        pak::BridgeProjection p{float(raster),float(stepPixels),verticalStep(),ns};
        const auto image=[&](image_id id){return id==IMG_EMPTY?pak::Sprite{}:pakImage(id,player);};
        if (part==PakCache::BridgePart::pillar) {
            p.pillar(m,image(back),uploadPak);
        } else if (part==PakCache::BridgePart::side || part==PakCache::BridgePart::bent) {
            for (auto id:{back,front}) if (id!=IMG_EMPTY) {
                const auto s=image(id);
                const float across=.5f*float(frame)+(id==front?.001f:0);
                if (part==PakCache::BridgePart::bent) p.bent(m,s,uploadPak(s),across);
                else p.side(m,s,uploadPak(s),across);
            }
        } else {
            p.span(m,image(back),image(front),float(corner_nw(frame))*p.step,
                   float(ns?corner_sw(frame):corner_ne(frame))*p.step,uploadPak);
        }
    }
    const auto pos=g->get_pos();
    placePak(mesh,it->second,{float(pos.x),base,float(pos.y)},0,{1,scale,1});
}

// One cached mesh from both rows of side panels, centred on the span.
// Use the original way slots found by the same topology walk as 3D decks.
bool pakArch(Mesh &mesh, const grund_t *g, bool ns, int piece, std::string_view spanId) {
    // One-tile GUI previews show that tile's own panel.
    if (&mesh!=&staticMesh || spanId.empty() || (piece!=1 && piece!=2)) return false;
    const auto seat=bridgeSeat(g,ns,piece==1,spanId);
    const int raster=get_base_tile_raster_width();
    const int stepPixels=tile_raster_scale_y(TILE_HEIGHT_STEP,raster);
    if (!seat.pairedOffset || !seat.onDeck || raster<4 || stepPixels<=0 ||
        raster>512 || seat.length*raster>4096) return false;
    const SpanPattern shape(rules("span",spanId).get("panels"));
    const auto origin=g->get_pos();
    PakCache::ArchPanels panels;
    for (int row:{1,2}) for (int i=0;i<seat.length;++i) {
        const int cross=row==piece?0:seat.pairedOffset;
        const int along=i-seat.panel;
        const auto &slot=shape.panels[size_t(i)];
        bool found=false;
        for (int j=0;j<slot.count && !found;++j) {
            const int z=seat.level+slot.level[j];
            if (z<-128 || z>127) continue;
            const auto layer=map->lookup(koord3d(sint16(origin.x+(ns?cross:along)),
                                                sint16(origin.y+(ns?along:cross)),sint8(z)));
            if (!layer) continue;
            for (uint8 k=0;k<2 && !found;++k) if (auto w=layer->get_weg_nr(k)) {
                const auto name=w->get_desc()->get_name();
                const auto &r=rules("way",name);
                if (r.is("span",spanId) && r.integer("piece")==row &&
                    r.has("bridgePart") && !form(wayForms,name).authored) {
                    panels.emplace_back(w->get_image(),w->get_front_image(),slot.level[j],w->get_owner_nr());
                    found=true;
                }
            }
        }
        if (!found) return false;
    }
    auto [it,fresh]=pakCache.archArt.try_emplace(std::make_pair(panels,ns));
    pak::BridgeProjection p{float(raster),float(stepPixels),verticalStep(),ns};
    if (fresh) {
        pak::BridgeRib front(seat.length,raster),back(seat.length,raster);
        int i=0;
        for (auto [bg,fg,level,player]:panels) {
            const bool nearSide=i<seat.length;
            for (auto id:{bg,fg}) if (id!=IMG_EMPTY)
                (nearSide?front:back).add(p,pakImage(id,player),i%seat.length,level,nearSide);
            ++i;
        }
        it->second=pak::bridgeRibs(p,front,back,uploadPak);
    }
    if (it->second.empty()) return false;
    if (piece==1 && seat.panel==seat.length/2) {
        const float sign=ns?-1.f:1.f;
        const float x=.5f+sign*seat.rib, end=.5f+sign*seat.opposite;
        const auto pos=Vec3{float(origin.x),seat.base,float(origin.y)}+
                       p.point(std::min(x,end),-float(seat.panel),0);
        placePak(mesh,it->second,pos,0,p.point(std::abs(x-end),1,1));
    }
    return true;
}

bool pakBridgeWay(Mesh &mesh, const grund_t *g, const weg_t *w) {
    const auto bits=w->get_ribi_unmasked();
    bool ns=(bits&5)!=0;
    if (g->ist_bruecke()) {
        if (g->get_weg_nr(0)!=w || !spriteBridge(g)) return false;
        const auto b=g->find<bruecke_t>();
        const auto wt=b->get_waytype();
        const float lift=wt==road_wt?roadSurface:wt==water_wt?.035f:railSurface;
        const float y=height(g->get_hoehe()+g->get_bridge_slope_extra_height());
        pakBridgeArt(mesh,g,PakCache::BridgePart::span,w->get_image(),b->get_front_image(),
                     b->get_owner_nr(),ns,g->get_weg_hang(),y+lift);
        return true;
    }

    // Some paksets put the two sides of a bridge on decorative ways
    // flanking a separate carriageway. These may encode panel number as
    // slope, so keep the exact sprite and anchor instead of tilting it.
    const auto name=w->get_desc()->get_name();
    const auto &formData=form(wayForms,name);
    if (formData.authored) return false;
    const auto &rule=rules("way",name);
    if (!rule.has("bridgePart")) return false;
    if (formData.kind=="arch" && pakArch(mesh,g,ns,formData.piece,rule.get("span")))
        return true;
    int frame=1; // Twice the transverse position in tiles.
    if (formData.kind=="pier" && !rule.has("tower")) {
        // A bent spans the road transversely. Half pieces meet at the
        // shared tile boundary indicated by the dead end.
        if (rule.has("seamPier") && ribi_t::is_single(bits)) frame=(bits&6)?2:0;
        const auto plan=map->access(g->get_pos().get_2d());
        const auto ground=map->lookup_kartenboden(g->get_pos().get_2d());
        const float y=surface(g,.5f,.5f,true);
        float top=1e6f, base=ground?surface(ground,.5f,.5f):y;
        for (unsigned i=0;i<plan->get_boden_count();++i) {
            const auto layer=plan->get_boden_bei(i);
            if (layer==g) continue;
            const float h=surface(layer,.5f,.5f,true);
            if (h<y) base=std::max(base,h);
            if (h>y && h<top) {
                top=h;
                if (auto deck=layer->get_weg_nr(0)) ns=(deck->get_ribi_unmasked()&5)!=0;
            }
        }
        if (top==1e6f) top=y+crossingHeight;
        top-=deckProfile().depth;
        if (top>base)
            pakBridgeArt(mesh,g,PakCache::BridgePart::bent,w->get_image(),w->get_front_image(),
                         w->get_owner_nr(),!ns,frame,base,top-base);
        return true;
    } else if (formData.piece==1 || formData.piece==2) {
        frame=formData.piece==1?0:2;
    }
    pakBridgeArt(mesh,g,PakCache::BridgePart::side,w->get_image(),w->get_front_image(),
                 w->get_owner_nr(),ns,frame,height(g->get_hoehe()));
    return true;
}

void pakBridgeObject(Mesh &mesh, const grund_t *g, const obj_t *obj) {
    if (obj->get_typ()==obj_t::pillar) {
        const auto pillar=static_cast<const pillar_t *>(obj);
        if (!pillar->get_desc() || form(bridges,pillar->get_desc()->get_name()).authored) return;
        const auto id=pillar->get_image()!=IMG_EMPTY?pillar->get_image():pillar->get_front_image();
        const float base=height(g->get_hoehe())-pillar->get_yoff()*verticalStep()/float(std::max(1,int(TILE_HEIGHT_STEP)));
        pakBridgeArt(mesh,g,PakCache::BridgePart::pillar,id,IMG_EMPTY,pillar->get_owner_nr(),true,0,base);
    } else if (!g->get_weg_nr(0) && spriteBridge(g)) {
        // A power line has no way slot. Its visible bridge is on the
        // front layer, and the line object itself is hidden in 2D.
        const auto power=g->find<leitung_t>();
        pakBridgeArt(mesh,g,PakCache::BridgePart::side,IMG_EMPTY,obj->get_front_image(),
                     obj->get_owner_nr(),power && (power->get_ribi()&5),1,
                     height(g->get_hoehe()+g->get_bridge_slope_extra_height()));
    }
}
