#include "pak_building_source.inc"

// The engine has selected the slope, junction, diagonal and season. Preserve
// both transparent layers and the signed offsets, even beyond a tile edge.
void pakWayImages(Mesh &mesh, const grund_t *g, const weg_t *way, float baseLift) {
    const auto pos=g->get_pos();
    const auto bits=way->get_ribi_unmasked();
    const int player=way->get_owner_nr();
    const int raster=get_base_tile_raster_width();
    const int sl=g->get_weg_hang();
    const pak::WayProjection projection(float(tile_raster_scale_y(TILE_HEIGHT_STEP,raster)),
                                         raster,corner_nw(sl),corner_ne(sl),corner_sw(sl));
    Vec3 p[4];
    corners(g,p,true);
    const Vec3 normal=normalize(cross(p[3]-p[0],p[1]-p[0]));
    const std::string_view name=way->get_desc()->get_name();
    const pak::Reconstruction spec("roadmark","way",name);
    const bool ramp=raisedWay(g) && spec.object.has("rampFascia") &&
                    (ribi_t::is_single(bits) || ribi_t::is_bend(bits));
    const auto layers=spec.get("spriteLayers");
    const float biasScale=spec.number("spritePaintBias",.0006f,0,.01f);
    for (bool front:{false,true}) {
        if (layers==(front?"background":"foreground")) continue;
        auto id=front?way->get_front_image():way->get_image();
        // A slope viewed edge-on in 2D has no invertible surface. Project
        // its flat image of the same direction and season onto the ramp.
        const bool flat=sl && !projection.visible();
        if (flat) id=way->get_desc()->get_image_id(bits,way->is_snow(),front);
        if (id==IMG_EMPTY) continue;
        const bool raised=ramp && !front;
        auto [it,fresh]=pakCache.wayImages.try_emplace(std::make_tuple(id,display_get_player_ramps(player),raised,name));
        if (fresh) it->second=pak::roadMark(pakImage(id,player),raster,uploadPak,raised,name);
        const float lift=front ? spec.number("spriteFrontLift",.005f,-.1f,.1f)
                               : spec.number("spriteBackLift",.003f,-.1f,.1f);
        for (auto v:it->second) {
            if (sl && !flat) v.p=projection.onSlope(v.p);
            if (sl && std::abs(v.n.y)>.99f) v.n=normal*v.n.y;
            // Adjacent sprites overlap at the median. Preserve the native
            // back-to-front tile order with a small local depth offset.
            const float bias=biasScale*(1.1f-1.2f*v.p.x-v.p.z);
            v.p.y+=p[0].y+(p[1].y-p[0].y)*v.p.x+(p[3].y-p[0].y)*v.p.z+baseLift+lift+bias;
            v.p.x+=pos.x;
            v.p.z+=pos.y;
            mesh.push_back(v);
        }
    }
}

// The game supplies the current image for crops, snow and ground objects.
// A low patch of flowers hugs the slope. A rock or a tree emerging above
// the ground diamond has a vertical silhouette of its own.
bool pakCover(Mesh &mesh, const obj_t *obj, const grund_t *ground, std::string_view name) {
    const bool field = obj->get_typ()==obj_t::field;
    const auto id=obj->get_image();
    if (id==IMG_EMPTY) return false;
    const int r=get_base_tile_raster_width();
    if (r<4) return false;
    auto [it, fresh]=pakCache.covers.try_emplace(std::make_tuple(id,field,name));
    auto &cover=it->second;
    if (fresh) {
        auto sprite=pakImage(id);
        if (sprite.empty()) return false;
        const auto category=field ? "field" : "groundobj";
        const pak::Reconstruction spec(category,category,name);
        const auto shape=pak::coverShape(sprite,r,field,spec);
        if (shape=="building" || shape=="box" || shape=="cylinder") {
            pak::buildings::Views views;
            views[0]=std::move(sprite);
            cover.shape=pak::buildings::reconstruct(views,r,1,1,uploadPak,name,category);
        } else if (shape=="revolve" || shape=="board" || shape=="cross") {
            cover.shape=pak::detailMesh(sprite,r,uploadPak,spec);
        } else if (field && shape=="crop" && !spec.get("crop").empty()) {
            return false; // Use the field assembly, even with native sprites.
        } else {
            auto tile=pak::unprojectTile(sprite,r,false);
            if (!tile.empty()) {
                cover.decal=uploadPak(tile);
                cover.decal.sx*=float(tile.w);
                cover.decal.sy*=float(tile.h);
            }
        }
    }
    const auto pos=ground->get_pos();
    if (!cover.shape.empty()) {
        return placePak(mesh,cover.shape,{float(pos.x)+.5f,surface(ground,.5f,.5f)+.002f,
                                          float(pos.y)+.5f});
    }
    if (cover.decal.layer<0) return false;
    Vec3 p[4];
    corners(ground,p);
    for (auto &v:p) v.y+=.004f;
    const size_t start=mesh.size();
    quad(mesh,p[0],p[3],p[2],p[1],{1,1,1},material(PakSprite));
    for (size_t i=start; i<mesh.size(); ++i) {
        auto &v=mesh[i];
        v.tex=cover.decal.uv(v.p.x-pos.x,v.p.z-pos.y);
    }
    return true;
}

