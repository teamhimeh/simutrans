// Included by sim3d.cc. The 2D renderer owns the compressed pixels. Never
// retain its pointers, change its zoom, or activate a different player.
pak::Sprite pakImage(image_id id, int player = 0) {
    size_t words;
    auto data = display_get_base_rle(id, words);
    if (!data) return {};
    scr_coord_val x = 0, y = 0, w = 0, h = 0;
    display_get_base_image_offset(id, &x, &y, &w, &h);
    const auto ramps = display_get_player_ramps(player);
    pak::Palette palette;
    for (unsigned i = 0; i < 16; ++i)
        palette[i] = get_color_rgb(((ramps >> (i < 8 ? 0 : 8)) & 255) + (i & 7));
    for (unsigned i = 16; i < palette.size(); ++i)
        palette[i] = image_t::rgbtab[i];
    return pak::decode(data, words, w, h, x, y, palette);
}

struct PakCache {
    // Sprite layers grow independently of any optional OBJ surface maps.
    pak::Atlas atlas;
    std::unordered_set<std::string> namedVehicles, namedBuildings;
    int layers = 0;
    size_t uploads = 0, dropped = 0, reused = 0, lit = 0, emptyVehicles = 0, emptyBuildings = 0;
    int edgeLimit = 384;
    Vec3 origin{};
    std::map<std::tuple<int,int,size_t,uint64_t>,pak::Region> textures;
    std::map<std::pair<image_id,bool>,pak::Region> ground;
    // Image IDs may be shared by descriptors with different reconstruction
    // rules. The name views refer to pak descriptors, like BuildingKey below.
    using SpriteKey=std::pair<image_id,std::string_view>;
    std::map<SpriteKey,Mesh> trees, details;
    enum class BridgePart { span, side, pillar, bent };
    using BridgeKey=std::tuple<BridgePart,image_id,image_id,uint16_t,bool,int>;
    std::map<BridgeKey,Mesh> bridgeArt;
    using ArchPanels=std::vector<std::tuple<image_id,image_id,int,int>>;
    std::map<std::pair<ArchPanels,bool>,Mesh> archArt;
    std::map<std::tuple<image_id,uint16_t,bool,std::string_view>,Mesh> wayImages;
    struct Cover {
        pak::Region decal{0,0,-1};
        Mesh shape;
    };
    std::map<std::tuple<image_id,bool,std::string_view>,Cover> covers;
    std::map<std::string,Mesh> supports;
    using BuildingKey = std::tuple<const building_desc_t *, int, int, uint16_t>;
    std::map<BuildingKey,Mesh> buildings;
    using VehicleKey = std::tuple<const void *, const goods_desc_t *, uint16_t, bool, bool>;
    std::map<VehicleKey,Mesh> vehicles;

    // Different loaded states, layouts and player numbers frequently use
    // identical pixels. Share the texture without retaining full CPU copies.
    auto fingerprint(const pak::Sprite &s) const {
        std::string_view bytes(reinterpret_cast<const char *>(s.pixels.data()),s.pixels.size()*4);
        uint64_t h = 14695981039346656037ULL;
        for (auto p : s.pixels) h = (h^p)*1099511628211ULL;
        return std::make_tuple(s.w,s.h,std::hash<std::string_view>{}(bytes),h);
    }

