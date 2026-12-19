// Translucent map annotations, drawn after lighting and before the native UI.
// The resolved depth reduces opacity behind buildings without losing a
// selected route. These vertices never write scene depth or cast shadows.
GLuint overlayProgram = 0, overlayVbo = 0;
Mesh annotations;
struct OverlayStats {
    size_t routes = 0, arrows = 0, ways = 0, coverage = 0, marks = 0, owners = 0, grid = 0;
    size_t roadArrows = 0, previewArrows = 0;
    size_t text = 0, factories = 0, offsets = 0, cities = 0, search = 0;
};
OverlayStats overlays;
const std::string overlayVS = "#version 150\n" + cameraGLSL + R"GLSL(
in vec3 position, vertexColor, surface;
out vec4 tint;
void main() {
    gl_Position=cameraClip(position-eye);
    tint=vec4(vertexColor,surface.x);
}
)GLSL";
const char *overlayFS = R"GLSL(#version 150
in vec4 tint;
uniform sampler2D depthBuffer;
uniform vec2 depthScale;
uniform float minDepth;
out vec4 outColor;
void main() {
    float depth=texelFetch(depthBuffer,ivec2(gl_FragCoord.xy*depthScale),0).r;
    if(min(depth,gl_FragCoord.z)<minDepth) discard;
    float visible=gl_FragCoord.z<=depth+.000002 ? 1. : .24;
    outColor=vec4(tint.rgb,tint.a*visible);
}
)GLSL";
void drawAnnotations(float aspect) {
    if (annotations.empty())
        return;
    glUseProgram(overlayProgram);
    bindCamera(overlayProgram,aspect);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    glUniform1i(glGetUniformLocation(overlayProgram, "depthBuffer"), 0);
    // Route lines and construction markers stay at the native output resolution.
    glUniform2f(glGetUniformLocation(overlayProgram, "depthScale"),
                float(renderW) / screenW, float(renderH) / screenH);
    // Never tint the instrument panel or project a selected tile inside it.
    const float minDepth = cabSource ? (1 - camera.nearClip / .11f) /
                                        (1 - camera.nearClip / Camera::farClip) : 0.f;
    glUniform1f(glGetUniformLocation(overlayProgram, "minDepth"), minDepth);
    bindMesh(overlayVbo, overlayProgram);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(annotations.size() * sizeof(Vertex)),
                 annotations.data(), GL_STREAM_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(annotations.size()));
    glDisable(GL_BLEND);
}
Vec3 overlayColor(PIXVAL c) {
    return {float((c >> 11) & 31) / 31.f, float((c >> 5) & 63) / 63.f, float(c & 31) / 31.f};
}
Vec3 inkPoint(const grund_t *g, float dx, float dz) {
    const auto p = g->get_pos();
    return {float(p.x) + .5f + dx, surface(g, dx + .5f, dz + .5f, g->hat_wege()) + .065f,
            float(p.y) + .5f + dz};
}
void overlayRect(grund_t *g, float x, float z, float halfX, float halfZ, Vec3 rgb, float opacity) {
    quad(annotations, inkPoint(g, x - halfX, z - halfZ), inkPoint(g, x - halfX, z + halfZ),
         inkPoint(g, x + halfX, z + halfZ), inkPoint(g, x + halfX, z - halfZ), rgb,
         {opacity, 0, 0});
}
void overlayTile(grund_t *g, Vec3 rgb, float alpha) {
    overlayRect(g, 0, 0, .493f, .493f, rgb, alpha);
}
void tileBorder(grund_t *g, Vec3 rgb, float alpha, float w) {
    for (float side : {-1.f, 1.f}) {
        overlayRect(g, 0, side * (.5f - w), .5f, w, rgb, alpha);
        overlayRect(g, side * (.5f - w), 0, w, .5f - 2 * w, rgb, alpha);
    }
}
void overlayArrow(grund_t *g, int direction, Vec3 rgb) {
    ++overlays.arrows;
    const Vec3 d = travelDirection(direction);
    auto p = [&](float forward, float side) {
        return inkPoint(g, d.x * forward - d.z * side, d.z * forward + d.x * side);
    };
    auto arrow = [&](float pad, Vec3 col) {
        const float a = .034f + pad, b = .125f + pad;
        quad(annotations, p(.045f - pad, -a), p(.045f - pad, a), p(.268f, a), p(.268f, -a), col,
             {.98f, 0, 0});
        triangle(annotations, p(.237f - pad, -b), p(.237f - pad, b), p(.437f + pad, 0), col,
                 {.98f, 0, 0});
    };
    arrow(.023f, color(0x112238));
    arrow(0, rgb);
}
#include "way_overlays.inc"