bool pakBuilding(Mesh &mesh, const building_tile_desc_t *tile, const gebaeude_t *b, Vec3 pos,
                 float headroom, float heading, float span) {
    const auto desc = tile->get_desc();
    const auto wt = desc->get_extra();
    const bool stop = desc->get_type() == building_desc_t::generic_stop &&
                      (wt == road_wt || wt == track_wt || wt == tram_wt || wt == monorail_wt ||
                       wt == maglev_wt || wt == narrowgauge_wt);
    const int player = b ? b->get_owner_nr() : map->get_active_player_nr();
    const int season = b ? b->get_season() : 0;
    const PakCache::BuildingKey key{desc,tile->get_layout(),season,display_get_player_ramps(player)};
    auto [it, fresh] = pakCache.buildings.try_emplace(key);
    if (fresh) {
        const int raster = get_base_tile_raster_width();
        if (stop && tile->get_seasons()) {
            auto s = uint8(season < tile->get_seasons() ? season : 0);
            it->second = pak::stopMesh(pakImage(tile->get_background(0,0,s),player),
                                       pakImage(tile->get_foreground(0,s),player),
                                       tile->get_layout()&1,wt == road_wt,raster,uploadPak,desc->get_name());
        } else {
            it->second = pakBuildingMesh(tile, season, player, raster, uploadPak);
        }
        if (it->second.empty() && pakCache.emptyBuildings++ < 10)
            fprintf(stderr,"pak-sprites: empty building %s layout=%d season=%d stop=%d\n",
                    desc->get_name(),int(tile->get_layout()),season,int(stop));
    }
    Vec3 scale{1,1,1};
    if (headroom < 1e8f) {
        float top = .001f;
        for (auto &v : it->second) top = std::max(top,v.p.y);
        scale.y = std::clamp((headroom-.003f)/top,.01f,1.f);
    }
    if (stop) {
        // +X points towards the foreground in both orthogonal layouts.
        scale.z = span;
        if (span == 1) heading = (tile->get_layout() & 1) ? -1.57079633f : 0.f;
    }
    return placePak(mesh,it->second,pos,stop ? heading : 0,scale);
}

// Loaded sprites and geometry must represent the same shipment. A carrier
// can also contain a vehicle which isn't part of the regular freight list.
const goods_desc_t *vehicleLoad(const vehicle_desc_t *d, const vehicle_t *v) {
    if (!v) return nullptr;
    if (!v->get_cargo().empty()) return v->get_cargo().front().get_desc();
    const auto *c = v->get_convoi();
    return c && c != reinterpret_cast<const convoi_t *>(1) && c->is_shipping_vehicle_loaded(v)
        ? d->get_freight_type() : nullptr;
}

bool pakVehicle(Mesh &mesh, const vehicle_desc_t *d, const vehicle_t *v,
                Vec3 pos, float angle, float length, bool reversed) {
    const auto *convoy = v ? v->get_convoi() : nullptr;
    if (convoy == reinterpret_cast<const convoi_t *>(1)) convoy = nullptr;
    bool powerless = convoy && !convoy->get_use_electric();
    const auto *load = vehicleLoad(d,v);
    const int player = v ? v->get_owner_nr() : map->get_active_player_nr();
    auto [it, fresh] = pakCache.vehicles.try_emplace(
        PakCache::VehicleKey{d,load,display_get_player_ramps(player),reversed,powerless});
    if (fresh) {
        using Kind = pak::VehicleKind;
        const auto wt = d->get_waytype();
        const Kind kind = wt == road_wt ? Kind::Road : wt == water_wt ? Kind::Ship :
                          wt == air_wt ? Kind::Air : Kind::Rail;
        std::array<pak::Sprite,8> views;
        for (unsigned i = 0; i < views.size(); ++i) {
            auto dir = ribi_t::dir(i);
            auto id = d->get_image_id(dir,load,reversed,powerless);
            if (id == IMG_EMPTY) id = d->get_image_id(dir,nullptr);
            if (id == IMG_EMPTY) id = d->get_image_id(dir,d->get_freight_type());
            views[i] = pakImage(id,player);
        }
        it->second = pak::vehicleMesh(views,kind,length,get_base_tile_raster_width(),uploadPak,d->get_name());
        const auto spec=pak::vehicle::settings(kind,d->get_name());
        const float lift=spec.number("spriteLift",wt==air_wt?-.035f:0,-2,2);
        if (lift!=0) for (auto &vtx : it->second) vtx.p.y+=lift;
        if (it->second.empty() &&
            !std::any_of(views.begin(),views.end(),[](const auto &s){return s.pixels.size()==1;}) &&
            pakCache.emptyVehicles++ < 15)
            fprintf(stderr,"pak-sprites: missing vehicle views for %s\n",d->get_name());
    }
    return placePak(mesh,it->second,pos,angle);
}

void pakTraffic(Mesh &mesh, const vehicle_base_t *v, Vec3 pos, float angle,
                std::string_view pedestrianName={}) {
    if (auto car = dynamic_cast<const private_car_t *>(v); car && car->get_desc()) {
        auto desc = car->get_desc();
        auto [it, fresh] = pakCache.vehicles.try_emplace(
            PakCache::VehicleKey{desc,nullptr,display_get_player_ramps(0),false,false});
        if (fresh) {
            std::array<pak::Sprite,8> views;
            for (unsigned i=0; i<views.size(); ++i)
                views[i] = pakImage(desc->get_image_id(ribi_t::dir(i)));
            it->second = pak::vehicleMesh(views,pak::VehicleKind::Car,0,
                                          get_base_tile_raster_width(),uploadPak,desc->get_name());
        }
        placePak(mesh,it->second,pos,angle);
    } else {
        auto id = v->get_image();
        if (id == IMG_EMPTY) return;
        auto [it, fresh] = pakCache.details.try_emplace(PakCache::SpriteKey{id,pedestrianName});
        if (fresh) {
            const pak::Reconstruction spec("pedestrian","pedestrian",pedestrianName);
            it->second = pak::detailMesh(pakImage(id),get_base_tile_raster_width(),uploadPak,spec,true);
        }
        placePak(mesh,it->second,pos,angle);
    }
}
