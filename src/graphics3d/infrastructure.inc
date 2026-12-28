// Per-pak metadata, loaded once on F4. Names from different descriptor
// categories need not be unique, so always look up (type, name).
using StructureTable = std::map<std::string,Structure,std::less<>>;
StructureTable wayForms, attachments, bridges, tubes;
// Seed only once per pak or mode change. A supplied infrastructure.tab
// can override any individual entry, including its surface textures.
void nativeStructures() {
    for (const auto &entry:way_builder_t::get_desc_table()) {
        auto d=entry.value;
        const auto wt=d->get_waytype();
        const bool tram=wt==tram_wt || (wt==track_wt && d->get_styp()==type_tram);
        auto v=nativeWayForm(d->get_name(),wt==road_wt,tram);
        if (!v.kind.empty()) wayForms.emplace(d->get_name(),std::move(v));
    }
    for (const auto &entry:wayobj_t::get_list()) {
        const auto name=entry.value->get_name();
        auto v=nativeRoadEdge(name);
        if (!v.kind.empty()) attachments.emplace(name,std::move(v));
    }
    auto fill=[](const auto &descs, auto &table, const char *category) {
        for (const auto &entry:descs) {
            const auto name=entry.value->get_name();
            auto v=nativeStructure(category,name);
            if (!v.kind.empty()) table.emplace(name,std::move(v));
        }
    };
    fill(bridge_builder_t::get_desc_table(),bridges,"bridge");
    fill(tunnel_builder_t::get_desc_table(),tubes,"tunnel");
}
void readStructures(const std::filesystem::path &folder) {
    std::ifstream file(folder / "infrastructure.tab");
    std::string line;
    while (std::getline(file,line)) {
        std::istringstream in(line);
        std::string category,name;
        Structure v;
        if (!(in >> category >> std::quoted(name) >> v.kind >> v.sides.front >> v.sides.back >>
              std::hex >> v.sides.tint)) continue;
        in >> v.tone; // Optional seventh column, still in hex.
        in >> std::dec >> v.piece >> v.family;
        v.authored = true;
        auto table = category=="way" ? &wayForms : category=="wayobject" ? &attachments :
                     category=="bridge" ? &bridges : category=="tunnel" ? &tubes : nullptr;
        if (table) (*table)[name] = v;
    }
}
const Structure &form(const StructureTable &table, const char *name) {
    static const Structure empty;
    if (!name || table.empty()) return empty;
    auto it=table.find(name);
    return it!=table.end() ? it->second : empty;
}
bool raisedWay(const grund_t *g) {
    return g->ist_bruecke() || g->get_typ()==grund_t::monorailboden;
}
bool spriteBridge(const grund_t *g) {
    if (!pakSprites || !g->ist_bruecke()) return false;
    const auto b=g->find<bruecke_t>();
    return b && b->get_desc() && !form(bridges,b->get_desc()->get_name()).authored;
}
// Shared elevated structures use the road footprint for a tram in a street.
// Real crossings at grade, runways and station halls retain a full base.
// Canals keep it too unless the pak supplies a waterway deck.
bool ribbonDeck(const grund_t *g) {
    if (!raisedWay(g)) return false;
    // The image supplies the entire outline, even for canals or power lines.
    if (spriteBridge(g)) return true;
    auto w=g->get_weg_nr(0);
    if (!w) return false;
    const auto wt=w->get_waytype();
    // Platforms, elevated footways and occupied lots need support across
    // their actual footprint. Standalone decorative beams have no floor.
    const auto &kind=form(wayForms,w->get_desc()->get_name()).kind;
    // These frames supply their own supports. The building above them
    // contains its floor, so a generic elevated deck would add extra piers.
    if (kind == "frame" && rules("way",w->get_desc()->get_name()).has("frameSupport"))
        return true;
    if (auto b = g->find<gebaeude_t>()) {
        // A platform belongs on the authored slab. A second, square
        // concrete base would cover its ballast and fill cut-off corners.
        auto tile = b->get_tile();
        if (!tile || tile->get_desc()->get_type() != building_desc_t::generic_stop ||
            g->get_weg_hang() != slope_t::flat || g->has_two_ways() || w->is_close_diagonal())
            return false;
        if (wt == road_wt)
            return gebaeude_t::get_diagonal_layout_ribi(tile->get_layout()) != ribi_t::none;
        if (!(wt == track_wt || wt == narrowgauge_wt || wt == tram_wt) ||
            !railYardWay(w->get_desc()->get_name())) return false;
    }
    if (kind=="walk" || kind=="yard" || kind=="square" || kind=="treesquare" ||
        kind=="passage" || kind=="parking" || kind=="garden" || kind=="plaza") return false;
    if (g->has_two_ways() && !g->has_two_same_waytype_ways() && !g->hat_weg(road_wt))
        return false;
    // Opt in only for authored channels. Keep the full floor under a
    // projected water sprite or a station, and never narrow another pak.
    // wayMesh already uses waterHalf for the deck, guards and piers.
    if (wt==water_wt) {
        const auto name=w->get_desc()->get_name();
        return (!pakSprites || form(wayForms,name).authored) &&
               rules("way",name).has("waterDeck");
    }
    return wt==road_wt || wt==track_wt || wt==tram_wt || wt==narrowgauge_wt ||
           wt==monorail_wt || wt==maglev_wt;
}