// Whole-schedule and cache lists can overlap themselves and contain gaps.
// Only join consecutive neighbours and never draw a chord across a gap.
void paintRoute(const vector_tpl<koord3d> &tiles) {
    if (tiles.empty())
        return;
    std::unordered_map<grund_t *, int> links;
    grund_t *previous = nullptr;
    for (const auto &p : tiles) {
        auto g = p == koord3d::invalid ? nullptr : map->lookup(p);
        if (!g || !g->is_visible()) {
            previous = nullptr;
            continue;
        }
        auto &bits = links[g];
        if (previous) {
            auto a = previous->get_pos();
            int dx = p.x - a.x, dz = p.y - a.y;
            if (std::abs(dx) + std::abs(dz) == 1) {
                int dir = dx > 0 ? 2 : dx < 0 ? 8 : dz > 0 ? 4 : 1;
                links[previous] |= dir;
                bits |= ((dir << 2) | (dir >> 2)) & 15;
            }
        }
        previous = g;
    }
    overlays.routes = links.size();
    for (const auto &[g, bits] : links) {
        overlayTile(g, color(0x126ae4), .32f);
        for (int band = 0; band < 3; band++) {
            const float r = band == 0 ? .153f : band == 1 ? .124f : .071f;
            const auto c = color(band == 0 ? 0x093d83 : band == 1 ? 0xe6fbff : 0x00aaff);
            const float left = bits & 8 ? .5f : r, right = bits & 2 ? .5f : r;
            const float top = bits & 1 ? .5f : r, bottom = bits & 4 ? .5f : r;
            overlayRect(g, (right - left) * .5f, 0, (left + right) * .5f, r, c, .96f);
            if (bits & 5)
                overlayRect(g, 0, (bottom - top) * .5f, r, (top + bottom) * .5f, c, .96f);
        }
    }
}
void paintSearchResults(const minimap_t &mini) {
    auto mark = [](grund_t *g, Vec3 c) {
        if (!g || !g->is_visible())
            return;
        tileBorder(g, c, 1, .055f);
        overlayTile(g, c, .26f);
        overlays.search++;
    };
    for (auto p : mini.get_highlighted_depots())
        mark(map->lookup_kartenboden(p), color(0xff9a40));
    for (auto h : mini.get_route_halts())
        if (h.is_bound())
            mark(map->lookup(h->get_basis_pos3d()), color(0x12dfff));
    for (auto h : mini.get_transfer_halts())
        if (h.is_bound())
            mark(map->lookup(h->get_basis_pos3d()), color(0xffcd37));
}
void paintCoverage(planquadrat_t *plan, grund_t *g) {
    if (!env_t::station_coverage_show || !plan->get_haltlist_count())
        return;
    const auto list = plan->get_haltlist();
    for (unsigned i = 0; i < plan->get_haltlist_count(); i++) {
        auto halt = list[i];
        if (!halt.is_bound() || !halt->get_owner())
            continue;
        ++overlays.coverage;
        auto col = overlayColor(color_idx_to_rgb(halt->get_owner()->get_player_color1() + 4));
        if (env_t::use_transparency_station_coverage)
            overlayTile(g, col, .32f);
        else {
            float x = -.33f + .17f * float(i % 5), z = .32f - .17f * float((i / 5) % 5);
            overlayRect(g, x, z, .083f, .083f, color(0x101518), .94f);
            overlayRect(g, x, z, .063f, .063f, col, 1);
        }
    }
}
void paintTransformer(grund_t *g) {
    if (g->get_typ() != grund_t::fundament || grund_t::underground_mode == grund_t::ugm_none ||
        (grund_t::underground_mode == grund_t::ugm_level &&
         g->get_hoehe() !=
             grund_t::underground_level + map->get_settings().get_way_height_clearance()) ||
        !tool_t::general_tool[TOOL_TRANSFORMER]->is_selected())
        return;
    auto b = g->find<gebaeude_t>();
    auto factory = b ? b->get_fabrik() : nullptr;
    if (!factory)
        return;
    const bool connected = factory->is_transformer_connected();
    const auto c = factory->get_desc()->is_electricity_producer()
                       ? (connected ? COL_LIGHT_TURQUOISE : COL_LIGHT_BLUE)
                   : factory->get_prodfactor_electric() > 0 ? COL_GREEN
                   : connected                              ? COL_ORANGE
                                                            : COL_RED;
    overlayTile(g, overlayColor(color_idx_to_rgb(c)), .56f);
}
void paintGround(planquadrat_t *plan, grund_t *g, stadt_t *city) {
    if (g->ist_karten_boden()) {
        paintCoverage(plan, g);
        if (grund_t::show_grid || hiddenAt(g)) {
            ++overlays.grid;
            overlayRect(g, 0, -.492f, .5f, .008f, color(0xe1f5ed), .58f);
            overlayRect(g, -.492f, 0, .008f, .5f, color(0xe1f5ed), .58f);
        }
    }
    if (city) {
        auto b = g->find<gebaeude_t>();
        if (b && b->is_building_of_city() && b->get_stadt() == city) {
            overlayTile(g, color(0x60d4ff), .58f);
            ++overlays.cities;
        }
    }
    bool marked = g->get_flag(grund_t::marked), highlighted = false;
    int roadPreview = -1;
    const player_t *owner = nullptr;
    for (unsigned i = 0; i < g->get_top(); i++) {
        auto obj = g->obj_bei(uint8(i));
        if (!obj)
            continue;
        if (obj->get_typ() == obj_t::zeiger) {
            marked = true;
            const int dirs = static_cast<zeiger_t *>(obj)->get_preview_road_ribi();
            if (dirs >= 0)
                roadPreview = dirs;
        }
        highlighted |= obj->get_flag(obj_t::highlight);
        if (obj_t::show_owner && !owner && obj->get_owner_nr() != PLAYER_UNOWNED)
            owner = obj->get_owner();
    }
    if (owner) {
        ++overlays.owners;
        overlayTile(g, overlayColor(color_idx_to_rgb(owner->get_player_color1() + 2)), .58f);
    }
    const auto before = annotations.size();
    wayOverlays(g, roadPreview);
    if (annotations.size() != before)
        ++overlays.ways;
    if (marked || highlighted) {
        ++overlays.marks;
        auto c = color(highlighted ? 0xff4039 : 0xffc634);
        tileBorder(g, c, .98f, .031f);
        overlayTile(g, c, .24f);
    }
}