    void grow() {
        using A = pak::Atlas;
        const int count = std::max(4, 2*layers);
        GLuint next;
        glGenTextures(1, &next);
        glBindTexture(GL_TEXTURE_2D_ARRAY, next);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, A::levels-1);
        for (int l = 0; l < A::levels; ++l)
            glTexImage3D(GL_TEXTURE_2D_ARRAY, l, GL_RGBA8, A::side >> l, A::side >> l,
                         count, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        if (layers) {
            // Only on growth, and entirely on the GPU. Keep all previously
            // assigned regions valid, including the small preview cache.
            GLint read;
            GLuint fbo;
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
            glGenFramebuffers(1, &fbo);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
            for (int l = 0; l < A::levels; ++l)
                for (int i = 0; i < layers; ++i) {
                    glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, pakSpriteTexture, l, i);
                    glCopyTexSubImage3D(GL_TEXTURE_2D_ARRAY, l, 0, 0, i, 0, 0, A::side >> l, A::side >> l);
                }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
            glDeleteFramebuffers(1, &fbo);
        }
        glDeleteTextures(1, &pakSpriteTexture);
        pakSpriteTexture = next;
        layers = count;
    }

    pak::Region upload(const pak::Sprite &s) {
        if (s.empty()) return {};
        auto key = fingerprint(s);
        auto match = textures.find(key);
        if (match != textures.end()) {
            ++reused;
            return match->second;
        }
        const bool lights = std::any_of(s.pixels.begin(),s.pixels.end(),pak::nightPixel);
        auto r = atlas.reserve(s,edgeLimit,lights);
        if (r.layer >= 64) {
            if (++dropped == 1) fprintf(stderr,"pak-sprites: sprite cache full\n");
            return {0,0,-1,0,0};
        }
        glActiveTexture(GL_TEXTURE6);
        if (r.layer >= layers) grow();
        glBindTexture(GL_TEXTURE_2D_ARRAY, pakSpriteTexture);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int i = 0; i <= int(lights); ++i) {
            pak::Atlas::fill(r, s, [&](int l, int w, int h, const pak::Atlas::Texel *rgba) {
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, l, (r.x+i*r.w) >> l, r.y >> l, r.layer,
                                w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            },i!=0);
        }
        lit += lights;
        ++uploads;
        return textures.emplace(key,r.region(s)).first->second;
    }
} pakCache;
const pak::Upload uploadPak = [](const pak::Sprite &s) { return pakCache.upload(s); };

bool placePak(Mesh &mesh, const Mesh &source, Vec3 pos, float rotation = 0, Vec3 scale = {1,1,1}) {
    if (source.empty()) return false;
    if (&mesh == &staticMesh || &mesh == &dynamicMesh)
        instances.place(&mesh == &staticMesh ? blockModels : movingModels, source,
                        InstancePose(pos,scale,rotation));
    else
        append(mesh,source,pos,scale,rotation);
    return true;
}

// Sprite-less fittings share one cached mesh per pak shape.
bool pakSupport(Mesh &mesh, const std::string &name, const std::string &type,
                Vec3 pos, Vec3 scale, float yaw) {
    const auto shape=supportShape(type,name);
    if (shape.empty()) return false;
    auto [entry,fresh]=pakCache.supports.try_emplace(std::string(shape));
    if (fresh) entry->second=supportMesh(shape,contactWire);
    return placePak(mesh,entry->second,pos,yaw,scale);
}

// Cache a square instead of repeatedly sampling the cropped diamond,
// keeping its corners intact even on a raised or curved mesh.
const pak::Region *pakTile(image_id id, bool hasLanePaint) {
    if (id == IMG_EMPTY) return nullptr;
    auto [it, fresh] = pakCache.ground.try_emplace(std::make_pair(id,hasLanePaint));
    if (fresh) {
        auto source = pakImage(id);
        if (hasLanePaint) pak::removeDuplicatePaint(source);
        auto square = pak::unprojectTile(source, get_base_tile_raster_width(), true);
        it->second = square.empty() ? pak::Region{0,0,-1} : uploadPak(square);
        it->second.sx *= float(square.w);
        it->second.sy *= float(square.h);
    }
    return it->second.layer < 0 ? nullptr : &it->second;
}
void mapPakTile(Mesh &mesh, size_t begin, const grund_t *g, image_id id,
                bool pavement, bool hasLanePaint=false) {
    if (auto region = pakTile(id,hasLanePaint)) {
        for (size_t i = begin; i < mesh.size(); ++i) {
            auto &v = mesh[i];
            if (pavement && v.mat.z != float(Asphalt) && v.mat.z != float(DirtRoad) &&
                v.mat.z != float(GravelRoad) && v.mat.z != float(Pavers)) continue;
            const auto u = std::clamp(v.p.x - g->get_pos().x,0.f,1.f);
            const auto z = std::clamp(v.p.z - g->get_pos().y,0.f,1.f);
            v.c = pavement ? Vec3{1,1,1} : Vec3{.88f,.91f,.87f};
            v.mat = material(PakSprite);
            v.tex = region->uv(u,z);
        }
    }
}
void pakTree(Mesh &mesh, image_id id, Vec3 p, float yaw, std::string_view name) {
    auto [it, fresh] = pakCache.trees.try_emplace(PakCache::SpriteKey{id,name});
    if (fresh) it->second = pak::treeMesh(pakImage(id),get_base_tile_raster_width(),uploadPak,name);
    placePak(mesh, it->second, p, yaw);
}
