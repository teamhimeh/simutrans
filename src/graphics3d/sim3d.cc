// Simutrans 3D presentation adapter. Simulation state is read, never replaced.
#include "sim3d.h"
#include "../../engine/bauer/hausbauer.h"
#include "../../engine/bauer/vehikelbauer.h"
#include "../../engine/bauer/wegbauer.h"
#include "../../engine/bauer/brueckenbauer.h"
#include "../../engine/bauer/tunnelbauer.h"
#include "../../engine/boden/grund.h"
#include "../../engine/boden/wege/schiene.h"
#include "../../engine/boden/wege/strasse.h"
#include "../../engine/boden/wege/weg.h"
#include "../../engine/dataobj/environment.h"
#include "../../engine/dataobj/translator.h"
#include "../../engine/descriptor/building_desc.h"
#include "../../engine/descriptor/citycar_desc.h"
#include "../../engine/descriptor/goods_desc.h"
#include "../../engine/descriptor/ground_desc.h"
#include "../../engine/descriptor/pedestrian_desc.h"
#include "../../engine/descriptor/vehicle_desc.h"
#include "../../engine/descriptor/way_desc.h"
#include "../../engine/descriptor/way_obj_desc.h"
#include "../../engine/display/simgraph.h"
#include "../../engine/display/viewport.h"
#include "../../engine/gui/city_info.h"
#include "../../engine/gui/components/gui_combobox.h"
#include "../../engine/gui/components/gui_label.h"
#include "../../engine/gui/gui_frame.h"
#include "../../engine/gui/minimap.h"
#include "../../engine/gui/simwin.h"
#include "../../engine/io/raw_image.h"
#include "../../engine/network/mcp_server.h"
#include "../../engine/obj/gebaeude.h"
#include "../../engine/obj/leitung2.h"
#include "../../engine/obj/signal.h"
#include "../../engine/obj/wayobj.h"
#include "../../engine/obj/zeiger.h"
#include "../../engine/player/simplay.h"
#include "../../engine/simevent.h"
#include "../../engine/simcolor.h"
#include "../../engine/simconvoi.h"
#include "../../engine/simdebug.h"
#include "../../engine/simfab.h"
#include "../../engine/simhalt.h"
#include "../../engine/simplan.h"
#include "../../engine/simskin.h"
#include "../../engine/simtool.h"
#include "../../engine/simworld.h"
#include "../../engine/sys/simsys.h"
#include "../../engine/vehicle/pedestrian.h"
#include "../../engine/vehicle/simroadtraffic.h"
#include "../../engine/vehicle/simvehicle.h"
#include "../../engine/descriptor/bridge_desc.h"
#include "../../engine/descriptor/crossing_desc.h"
#include "../../engine/descriptor/factory_desc.h"
#include "../../engine/descriptor/groundobj_desc.h"
#include "../../engine/descriptor/roadsign_desc.h"
#include "../../engine/descriptor/tree_desc.h"
#include "../../engine/descriptor/tunnel_desc.h"
#include "../../engine/obj/baum.h"
#include "../../engine/obj/bruecke.h"
#include "../../engine/obj/crossing.h"
#include "../../engine/obj/field.h"
#include "../../engine/obj/groundobj.h"
#include "../../engine/obj/pillar.h"
#include "../../engine/obj/tunnel.h"
#include "../../engine/vehicle/movingobj.h"
#include "../../engine/obj/wolke.h"
#include <cstdlib>
#ifdef _WIN32
// Drop the Windows SDK's near/far macros before parsing the geometry headers.
#include "windows_gl.h"
#endif
#include "follow.h"
#include "instance_pose.h"
#include "instance_shaders.h"
#include "cab_pack.h"
#include "cab_shaders.h"
#include "mesh.h"
#include "mesh_indices.h"
#include "pak_mapping.h"
#include "pak_rle.h"
#include "pak_atlas.h"
#include "pak_scenery.h"
#include "pak_bridge.h"
#include "pak_ways.h"
#include "pak_stop.h"
#include "pak_vehicle.h"
#include "pak_building.h"
#include "minimap_camera.h"
#include "preview.h"
#include "shaders.h"
#include "display_rules.h"
#include "support_shape.h"
#include "streets.h"
#include "viaduct.h"
#include "bridge_arch.h"
#include "bridge_stayed.h"
#include "road_deck.h"
#include "guided_deck.h"
#include "airfield.h"
#include "terrain_geometry.h"
#include "traffic.h"
#include "rail_consist.h"
#include "visibility.h"
#include "way_geometry.h"
#include "platform_catalog.h"
#include "passenger_doors.h"
#include "rotor.h"
#ifndef _WIN32
#include <OpenGL/gl3.h>
#endif
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

void display_text_label(sint16, sint16, const char *, const player_t *, bool);

namespace sim3d {
using namespace s3d;
static bool pakSprites = false;
namespace {
bool preferModels = true;
unsigned pakModelGeneration = 0, pakModelErrors = 0;
std::filesystem::path chosenModels;
std::string pakNotice;
double pakNoticeUntil = 0;
SDL_Window *window = nullptr;
SDL_GLContext context = nullptr;
karte_t *map = nullptr;
bool enabled = true, looking = false, dragLook = false, ready = false, night = false, help = true,
     photo = false, shadows = true;
float darkness = 0, exposure = 1;
int lightOverride = -1;
int uiW = 1280, uiH = 800, screenW = 0, screenH = 0;
// Only the 3D scene and its lighting passes use this smaller pixel grid.
// Window input, camera projection, native overlays and captures keep their sizes.
int renderW = 0, renderH = 0;
float renderScale = 1.f;
Camera camera;
FollowCamera followCamera;
CabCamera cab;
CabKind cabKind = CabKind::Road;
// A shipped convoy can be followed via its carrier. Keep the selected
// handle separate from the visible vehicle supplying the seat position.
uint32 cabId = 0, cabSource = 0;
int cabSpeed = 0;
bool cabLoading = false;
bool showInterior = true;
RoadTracking cabTracking;
MinimapPan minimapPan;
RoadTracking roadTracking;
AircraftTracking aircraftTracking;
uint32 trackedAircraftId = 0;
uint32 trackedRoadId = 0;
uint32 followedId = 0;
unsigned worldChanges = 0;
int stationLabels = 0, vehicleLabels = 0, filteredStops = 0;
Mat4 viewProjection;
GLuint sceneProgram = 0, uiProgram = 0, shadowProgram = 0, vao = 0, vbo = 0, uiTexture = 0;
GLuint shadowFbo = 0, shadowTexture = 0, frameFbo = 0, frameTexture = 0;
GLuint scaledFbo = 0, scaledColor = 0;
GLuint finishProgram = 0, resolveFbo = 0, sceneSurface = 0;
GLuint radianceTexture = 0, surfaceTexture = 0, depthTexture = 0;
GLuint shadowFarTexture = 0;
GLuint materialTexture = 0, pavingTexture = 0, pakSpriteTexture = 0;
bool textured = false;
constexpr int shadowSize = 4096;
constexpr int shadowCascades = 2;
GLuint skyProgram = 0, sceneFbo = 0, sceneColor = 0, sceneDepth = 0;
int msaaSamples = 4;
bool allowLod = false;
Mesh staticMesh, dynamicMesh;
struct Fixture {
    Vec3 position;
    float radius;
    Fixture(Vec3 p, float range = .77f) : position(p), radius(range) {}
};
std::vector<Fixture> streetLights;
GLuint lampGrid = 0;
int lampX = 0, lampZ = 0;
// Each tile can have a pair of corner or platform lamps. Store the actual
// world position and throw radius, so a bridge and the street below differ.
// A 1-tile border makes the fragment shader's 3x3 neighbourhood safe.
void uploadLamps(int x0, int z0, int x1, int z1) {
    lampX = x0 - 1;
    lampZ = z0 - 1;
    const int w = std::max(3, x1 - x0 + 2), h = std::max(3, z1 - z0 + 2);
    struct Lamp {
        float x, y, z, radius;
    };
    std::vector<Lamp> texels(2 * w * h);
    for (const auto &light : streetLights) {
        auto p = light.position;
        int x = int(std::floor(p.x)) - lampX, z = int(std::floor(p.z)) - lampZ;
        if (x <= 0 || z <= 0 || x >= w - 1 || z >= h - 1)
            continue;
        auto &first = texels[z * w + x];
        auto &lamp = first.radius > 0 ? texels[(z + h) * w + x] : first;
        lamp = {p.x, p.y, p.z, light.radius};
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, lampGrid);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, 2 * h, 0, GL_RGBA, GL_FLOAT, texels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}
struct Beam {
    Vec3 origin, direction;
};
std::vector<Beam> headlights;
struct BuildingHit {
    Vec3 low, high;
    koord3d position;
    const building_tile_desc_t *tile;
};
bool inspectingPak = false;
std::vector<BuildingHit> buildingHits;
// Keep static geometry in independently replaceable 8 x 8 tile buffers.
// The mesh and light/hit lists above serve as scratch space for one block.
constexpr int blockSide = 8;
#include "instance_batches.inc"
struct SceneryBlock {
    InstanceList models;
    uint64_t signature=0;
    Vec3 eye;
    double built=0;
    size_t meadows = 0;
    GLuint buffer = 0;
    int buildingReach = 0;
    size_t vertices = 0, treesHidden = 0, buildingsHidden = 0;
    std::vector<MeshRange> ranges;
    std::vector<Fixture> lights;
    std::vector<BuildingHit> hits;
};
using BlockKey = std::pair<int, int>;
std::map<BlockKey, SceneryBlock> scenery;
size_t staticVertices = 0, refreshIndex = 0;
size_t hiddenTrees = 0, hiddenBuildings = 0;
koord hideCenter = koord::invalid;
uint16 hideRadius = 0;
bool hiddenAt(const grund_t *g) {
    return hideCenter != koord::invalid &&
           shortest_distance(g->get_pos().get_2d(), hideCenter) <= hideRadius;
}
void ghostMesh(Mesh &mesh, size_t start) {
    // Negative roughness selects screen-door transparency. The world shader
    // restores the material value, and the shadow pass skips the hidden model.
    for (size_t i = start; i < mesh.size(); ++i)
        mesh[i].mat.x = -1 - mesh[i].mat.x;
}
int cacheX0 = 0, cacheZ0 = 0, cacheX1 = 0, cacheZ1 = 0;
void clearScenery() {
    for (auto &entry : scenery)
        glDeleteBuffers(1, &entry.second.buffer);
    scenery.clear();
    blockModels.clear();
    movingModels.clear();
    movingVertices = instanceCount = meadowTiles = 0;
    staticVertices = refreshIndex = 0;
}
GLuint previewProgram = 0, previewFbo = 0, previewTexture = 0, previewDepth = 0, previewVbo = 0;
struct PreviewImage {
    std::vector<PIXVAL> pixels;
    uint64_t touched = 0;
};
std::unordered_map<uint64_t, PreviewImage> previewImages;
uint64_t previewTick = 0;
size_t previewBytes = 0;
int previewWidth = 0, previewHeight = 0;
void drawSceneryAndInstances(const Mat4 &vp, GLuint p) {
    for (const auto &entry : scenery) {
        const auto &block = entry.second;
        instances.collect(block.models, vp, p == shadowProgram);
        static std::vector<GLint> offsets;
        static std::vector<GLsizei> counts;
        offsets.clear();
        counts.clear();
        for (const auto &chunk : block.ranges)
            if (chunk.visible(vp) && (p!=shadowProgram || casterClip.visible(chunk))) {
                (p==shadowProgram ? shadowPass : mainPass).vertices += chunk.count;
                if (!offsets.empty() && offsets.back() + counts.back() == chunk.first)
                    counts.back() += chunk.count;
                else {
                    offsets.push_back(chunk.first);
                    counts.push_back(chunk.count);
                }
            }
        if (!offsets.empty()) {
            bindMesh(block.buffer, p);
            glMultiDrawArrays(GL_TRIANGLES, offsets.data(), counts.data(), GLsizei(counts.size()));
        }
    }
    instances.collect(movingModels, vp, p == shadowProgram);
    instances.flush(p);
}
Vec3 cacheCenter{-10000, 0, 0};
double nextCache = 0, lastTime = 0;
int knownX = 0, knownY = 0;

float fps = 0;
struct Geometry {
    std::shared_ptr<const Mesh> mesh, lod;
    float width = 1, depth = 1;
    float top = 0;
    bool hasDoors = false, hasRotors = false;
};
struct Asset : pak::ModelOptions {
    std::shared_ptr<const Geometry> geometry;
    std::filesystem::path package;
    size_t priority = 0;
    int variants = -1;
    float length() const { return sideways() ? geometry->width : geometry->depth; }
};
std::unordered_map<std::string, Asset> assets;
bool pakHasModel(const char *name) {
    return name && !assets.empty() && assets.count(name);
}
PlatformCatalog platforms;
PlatformStyle platformStyle(std::string_view name, int layout) {
    return platforms.get(name, layout);
}
double now() { return double(SDL_GetTicksNS()) / 1e9; }
enum class CpuClock { Thread, Process };
double cpuSeconds(CpuClock clock) {
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    const BOOL ok = clock == CpuClock::Thread
        ? GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)
        : GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    // Windows reports kernel and user time in 100 ns units.
    auto ticks = [](FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return ok ? double(ticks(kernel) + ticks(user)) * 1e-7 : 0.;
#else
    const auto id = clock == CpuClock::Thread ? CLOCK_THREAD_CPUTIME_ID : CLOCK_PROCESS_CPUTIME_ID;
    return double(clock_gettime_nsec_np(id)) * 1e-9;
#endif
}
// Optional cumulative diagnostics. Read the thread CPU clock only after
// a developer asks for the camera state, never during normal gameplay.
struct RenderCounters {
    bool measure = false;
    uint64_t frames = 0;
    double drawCPU = 0, meshCPU = 0, sceneryCPU = 0, overlayCPU = 0;
    double threadTime() const {
        return measure ? cpuSeconds(CpuClock::Thread) : 0.;
    }
} counters;

float verticalStep() {
    return stepHeight(map ? map->get_settings().get_way_height_clearance() : 0,
                      env_t::pak_height_conversion_factor);
}
float height(int h) { return float(h - (map ? map->get_groundwater() : 0)) * verticalStep(); }
unsigned hash(int x, int y) {
    unsigned h = unsigned(x) * 374761393u + unsigned(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
void logInitError(const char *stage, const char *message) {
    // With -debug and -log, Simutrans writes to both simu.log and stderr.
    if (dbg && env_t::verbose_debug >= log_t::LEVEL_ERROR) {
        dbg->error(stage, "%s", message);
    } else {
        fprintf(stderr, "%s: %s\n", stage, message);
    }
}
GLuint shader(GLenum type, const char *source) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        const char *stage = type == GL_VERTEX_SHADER ? "vertex" : "fragment";
        throw std::runtime_error(std::string(stage) + " shader compilation failed: " + log);
    }
    return s;
}
GLuint program(const char *vs, const char *fs) {
    GLuint p = glCreateProgram(), v = shader(GL_VERTEX_SHADER, vs),
           f = shader(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindFragDataLocation(p, 0, "outColor");
    glBindFragDataLocation(p, 1, "outSurface");
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("3D shader link failed: ") + log);
    }
    return p;
}
const char *uiVS = R"GLSL(#version 150
out vec2 uv;uniform float flip;
void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=vec2(p.x,mix(p.y,1-p.y,flip));gl_Position=vec4(p*2-1,0,1);}
)GLSL";
const char *uiFS = R"GLSL(#version 150
in vec2 uv;uniform sampler2D screen;uniform float transparent;out vec4 outColor;
void main(){vec3 c=texture(screen,uv).rgb;if(transparent>0.5&&c.r>.98&&c.g<.01&&c.b>.98)discard;outColor=vec4(c,1);}
)GLSL";
void bindMesh(GLuint buffer, GLuint p, GLuint vertexArray) {
    glBindVertexArray(vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const char *names[] = {"position", "normal", "vertexColor", "surface", "texCoord"};
    for (int i = 0; i < 5; i++) {
        GLint loc = glGetAttribLocation(p, names[i]);
        if (loc >= 0) {
            glEnableVertexAttribArray(GLuint(loc));
            glVertexAttribPointer(GLuint(loc), 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                  reinterpret_cast<void *>(size_t(i) * sizeof(Vec3)));
        }
    }
}
pak::CabCatalog cabCatalog;
std::string cabVehicle;
// The interior is independent of map chunks and never casts into the world
// shadow atlas. Keep one vehicle type resident and stream only live readings.
struct CabRenderer {
    GLuint shader = 0, shell = 0, instruments = 0;
    GLsizei shellCount = 0, instrumentCount = 0;
    CabKind kind = CabKind::Road;
    std::string vehicle;
    pak::CabCatalog::Source source = pak::CabCatalog::Source::Missing;
    pak::CabPanel panel;
    unsigned seconds = 0;
    bool loading = false, hasClock = false;
    int speed = 0;
    float pitch = 0, bank = 0, yaw = 0;
    Mesh readings;

    void init() {
        shader = program(cabVS, cabFS.c_str());
        glGenBuffers(1, &shell);
        glGenBuffers(1, &instruments);
    }
    void release() {
        glDeleteProgram(shader);
        glDeleteBuffers(1, &shell);
        glDeleteBuffers(1, &instruments);
        *this = {};
    }
    void draw(float aspect) {
        const bool changed = !shellCount || kind != cabKind || vehicle != cabVehicle;
        if (changed) {
            kind = cabKind;
            vehicle = cabVehicle;
            Mesh mesh;
            source = cabCatalog.resolve(vehicle, kind, mesh, panel, pakModelErrors);
            hasClock = std::any_of(panel.gauges.begin(), panel.gauges.end(), [](const auto &g) {
                return g.type == pak::CabPanel::Gauge::Clock;
            });
            glBindBuffer(GL_ARRAY_BUFFER, shell);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(Vertex)), mesh.data(),
                         GL_STATIC_DRAW);
            shellCount = GLsizei(mesh.size());
        }
        const Camera &body = cab.body;
        unsigned time = 0;
        if (hasClock) {
            // Match the calendar/day cycle of the status bar, including pause.
            static constexpr unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
            const unsigned count = env_t::show_month > env_t::DATE_FMT_MONTH ?
                                   days[map->get_last_month()%12] : 1;
            const auto ticks = map->get_ticks() % map->ticks_per_world_month;
            time = unsigned((uint64_t(ticks)*count*86400 / map->ticks_per_world_month) % 86400);
        }
        if (changed || cabSpeed != speed || time != seconds || loading != cabLoading ||
            (panel.readings && yaw != body.yaw) ||
            (panel.readings == CabKind::Aircraft && (pitch != body.pitch || bank != body.roll))) {
            speed = cabSpeed;
            loading = cabLoading;
            seconds = time;
            pitch = body.pitch;
            bank = body.roll;
            yaw = body.yaw;
            readings.clear();
            panel.update(readings, speed, pitch, bank, yaw, seconds, loading);
            glBindBuffer(GL_ARRAY_BUFFER, instruments);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(readings.size() * sizeof(Vertex)),
                         readings.data(), GL_STREAM_DRAW);
            instrumentCount = GLsizei(readings.size());
        }
        // Transform eye-relative metres on the GPU so a moving vehicle or a
        // turn of the driver's head does not invalidate the static buffer.
        Camera local = camera;
        local.eye = {};
        const Mat4 vp = local.vp(aspect);
        const Vec3 f = body.forward(), r = body.viewRight(), u = cross(r, f);
        const float basis[] = {r.x, r.y, r.z, u.x, u.y, u.z, -f.x, -f.y, -f.z};
        glUseProgram(shader);
        glUniformMatrix4fv(glGetUniformLocation(shader, "vp"), 1, GL_FALSE, vp.m);
        glUniformMatrix3fv(glGetUniformLocation(shader, "basis"), 1, GL_FALSE, basis);
        glUniform1f(glGetUniformLocation(shader, "night"), darkness);
        bindMesh(shell, shader);
        glDrawArrays(GL_TRIANGLES, 0, shellCount);
        if (instrumentCount) {
            bindMesh(instruments, shader);
            glDrawArrays(GL_TRIANGLES, 0, instrumentCount);
        }
    }
} cabRenderer;
void loadSurfaceMaps(const std::filesystem::path &path) {
    raw_image_t source;
    if (!source.read_from_file(path.u8string().c_str()) || source.get_width() < 64 ||
        source.get_height() < 32 || source.get_width() > 8192 || source.get_height() > 4096 ||
        source.get_width() != source.get_height() * 2 ||
        source.get_format() != raw_image_t::FMT_RGBA8888)
        throw std::runtime_error("Material atlas must be a RGB/RGBA PNG, four columns by two rows");
    // Texture-array layers have independent repeat wrapping and mipmaps. Atlas
    // neighbours can never bleed into grass or asphalt at oblique viewing angles.
    const int size = int(std::min(source.get_width() / 4, source.get_height() / 2)) - 4;
    glBindTexture(GL_TEXTURE_2D_ARRAY, materialTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, size, size, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 nullptr);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, GLint(source.get_width()));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int i = 0; i < 8; i++) {
        const uint32 x = uint32(i % 4) * source.get_width() / 4 + 2;
        const uint32 y = uint32(i / 4) * source.get_height() / 2 + 2;
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        source.access_pixel(x, y));
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    GLint extensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
    for (GLint i = 0; i < extensions; i++)
        if (std::strcmp(reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i))),
                        "GL_EXT_texture_filter_anisotropic") == 0) {
            constexpr GLenum anisotropy = 0x84fe, maximum = 0x84ff;
            GLfloat limit = 1;
            glGetFloatv(maximum, &limit);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, anisotropy, std::min(8.f, limit));
        }
    textured = true;
    fprintf(stderr, "pak3d: material atlas %d x %d x 8\n", size, size);
}
void bindSurfaces(GLuint p) {
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, pakSpriteTexture ? pakSpriteTexture : pavingTexture);
    glUniform1i(glGetUniformLocation(p, "spriteMaps"), 6);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D_ARRAY,pavingTexture);
    glUniform1i(glGetUniformLocation(p,"pavingMaps"),5);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, materialTexture);
    glUniform1i(glGetUniformLocation(p, "surfaceMaps"), 3);
    glUniform1f(glGetUniformLocation(p, "textured"), textured ? 1.f : 0.f);
}
#include "infrastructure.inc"
#include "paving.inc"
#include "pak_cache.inc"
// Only nearby boarding or departing cars need history. Never dereference
// the stored keys. Unseen entries expire at the end of the frame.
std::unordered_map<const vehicle_t *, PassengerDoors> passengerDoors;
std::unordered_map<const vehicle_t *, RotorMotion> rotorMotion;

// F9 is a comparison, not a disk reload. Keep immutable OBJ meshes and
// their own texture arrays alive while rebuilding the native-image view.
// The currently inactive tables are never consulted by the renderer.
struct HiddenModels {
    decltype(assets) mappings;
    pak::CabCatalog cabs;
    PlatformCatalog stops;
    StructureTable ways, fittings, spans, tunnels;
    bool materials = false;
    unsigned errors = 0;
    void swapActive() {
        mappings.swap(assets);
        cabs.entries.swap(cabCatalog.entries);
        stops.rows.swap(platforms.rows);
        ways.swap(wayForms);
        fittings.swap(attachments);
        spans.swap(bridges);
        tunnels.swap(tubes);
        std::swap(materials,textured);
        std::swap(errors,pakModelErrors);
    }
};
std::optional<HiddenModels> hiddenModels;
std::string loadedPakDir;
#include "pak_inventory.inc"

// F9 only hides additional models. Keep the same common, data-defined
// interiors for first-person viewing, even in a pure sprite pack.
void loadCommonCabs() {
    auto manifest=std::filesystem::u8path(env_t::data_dir)/"pak3d"/"cabs"/"cab.tab";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(manifest,ec)) return;
    pakModelErrors+=cabCatalog.read(manifest);
    auto &rows=cabCatalog.entries;
    for (auto it=rows.begin();it!=rows.end();) {
        if (it->first.front()!='@') it=rows.erase(it);
        else ++it;
    }
}

std::vector<std::filesystem::path> modelManifests() {
    namespace fs = std::filesystem;
    std::vector<fs::path> manifests;
    if (pakSprites && !preferModels) {
        loadCommonCabs();
        return manifests;
    }
    auto collect = [&](const fs::path &root, bool explicitChoice = false) {
        std::error_code ec;
        std::vector<fs::path> entries;
        auto add = [&](const fs::path &dir) {
            std::error_code ignored;
            if (fs::is_regular_file(dir/"models.tab", ignored))
                entries.push_back(dir/"models.tab");
            if (fs::is_regular_file(dir/"cab.tab", ignored))
                entries.push_back(dir/"cab.tab");
        };
        add(root);
        const size_t direct = entries.size();
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code ignored;
            if (it->is_directory(ignored)) add(it->path());
        }
        if (ec && (explicitChoice || ec != std::errc::no_such_file_or_directory)) {
            ++pakModelErrors;
            fprintf(stderr,"pak3d: cannot read model pack %s\n",root.u8string().c_str());
        }
        std::sort(entries.begin()+direct, entries.end());
        for (auto &entry : entries) {
            // A directly selected pack always has final priority, even
            // when its directory was already found in the user profile.
            auto old = std::find(manifests.begin(), manifests.end(), entry);
            if (old != manifests.end()) manifests.erase(old);
            manifests.push_back(entry);
        }
    };
    collect(fs::u8path(env_t::data_dir)/"pak3d");
    if (!env_t::pak_dir.empty()) collect(fs::u8path(env_t::pak_dir)/"pak3d");
    if (strcmp(env_t::user_dir, env_t::data_dir)) collect(fs::u8path(env_t::user_dir)/"pak3d");
    if (pakSprites && !chosenModels.empty()) collect(chosenModels, true);
    // An interior pack can be installed independently of exterior models.
    manifests.erase(std::remove_if(manifests.begin(), manifests.end(), [](const auto &path) {
        if (path.filename() != "cab.tab") return false;
        pakModelErrors += cabCatalog.read(path);
        return true;
    }), manifests.end());
    return manifests;
}

void resetPlacements() {
    // All placement references must go before destroying a pak's meshes.
    clearScenery();
    instances.clear();
    passengerDoors.clear();
    rotorMotion.clear();
    ++pakModelGeneration;
    cabRenderer.shellCount = 0;
    nextCache = 0;
    glDeleteTextures(1, &pakSpriteTexture);
    pakSpriteTexture = 0;
    pakCache = {};
    previewImages.clear();
    previewBytes = 0;
}
void loadAssets() {
    resetPlacements();
    hiddenModels.reset();
    loadedPakDir = env_t::pak_dir;
    pakModelErrors = 0;
    cabCatalog.entries.clear();
    assets.clear();
    platforms.rows.clear();
    wayForms.clear(); attachments.clear(); bridges.clear(); tubes.clear();
    // Rules also interpret 2D images (e.g. which tracks are paint).
    // Keep them active during an F9 comparison. They never load OBJ files.
    namespace fs=std::filesystem;
    auto &definitions=displayRules();
    definitions.clear();
    pakModelErrors+=definitions.load(fs::u8path(env_t::data_dir)/"pak3d");
    if (!env_t::pak_dir.empty())
        pakModelErrors+=definitions.load(fs::u8path(env_t::pak_dir)/"pak3d");
    if (strcmp(env_t::user_dir, env_t::data_dir)) pakModelErrors+=definitions.load(fs::u8path(env_t::user_dir)/"pak3d");
    if (pakSprites && !chosenModels.empty()) pakModelErrors+=definitions.load(chosenModels);
    if (ready) nativeStructures();
    if (!materialTexture)
        glGenTextures(1, &materialTexture);
    if (!pavingTexture) glGenTextures(1,&pavingTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY,pavingTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,1,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    textured = false;
    glBindTexture(GL_TEXTURE_2D_ARRAY, materialTexture);
    const unsigned char white[32] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
                                     255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
                                     255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 1, 1, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    const auto manifests = modelManifests();
    if (pakSprites)
        fprintf(stderr, "pak-sprites: reconstructing from native pak images with %zu model packs\n",
                manifests.size());
    // Many native descriptors share one shape. Keep a single expanded copy,
    // including the distant mesh, while allowing per-mapping scale and yaw.
    std::unordered_map<std::filesystem::path, std::shared_ptr<const Geometry>> loaded;
    MeshPool models;
#ifdef _WIN32
    double nextPump = 0;
#endif
    size_t priority = 0;
    for (const auto &path : manifests) {
        ++priority;
        std::ifstream f(path);
        if (!f) {
            ++pakModelErrors;
            fprintf(stderr, "pak3d: cannot open %s\n", path.u8string().c_str());
            continue;
        }
        readStructures(path.parent_path());
        loadPaving(path.parent_path());
        std::string line;
        size_t lineNumber = 0;
        while (std::getline(f, line)) {
            if (++lineNumber == 1 && line.compare(0,3,"\xef\xbb\xbf") == 0)
                line.erase(0,3);
            std::istringstream in(line);
            in >> std::ws;
            if (in.eof() || in.peek() == '#') continue;
            std::string name;
            try {
                std::filesystem::path relative;
                const auto options = pak::readMapping(in,name,relative);
                if (name == "@materials") {
                    loadSurfaceMaps(path.parent_path() / relative);
                    continue;
                }
                const auto key = path.parent_path() / relative;
                auto &geometry = loaded[key];
                if (!geometry) {
#ifdef _WIN32
                    // Keep the window responsive even on a cold disk. Preserve
                    // queued input and close events for the main event loop.
                    if (now() >= nextPump) {
                        SDL_PumpEvents();
                        nextPump = now() + .1;
                    }
#endif
                    auto shape = std::make_shared<Geometry>();
                    shape->mesh = models.keep(loadObj(key, &shape->hasDoors));
                    const auto lodPath = path.parent_path() / "lod" / relative;
                    std::error_code ec;
                    if (std::filesystem::is_regular_file(lodPath,ec)) {
                        try {
                            shape->lod = models.keep(loadObj(lodPath));
                        } catch (const std::exception &e) {
                            ++pakModelErrors;
                            fprintf(stderr,"pak3d: ignoring optional LOD %s: %s\n",
                                    lodPath.u8string().c_str(),e.what());
                        }
                    }
                    float minZ = 1e30f, maxZ = -1e30f, minX = 1e30f, maxX = -1e30f;
                    for (const auto &v : *shape->mesh) {
                        if (v.mat.z>=rotorSurface) shape->hasRotors=true;
                        minX = std::min(minX, v.p.x);
                        maxX = std::max(maxX, v.p.x);
                        minZ = std::min(minZ, v.p.z);
                        maxZ = std::max(maxZ, v.p.z);
                        shape->top = std::max(shape->top, v.p.y);
                    }
                    // Keep the building scale fixed across detail transitions.
                    if (shape->lod)
                        for (const auto &v : *shape->lod)
                            shape->top = std::max(shape->top, v.p.y);
                    shape->depth = std::max(.001f, maxZ - minZ);
                    shape->width = std::max(.001f, maxX - minX);
                    geometry = shape;
                }
                Asset asset{options,geometry,path.parent_path(),priority};
                // A later user pack may override a procedural stop with an OBJ.
                platforms.rows.erase(name);
                assets[name] = std::move(asset);
            } catch (const std::exception &e) {
                ++pakModelErrors;
                fprintf(stderr, "pak3d: %s:%zu: %s: %s\n", path.u8string().c_str(),
                        lineNumber, name.c_str(), e.what());
            }
        }
        for (const auto file : {"platforms.tab", "bus-stops.tab"}) {
            std::ifstream stops(path.parent_path() / file);
            size_t row = 0;
            while (std::getline(stops, line)) {
                ++row;
                if (!platforms.parse(line))
                    fprintf(stderr, "pak3d: invalid %s line %zu in %s\n", file, row, path.parent_path().u8string().c_str());
            }
        }
    }
    fprintf(stderr, "pak3d: loaded %zu model mappings (%zu shared meshes), %zu unique vertex arrays including LODs\n",
            assets.size(), loaded.size(), models.size());
}
unsigned boardingSides(const vehicle_t *v, Vec3 modelX);
void animateDoors(InstancePose &pose, const vehicle_t *v) {
    const auto c = v->get_convoi();
    if (!c || c == reinterpret_cast<const convoi_t *>(1) ||
        v->get_desc()->get_freight_type()->get_index() != 0) return;
    const bool loading = c->is_loading() && c->get_akt_speed() == 0;
    if (!loading && passengerDoors.empty()) return;
    auto it = passengerDoors.find(v);
    if (it == passengerDoors.end()) {
        if (!loading) return;
        it = passengerDoors.try_emplace(v).first;
    }
    auto &motion = it->second;
    if (loading && motion.needsPlatform(c->get_arrived_time())) {
        motion.setPlatform(c->get_arrived_time(), boardingSides(v, pose.x));
    }
    if (!motion.sides) {
        motion.visible = loading;
        return;
    }
    // Buses and aircraft have fixed passenger doors on the model itself.
    if (v->get_waytype() != road_wt && v->get_waytype() != air_wt) motion.alignVehicle(pose.x);
    const float amount = motion.sample(map->get_ticks(), loading);
    motion.visible = loading || amount > 0;
    if (amount > 0) pose.setDoors(motion.sides, amount);
}
bool asset(Mesh &mesh, const std::string &name, const std::string &fallback, Vec3 pos,
           Vec3 scale = {1, 1, 1}, float rotation = 0, float vehicleLength = 0, unsigned ends=0,
           const vehicle_t *vehicle=nullptr, int owner=-1) {
    auto it = assets.find(name);
    // When migrating a pakset, an OBJ category must not hide all the
    // as-yet unconverted native descriptors in that category. Generic
    // fittings without their own native image may still use the OBJ pack.
    if (it == assets.end() && (!pakSprites || rules("support",fallback).has("allowModel")))
        it = assets.find(fallback);
    if (it == assets.end())
        return pakSprites && pakSupport(mesh,name,fallback,pos,scale,rotation);
    const auto &a = it->second;
    scale = a.fit(scale,vehicleLength,a.geometry->width,a.geometry->depth);
    auto livery=a.livery;
    if (a.ownerPaint && livery.active()) {
        if (vehicle) owner=vehicle->get_owner_nr();
        if (owner>=0 && owner<MAX_PLAYER_COUNT && owner!=PLAYER_UNOWNED) {
            const auto ramps=display_get_player_ramps(owner);
            livery.body.replacement=color(get_color_rgb((ramps&255)+4));
            livery.stripe.replacement=color(get_color_rgb((ramps>>8)+4));
        }
    }
    if (ends && std::cos(a.rotation)<0) ends^=4;
    const auto &shape = *a.geometry;
    const float lodDistance = vehicleLength > 0 || (vehicle && shape.hasDoors) ? 9.f
                              : (fallback == "@tree" || fallback == "@pine") ? 10.f
                                                                             : 14.f;
    // Preserve close-up door motion and the original detail in GUI previews.
    const bool distant = (allowLod || &mesh == &dynamicMesh) &&
                         dot(pos - camera.eye, pos - camera.eye) > lodDistance * lodDistance &&
                         shape.lod && !shape.lod->empty();
    const auto &source = distant ? *shape.lod : *shape.mesh;
    if (&mesh == &staticMesh || &mesh == &dynamicMesh) {
        if (!source.empty()) {
            InstancePose pose(pos, scale, rotation + a.rotation);
            pose.livery = livery;
            pose.hidden=-float(ends);
            if (vehicle && shape.hasDoors && !distant) animateDoors(pose, vehicle);
            instances.place(&mesh == &staticMesh ? blockModels : movingModels, source, pose);
        }
    } else {
        // GUI miniatures and compound procedural shapes still need a CPU mesh.
        const auto first = mesh.size();
        append(mesh, source, pos, scale, rotation + a.rotation);
        if (vehicleLength>0)
            for(size_t i=first;i<mesh.size();++i) resolveTrainLamp(mesh[i],ends);
        if (livery.active())
            for (size_t i = first; i < mesh.size(); ++i)
                mesh[i].c = livery.apply(mesh[i].c);
    }
    return true;
}
void corners(const grund_t *g, Vec3 (&p)[4], bool way = false) {
    const float step = verticalStep();
    const float x = float(g->get_pos().x), z = float(g->get_pos().y);
    const float base = height(g->get_hoehe() + (way ? g->get_bridge_slope_extra_height() : 0));
    int sl = way ? g->get_weg_hang() : g->get_grund_hang();
    // NW, NE, SE, SW in Simutrans grid coordinates.
    p[0] = {x, base + corner_nw(sl) * step, z};
    p[1] = {x + 1, base + corner_ne(sl) * step, z};
    p[2] = {x + 1, base + corner_se(sl) * step, z + 1};
    p[3] = {x, base + corner_sw(sl) * step, z + 1};
}
float surface(const grund_t *g, float x, float z, bool way = false) {
    Vec3 p[4];
    corners(g, p, way);
    return p[0].y * (1 - x) * (1 - z) + p[1].y * x * (1 - z) + p[2].y * x * z +
           p[3].y * (1 - x) * z;
}
#include "pak_models.inc"
void terrainWalls(Mesh &mesh, const grund_t *g, bool miniature = false) {
    if (!g->ist_karten_boden())
        return;
    Vec3 p[4];
    // Use the terrain, not an elevated way or a bridge deck. Filling down
    // from a deck would obstruct the road/water underneath the bridge.
    corners(g, p);
    if (g->is_water())
        for (auto &v : p)
            v.y = height(g->get_hoehe()) + .035f;
    const float base = std::min({p[0].y, p[1].y, p[2].y, p[3].y}) - .12f;
    for (int edge = 0; edge < 4; edge++) {
        const koord delta(static_cast<ribi_t::ribi>(1 << edge));
        const auto neighbor = map->lookup_kartenboden(g->get_pos().get_2d() + delta);
        if (!neighbor && !miniature)
            continue; // The map boundary has its own skirt.
        Vec3 n[4] = {{0, base, 0}, {0, base, 0}, {0, base, 0}, {0, base, 0}};
        if (neighbor) {
            corners(neighbor, n);
            if (neighbor->is_water())
                for (auto &v : n)
                    v.y = height(neighbor->get_hoehe()) + .035f;
        }
        // A preview includes a thin base below the isolated tile. Extend its
        // real walls to that base, rather than layering two coplanar faces.
        const float lowerA = n[(edge + 3) % 4].y, lowerB = n[(edge + 2) % 4].y;
        retainingWall(mesh, p[edge], p[(edge + 1) % 4], miniature ? std::min(base, lowerA) : lowerA,
                      miniature ? std::min(base, lowerB) : lowerB);
    }
}
void strip(Mesh &mesh, const grund_t *g, float ax, float az, float bx, float bz, float width,
           float lift, Vec3 col, Surface kind = Plain) {
    Vec3 a{float(g->get_pos().x) + ax, surface(g, ax, az, true) + lift, float(g->get_pos().y) + az},
        b{float(g->get_pos().x) + bx, surface(g, bx, bz, true) + lift, float(g->get_pos().y) + bz};
    Vec3 side = normalize(cross(b - a, {0, 1, 0})) * width * .5f;
    quad(mesh, a + side, b + side, b - side, a - side, col, material(kind));
}
bool railGeometry(const weg_t *w) {
    const auto wt = w->get_desc()->get_waytype();
    return wt == track_wt || wt == tram_wt || wt == narrowgauge_wt || wt == monorail_wt ||
           wt == maglev_wt;
}
// A legacy OTRP four-way image can represent two independent curves.
// Explicitly opt in for authored roads and waterways. An ordinary crossing,
// two separate way objects or a native sprite still use the default path.
bool splitWay(const weg_t *w) {
    if (!w->is_close_diagonal()) return false;
    if (railGeometry(w)) return true;
    if (w->get_waytype()!=road_wt && w->get_waytype()!=water_wt) return false;
    const auto name=w->get_desc()->get_name();
    return (!pakSprites || form(wayForms,name).authored) && rules("way",name).has("closeLegs");
}
WayGeometry wayGeometry(const grund_t *g, const weg_t *w, int leg = 0) {
    // A road cubic takes the tile centre, a channel runs along the chord.
    if (leg && w->is_close_diagonal())
        return {closeDiagonalLeg(w->is_close_diagonal(), leg), w->get_waytype()!=road_wt};
    return {w->get_ribi_unmasked(),
            (railGeometry(w) || w->get_waytype()==water_wt) &&
            g->get_weg_hang() == slope_t::flat && w->calc_diagonal()};
}
int railLeg(const weg_t *way,int edge) {
    return way->is_close_diagonal() && !(closeDiagonalLeg(way->is_close_diagonal(),1)&edge) ? 2 : 1;
}
int railLegBits(const weg_t *way,int edge) {
    return way->is_close_diagonal() ?
        closeDiagonalLeg(way->is_close_diagonal(),railLeg(way,edge)) : way->get_ribi_unmasked();
}
bool smoothTram(const weg_t *way) {
    return (way->get_desc()->is_tram() || way->get_desc()->get_waytype()==tram_wt) &&
           rules("way",way->get_desc()->get_name()).has("smoothDiagonal");
}
bool sharedTramEdge(const grund_t *g,const weg_t *w,int edge);
// Follow the active switch image on the far side of a corner. A four-way
// OTRP image may instead contain two separate curves.
bool railContinuesDiagonal(const grund_t *g,const weg_t *w,int entry,int turn) {
    const int corner=turn==(entry+1)%4 ? entry : turn;
    const auto edge=ribi_t::ribi(1<<turn);
    grund_t *far=nullptr;
    if (!g->get_neighbour(far,w->get_waytype(),edge) ||
        far->get_weg_hang()!=slope_t::flat) return false;
    const auto back=ribi_t::backward(edge);
    const auto way=far->get_weg(w->get_waytype(),back);
    if (!way) return false;
    const int farBits=railLegBits(way,back);
    const int routes=railRoutes(farBits,way->get_switch_image_nr(),way->get_desc()->get_name());
    return (routes&(1<<((corner+2)%4)))!=0;
}
// A plain straight may share its last half-tile with the start of a
// diagonal. Resolve the other end of that corner from either side of the
// seam, respecting the selected switch image and the connected OTRP leg.
int railTransitionTurn(const grund_t *g,const weg_t *w,int k,
                       const grund_t *neighbor,const weg_t *other) {
    // An opted-in tram can approach either leg of an OTRP double curve.
    if ((w->is_close_diagonal() || other->is_close_diagonal()) &&
        (!smoothTram(w) || !smoothTram(other))) return 0;
    const int bits=railLegBits(w,1<<k), next=railLegBits(other,1<<((k+2)%4));
    // An embedded terminal contributes the same half-tile as a straight
    // street. Keep ordinary buffers and independent railway ends fixed.
    const int back=1<<((k+2)%4);
    const bool end=bits==(1<<k) || next==back;
    if (end && (!sharedTramEdge(g,w,1<<k) || !sharedTramEdge(neighbor,other,back))) return 0;
    const bool straight=bits==5 || bits==10 || bits==(1<<k);
    if (!straight && next!=5 && next!=10 && next!=back) return 0;
    const auto bend=ribi_t::ribi(straight ? next : bits);
    if (!ribi_t::is_bend(bend)) return 0;
    const int entry=straight ? (k+2)%4 : k;
    const int turn=(bend&(1<<((entry+1)%4))) ? (entry+1)%4 : (entry+3)%4;
    return railContinuesDiagonal(straight?neighbor:g,w,entry,turn) ? turn+1 : 0;
}

// Two adjacent tram bends facing the same way share a displaced edge.
// Derive it from the tracks, so the same shape works on a street or on
// reserved track. Never move a switch, or the end of a non-tram track.
float tramInset(const grund_t *g,const weg_t *w,int k,
                const grund_t *neighbor,const weg_t *other) {
    if (!smoothTram(w) || !smoothTram(other)) return 0;
    const int back=(k+2)%4;
    const int bits=railLegBits(w,1<<k), next=railLegBits(other,1<<back);
    if (!ribi_t::is_bend(ribi_t::ribi(bits)) || !ribi_t::is_bend(ribi_t::ribi(next))) return 0;
    const int turn=(bits&(1<<((k+1)%4))) ? (k+1)%4 : (k+3)%4;
    if (!(next&(1<<turn))) return 0;
    const int count=int(railContinuesDiagonal(g,w,k,turn)) +
                    int(railContinuesDiagonal(neighbor,other,back,turn));
    return float(count)*RoadBend::trim;
}
bool smoothRoad(const grund_t *g,const weg_t *w);
bool sharedTramEdge(const grund_t *g,const weg_t *w,int edge) {
    if (!smoothTram(w)) return false;
    const auto street=g->get_weg(road_wt,ribi_t::ribi(edge));
    return smoothRoad(g,street) && railLegBits(street,edge)==railLegBits(w,edge);
}
// Mesh, catenary and rolling stock must agree about a change of grade.
// Only a tram following the same authored street may borrow the ramp.
void railJoin(RailJoins &joins,const grund_t *g,const weg_t *w,int k,
              const grund_t *neighbor,const weg_t *other) {
    const int back=1<<((k+2)%4);
    const bool grade=g->get_weg_hang()!=slope_t::flat || neighbor->get_weg_hang()!=slope_t::flat;
    if (grade && (!sharedTramEdge(g,w,1<<k) || !sharedTramEdge(neighbor,other,back))) return;
    const int turn=railTransitionTurn(g,w,k,neighbor,other);
    if (grade && !turn) return;
    if (grade) joins.gradeEdge=k+1;
    joins.turn[k]=turn;
    joins.inset[k]=grade ? 0 : tramInset(g,w,k,neighbor,other);
    joins.neighbor[k]=railRoutes(railLegBits(other,back),other->get_switch_image_nr(),
                                other->get_desc()->get_name());
}
// Two wide channels may need a narrower cross-section on a shared tile.
// Leave the normal gauge elsewhere, tapering both sides to a common seam.
float waterWidthScale(const grund_t *g,const weg_t *w) {
    if (w->get_waytype()!=water_wt ||
        !(w->is_close_diagonal() || g->has_two_same_waytype_ways())) return 1.f;
    return std::clamp(rules("way",w->get_desc()->get_name()).num("closeWaterScale",1.f),.5f,1.f);
}
// Resolve both sides of a bend before laying the deck or its fittings.
RailTile wayArms(const grund_t *g,const weg_t *w,const WayGeometry &geometry,Vec3 center,bool rail) {
    RailTile tile{};
    const bool connect=railGeometry(w) || w->get_waytype()==water_wt;
    const float width=waterWidthScale(g,w);
    for (int k=0;k<4;k++) if (geometry.bits&(1<<k)) {
        const auto edge=WayGeometry::edge(k);
        const auto direction=geometry.outward(k);
        const auto side=cross(direction,{0,1,0})*width;
        const Vec3 end{float(g->get_pos().x)+edge.x,surface(g,edge.x,edge.z,true),
                       float(g->get_pos().y)+edge.z};
        tile.arm[k]={center,end,side,side};
        grund_t *neighbor=nullptr;
        if (!connect || !g->get_neighbour(neighbor,w->get_waytype(),ribi_t::ribi(1<<k))) continue;
        const int reverse=(k+2)%4;
        const auto other=neighbor->get_weg(w->get_waytype(),ribi_t::ribi(1<<reverse));
        if (!other) continue;
        const auto adjacent=wayGeometry(neighbor,other,railLeg(other,1<<reverse));
        if (rail) railJoin(tile.joins,g,w,k,neighbor,other);
        const float common=std::min(width,waterWidthScale(neighbor,other));
        tile.arm[k].endSide=wayJoinSide(direction,adjacent.outward(reverse)*-1.f)*common;
    }
    return tile;
}
#include "scenery_ways.inc"
#include "pak_bridge.inc"
bool expressCorner(grund_t *g, const weg_t *w) {
    if (!w || (!ribi_t::is_bend(w->get_ribi_unmasked()) && !splitWay(w)) ||
        g->get_weg_hang() != slope_t::flat)
        return false;
    if (g->is_halt()) {
        auto b = g->find<gebaeude_t>();
        return b && b->get_tile() && b->get_tile()->get_desc()->get_extra() == road_wt &&
               gebaeude_t::get_diagonal_layout_ribi(b->get_tile()->get_layout()) != ribi_t::none;
    }
    if (g->has_two_ways() && !g->has_two_same_waytype_ways()) {
        auto other = g->get_weg_nr(g->get_weg_nr(0)==w ? 1 : 0);
        const auto &kind = form(wayForms,other->get_desc()->get_name()).kind;
        if (kind.empty() || kind=="way" || kind=="road" || kind=="highway" || g->get_crossing())
            return false;
    }
    // Imported local roads have their own bent and diagonal sprites too.
    if (!form(wayForms,w->get_desc()->get_name()).kind.empty()) return true;
    auto street = dynamic_cast<const strasse_t *>(w);
    if (raisedWay(g) || form(wayForms,w->get_desc()->get_name()).kind=="highway") return true;
    if (auto wo=g->get_wayobj(road_wt); wo && form(attachments,wo->get_desc()->get_name()).kind=="edge")
        return true;
    return street && street->get_overtaking_mode_raw() <= oneway_mode &&
           roadStyle(w->get_desc()->get_name(), w->get_max_speed(), w->hat_gehweg()).highway;
}
// Authored roads may lend part of an approach to the adjoining curve.
// The bend itself stays flat. A ramp can be its straight neighbour.
bool smoothRoad(const grund_t *g,const weg_t *w) {
    if (!w) return false;
    const auto bits=w->get_ribi_unmasked();
    if (g->get_weg_hang()!=slope_t::flat && bits!=5 && bits!=10) return false;
    const auto name=w->get_desc()->get_name();
    const auto &profile=form(wayForms,name);
    if (pakSprites && !profile.authored) return false;
    return rules("way",name).has("smoothDiagonal") && !profile.piece;
}

ribi_t::ribi roadLeg(const weg_t *w,int edge) {
    const int state=w->is_close_diagonal();
    return state && splitWay(w) ? ribi_t::ribi(closeDiagonalLeg(state,railLeg(w,edge))) : w->get_ribi_unmasked();
}

bool continuesDiagonal(grund_t *g,const weg_t *w,ribi_t::ribi edge) {
    grund_t *other=nullptr;
    if (!g->get_neighbour(other,road_wt,edge)) return false;
    const auto back=ribi_t::backward(edge);
    const auto next=other->get_weg(road_wt,back);
    return expressCorner(other,next) &&
           ribi_t::are_disjoint_bends(roadLeg(w,edge),roadLeg(next,back));
}

RoadBend roadBend(grund_t *g,const weg_t *w) {
    if (!w) return {};
    const auto bits=w->get_ribi_unmasked();
    RoadBend bend{expressCorner(g,w),0};
    const bool smooth=(bend.express || !ribi_t::is_bend(bits)) && smoothRoad(g,w);
    if (!bend.express && !smooth) return {};
    if (smooth && ribi_t::is_single(bits) && g->has_two_same_waytype_ways())
        bend.stub=bits;
    for (int k=0;k<4;++k) if (bits&(1<<k)) {
        const auto edge=ribi_t::ribi(1<<k);
        if (bend.express && continuesDiagonal(g,w,edge)) {
            bend.diagonalEdges|=edge;
            continue;
        }
        grund_t *other=nullptr;
        if (!smooth || !g->get_neighbour(other,road_wt,edge)) continue;
        const auto back=ribi_t::backward(edge);
        const auto next=other->get_weg(road_wt,back);
        if (!smoothRoad(other,next)) continue;
        const auto far=roadLeg(next,back);
        if (!(far & back)) continue;
        if (bend.express && expressCorner(other,next)) {
            // Adjacent bends facing the same side form a U. Pull both
            // ends of their shared cross-section inward, once for each
            // diagonal leg. Both tiles see exactly the same offset.
            const auto turn=ribi_t::ribi(far & ~back);
            if (ribi_t::is_single(turn) && (roadLeg(w,edge) & turn)) {
                const int count=int(continuesDiagonal(g,w,turn)) +
                                int(continuesDiagonal(other,next,turn));
                bend.inset[k]=float(count)*RoadBend::trim;
            }
            continue;
        }
        if (!bend.express && !expressCorner(other,next)) continue;
        const auto approach=bend.express ? far : bits;
        if (ribi_t::is_bend(approach)) continue;
        const auto turn=ribi_t::ribi(bend.express ? roadLeg(w,edge) & ~edge : far & ~back);
        if (!ribi_t::is_single(turn) ||
            !continuesDiagonal(bend.express ? g:other,bend.express ? w:next,turn)) continue;
        bend.turns[k]=turn==1 ? 1 : turn==2 ? 2 : turn==4 ? 3 : 4;
        auto base=bend.express ? other : g;
        const bool stub=ribi_t::is_single(approach) && base->has_two_same_waytype_ways();
        // Reserve the crossing and the platform. Shared tram tracks
        // already curve from the middle of the tile and use the full arc.
        if ((approach&5 && approach&10) || stub || base->get_crossing() ||
            base->ist_tunnel() || (base->is_halt() && !base->has_two_ways()))
            bend.junctionEdges|=edge;
    }
    return bend;
}
// The road cross-section turns before the boundary, so its left and
// right edges meet an incline at different times. Lift each vertex on the
// actual ramp side of the seam. Both meshes evaluate the same ground plane.
void gradeRoadJoin(Mesh &mesh,size_t first,grund_t *g,int k,Vec3 center,bool both=false) {
    grund_t *adjacent=nullptr;
    if (!g->get_neighbour(adjacent,road_wt,ribi_t::ribi(1<<k))) return;
    const bool ramp=g->get_weg_hang()!=slope_t::flat;
    const auto slope=ramp?g:adjacent;
    if (slope->get_weg_hang()==slope_t::flat) return;
    const auto axis=roadAxis(k);
    const auto step=ramp?axis*-1:axis;
    const auto border=center+axis*.5f;
    const float level=surface(slope,.5f-step.x*.5f,.5f-step.z*.5f,true);
    const float dy=surface(slope,.5f+step.x*.5f,.5f+step.z*.5f,true)-level;
    gradeRoad(mesh,first,border,step,level-center.y,dy);
    // A single tram mesh can cover two curved halves of the same ramp.
    if (ramp && both) gradeRoad(mesh,first,border+step,step,0,-dy);
}

float seatSurface(grund_t *g, waytype_t wt, Vec3 p);
// Render each connection from the same topology the route finder uses.
void wayMesh(Mesh &mesh, grund_t *g, weg_t *w, int leg = 0) {
    if (pakSprites && !leg && pakBridgeWay(mesh,g,w)) return;
    if (!leg && splitWay(w)) {
        wayMesh(mesh, g, w, 1);
        wayMesh(mesh, g, w, 2);
        return;
    }
    const auto geometry = wayGeometry(g, w, leg);
    const auto bits = ribi_t::ribi(geometry.bits);
    const auto wt = w->get_desc()->get_waytype();
    const bool road = wt == road_wt, water = wt == water_wt, air = wt == air_wt;
    const bool mono = wt == monorail_wt, maglev = wt == maglev_wt;
    const bool tram = wt == tram_wt || w->get_desc()->is_tram();
    const bool narrow = wt == narrowgauge_wt;
    const bool rail = wt == track_wt || tram || narrow;
    const bool runway = air && w->get_desc()->get_styp() == type_runway;
    const bool sharedRoad = !road && g->hat_weg(road_wt);
    const float ax = geometry.center.x, az = geometry.center.z;
    const Vec3 center{float(g->get_pos().x) + ax, surface(g, ax, az, true),
                      float(g->get_pos().y) + az};
    const float distance2 = allowLod ? dot(center - camera.eye, center - camera.eye) : 0;
    const auto &placement=pathPlacement();
    const bool detail=distance2<placement.detail2;
    const bool closeUp=distance2<placement.close2;
    const auto h = hash(g->get_pos().x, g->get_pos().y);
    const auto name = w->get_desc()->get_name();
    const auto &profile=form(wayForms,name);
    // Way types describe routing. Their artwork can represent a canal,
    // pavement, actual tram rails, markings or even an invisible overlay.
    // Only an explicit 3D pack can replace it. A split way shares one image.
    const bool useImages=pakSprites && !profile.authored;
    // An overlay can erase or change the painted lanes. Keep the matching
    // road image under it instead of adding a second set of lane markings.
    const auto overlay=useImages && road && !profile.piece && g->has_two_ways()
                     ? g->get_weg_nr(g->get_weg_nr(0)==w ? 1 : 0) : nullptr;
    const bool roadBelowTram=overlay && (overlay->get_waytype()==tram_wt || overlay->get_desc()->is_tram());
    const bool spriteWay=useImages && (water || tram || roadBelowTram ||
        (narrow && !w->get_desc()->get_topspeed() && !profile.spriteTile));
    if (spriteWay && leg!=2) {
        const float lift=water ? .035f : roadBelowTram ? roadSurface-.003f :
                         sharedRoad ? roadSurface : railSurface;
        pakWayImages(mesh,g,w,lift);
    }
    // The second way at a junction supplies the actual merge paint.
    // Use it in either renderer when no authored paving replaces it.
    if (!spriteWay && sharedRoad && tram && profile.kind=="roadmark" &&
        profile.paving(bits,w->calc_diagonal())<0) {
        if (leg!=2) pakWayImages(mesh,g,w,roadSurface);
        return;
    }
    const int paving=road ? profile.paving(bits, w->calc_diagonal()) : -1;
    const size_t roadStart=mesh.size();
    auto textureRoad=[&](bool markings) {
        if (pakSprites && paving < 0 && road && !g->get_weg_hang()) {
            mapPakTile(mesh,roadStart,g,w->get_image(),true,markings);
            return;
        }
        if (paving<0) return;
        for (size_t i=roadStart;i<mesh.size();++i) {
            auto &v=mesh[i];
            if (v.mat.z!=float(Asphalt)) continue;
            v.mat=material(PakPaving);
            v.tex={v.p.x-g->get_pos().x,float(paving),v.p.z-g->get_pos().y};
        }
    };
    const bool decoration=!spriteWay && decorativeWay(mesh,g,profile,geometry,center,w,detail);
    const bool scenic=spriteWay || decoration;
    const bool elevated=!decoration && ribbonDeck(g) && !sharedRoad;
    const bool split=leg || (g->has_two_same_waytype_ways() && g->get_weg_hang()==slope_t::flat);
    const bool diagonal=geometry.center.x!=.5f;
    const auto &deck=deckProfile();
    const float half=decoration || water ? deck.waterHalf : road ? deck.roadHalf : deck.trackHalf;
    const bool hub=!diagonal && bits!=5 && bits!=10;
    const auto wo=g->get_wayobj(w->get_waytype());
    const auto &decor=form(attachments,wo ? wo->get_desc()->get_name():nullptr);
    if (scenic && !elevated && (!wo || decor.kind.empty() || decor.kind=="empty")) return;
    const bool explicitEdge=decor.kind=="edge" || decor.kind=="canopy";
    EdgePair guards=explicitEdge ? decor.sides : EdgePair{};
    if (!explicitEdge && elevated && !g->is_halt() && decor.kind!="empty")
        guards={road ? Parapet : LowWall,road ? Parapet : LowWall,deck.guard};
    const bool builtEdge=explicitEdge || elevated || decor.kind=="empty";
    const bool guided=!scenic && (mono || maglev) && guidedWay(name);
    auto bridge=g->ist_bruecke()?g->find<bruecke_t>():nullptr;
    const char *bridgeName=bridge && bridge->get_desc()?bridge->get_desc()->get_name():nullptr;
    const auto &spanStyle=form(bridges,bridgeName);
    // Some bridge tiles may carry an unrelated default way. The bridge
    // selects the cross-section, while the way still selects the rails.
    const auto &spanRule=rules("family",spanStyle.family);
    const auto slabName=bridgeName && (spanRule.has("rail_bridge") || rules("way",bridgeName).has("rail_bridge"))
                       ? bridgeName : name;
    const bool yard=rail && !scenic && elevated && !split && g->get_weg_hang()==slope_t::flat &&
                    railYardWay(slabName);
    const bool groundSlab=rail && !scenic && !elevated && !split && !sharedRoad &&
                          g->get_weg_hang()==slope_t::flat && railYardGround(name);
    const bool paintedRoad=road && !scenic && !split && (paving>=0 || pakSprites) && profile.piece &&
                           (rules("way",name).has("fullDeck") || rules("family",profile.family).has("fullDeck"));
    const unsigned beam=bridge?spanStyle.sides.tint:deck.beam;
    const bool truss=spanStyle.kind=="truss" && !spanRule.has("framedTruss");
    auto support=[&](Vec3 p,Vec3 side) {
        if (!elevated || g->ist_karten_boden()) return;
        deckPier(mesh,g,p,side,half*waterWidthScale(g,w),false,split && !diagonal);
    };
    auto structure=[&](const WaySpan &path, bool post, Vec3 normal) {
        if (elevated)
            deckSpan(mesh,path,half,beam,truss);
        if (!builtEdge || (!guards.front && !guards.back)) return;
        for (float s:{-1.f,1.f})
            guardSection(mesh,path,s,half,guards.at(normal*s),guards.tint,detail,post);
    };
    bool urban = w->hat_gehweg() || g->is_halt();
    if (road && !urban && !raisedWay(g) && !explicitEdge && profile.kind!="highway" && !g->ist_tunnel()) {
        for (const koord delta : {koord(1, 0), koord(-1, 0), koord(0, 1), koord(0, -1)}) {
            auto n = map->lookup_kartenboden(g->get_pos().get_2d() + delta);
            if (n && n->find<gebaeude_t>()) {
                urban = true;
                break;
            }
        }
    }
    auto style=road?roadStyle(name,w->get_max_speed(),urban):RoadStyle{};
    const auto street = road ? dynamic_cast<strasse_t *>(w) : nullptr;
    const bool oneWay = street && street->get_overtaking_mode_raw() <= oneway_mode;
    // Bridge construction can substitute the pak's default concrete road.
    // A high-speed, one-way bridge still needs two marked lanes and rails.
    if (road && style.design==RoadDesign::Standard && (profile.kind=="highway" ||
        (oneWay && (raisedWay(g) || explicitEdge) && w->get_max_speed() >= placement.bridgeSpeed)))
        style = expressRoadStyle();
    if (road && profile.tone && style.junction!=JunctionPaint::Colour)
        style.tone=profile.tone;
    if (road && builtEdge) style.sidewalk=false;
    if (paintedRoad) {
        const auto &roadRule=rules("way",name);
        const bool swapSides=roadRule.has("swap_diagonal") || rules("family",profile.family).has("swap_diagonal");
        const bool rounded=roadRule.has("rounded_turn") && !w->calc_diagonal();
        pavedRoadTile(mesh,{float(g->get_pos().x),0,float(g->get_pos().y)},bits,profile.piece,
                      paving,style.tone,swapSides,elevated,swapSides && raisedWay(g) && decor.kind!="empty",
                      detail,explicitEdge ? guards : EdgePair{},rounded,
                      [&](float x,float z){return surface(g,x,z,true)+roadSurface;});
        if (paving<0) {
            // The slab already has the correct incline. A projected slope
            // sprite would foreshorten the lane markings a second time.
            const auto id=g->get_weg_hang() ? w->get_desc()->get_image_id(w->get_ribi_unmasked(),w->is_snow())
                                            : w->get_image();
            mapPakTile(mesh,roadStart,g,id,true);
        }
        RoadPose pose{center,geometry.outward(bits&1?0:bits&2?1:bits&4?2:3)};
        auto bend=roadBend(g,w);
        if (bend.express)
            pose=bend.sample(center,geometry.outward(bits&1?0:2)*-1.f,geometry.outward(bits&2?1:3),.5f);
        support(pose.position,cross(pose.forward,{0,1,0}));
        if (wo && !explicitEdge && !decor.kind.empty()) {
            for (int k=0;k<4;++k) if (bits&(1<<k)) {
                Vec3 end=WayGeometry::edge(k);
                const Vec3 side=cross(geometry.outward(k),{0,1,0});
                end={g->get_pos().x+end.x,surface(g,end.x,end.z,true),g->get_pos().y+end.z};
                pathDecoration(mesh,{center,end,side,side},decor,detail,.5f,k,geometry,wo->get_desc()->get_name());
            }
        }
        return;
    }
    const auto bend=road && !scenic ? roadBend(g,w) : RoadBend{};
    if (!scenic && road) {
        if (bend.express) {
            Vec3 in = geometry.outward((bits & 1) ? 0 : 2) * -1.f;
            Vec3 out = geometry.outward((bits & 2) ? 1 : 3);
            auto midpoint=bend.sample(center,in,out,.5f);
            const auto middleSide=cross(midpoint.forward,{0,1,0});
            support(midpoint.position,middleSide);
            const auto first=mesh.size();
            curvedRoad(mesh,bend,center,in,out,style,detail,builtEdge,oneWay,
                       [&](const WaySpan &path, int i, int count) {
                           structure(path,i==count/2 || (detail && i==0),middleSide);
                           if (wo && !decor.kind.empty() && decor.kind!="edge")
                               pathDecoration(mesh,path,decor,detail,half,(bits&1)?0:1,geometry,
                                              wo->get_desc()->get_name(),i==count/2);
                       });
            for (int k=0;k<4;++k) if ((bits&(1<<k)) && bend.turns[k])
                gradeRoadJoin(mesh,first,g,k,center);
            textureRoad(style.stripe);
            asset(mesh, name, "@way-decoration", center + Vec3{0, placement.decorationLift, 0});
            return;
        }
    }
    if (bend.stub) {
        // OTRP may keep a separate, one-ended road next to another
        // way on the same tile. Stop before its kerb instead of drawing
        // an apparent intersection or a parapet across the other way.
        const int k=bits==1?0:bits==2?1:bits==4?2:3;
        const auto axis=roadAxis(k);
        const auto side=cross(axis,{0,1,0});
        auto sample=[&](float t) {
            return bend.approach({},axis,2*RoadBend::junctionStart*(1-t)+t);
        };
        roadSections(mesh,style,detail,builtEdge,oneWay,true,sample,
                     [&](const WaySpan &part,int i,int n){structure(part,i==n/2,side);},center);
        if (builtEdge) {
            const auto p=sample(0).position+center;
            WaySpan end{p-side*half,p+side*half,axis,axis};
            if (elevated) beamFace(mesh,end,0,-deck.depth,0,beam);
            guardSection(mesh,end,-1,0,guards.at(axis*-1),guards.tint,detail,true);
        }
        textureRoad(style.stripe);
        return;
    }
    auto tracks=wayArms(g,w,geometry,center,!scenic && (rail || guided));
    const bool transition=tracks.joins.transition();
    const bool railDeck=yard || (rail && !scenic && builtEdge &&
                                 (transition || (hub && (bits&5) && (bits&10))));
    const bool curvedEnd=road && ribi_t::is_single(bits) && !bend.junctionEdges &&
        (bend.turns[0] || bend.turns[1] || bend.turns[2] || bend.turns[3]);
    if (builtEdge && hub && !curvedEnd && !railDeck && !guided)
        deckHub(mesh,center,bits,half,guards,beam,elevated,detail);
    if (elevated && !railDeck && !guided)
        support(center,cross(geometry.outward((bits&1)?0:(bits&2)?1:(bits&4)?2:3),{0,1,0}));
    const bool junction = (bits & 5) && (bits & 10);
    const bool crossing = road && g->has_two_ways();
    if (style.terminalEdges && crossing && ribi_t::is_single(bits)) {
        // An aligned tram terminus has rails instead of zebra markings,
        // but needs the same full pavement as any other street end.
        const auto tramEnd=g->get_weg(track_wt,bits);
        style.terminalEdges=tramEnd && tramEnd->get_ribi_unmasked()==bits && smoothTram(tramEnd);
    }
    const bool planted =
        road && style.sidewalk && !junction && !crossing && !g->is_halt() && !g->ist_tunnel() &&
        !g->ist_bruecke() && g->get_weg_hang() == slope_t::flat &&
        h % unsigned(style.plantPeriod) < unsigned(style.plantCount);
    if (air && !runway && junction) {
        const auto &taxi=taxiwayProfile(name);
        const float width=taxiwayWidth(taxi);
        strip(mesh,g,(1-width)*.5f,.5f,(1+width)*.5f,.5f,width,roadSurface,
              color(profile.tone?profile.tone:taxi.color("pavement",0x83837f)),Concrete);
    }
    if (!scenic && road && !curvedEnd && (junction || ribi_t::is_single(bits))) {
        // A single central cap avoids coplanar overlapping arms in a T junction.
        auto rect = [&](float x, float z, float width, float depth, float y, unsigned rgb,
                        Surface mat) {
            strip(mesh, g, x - width * .5f, z, x + width * .5f, z, depth, y, color(rgb), mat);
        };
        rect(.5f, .5f, roadWidth, roadWidth, roadSurface, style.tone, style.pavement);
        if (junction && !crossing)
            roadJunction(mesh,center,style,bits,street?street->get_ribi():bits,detail,oneWay);
        if (style.sidewalk && junction) {
            const float extent=std::clamp(rules("profile","road").num("cornerExtent",.5f),
                                          roadWidth*.5f,.5f);
            const float width=extent-roadWidth*.5f, inset=.5f-extent+width*.5f;
            for (float x : {inset, 1-inset})
                for (float z : {inset, 1-inset})
                    rect(x,z,width,width,placement.cornerY,placement.cornerTone,Concrete);
            for (int k = 0; k < 4; k++)
                if (!(bits & (1 << k))) {
                    auto edge = WayGeometry::edge(k);
                    rect(inset+(1-2*inset)*edge.x,inset+(1-2*inset)*edge.z,k%2?width:roadWidth,
                         k%2?roadWidth:width,placement.cornerY,placement.cornerTone,Concrete);
                }
        }
    }
    for (int k = 0; k < 4; k++)
        if (bits & (1 << k)) {
            const auto &path=tracks.arm[k];
            if (road && !bend.express && bend.turns[k]) {
                const auto in=roadAxis(k);
                // The dead-end cap runs behind the start of the curve. In
                // a junction leave room for the central square and zebra.
                if (curvedEnd) {
                    WaySpan cap{center-in*(roadWidth*.5f),center,path.side,path.side};
                    roadSpan(mesh,cap,style,false,true,false,detail,false,oneWay,builtEdge);
                    if (builtEdge) {
                        cap.a=center-in*half;
                        structure(cap,false,path.side);
                        WaySpan wall{cap.a-path.side*half,cap.a+path.side*half,in,in};
                        if (elevated) beamFace(mesh,wall,0,-deck.depth,0,beam);
                        guardSection(mesh,wall,-1,0,guards.at(in*-1),guards.tint,detail,true);
                    }
                }
                const auto first=mesh.size();
                const float start=(bend.junctionEdges&(1<<k)) ? RoadBend::junctionStart : 0.f;
                if (start>0) {
                    WaySpan lead{center,center+in*start,path.side,path.side};
                    roadSpan(mesh,lead,style,hub,crossing,map->get_settings().is_drive_left(),
                             detail,false,oneWay,builtEdge,bits,k,street?street->get_ribi():bits,true);
                    if (builtEdge && (!hub || start>half)) {
                        if (hub) lead.a=center+in*half;
                        structure(lead,false,path.side);
                    }
                }
                auto sample=[&](float t){return bend.approach({},in,2*start*(1-t)+t);};
                roadSections(mesh,style,detail,builtEdge,oneWay,true,sample,
                    [&](const WaySpan &part,int i,int count) {
                        structure(part,i==count/2,path.side);
                        if (wo && !decor.kind.empty() && decor.kind!="edge")
                            pathDecoration(mesh,part,decor,detail,half,k,geometry,wo->get_desc()->get_name(),
                                           i==count/2);
                    },center);
                if (g->get_weg_hang()!=slope_t::flat) gradeRoadJoin(mesh,first,g,k,center);
                continue;
            }
            if (!scenic && spanRule.has("framedTruss"))
                bridgeTrussPanel(mesh,path,spanStyle.piece,beam,detail,half,bridgeName?bridgeName:"");
            if (builtEdge && !railDeck && !guided) {
                WaySpan part=path;
                if (hub) {
                    // Keep hub corners square while matching the adjacent miter.
                    part.a=path.a+(path.b-path.a)*(2*half);
                }
                structure(part,true,path.side);
            }
            if (!decor.kind.empty() && wo && (!wo->get_dir() || (wo->get_dir() & (1<<k)))) {
                const bool curved=transition && (tracks.joins.turn[k] || (bits!=5 && bits!=10));
                const int count=curved && decor.kind=="third" ? 4:1;
                for (int n=0;n<count;n++) {
                    const auto part=curved ? railFittingSpan(tracks,bits,k,float(n)/float(count),
                                                             float(n+1)/float(count)) : path;
                    pathDecoration(mesh,part,decor,detail,half,k,geometry,wo->get_desc()->get_name());
                }
            }
            if (scenic) continue;
            if (road && builtEdge && !style.highway && !hub)
                sweepSection(mesh,path,style.shoulderShape,"bridge");
            if (road) {
                roadSpan(mesh, path, style, junction || ribi_t::is_single(bits), crossing,
                         map->get_settings().is_drive_left(), detail, planted, oneWay, builtEdge,
                         bits, k, street ? street->get_ribi() : bits);
                if (oneWay && style.highway && !crossing && (bits == 5 || bits == 10) &&
                    street->get_ribi() == (1 << k)) {
                    if ((style.line==RoadLine::Dashed || style.line==RoadLine::Auto) &&
                        placement.arrowEvery && (g->get_pos().x + g->get_pos().y) % placement.arrowEvery == 0)
                        laneArrows(mesh, path);
                    const auto dir = static_cast<ribi_t::ribi>(1 << k);
                    grund_t *neighbor=nullptr;
                    if (distance2 < placement.board2 && !g->ist_tunnel() && !g->ist_bruecke() &&
                        g->get_neighbour(neighbor, road_wt, dir)) {
                        auto next = neighbor->get_weg(road_wt);
                        const int exits = next ? next->get_ribi() : 0;
                        const int right = 1 << ((k + 1) % 4), left = 1 << ((k + 3) % 4);
                        if (exits == (dir | left) || exits == (dir | right))
                            exitBoard(mesh, path, (exits & right) ? 1.f : -1.f);
                    }
                }
            } else if (rail || guided) {
                continue;
            } else if (mono || maglev || water) {
                const auto &way=rules("way",name);
                if (sweepSection(mesh,path,way.get("shape"),"strips",0,1,0,0,profile.tone)) continue;
                // Natural water is already a complete surface. Artificial
                // basins span a whole tile while channels follow each arm.
                if (water && g->get_typ()==grund_t::wasser) continue;
                const auto &layout=water?rules("waterway",profile.kind):
                                  rules("profile",mono?"monorail":"maglev");
                if (water && layout.has("fullTile")) {
                    const float level=std::clamp(layout.num("level",.034f),-.5f,.5f);
                    strip(mesh,g,0,.5f,1,.5f,1,level,color(layout.color("water",0x4f9baa)),Water);
                    break;
                }
                WaySpan bed=path;
                if (g->get_weg_hang()) {
                    // Keep the original offset heights on inclined joins.
                    auto sideSlope=[&](Vec3 a,Vec3 side) {
                        return surface(g,a.x-g->get_pos().x+side.x,a.z-g->get_pos().y+side.z,true)-a.y;
                    };
                    bed.side.y=sideSlope(path.a,path.side);
                    bed.endSide.y=sideSlope(path.b,path.endSide);
                }
                auto shape=layout.get("shape");
                sweepSection(mesh,bed,shape,"strips",0,1,0,0,profile.tone);
                if (decor.kind=="guide") sweepSection(mesh,path,shape,"guide");
            } else if (air) {
                const int axis = (k & 1) ? 10 : 5;
                const bool taxiExit = runway && junction && (bits & axis) != axis;
                airfieldSpan(mesh, path, runway, ribi_t::is_single(bits), junction, taxiExit, detail,profile.tone,name);
            }
        }
    if (scenic) return;
    textureRoad(style.stripe && !crossing);
    if (guided)
        guidedDeckTile(mesh,tracks,bits,name,detail,elevated,w->get_switch_image_nr(),
                       explicitEdge ? guards : EdgePair{},decor.kind=="guide",
                       [&](Vec3 p,Vec3 side,float extent,bool portal) {
                           if (elevated && !g->ist_karten_boden())
                               deckPier(mesh,g,p,side,extent,true,portal);
                       });
    if (yard) {
        // The adjacent track shares this support slab even when switching
        // to that track isn't possible on the current tile.
        int adjacent=0;
        for (int k=0;k<4;++k) {
            auto next=map->lookup(g->get_pos()+koord(ribi_t::ribi(1<<k)));
            if (!next || !raisedWay(next) || next->get_weg_hang()!=slope_t::flat) continue;
            auto other=next->get_weg(w->get_waytype());
            if (!other || !railYardWay(other->get_desc()->get_name())) continue;
            auto a=railSlab(slabName), b=railSlab(other->get_desc()->get_name());
            if (!(bits&(1<<k)) && ((a==RailSlab::Front && b==RailSlab::Back) ||
                                    (a==RailSlab::Back && b==RailSlab::Front))) continue;
            adjacent|=1<<k;
        }
        railYardDeck(mesh,tracks,bits,slabName,detail,adjacent,guards,beam,profile.tone,support);
    } else if (groundSlab)
        railYardDeck(mesh,tracks,bits,name,detail,0,guards,beam,profile.tone,support,true);
    else if (railDeck)
        railDeckTile(mesh,tracks,bits,name,detail,closeUp,w->get_switch_image_nr(),guards,beam,
                     elevated,truss,support);
    if (rail) {
        // Build the tram on one plane, then cut it at the same grade
        // break as the street. A diagonal's geometry centre is offset.
        const int grade=tracks.joins.gradeEdge;
        if (grade) for (auto &arm:tracks.arm) arm.b.y=center.y;
        const size_t first=mesh.size();
        trackTile(mesh, tracks, bits, narrow, sharedRoad, tram, name, detail, closeUp,
                  w->get_switch_image_nr(), profile.tone);
        if (grade) {
            const auto p=g->get_pos();
            const int k=grade-1;
            gradeRoadJoin(mesh,first,g,k,{p.x+.5f,center.y,p.y+.5f},tracks.joins.turn[(k+2)%4]!=0);
        }
    }
    auto streetLamp=[&](const SupportStyle &lamp,Vec3 origin,float angle) {
        if (!asset(mesh,lamp.key,"@streetlight",origin,{1,1,1},angle) || !allowLod) return;
        const float x=lamp.num("lightX"),z=lamp.num("lightZ"),c=std::cos(angle),s=std::sin(angle);
        streetLights.push_back(origin+Vec3{x*c+z*s,lamp.num("lightY"),z*c-x*s});
    };
    if (road && style.sidewalk && g->is_halt() && !junction && !g->ist_tunnel() &&
        distance2 < placement.cornerLamp2) {
        float angle = bits == 5 ? 3.14159265f : -1.57079633f;
        streetLamp(SupportStyle("@streetlight",name),center,angle);
    }
    if (road && style.sidewalk && junction && !crossing && !g->ist_tunnel() && !g->ist_bruecke() &&
        distance2 < placement.cornerLamp2) {
        const SupportStyle lamp("@streetlight",name);
        const float offset=lamp.num("corner"), setback=lamp.num("setback");
        for (float sign : {-1.f, 1.f}) {
            Vec3 corner = center + Vec3{sign * offset, 0, sign * offset};
            float angle = sign > 0 ? -.78539816f : 2.35619449f;
            Vec3 origin = corner - Vec3{setback * std::cos(angle), 0, -setback * std::sin(angle)};
            streetLamp(lamp,origin,angle);
        }
    }
    if (road && (bits == 5 || bits == 10) && !g->is_halt() && !g->ist_tunnel()) {
        const bool hidePlanting = allowLod && (env_t::hide_trees || hiddenAt(g));
        if (planted && distance2 < placement.plant2 && (!hidePlanting || env_t::hide_with_transparency)) {
            const auto start = blockModels.size();
            const Vec3 side = bits == 5 ? Vec3{placement.plantX,0,0} : Vec3{0,0,placement.plantX};
            for (float sign : {-1.f, 1.f}) {
                const float scale=style.plantScale+float((h >> 8) % 15)*.01f;
                asset(mesh, "", "@tree", center + side * sign + Vec3{0,placement.plantY,0},
                      {scale*placement.plantWidth,scale,scale*placement.plantWidth},float(h % 61)*.1f+sign);
            }
            if (hidePlanting)
                for (size_t i = start; i < blockModels.size(); ++i)
                    blockModels[i].pose.hidden = 1;
        }
        if (style.sidewalk && !crossing && distance2 < placement.lamp2) {
            const bool leftLamp = (g->get_pos().x + g->get_pos().y) % 2 != 0;
            const float angle = (bits == 5 ? 0 : 1.5707963f) + (leftLamp ? 3.14159265f : 0.f);
            Vec3 pos{float(g->get_pos().x) + .5f, surface(g, .5f, .5f, true),
                     float(g->get_pos().y) + .5f};
            streetLamp(SupportStyle("@streetlight",name),pos,angle);
            if (placement.furnitureEvery && h % placement.furnitureEvery==0 && distance2 < placement.furniture2)
                asset(mesh,supportKey("@street-furniture",name),"@street-furniture",pos,{1,1,1},angle);
        }
    }
    // A round end cap fills the missing outer quadrant of a turn.
    // Straight sections already cover it, and a horizontal instance
    // on an incline would project out of the sloping canal bed.
    if (water && rules("way",name).has("waterEndCap") &&
        (diagonal || g->get_typ()==grund_t::wasser || g->get_weg_hang()!=slope_t::flat ||
         !(ribi_t::is_single(bits) || ribi_t::is_bend(bits)))) return;
    asset(mesh,name,"@way-decoration",center+Vec3{0,placement.decorationLift,0});
}
void cable(Mesh &mesh, Vec3 a, Vec3 b, float width, Vec3 col) {
    Vec3 side = normalize(cross(b - a, {0, 1, 0})) * width * .5f;
    quad(mesh, a + side, b + side, b - side, a - side, col);
    Vec3 up{0, width * .5f, 0};
    quad(mesh, a - up, b - up, b + up, a + up, col);
}
// A pak may opt into one model for a whole lot. Tile-based station platforms,
// piers and existing add-ons keep their previous placement unless requested.
float buildingHeightFactor(const building_desc_t *desc) {
    const auto &r=rules("building",desc->get_name());
    const auto &base=rules("profile",desc->get_type()==building_desc_t::city_com?"commercial":
                                    desc->get_type()==building_desc_t::city_res?"residential":"building");
    float perLevel=r.num("heightPerLevel",base.num("heightPerLevel"));
    float limit=r.num("maxHeightScale",base.num("maxHeightScale",1));
    return std::clamp(std::min(limit,1+float(desc->get_level())*perLevel),.01f,100.f);
}
// A partial override of a category must not pick variants from a different pack.
std::string modelVariant(const std::string &key,size_t seed) {
    auto base=assets.find(key);
    if (base==assets.end()) return key;
    int &n=base->second.variants;
    if (n<0) {
        n=std::clamp(rules("fallback",key).integer("variants",-1),-1,1024);
        if (n<0) {
            // The unnumbered model supplies slot zero. Count consecutive
            // siblings in this manifest, once per category and reload.
            for (n=1;n<1024;++n) {
                const auto next=assets.find(key+"-"+std::to_string(n));
                if (next==assets.end() || next->second.package!=base->second.package) break;
            }
            if (n==1) n=0;
        }
    }
    if (n>0) {
        auto candidate=key+"-"+std::to_string(seed%size_t(n));
        const auto alt=assets.find(candidate);
        if (alt!=assets.end() && base->second.package==alt->second.package)
            return candidate;
    }
    return key;
}
struct BuildingModel {
    std::string key;
    const Asset *base = nullptr;
    bool whole = false, oriented = false;
};
BuildingModel buildingModel(const building_tile_desc_t *tile) {
    auto desc = tile->get_desc();
    BuildingModel result{desc->get_name()};
    const auto base = assets.find(result.key);
    if (base != assets.end()) result.base = &base->second;
    // Migrating a single layout needs no placeholder for the other
    // layouts. A later whole-building override wins over older variants.
    if (!assets.empty() && (pakSprites || (result.base && result.base->byLayout))) {
        const auto key = "@layout/" + std::to_string(tile->get_layout()) + "/" + result.key;
        auto variant = assets.find(key);
        if (variant != assets.end() && (pakSprites
                ? !result.base || variant->second.priority >= result.base->priority
                : variant->second.package == result.base->package)) {
            result.oriented = true;
            result.key = key;
            if (pakSprites)
                result.base = &variant->second;
        }
    }
    // A placement on an orientation wins. Otherwise inherit a placement
    // from the base in the same pack, preserving existing layouts packs.
    const Asset *placement = result.base;
    if (result.oriented && base != assets.end() && !placement->placementSpecified &&
        placement->priority==base->second.priority)
        placement = &base->second;
    result.whole = placement ? placement->footprint
                               : pakSprites && desc->get_type()!=building_desc_t::generic_stop;
    return result;
}
// When the cursor hides a whole lot, its chimney may be on a different
// tile from the anchor. Test the same footprint for both the lot and smoke.
bool hiddenBuilding(const grund_t *g,const gebaeude_t *b,bool whole) {
    const auto tile=b->get_tile();
    const auto desc=tile->get_desc();
    if (env_t::hide_buildings && (b->is_building_of_city() ||
        (env_t::hide_buildings==env_t::ALL_HIDDEN_BUILDING && desc->get_type()<building_desc_t::others)))
        return true;
    if (hideCenter==koord::invalid) return false;
    if (!whole) return hiddenAt(g);
    const auto size=desc->get_size(tile->get_layout());
    const auto corner=g->get_pos().get_2d()-tile->get_offset();
    const koord closest(sint16(std::clamp<int>(hideCenter.x,corner.x,corner.x+size.x-1)),
                        sint16(std::clamp<int>(hideCenter.y,corner.y,corner.y+size.y-1)));
    return shortest_distance(closest,hideCenter)<=hideRadius;
}
float buildingGround(const grund_t *g, const building_desc_t *desc, bool whole) {
    // A pier can be selected on either the sloped shore or a flat water tile.
    // Both must resolve to the same horizontal deck height.
    if (whole && (desc->get_type() == building_desc_t::dock ||
                  desc->get_type() == building_desc_t::flat_dock))
        return height(g->get_hoehe()) + .035f;
    return surface(g, .5f, .5f, true);
}
// Water stops in Japanese paksets often supply the shops or lower storeys
// of an elevated station. The same sprite can stand alone or under a deck.
float waterStopHeadroom(const grund_t *g, float originY) {
    float room = 1e9f;
    auto plan = map->access(g->get_pos().get_2d());
    for (unsigned i = 0; i < plan->get_boden_count(); ++i) {
        auto upper = plan->get_boden_bei(i);
        if (upper->get_hoehe() <= g->get_hoehe() || !raisedWay(upper))
            continue;
        // These open frames have no slab. An upper building carries its own
        // floor and a stacked storey below must end flush with that floor.
        if (auto way = upper->get_weg_nr(0)) {
            const auto name = way->get_desc()->get_name();
            if (rules("way",name).has("frameSupport") && form(wayForms, name).kind == "frame") {
                if (upper->find<gebaeude_t>())
                    room = std::min(room, surface(upper, .5f, .5f, true) + .01f - originY);
                continue;
            }
        }
        float depth = .065f;
        if (upper->ist_bruecke() && ribbonDeck(upper)) {
            auto bridge = upper->find<bruecke_t>();
            if (bridge && bridge->get_desc()) {
                const auto &style = form(bridges, bridge->get_desc()->get_name());
                if (style.kind == "truss" && !rules("family",style.family).has("framedTruss"))
                    depth = .081f;
            }
        }
        Vec3 deck[4];
        corners(upper, deck, true);
        room = std::min(room, deckHeadroom(deck, originY, depth));
    }
    return room;
}
#include "platforms.inc"
#include "bus_stops.inc"
void buildingMesh(Mesh &mesh, gebaeude_t *b, grund_t *g, bool pickable = true,
                  const building_tile_desc_t *second = nullptr) {
    auto tile = second ? second : b->get_tile();
    if (!tile)
        return;
    // OTRP can store two independent diagonal platforms on one building.
    // Give each leg its own placement, layout and selectable bounds.
    if (!second && b->get_tile2())
        buildingMesh(mesh, b, g, pickable, b->get_tile2());
    const size_t begin = mesh.size();
    auto desc = tile->get_desc();
    auto choice = buildingModel(tile);
    auto &model = choice.key;
    const bool whole = choice.whole;
    const bool generated = pakSprites && !choice.base;
    int type = desc->get_type();
    std::string fallback = "@house";
    const float sy = buildingHeightFactor(desc);
    unsigned h = hash(b->get_pos().x, b->get_pos().y);
    if (type == building_desc_t::city_com) {
        fallback = "@office";
    } else if (type == building_desc_t::city_res) {
        fallback = desc->get_level() > rules("fallback","@house").integer("apartmentAbove",3) ? "@apartment" : "@house";
    } else if (type == building_desc_t::factory || type == building_desc_t::city_ind)
        fallback = "@factory";
    else if (type == building_desc_t::headquarters)
        fallback = "@office";
    else if (type == building_desc_t::townhall)
        fallback = "@townhall";
    else if (type == building_desc_t::depot)
        fallback = desc->get_extra() == air_wt     ? "@hangar"
                   : desc->get_extra() == water_wt ? "@shipyard"
                                                   : "@depot";
    else if (type == building_desc_t::generic_stop)
        fallback = desc->get_extra() == air_wt     ? "@air-stop"
                   : desc->get_extra() == water_wt ? "@dock"
                   : g->hat_weg(road_wt)           ? "@bus-stop"
                                                   : "@station";
    else if (type == building_desc_t::generic_extension)
        fallback = desc->get_extra() == air_wt ? "@terminal" : "@station-building";
    else if (type == building_desc_t::monument || type == building_desc_t::attraction_city ||
             type == building_desc_t::attraction_land)
        fallback = "@landmark";
    else if (type == building_desc_t::dock || type == building_desc_t::flat_dock)
        fallback = "@dock";
    if (!pakSprites && !whole) {
        fallback=std::string(rules("building",desc->get_name()).get("fallback",fallback));
        fallback=modelVariant(fallback,h);
    }
    float rotation = float(tile->get_layout() % 4) * 1.5707963f;
    if (type == building_desc_t::depot) {
        // Depot entrances point toward the connected end of the way.
        if (auto w = g->get_weg(static_cast<waytype_t>(desc->get_extra()))) {
            int r = w->get_ribi_unmasked();
            rotation = (r & 2) ? 1.5707963f : (r & 8) ? -1.5707963f : (r & 1) ? 3.1415927f : 0;
        }
    }
    if (!whole && (type == building_desc_t::dock || type == building_desc_t::flat_dock)) {
        // A multi-tile dock extends out from shore. Keep its quay alongside
        // the coastal sailing direction, rather than across the ship's path.
        const auto size = desc->get_size(tile->get_layout());
        rotation = size.x > size.y ? 0 : 1.5707963f;
    }
    Vec3 pos{float(b->get_pos().x) + .5f, buildingGround(g, desc, whole) + .01f,
             float(b->get_pos().y) + .5f};
    Vec3 scale{1, sy, 1};
    if (type == building_desc_t::generic_stop && !whole) {
        const auto wt = static_cast<waytype_t>(desc->get_extra());
        auto w = g->get_weg(wt == tram_wt ? track_wt : wt);
        if (!w) w = g->get_weg_nr(0);
        if (w) {
            const auto layout = tile->get_layout();
            int bits = gebaeude_t::get_diagonal_layout_ribi(layout);
            if (!bits) bits = w->get_ribi_unmasked();
            if (!bits) bits = (layout & 1) ? 10 : 5;
            const WayGeometry axis(bits, true);
            // Foreground stops are +X on NS roads and +Z on EW roads.
            rotation = bits & 5 ? 0 : wt == road_wt ? -1.5707963f : 1.5707963f;
            if (axis.center.x != .5f) {
                // Match the chord joining the middle of the two connected
                // edges. This also covers custom OBJ and roadside stops.
                pos.x += axis.center.x - .5f;
                pos.z += axis.center.z - .5f;
                scale.z = .70710678f;
                rotation = (bits == 3 || bits == 12) ? .78539816f : -.78539816f;
            }
        }
    }
    if (whole) {
        const auto size = desc->get_size(tile->get_layout());
        const auto offset = tile->get_offset();
        pos.x += (size.x - 1) * .5f - offset.x;
        pos.z += (size.y - 1) * .5f - offset.y;
        // append() scales in object space before applying the layout rotation.
        const auto base = pakSprites && choice.oriented ? size : desc->get_size();
        scale = {float(base.x), float(std::min(base.x, base.y)), float(base.y)};
    }
    if (allowLod && fallback == "@station" && !choice.base) {
        for (float z : {-.163f, .361f}) {
            const float c = std::cos(rotation), s = std::sin(rotation);
            streetLights.emplace_back(pos + Vec3{.16f * c + z * s, .203f * sy, -.16f * s + z * c},
                                      .48f);
        }
    }
    // Leave the curved end of a roadside platform clear of the
    // traffic lanes. Keep the other end flush with adjacent stops.
    if (type==building_desc_t::generic_stop && choice.oriented &&
        rules("building",desc->get_name()).has("fitRoadStop")) {
        if (auto road=g->get_weg(road_wt)) {
            const auto bend=roadBend(g,road);
            const int bits=road->get_ribi_unmasked();
            if (bits==5 || bits==10) for (int k=0;k<4;k++) if (bend.turns[k]) {
                const float trim=(bend.junctionEdges&(1<<k)) ? .15f : .265f;
                pos=pos-roadAxis(k)*(trim*.5f);
                (k&1 ? scale.x : scale.z)-=trim;
            }
        }
    }
    // Some pak buildings use layout slots for entirely different designs.
    // A separate mesh is already oriented as drawn in that layout's sprite.
    if (choice.oriented) rotation = 0;
    const bool waterStop = (generated || !whole) && desc->get_extra() == water_wt &&
                           (type == building_desc_t::generic_stop || type == building_desc_t::generic_extension);
    const float room = waterStop ? waterStopHeadroom(g, pos.y) : 1e9f;
    if (choice.base && choice.base->stacked) {
        auto above = g->get_pos();
        above.z += verticalStep() < crossingHeight ? 2 : 1;
        const auto &a = *choice.base;
        if (auto next = map->lookup(above); (next && next->find<gebaeude_t>()) ||
            a.geometry->top * a.scale * a.heightScale * scale.y > room) {
            const auto key = "@stacked/" + model;
            if (auto variant = assets.find(key);
                variant != assets.end() && variant->second.package == a.package)
                model = key;
        }
    }
    // Look up snow after choosing the exact orientation and storey. Never
    // reuse a different package's snow cover for an overridden base model.
    // See gebaeude_t::calc_image. For four-season tiles, slot 2 is
    // also used in summer, so it needs a snowline / climate check.
    const auto seasons=tile->get_seasons();
    const bool snow=seasons==4 ?
        b->get_season()==2 && (b->get_pos().z-b->get_yoff()/TILE_HEIGHT_STEP>=map->get_snowline() ||
                               map->get_climate(b->get_pos().get_2d())==arctic_climate) :
        b->get_season()==(seasons==5 ? 4 : 1);
    if (choice.base && snow) {
        const auto snowy=assets.find("@snow/"+model);
        if (snowy!=assets.end() && snowy->second.package==choice.base->package)
            model=snowy->first;
    }
    if (waterStop) {
        // Apply the limit to the actual layout/storey variant, including
        // the pak's explicit height multiplier. Preserve the floor plan.
        auto selected = assets.find(model);
        if (!pakSprites && selected == assets.end())
            selected = assets.find(fallback);
        float top = .9f;
        if (selected != assets.end()) {
            const auto &a = selected->second;
            top = a.geometry->top * a.scale * a.heightScale;
        }
        scale.y = fitRoofScale(scale.y, top, room);
        if (scale.y <= 0)
            return;
    }
    const size_t firstModel = blockModels.size();
    // A station pack can supply a platform for a specific layout and
    // a base OBJ for all remaining ones. A later OBJ clears old rows.
    const bool platform = !(pakSprites && choice.oriented) &&
        (busStopMesh(mesh,g,tile,pos,rotation) || railPlatformMesh(mesh,g,tile));
    if (!platform) {
        if (generated) {
            pakBuilding(mesh, tile, b, pos, room, rotation, scale.z);
        } else if (asset(mesh, model, fallback, pos, scale, rotation,0,0,nullptr,b->get_owner_nr())) {
            if (pakSprites && &mesh==&staticMesh) pakCache.namedBuildings.insert(model);
        } else {
            const auto &style=rules("fallback","building");
            PartFrame frame;
            frame.origin=pos;
            frame.height=scale.y;
            frame.tint=style.color(h&1?"tint":"alternateTint");
            drawParts(mesh,style.get("partsShape"),style,frame);
        }
    }
    if (pickable && blockModels.size() > firstModel) {
        const auto &model = blockModels.back();
        auto bounds = model.bounds;
        // A rotated local box is exact for the quarter turns used by the
        // native layouts. Preserve tight picking for arbitrary pak rotations.
        if (std::abs(model.pose.x.x * model.pose.x.z) > .00001f) {
            bounds.low = bounds.high = model.pose.point(model.model->mesh->front().p);
            for (const auto &v : *model.model->mesh) {
                const Vec3 p = model.pose.point(v.p);
                bounds.low = {std::min(bounds.low.x, p.x), std::min(bounds.low.y, p.y),
                              std::min(bounds.low.z, p.z)};
                bounds.high = {std::max(bounds.high.x, p.x), std::max(bounds.high.y, p.y),
                               std::max(bounds.high.z, p.z)};
            }
        }
        buildingHits.push_back({bounds.low, bounds.high, g->get_pos(),tile});
    } else if (pickable && mesh.size() > begin) {
        BuildingHit hit{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}, g->get_pos(),tile};
        for (size_t i = begin; i < mesh.size(); i++) {
            const auto p = mesh[i].p;
            hit.low = {std::min(hit.low.x, p.x), std::min(hit.low.y, p.y),
                       std::min(hit.low.z, p.z)};
            hit.high = {std::max(hit.high.x, p.x), std::max(hit.high.y, p.y),
                        std::max(hit.high.z, p.z)};
        }
        buildingHits.push_back(hit);
    }
}
#include "overhead.inc"
#include "sign_mesh.inc"
void objectMesh(Mesh &mesh, obj_t *obj, grund_t *g, bool pickable = true) {
    int type = obj->get_typ();
    if (pakSprites && (type==obj_t::pillar || type==obj_t::bruecke)) {
        pakBridgeObject(mesh,g,obj);
        return;
    }
    Vec3 p{float(obj->get_pos().x) + .5f, surface(g, .5f, .5f), float(obj->get_pos().y) + .5f};
    if (pakSprites && (type==obj_t::groundobj || type==obj_t::field)) {
        auto id = [](const auto *desc){return desc ? desc->get_name() : nullptr;};
        const char *name = type==obj_t::field ? id(static_cast<field_t *>(obj)->get_desc())
                                              : id(static_cast<groundobj_t *>(obj)->get_desc());
        if (pakHasModel(name) && asset(mesh,name,"",p)) return;
        if (pakCover(mesh,obj,g,name?name:"")) return;
    }
    if (signMesh(mesh,obj,g)) return;
    unsigned h = hash(obj->get_pos().x, obj->get_pos().y);
    if (type == obj_t::gebaeude || type == obj_t::bahndepot || type == obj_t::strassendepot ||
        type == obj_t::schiffdepot || type == obj_t::airdepot || type == obj_t::monoraildepot ||
        type == obj_t::tramdepot || type == obj_t::maglevdepot || type == obj_t::narrowgaugedepot) {
        buildingMesh(mesh, static_cast<gebaeude_t *>(obj), g, pickable);
        return;
    }
    if (type == obj_t::baum) {
        if (pakSprites) {
            auto tree = static_cast<baum_t *>(obj);
            const auto offset = tree->get_tile_offset();
            p.x = obj->get_pos().x + offset.x/32.f;
            p.z = obj->get_pos().y + (32-offset.y)/32.f;
            p.y = surface(g,offset.x/32.f,(32-offset.y)/32.f);
            float yaw = float(h % 360)*.017453293f;
            auto d = tree->get_desc();
            if (d && pakHasModel(d->get_name())) {
                // Match the image selected by the simulator, including its
                // climate and age remapping for two- and five-season trees.
                const auto base=assets.find(d->get_name());
                auto model=base;
                float scale=1;
                if (pakHasModel((std::string("@season/0/")+d->get_name()).c_str())) {
                    const auto image=tree->get_outline_image();
                    const int count=std::min(5,int(d->get_seasons()));
                    for (int s=0;s<count;++s) {
                        for (int age=4;age>=0;--age) {
                            if (image==IMG_EMPTY || image!=d->get_image_id(uint8(s),uint16(age))) continue;
                            auto variant=assets.find("@season/"+std::to_string(s)+"/"+d->get_name());
                            if (variant!=assets.end() && variant->second.package==base->second.package) {
                                model=variant;
                                scale=float(age+1)*.2f;
                            }
                            break;
                        }
                        if (model!=base) break;
                    }
                }
                asset(mesh,model->first,"@tree",p,{scale,scale,scale},yaw);
            }
            else pakTree(mesh,tree->get_outline_image(),p,yaw,d?d->get_name():"");
            return;
        }
        auto d=static_cast<baum_t *>(obj)->get_desc();
        const auto id=d?d->get_name():"";
        std::string kind(rules("tree",id).get("fallback","@tree"));
        const auto &r=rules("fallback",kind);
        float scale=r.num("baseScale",1)+float(h%std::clamp(r.integer("scaleSteps"),1,1000))/100;
        int steps=std::clamp(r.integer("scatterSteps"),0,100);
        if (steps) {
            p.x+=float((h>>8)%steps)/100-float(steps)/200;
            p.z+=float((h>>16)%steps)/100-float(steps)/200;
        }
        p.y=surface(g,p.x-std::floor(p.x),p.z-std::floor(p.z));
        int every=r.integer("every");
        if (every>0 && h%every==0) kind=std::string(r.get("alternate",kind));
        const float width=scale*r.num("width",1);
        asset(mesh,id,kind,p,{width,scale*r.num("height",1),width},float(h%360)*.01745f);
    }
    if (type == obj_t::signal || type == obj_t::roadsign) {
        auto sign = static_cast<roadsign_t *>(obj);
        const int direction = sign->get_dir();
        float angle = (direction & 2)   ? 1.5707963f
                      : (direction & 8) ? -1.5707963f
                      : (direction & 1) ? 3.1415927f
                                        : 0;
        Mesh signalMesh;
        const SupportStyle pole("@signal",sign->get_desc()?sign->get_desc()->get_name():"");
        asset(signalMesh,pole.key,"@signal",{0,0,0});
        auto state = sign->get_state();
        Vec3 lamp=color(pole.tint(state==roadsign_t::STATE_GREEN?"green":
                                  state==roadsign_t::STATE_RED?"red":"amber"));
        const Vec3 size{pole.num("lampWidth"),pole.num("lampHeight"),pole.num("lampDepth")};
        const float z=pole.num("lampZ");
        if (size.x>0 && size.y>0 && size.z>0)
            for (float side:{z,-z})
                box(signalMesh,{pole.num("lampX"),pole.num("lampY"),side},size,lamp);
        append(mesh, signalMesh, p, {1, 1, 1}, angle);
    }
    if (type == obj_t::leitung || type == obj_t::pumpe || type == obj_t::senke) {
        if (type==obj_t::leitung && spriteBridge(g)) return;
        auto power = static_cast<leitung_t *>(obj);
        int bits = power->get_ribi();
        const SupportStyle pole("@power",power->get_desc()?power->get_desc()->get_name():"");
        // Both transformers use the power line descriptor. Prefer their own
        // object names when a pack has provided dedicated substation geometry.
        const char *station = type==obj_t::pumpe ? "@power:PowerSource" :
                              type==obj_t::senke ? "@power:PowerDest" : nullptr;
        const bool dedicated = pakHasModel(station);
        if (dedicated) asset(mesh,station,"",p);
        else asset(mesh,pole.key,"@power",p,{1,1,1},(bits & 5)?0:1.5707963f);
        const float reach = dedicated ? std::clamp(pole.num("terminalReach"),0.f,.5f) : 0;
        const float drop = dedicated ? pole.num("terminalDrop") : 0;
        const float pitch=pole.num("wirePitch"), wireY=pole.num("wireY");
        const float sag=pole.num("sag"), width=pole.num("wireWidth");
        const auto tint=color(pole.tint("wireColor"));
        if (width<=0) return;
        for (int k = 0; k < 4; k++)
            if (bits & (1 << k)) {
                koord delta = koord(static_cast<ribi_t::ribi>(1 << k));
                auto neighbor = map->lookup_kartenboden(obj->get_pos().get_2d() + delta);
                float endY = neighbor ? surface(neighbor, .5f, .5f) : p.y;
                Vec3 end = p + Vec3{float(delta.x), endY - p.y, float(delta.y)};
                for (float side : {-pitch, 0.f, pitch}) {
                    Vec3 offset{float(delta.y) * side, wireY, -float(delta.x) * side};
                    const Vec3 terminal{delta.x*reach,-drop,delta.y*reach};
                    cable(mesh,p+offset+terminal,(p+end)*.5f+offset-Vec3{0,sag,0},width,tint);
                }
            }
    }
    if (type == obj_t::wayobj) {
        auto wayobj = static_cast<wayobj_t *>(obj);
        const auto wt = wayobj->get_desc()->get_waytype();
        p.y = surface(g, .5f, .5f, true);
        // Guideways use internal power. Their decorative attachments may
        // still represent station furniture or lighting.
        if ((wt == maglev_wt || wt == monorail_wt) &&
            form(attachments,wayobj->get_desc()->get_name()).kind.empty()) return;
        int bits = wayobj->get_dir();
        auto way = g->get_weg(wt);
        // Tram supply descriptors may use tram_wt while the shared way is track_wt.
        if (!way && wt == tram_wt)
            way = g->get_weg(track_wt);
        const bool twins = way && g->has_two_same_waytype_ways();
        const bool split = way && way->is_close_diagonal();
        // OTRP 64 may encode two tracks with a single, shared way object.
        for (int leg = 1; leg <= (twins || split ? 2 : 1); leg++) {
            auto current = twins ? g->get_weg_nr(leg - 1) : way;
            const auto geometry = current ? wayGeometry(g, current, leg) : WayGeometry(bits, false);
            const int connected = bits & geometry.bits;
            if (bits && !connected)
                continue;
            p.x = float(g->get_pos().x) + geometry.center.x;
            p.z = float(g->get_pos().y) + geometry.center.z;
            p.y = surface(g, geometry.center.x, geometry.center.z, true);
            int first = 0;
            while (first < 3 && !(geometry.bits & (1 << first)))
                first++;
            auto direction = geometry.outward(first);
            RailTile wires{};
            // A four-way OTRP image can carry two independent tram curves.
            // Follow each leg to the same displaced edge as its rail heads.
            const auto legBits=ribi_t::ribi(geometry.bits);
            if (current && railGeometry(current) && (!split || smoothTram(current)) &&
                (g->get_weg_hang()==slope_t::flat || sharedTramEdge(g,current,1<<first)) &&
                (geometry.bits==5 || geometry.bits==10 || ribi_t::is_bend(legBits) ||
                 (ribi_t::is_single(legBits) && smoothTram(current)))) {
                wires=wayArms(g,current,geometry,p,true);
                if (wires.joins.transition()) {
                    const auto path=railFittingSpan(wires,geometry.bits,first);
                    p=path.a;
                    if (wires.joins.gradeEdge) p.y=seatSurface(g,road_wt,p);
                    direction=cross({0,1,0},path.side);
                }
            }
            float angle = std::atan2(direction.x, direction.z);
            if (angle < 0)
                angle += 3.14159265f;
            if (angle >= 3.14159265f)
                angle -= 3.14159265f;
            // Keep masts off the boarding edge of a platform.
            if (g->is_halt() && (geometry.bits & 5))
                angle += 3.14159265f;
            const auto *id=wayobj->get_desc()->get_name();
            const auto &spec=form(attachments,id);
            const auto &type=spec.kind;
            if (!type.empty() && type!="wirepole" && type!="wire" && type!="gantry" && type!="rigid" && type!="trolley") {
                // Linear objects are part of the path mesh and have already
                // followed the same grade, bend and branch caps as the road.
                if (type=="plant" || type=="nameboard" || type=="clock" || type=="lift" ||
                    type=="line" || type=="window" || type=="entrance" || type=="shop" || type=="shade")
                    wayFurniture(mesh,type,id,p+Vec3{0,.031f,0},direction,spec.sides.tint,
                                 !allowLod || dot(p-camera.eye,p-camera.eye)<144);
                continue;
            }
            const std::string_view pole(id);
            const auto &line=rules("wayobject",pole);
            if (line.has("reverseMast")) angle+=3.14159265f;
            const float wireHeight=contactWire+line.num("wireLift");
            const float range=line.num("wireDetailDistance",12);
            const bool near = !allowLod || dot(p-camera.eye,p-camera.eye)<range*range;
            if (type!="wire" && type!="rigid" &&
                !overheadSupport(mesh,pole,p,direction,near,geometry.bits)) {
                asset(mesh,id,"@catenary",p,{1,1,1},angle);
                if (type=="gantry") asset(mesh,id,"@catenary",p,{1,1,1},angle+3.14159265f);
            }
            for (int k = 0; k < 4; k++)
                if (connected & (1 << k)) {
                    const auto e = WayGeometry::edge(k);
                    Vec3 a = p + Vec3{0, wireHeight, 0};
                    Vec3 b{float(g->get_pos().x) + e.x, surface(g, e.x, e.z, true) + wireHeight,
                           float(g->get_pos().y) + e.z};
                    if (wires.joins.transition())
                        b=railFittingSpan(wires,geometry.bits,k).b+Vec3{0,wireHeight,0};
                    if (wires.joins.gradeEdge) b.y=seatSurface(g,road_wt,b)+wireHeight;
                    if (type=="trolley") {
                        auto offset=cross(geometry.outward(k),{0,1,0})*line.num("trolleyOffset");
                        for (float sign:{-1.f,1.f})
                            cable(mesh,a+offset*sign,b+offset*sign,line.num("trolleyWidth"),color(line.color("trolleyTint")));
                        continue;
                    }
                    const bool rigid=type=="rigid";
                    cable(mesh,a,b,line.num(rigid?"rigidWidth":"wireWidth",.001f),
                          color(line.color(rigid?"rigidTint":"wireTint")));
                    if (rigid) continue;
                    if (near) {
                        float gap=line.num("messengerGap"), rise=line.num("messengerRise");
                        int segments=std::clamp(line.integer("wireSegments"),0,32);
                        int period=std::clamp(line.integer("dropperPeriod"),0,32);
                        Vec3 prev=a+Vec3{0,gap+rise,0};
                        for (int n=1;n<=segments;++n) {
                            float t=float(n)/float(segments);
                            Vec3 lower=a*(1-t)+b*t;
                            Vec3 upper=lower+Vec3{0,gap+rise*(1-t)*(1-t),0};
                            cable(mesh,prev,upper,line.num("messengerWidth"),color(line.color("messengerTint")));
                            if (period && (n-1)%period==0)
                                cable(mesh,lower,upper+Vec3{.0001f,0,0},line.num("dropperWidth"),
                                      color(line.color("dropperTint")));
                            prev=upper;
                        }
                    }
                }
        }
    }
    if (type == obj_t::field) {
        const auto &style=rules("fallback","field");
        drawParts(mesh,style.get("partsShape"),style,PartFrame{p});
    }
    if (type == obj_t::tunnel && g->ist_karten_boden()) {
        Vec3 corners_[4];
        corners(g, corners_);
        int edge = 0;
        float low = 1e9f;
        for (int k = 0; k < 4; k++) {
            float y = corners_[k].y + corners_[(k + 1) % 4].y;
            if (y < low) {
                low = y;
                edge = k;
            }
        }
        const koord outward(static_cast<ribi_t::ribi>(1 << edge));
        const auto desc=static_cast<tunnel_t *>(obj)->get_desc();
        const SupportStyle portal("@tunnel",desc?desc->get_name():"");
        p.y = height(g->get_hoehe());
        p.x += outward.x * portal.num("offset");
        p.z += outward.y * portal.num("offset");
        asset(mesh,portal.key,"@tunnel",p,{1,portal.num("scaleY",1.f),1},
              std::atan2(float(outward.x), float(outward.y)));
    }
}
// OTRP automatically slices the map at the followed convoy's elevation.
// Keep that setting for the exterior and 2D views, but render the complete
// world from the cab, including other levels ahead on a grade.
uint8 sceneryMode() {
    return cabSource ? uint8(grund_t::ugm_none) : grund_t::underground_mode;
}
bool visibleGround(grund_t *g) {
    // Interior geometry is hidden by actual terrain in the surface view, but
    // remains visible through portals and to a camera inside a tunnel.
    return g && (sceneryMode() == grund_t::ugm_none || g->is_visible());
}
bool adjacentTunnel(const grund_t *g, const Vec3 (&floor)[4], int edge) {
    const koord side(static_cast<ribi_t::ribi>(1 << edge));
    auto plan = map->access(g->get_pos().get_2d() + side);
    if (!plan) return false;
    for (unsigned i = 0; i < plan->get_boden_count(); ++i) {
        auto neighbor = plan->get_boden_bei(i);
        if (!neighbor->ist_tunnel()) continue;
        Vec3 other[4];
        corners(neighbor, other, true);
        if (sharedTunnelEdge(floor, edge, other)) return true;
    }
    return false;
}
void tunnelSurface(Mesh &mesh, grund_t *g) {
    const float x = g->get_pos().x, z = g->get_pos().y;
    int bits = 0;
    for (int i = 0; i < 2; i++)
        if (auto w = g->get_weg_nr(i))
            bits |= w->get_ribi_unmasked();
    Vec3 edgePoints[4];
    int edge = -1;
    if (g->ist_karten_boden()) {
        corners(g, edgePoints);
        float low = 1e9f;
        for (int k = 0; k < 4; k++) {
            float h = edgePoints[k].y + edgePoints[(k + 1) % 4].y;
            if (h < low) {
                low = h;
                edge = k;
            }
        }
        bits |= 1 << edge; // A portal is open even before an approach way is connected.
    }
    auto tunnel=g->find<tunnel_t>();
    const auto &lining=form(tubes,tunnel && tunnel->get_desc()?tunnel->get_desc()->get_name():nullptr);
    const Vec3 c = color(lining.kind.empty()?0x65706b:lining.sides.tint);
    // The two half portals open onto a shared bore. Some flat underground
    // tracks already supply their own sided lining and light fittings.
    const auto track=g->get_weg(track_wt);
    const bool ownWalls=track && !g->hat_weg(road_wt) && !g->has_two_same_waytype_ways() &&
        g->get_weg_hang()==slope_t::flat && !track->is_close_diagonal() &&
        rules("way",track->get_desc()->get_name()).has("tunnel_wall");
    const bool ceiling = sceneryMode() == grund_t::ugm_none;
    int closed = ownWalls ? 0 : lining.piece == 1 ? 6 : lining.piece == 2 ? 9 : 15;
    Vec3 floor[4];
    corners(g, floor, true);
    if (ceiling && closed != 15) {
        // A half lining opens into its other half, never into empty space
        // beneath a neighbouring track. Keep real exits and modelled walls.
        const int supplied = ownWalls ?
            railSlabWalls(railSlab(track->get_desc()->get_name(), true), track->get_ribi_unmasked()) : 0;
        for (int i = 0; i < 4; ++i) {
            if (!((bits | closed | supplied) & (1 << i)) && !adjacentTunnel(g, floor, i))
                closed |= 1 << i;
        }
    }
    tunnelLining(mesh, floor, closed & ~bits, ceiling, c);
    if (edge >= 0) {
        const auto begin = mesh.size();
        const bool ns = (edge & 1) == 0;
        auto terrainStrip = [&](float lo, float hi, float from, float to) {
            Vec3 v[4];
            const float u[4][2] = {{lo, from}, {lo, to}, {hi, to}, {hi, from}};
            for (int i = 0; i < 4; i++) {
                float dx = ns ? u[i][0] : u[i][1], dz = ns ? u[i][1] : u[i][0];
                v[i] = {x + dx, surface(g, dx, dz), z + dz};
            }
            if (ns)
                quad(mesh, v[0], v[1], v[2], v[3], color(0x91ac76));
            else
                quad(mesh, v[3], v[2], v[1], v[0], color(0x91ac76));
        };
        portalTerrain(edgePoints[0].y, edgePoints[2].y, floor[0].y, lining.piece, ceiling, terrainStrip);
        if (pakSprites) {
            // The tunnel image contains the mouth, so use the same ground
            // texture as adjoining slopes. Never texture the bore lining.
            const auto id = g->get_hoehe() >= map->get_snowline() ?
                ground_desc_t::get_snow_tile(0) :
                ground_desc_t::get_climate_tile(map->get_climate(g->get_pos().get_2d()), 0);
            mapPakTile(mesh, begin, g, id, false);
        }
    }
}
void region(int &x0, int &z0, int &x1, int &z1) {
    Vec3 f = camera.forward();
    Vec3 center = camera.eye + f * std::min(25.f, std::max(5.f, camera.eye.y));
    int cx = int(center.x), cz = int(center.z);
    const int width = map->get_size().x, length = map->get_size().y;
    // Keep the distant terrain mesh. Limit the live, detailed neighbourhood
    // near street level and widen it again when looking down from altitude.
    const int radius = pakSprites ? std::clamp(int(std::abs(camera.eye.y)*1.8f), 37, 55) : 65;
    x0 = std::clamp((cx - radius) / 4 * 4, 0, width);
    z0 = std::clamp((cz - radius) / 4 * 4, 0, length);
    x1 = std::clamp((cx + radius + 3) / 4 * 4, 0, width);
    z1 = std::clamp((cz + radius + 3) / 4 * 4, 0, length);
}
#include "scenery_cache.inc"
void buildBlock(SceneryBlock &block, int x0, int z0, int x1, int z1, bool horizon,
                bool reuse=false) {
    if (!horizon) {
        const auto signature=blockSignature(x0,z0,x1,z1);
        const auto delta=block.eye-camera.eye;
        // The periodic rebuild covers models borrowing geometry or material
        // from adjacent blocks. Motion invalidates distance-dependent detail.
        if (reuse && block.buffer && signature==block.signature && dot(delta,delta)<.36f &&
            now()-block.built < 4.) return;
        block.eye=camera.eye;
        block.signature=signature;
        block.built=now();
    }
    staticMesh.clear();
    blockModels.swap(block.models);
    blockModels.clear();
    streetLights.clear();
    buildingHits.clear();
    allowLod = true;
    block.treesHidden = block.buildingsHidden = 0;
    block.buildingReach = 0;
    auto &ranges = block.ranges;
    ranges.clear();
    // Coarse distant terrain continues beyond the detailed object cache. The
    // real map's mountains/river silhouette must not end at an arbitrary square.
    const int width = map->get_size().x, length = map->get_size().y;
    auto smoothTerrain = [&](size_t begin) {
        for (size_t i = begin; i < staticMesh.size(); i++) {
            const int x = int(staticMesh[i].p.x), z = int(staticMesh[i].p.z);
            const float dx = height(map->lookup_hgt(std::max(0, x - 1), z)) -
                             height(map->lookup_hgt(std::min(width, x + 1), z));
            const float dz = height(map->lookup_hgt(x, std::max(0, z - 1))) -
                             height(map->lookup_hgt(x, std::min(length, z + 1)));
            staticMesh[i].n = normalize({dx, 2.f, dz});
        }
    };
    if (horizon && sceneryMode() == grund_t::ugm_none) {
        auto terrainPoint = [&](int x, int z) {
            auto g =
                map->lookup_kartenboden(koord(std::min(x, width - 1), std::min(z, length - 1)));
            return Vec3{float(x),
                        g->get_typ() == grund_t::wasser
                            ? height(g->get_hoehe()) + .035f
                            : surface(g, x == width ? 1.f : 0.f, z == length ? 1.f : 0.f),
                        float(z)};
        };
        const int farX0 = std::max(0, int(camera.eye.x) - 384) / 4 * 4;
        const int farZ0 = std::max(0, int(camera.eye.z) - 384) / 4 * 4;
        const int step = width <= 256 && length <= 256 ? 1 : 4;
        for (int z = farZ0; z < std::min(length, int(camera.eye.z) + 384); z += step)
            for (int x = farX0; x < std::min(width, int(camera.eye.x) + 384); x += step) {
                if (x >= x0 && x < x1 && z >= z0 && z < z1)
                    continue;
                const int ex = std::min(width, x + step), ez = std::min(length, z + step);
                auto g = map->lookup_kartenboden(koord(x, z));
                const bool water = g->get_typ() == grund_t::wasser;
                const auto climate = map->access(koord(x, z))->get_climate();
                const Surface kind = water                       ? Water
                                     : climate == arctic_climate ? Snow
                                     : climate == desert_climate ? Soil
                                                                 : Grass;
                const size_t begin = staticMesh.size();
                quad(staticMesh, terrainPoint(x, z), terrainPoint(x, ez), terrainPoint(ex, ez),
                     terrainPoint(ex, z),
                     color(water          ? 0x4f9baa
                           : kind == Snow ? 0xdce6e4
                                          : 0x788367),
                     material(kind));
                if (!water)
                    smoothTerrain(begin);
            }
        if (!staticMesh.empty())
            ranges.emplace_back(staticMesh, 0);
    } else if (!horizon) {
        size_t runStart = 0;
        auto finishRun = [&]() {
            if (runStart < staticMesh.size())
                ranges.emplace_back(staticMesh, runStart);
            runStart = staticMesh.size();
        };
        for (int z = z0; z < z1; z++)
            for (int x = x0; x < x1; x++) {
                if ((x - x0) % 8 == 0)
                    finishRun();
                auto plan = map->access(koord(x, z));
                if (!plan)
                    continue;
                auto surfaceGround = plan->get_kartenboden();
                if (!surfaceGround)
                    continue;
                for (unsigned level = 0; level < plan->get_boden_count(); level++) {
                    grund_t *g = plan->get_boden_bei(level);
                    if (!visibleGround(g))
                        continue;
                    Vec3 p[4];
                    corners(g, p);
                    unsigned h = hash(x, z);
                    Vec3 col = color(0x788367);
                    Surface groundMaterial = Grass;
                    if (plan->get_climate() == desert_climate) {
                        col = color(0xb2a487);
                        groundMaterial = Soil;
                    }
                    if (plan->get_climate() == arctic_climate) {
                        col = color(0xdce6e4);
                        groundMaterial = Snow;
                    }
                    if (g->get_typ() == grund_t::wasser) {
                        col = color(0x4f9baa);
                        groundMaterial = Water;
                        for (auto &c : p)
                            c.y = height(g->get_hoehe()) + .035f;
                    }
                    const bool ribbon=ribbonDeck(g);
                    if (raisedWay(g)) {
                        // A ramp replaces the engine's surface ground. Preserve the
                        // terrain underneath it so the sky cannot leak through.
                        if (g->ist_karten_boden())
                            quad(staticMesh, p[0], p[3], p[2], p[1], col, material(groundMaterial));
                        col = color(0xaab6b6);
                        groundMaterial = Concrete;
                        corners(g, p, true);
                        if (!ribbon && g!=surfaceGround) {
                            const bool occupied = g->find<gebaeude_t>() != nullptr;
                            deckPier(staticMesh,g,{x+.5f,surface(g,.5f,.5f,true),z+.5f},
                                     {1,0,0},.4f,occupied,occupied);
                        }
                    }
                    if (g->get_typ() == grund_t::fundament) {
                        col = color(0xa3a398);
                        groundMaterial = Concrete;
                    }
                    if (g->ist_tunnel())
                        tunnelSurface(staticMesh, g);
                    else if (!ribbon && (g->get_typ() != grund_t::fundament || !g->hat_wege())) {
                        const size_t begin = staticMesh.size();
                        quad(staticMesh, p[0], p[3], p[2], p[1], col, material(groundMaterial));
                        if (pakSprites && (groundMaterial == Grass || groundMaterial == Snow ||
                                           groundMaterial == Soil)) {
                            auto id = g->get_image();
                            if (g->get_grund_hang() || id == IMG_EMPTY)
                                id = g->get_hoehe() >= map->get_snowline() ?
                                     ground_desc_t::get_snow_tile(0) :
                                     ground_desc_t::get_climate_tile(plan->get_climate(),0);
                            mapPakTile(staticMesh,begin,g,id,false);
                        }
                        if (g->ist_karten_boden() && !g->hat_wege() &&
                            (groundMaterial == Grass || groundMaterial == Snow ||
                             groundMaterial == Soil))
                            smoothTerrain(begin);
                        if (g == surfaceGround && groundMaterial == Grass && !g->is_halt() &&
                            (!g->hat_wege() || g->hat_weg(track_wt)) && !g->find<gebaeude_t>())
                            instances.meadow(p, h, g->hat_wege());
                    }
                    if (g == surfaceGround)
                        terrainWalls(staticMesh, g);
                    if (raisedWay(g) && !ribbon) {
                        const Vec3 drop{0,.065f,0};
                        quad(staticMesh,p[0]-drop,p[1]-drop,p[2]-drop,p[3]-drop,color(0x747c7c),material(Concrete));
                        for (int edge = 0; edge < 4; edge++) {
                            Vec3 a = p[edge], b = p[(edge + 1) % 4];
                            quad(staticMesh, a, b, b - Vec3{0, .065f, 0}, a - Vec3{0, .065f, 0},
                                 color(0x939e99));
                        }
                    }
                    if (level == 0 && env_t::draw_earth_border) {
                        for (int edge = 0; edge < 4; edge++) {
                            Vec3 a = p[edge], b = p[(edge + 1) % 4];
                            if ((edge == 0 && z == 0) ||
                                (edge == 1 && x == map->get_size().x - 1) ||
                                (edge == 2 && z == map->get_size().y - 1) || (edge == 3 && x == 0))
                                quad(staticMesh, a, b, {b.x, -2.f, b.z}, {a.x, -2.f, a.z},
                                     color(0x9c987c));
                        }
                    }
                    for (int k = 0; k < 2; k++)
                        if (auto w = g->get_weg_nr(uint8(k)))
                            wayMesh(staticMesh, g, w);
                    bool treeDone = false;
                    for (unsigned k = 0; k < g->get_top(); k++) {
                        auto obj = g->obj_bei(uint8(k));
                        if (!obj || obj->get_typ() >= 64)
                            continue;
                        if (obj->get_typ() == obj_t::baum) {
                            if (treeDone && !pakSprites)
                                continue;
                            treeDone = true;
                        }
                        const bool tree = obj->get_typ() == obj_t::baum;
                        const auto building = obj->get_typ() == obj_t::gebaeude
                                                  ? static_cast<gebaeude_t *>(obj)
                                                  : nullptr;
                        const bool hideTree = tree && (env_t::hide_trees || hiddenAt(g));
                        const auto tile = building ? building->get_tile() : nullptr;
                        const bool whole = tile && tile->get_desc()->get_area() > 1 &&
                                           buildingModel(tile).whole;
                        if (whole) {
                            // One owner even for sparse or cross-block lots. Previews
                            // bypass this step and can be opened from any occupied tile.
                            if (building->get_first_tile() != building)
                                continue;
                            const auto size = tile->get_desc()->get_size(tile->get_layout());
                            block.buildingReach = std::max(block.buildingReach,
                                                           std::max(size.x, size.y) - 1);
                        }
                        const bool hideBuilding = tile && hiddenBuilding(g,building,whole);
                        if (hideTree || hideBuilding) {
                            if (hideTree)
                                ++block.treesHidden;
                            else
                                ++block.buildingsHidden;
                            if (!env_t::hide_with_transparency)
                                continue;
                            size_t start = staticMesh.size(), lamps = streetLights.size();
                            const size_t startModel = blockModels.size();
                            objectMesh(staticMesh, obj, g, false);
                            for (size_t i = startModel; i < blockModels.size(); ++i)
                                blockModels[i].pose.hidden = 1;
                            ghostMesh(staticMesh, start);
                            while (streetLights.size() > lamps)
                                streetLights.pop_back();
                        } else
                            objectMesh(staticMesh, obj, g);
                    }
                }
            }
        finishRun();
    }
    allowLod = false;
    block.vertices = staticMesh.size();
    blockModels.swap(block.models);
    block.meadows = 0;
    for (const auto &item : block.models) {
        block.vertices += size_t(item.bounds.count);
        block.meadows += !item.model->mesh;
    }
    block.lights.assign(streetLights.begin(), streetLights.end());
    block.hits.assign(buildingHits.begin(), buildingHits.end());
    if (!block.buffer)
        glGenBuffers(1, &block.buffer);
    glBindBuffer(GL_ARRAY_BUFFER, block.buffer);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(staticMesh.size() * sizeof(Vertex)), staticMesh.data(),
                 GL_STATIC_DRAW);
}
// Discard all references, including GL batches, before recycling the UV
// space. This is only needed after travelling through several dense cities.
// Keep the existing GPU allocation to avoid copying the array on each reset.
void recyclePakCache(bool shrink) {
    clearScenery();
    instances.clear();
    previewImages.clear();
    previewBytes = 0;
    nextCache = 0;
    const int layers = pakCache.layers;
    const int limit = shrink ? std::max(32,pakCache.edgeLimit/2) : pakCache.edgeLimit;
    pakCache = {};
    pakCache.layers = layers;
    pakCache.edgeLimit = limit;
}
void refreshScenery() {
    const double start = now();
    const Vec3 movement = camera.eye - cacheCenter;
    if (pakSprites) {
        const auto travel = camera.eye - pakCache.origin;
        if (pakCache.atlas.pages.size() >= 38 && dot(travel,travel) > 24*24)
            recyclePakCache(false);
        if (!pakCache.uploads) pakCache.origin = camera.eye;
    }
    // All blocks must use the same cutaway plane when switching levels.
    static uint8 mode = 0;
    static sint8 level = 0;
    static int visibility = -1;
    const int currentVisibility = env_t::hide_buildings | int(env_t::hide_trees) << 2 |
                                  int(env_t::hide_with_transparency) << 3 |
                                  int(env_t::draw_earth_border) << 4;
    const auto oldCenter = hideCenter;
    const auto oldRadius = hideRadius;
    hideCenter = env_t::hide_under_cursor && map->get_zeiger()
                     ? map->get_zeiger()->get_pos().get_2d()
                     : koord::invalid;
    hideRadius = env_t::cursor_hide_range;
    const bool moved =
        oldCenter != hideCenter || (oldRadius != hideRadius && hideCenter != koord::invalid);
    const uint8 currentMode = sceneryMode();
    const sint8 currentLevel = currentMode == grund_t::ugm_level ? grund_t::underground_level : 0;
    const bool force = visibility != currentVisibility || nextCache == 0 || scenery.empty() ||
                       mode != currentMode || level != currentLevel;
    visibility = currentVisibility;
    mode = currentMode;
    level = currentLevel;
    const bool recenter = force || dot(movement, movement) > 64;
    // Free cameras used to re-upload every block on a single frame every
    // 600 ms. Keep the same rolling refresh used in tracking mode.
    const bool refreshAll = recenter;
    if (refreshAll) {
        region(cacheX0, cacheZ0, cacheX1, cacheZ1);
        // Align blocks to the map so overlapping buffers survive recentering.
        cacheX0 = cacheX0 / blockSide * blockSide;
        cacheZ0 = cacheZ0 / blockSide * blockSide;
        cacheX1 =
            std::min(int(map->get_size().x), (cacheX1 + blockSide - 1) / blockSide * blockSide);
        cacheZ1 =
            std::min(int(map->get_size().y), (cacheZ1 + blockSide - 1) / blockSide * blockSide);
        cacheCenter = camera.eye;
        for (auto it = scenery.begin(); it != scenery.end();) {
            const auto [x, z] = it->first;
            if (x >= 0 && (x < cacheX0 || z < cacheZ0 || x >= cacheX1 || z >= cacheZ1)) {
                glDeleteBuffers(1, &it->second.buffer);
                it = scenery.erase(it);
            } else
                ++it;
        }
    }
    if (recenter || start >= nextCache) {
        buildBlock(scenery[{-1, -1}], cacheX0, cacheZ0, cacheX1, cacheZ1, true);
        nextCache = start + 2.;
    }
    const size_t columns = size_t((cacheX1 - cacheX0 + blockSide - 1) / blockSide);
    const size_t rows = size_t((cacheZ1 - cacheZ0 + blockSide - 1) / blockSide);
    const size_t count = columns * rows;
    auto rebuild = [&](size_t index, bool onlyNew) {
        const int x = cacheX0 + int(index % columns) * blockSide;
        const int z = cacheZ0 + int(index / columns) * blockSide;
        auto &block = scenery[{x, z}];
        if (!onlyNew || !block.buffer)
            buildBlock(block, x, z, std::min(x + blockSide, cacheX1),
                       std::min(z + blockSide, cacheZ1), false, !force);
    };
    // Explicit camera jumps, map changes and asset reloads still publish a
    // complete world at once. In motion refresh the overlapping area in
    // small slices and upload only those slices, including their pick bounds.
    if (refreshAll) {
        for (size_t i = 0; i < count; ++i)
            rebuild(i, !force);
    }
    // Only invalidate the old and new cursor neighbourhoods.
    if (moved && !force) {
        for (auto &entry : scenery) {
            const int x = entry.first.first, z = entry.first.second;
            if (x < 0)
                continue;
            auto touched = [&](koord c, int r) {
                r += entry.second.buildingReach;
                return c != koord::invalid && c.x + r >= x && c.y + r >= z &&
                       c.x - r < x + blockSide && c.y - r < z + blockSide;
            };
            if (touched(oldCenter, oldRadius) || touched(hideCenter, hideRadius))
                buildBlock(entry.second, x, z, std::min(x + blockSide, cacheX1),
                           std::min(z + blockSide, cacheZ1), false);
        }
    }
    if (!force && count) {
        refreshIndex %= count;
        const size_t slice = std::max(
            size_t(1), size_t(std::ceil(float(count) / std::clamp(.36f * fps, 6.f, 28.f))));
        for (size_t i = 0; i < slice; i++) {
            rebuild(refreshIndex, false);
            refreshIndex = (refreshIndex + 1) % count;
            if (now() - start > .0025)
                break;
        }
    }
    streetLights.clear();
    buildingHits.clear();
    hiddenTrees = hiddenBuildings = staticVertices = instanceCount = meadowTiles = 0;
    for (const auto &entry : scenery) {
        auto &block = entry.second;
        staticVertices += block.vertices;
        instanceCount += block.models.size();
        meadowTiles += block.meadows;
        hiddenTrees += block.treesHidden;
        hiddenBuildings += block.buildingsHidden;
        streetLights.insert(streetLights.end(), block.lights.begin(), block.lights.end());
        buildingHits.insert(buildingHits.end(), block.hits.begin(), block.hits.end());
    }
    uploadLamps(cacheX0, cacheZ0, cacheX1, cacheZ1);
}
Vec3 travelDirection(int dir) {
    return {float(((dir & 2) ? 1 : 0) - ((dir & 8) ? 1 : 0)), 0,
            float(((dir & 4) ? 1 : 0) - ((dir & 1) ? 1 : 0))};
}
void bindCamera(GLuint shader, float aspect) {
    const auto f = camera.forward(), r = camera.viewRight(), u = cross(r, f);
    const float basis[] = {r.x, r.y, r.z, u.x, u.y, u.z, f.x, f.y, f.z};
    const auto lens = camera.projection(aspect);
    glUniformMatrix3fv(glGetUniformLocation(shader, "eyeBasis"), 1, GL_FALSE, basis);
    glUniform4f(glGetUniformLocation(shader, "lensClip"), lens.m[0], lens.m[5], -lens.m[10], lens.m[14]);
    glUniform3f(glGetUniformLocation(shader, "eye"), camera.eye.x, camera.eye.y, camera.eye.z);
}
#include "map_overlays.inc"
bool railVehicleType(waytype_t type) {
    return type == track_wt || type == tram_wt || type == narrowgauge_wt ||
           type == monorail_wt || type == maglev_wt;
}
RoadPose railCourse(grund_t *g,waytype_t wt,ribi_t::ribi dir,ribi_t::ribi exit,Vec3 pos,
                    float length,bool *streetGrade=nullptr) {
    const auto p=g->get_pos();
    const auto heading=travelDirection(dir);
    const bool bend=heading.x!=0 && heading.z!=0;
    const Vec3 center{float(p.x)+.5f,pos.y,float(p.y)+.5f};
    if (auto way=g->get_weg(wt==tram_wt ? track_wt : wt, exit)) {
        RailJoins joins{};
        int turn=0;
        const int bits=way->get_ribi_unmasked();
        if ((g->get_weg_hang()==slope_t::flat || smoothTram(way)) &&
            (bend || bits==5 || bits==10 || (ribi_t::is_single(ribi_t::ribi(bits)) && smoothTram(way)))) {
            // On a straight only the nearest half of the tile can
            // curve. A corner needs both inbound and outbound routes.
            const int edges=bend ?
                exit | ribi_t::backward(ribi_t::ribi(dir & ~exit)) :
                (dot(pos-center,heading)<0 ? ribi_t::backward(exit) : exit);
            for (int k=0;k<4;++k) {
                auto edge=ribi_t::ribi(1<<k);
                grund_t *neighbor=nullptr;
                if (!(edges&edge) || !g->get_neighbour(neighbor,way->get_waytype(),edge)) continue;
                const auto opposite=ribi_t::backward(edge);
                auto other=neighbor->get_weg(way->get_waytype(),opposite);
                if (!other) continue;
                railJoin(joins,g,way,k,neighbor,other);
                if (!bend) {
                    turn=joins.turn[k];
                    break;
                }
            }
        }
        if (bend || turn) {
            if (streetGrade) *streetGrade=joins.gradeEdge!=0;
            return bend ?
                railBendPose(pos,center,heading,travelDirection(exit),
                             way->is_close_diagonal() || way->calc_diagonal(),
                             way->get_desc()->get_name(),length,joins) :
                railStraightPose(pos,center,heading,turn,length);
        }
    }
    return {pos,heading};
}
Vec3 nativeVehiclePosition(vehicle_base_t *v, grund_t *g, Vec3 *forward, bool continuous = false) {
    auto p = v->get_pos();
    const auto wt = v->get_waytype();
    const bool rail = railVehicleType(wt);
    const bool road = wt == road_wt && v->get_typ() != obj_t::pedestrian;
    int ox = v->get_xoff(), oy = v->get_yoff();
    const bool aircraft = wt == air_wt;
    if (!road && !aircraft) {
        v->get_screen_offset(ox, oy, 64);
        if (rail || continuous) {
            // Preserve OTRP offsets for the way and reversed consists. Remove
            // only sprite travel: the 64px raster collapses 256 steps to 16.
            int dx = 0, dy = 0;
            v->vehicle_base_t::get_screen_offset(dx, dy, 64);
            ox -= dx;
            oy -= dy;
        } else
            oy -= v->get_hoff(64) / 64;
    }
    Vec3 pos{float(p.x) + .5f + float(ox) / 64 + float(oy) / 32, height(p.z),
             float(p.y) + .5f - float(ox) / 64 + float(oy) / 32};
    Vec3 heading = travelDirection(v->get_direction());
    if (aircraft || road || rail || continuous)
        pos = roadProgress(pos, heading, v->get_steps(), VEHICLE_STEPS_PER_TILE,
                           vehicle_base_t::get_diagonal_vehicle_steps_per_tile());
    bool streetGrade=false;
    if (road) {
        const auto overtaker = v->get_overtaker();
        const auto pose =
            roadPose(pos, {float(p.x) + .5f, pos.y, float(p.y) + .5f}, heading,
                     travelDirection(v->get_90direction()), map->get_settings().is_drive_left(),
                     overtaker ? overtaker->get_tiles_overtaking() : 0, roadBend(g, g->get_weg(road_wt, v->get_90direction())));
        pos = pose.position;
        if (auto way = g->get_weg(road_wt);
            way && way->get_vehicle_offset() != 0 && dynamic_cast<vehicle_t *>(v)) {
            const auto dir = ribi_t::get_dir(v->get_direction());
            auto offset = [&](bool horizontal) {
                return float(vehicle_t::vehicle_offset_defined_by_way(
                    dir, way->get_vehicle_offset(), horizontal, way->get_vehicle_offset_mode(),
                    64));
            };
            const float x = offset(true) / 64, y = offset(false) / 32;
            pos = pos + Vec3{x + y, 0, y - x};
        }
        heading = pose.forward;
    } else if (rail) {
        const auto *train=dynamic_cast<const vehicle_t *>(v);
        const float length=train ? float(train->get_desc()->get_length())/CARUNITS_PER_TILE : 0;
        const auto pose=railCourse(g,wt,v->get_direction(),v->get_90direction(),pos,length,&streetGrade);
        pos=pose.position;
        heading=pose.forward;
    }
    bool pavement = false;
    if (auto person = dynamic_cast<pedestrian_t *>(v)) {
        const auto dir = person->get_direction();
        const auto exit=person->get_90direction();
        const auto way=g->get_weg(road_wt,exit);
        const auto offset=way && ribi_t::is_single(exit) && smoothRoad(g,way)
                          ? rules("way",way->get_desc()->get_name()).num("walkOffset",0.f) : 0.f;
        if (offset>0 && offset<.5f) {
            const auto out=travelDirection(exit);
            const auto from=person->get_render_incoming();
            auto in=travelDirection(from);
            if (!ribi_t::is_single(from)) {
                // A new pedestrian or a loaded game has no remembered
                // approach. A diagonal direction identifies it exactly.
                const auto entry=ribi_t::ribi(roadLeg(way,exit)&~exit);
                in=ribi_t::is_bend(dir) && (dir&exit) ? travelDirection(dir)-out :
                   ribi_t::is_single(entry) ? travelDirection(entry)*-1 : out;
            }
            const Vec3 center{float(p.x)+.5f,pos.y,float(p.y)+.5f};
            const auto pose=walkPose(center,in,out,person->get_render_progress(),
                person->is_on_left() ? -offset : offset,
                ribi_t::is_single(dir) && dot(in,out)<.5f,roadBend(g,way));
            pos=pose.position;
            heading=pose.forward;
            pavement=true;
        } else if (ribi_t::is_single(dir) && g->hat_weg(road_wt)) {
            const float side = person->is_on_left() ? .265f : -.265f;
            if (dir & 5)
                pos.x = float(p.x) + .5f + ((dir & 4) ? side : -side);
            if (dir & 10)
                pos.z = float(p.y) + .5f + ((dir & 8) ? side : -side);
            pavement = true;
        }
    }
    if (forward) *forward=heading;
    if (road || pavement || streetGrade)
        pos.y=seatSurface(g,road_wt,pos)+(pavement ? .035f : streetGrade ? .02f : roadSurface);
    else
        pos.y=surface(g,std::clamp(pos.x-float(p.x),0.f,1.f),
                       std::clamp(pos.z-float(p.y),0.f,1.f),true)+.02f;
    if (auto vehicle = dynamic_cast<vehicle_t *>(v)) {
        const auto type = vehicle->get_desc()->get_waytype();
        if (type == monorail_wt)
            pos.y += .07f;
        if (type == maglev_wt)
            pos.y += .055f;
        if (type == track_wt || type == tram_wt || type == narrowgauge_wt)
            pos.y += railSurface - .02f;
        if (type == water_wt)
            pos.y = surface(g, .5f, .5f, true) + .035f;
    }
    if (auto plane = dynamic_cast<air_vehicle_t *>(v))
        pos.y =
            height(p.z) + .06f + plane->get_render_flying_height() / float(TILE_HEIGHT_STEP) * verticalStep();
    return pos;
}
float modelLength(const vehicle_desc_t *d) {
    if (d->get_waytype() == road_wt) {
        if (auto length = roadTractorLength(d->get_name()); length > 0) return length;
    }
    if (d->get_waytype() == road_wt && d->get_power() == 0 && roadTrainTrailer(d->get_name()))
        return float(d->get_length()) / CARUNITS_PER_TILE;
    const bool rail = railVehicleType(d->get_waytype());
    return std::max(.1f, float(d->get_length()) / CARUNITS_PER_TILE * (rail ? 1.f : .93f));
}
float vehicleGrade(const grund_t *g, Vec3 dir) {
    if (g->get_weg_hang() == slope_t::flat) return 0;
    return surface(g, .5f + dir.x * .5f, .5f + dir.z * .5f, true) -
           surface(g, .5f - dir.x * .5f, .5f - dir.z * .5f, true);
}

// Use the same pose for picking, body geometry and tracking. Only the
// short road-train tractors need these offsets. Ordinary bus pairs keep
// their own spacing and independent anchors.
bool roadTrailerPosition(vehicle_t *unit, convoi_t *convoy, RoadPose &pose) {
    auto cab = convoy->front();
    if (cab == unit || roadTractorLength(cab->get_desc()->get_name()) == 0) return false;
    auto sample = [](vehicle_t *v, RoadPose &p) -> grund_t * {
        auto ground = map->lookup(v->get_pos());
        if (ground) p.position = nativeVehiclePosition(v, ground, &p.forward);
        return ground;
    };
    RoadPose current, next;
    auto ground = sample(cab, current);
    if (!ground) return false;
    if (followedId && trackedRoadId && convoy->self.get_id() == trackedRoadId) {
        current.position = roadTracking.position() - roadTracking.offset;
        current.forward = roadTracking.heading;
    }
    current.rise = vehicleGrade(ground,current.forward);
    RoadTrain chain(current, modelLength(cab->get_desc()));
    ground = sample(convoy->get_vehikel(1), current);
    if (!ground) return false;
    for (uint16 i = 1; i < convoy->get_vehicle_count(); ++i) {
        auto trailer = convoy->get_vehikel(i);
        const float span = float(trailer->get_desc()->get_length()) / CARUNITS_PER_TILE;
        const bool more = i + 1 < convoy->get_vehicle_count();
        auto nextGround = more ? sample(convoy->get_vehikel(i + 1), next) : nullptr;
        if (more && !nextGround) return false;
        // A following anchor traces the end of the current box around
        // a junction. The last trailer uses its own road tangent.
        const Vec3 axle = more ? next.position + next.forward * chain.axleInset
                               : current.position - current.forward * (span - chain.axleInset);
        const bool longDrawbar = rules("vehicle",trailer->get_desc()->get_name()).has("longDrawbar");
        pose = chain.attach(axle, span, longDrawbar, [ground](Vec3 p) {
            return seatSurface(ground,road_wt,p) + roadSurface;
        });
        if (trailer == unit) return true;
        ground = nextGround;
        current = next;
    }
    return false;
}
// The simulation can advance between the camera update and presentation.
// Snapshot the selected train together so its couplings don't stretch.
struct RailFrame {
    struct Car {
        const vehicle_base_t *key;
        Vec3 position, heading;
        std::optional<float> rise{};
    };
    std::vector<Car> cars;
    uint32 id = 0;
    bool reversed = false;
} railFrame;
#include "rail_consist.inc"
// Rendering, picking, headlights, overlays and the debugger use the same
// pose. Keep articulated sections together and leave the simulation untouched.
Vec3 vehiclePosition(vehicle_base_t *v, grund_t *g, Vec3 *forward = nullptr,
                     std::optional<float> *coupledGrade = nullptr,RailFrames *cache=nullptr) {
    if (railVehicleType(v->get_waytype())) {
        auto vehicle=dynamic_cast<vehicle_t *>(v);
        auto cnv=vehicle ? vehicle->get_convoi() : nullptr;
        if (cnv && cnv!=reinterpret_cast<convoi_t *>(1)) {
            RailFrame scratch;
            const RailFrame *frame=nullptr;
            if (followedId && railFrame.id && cnv->self.get_id()==railFrame.id &&
                cnv->is_reversed()==railFrame.reversed) {
                frame=&railFrame;
            } else if (pakHasModel(vehicle->get_desc()->get_name()) &&
                       rules("vehicle",vehicle->get_desc()->get_name()).num("railFront",-1.f)>=0) {
                if (cache) {
                    const auto entry=cache->try_emplace(cnv);
                    if (entry.second) coupledFrame(cnv,entry.first->second);
                    frame=&entry.first->second;
                } else if (coupledFrame(cnv,scratch)) frame=&scratch;
            }
            if (frame) for (const auto &car:frame->cars) if (car.key==v) {
                if (forward) *forward=car.heading;
                if (coupledGrade) *coupledGrade=car.rise;
                return car.position;
            }
        }
    }
    if (followedId && trackedAircraftId && v->get_waytype() == air_wt) {
        auto plane = dynamic_cast<air_vehicle_t *>(v);
        auto cnv = plane ? plane->get_convoi() : nullptr;
        if (cnv && cnv->self.get_id() == trackedAircraftId && cnv->front() == v) {
            if (forward)
                *forward = aircraftTracking.heading;
            return aircraftTracking.position();
        }
    }
    if (v->get_waytype() == road_wt) {
        auto vehicle = dynamic_cast<vehicle_t *>(v);
        auto cnv = vehicle ? vehicle->get_convoi() : nullptr;
        if (cnv == reinterpret_cast<convoi_t *>(1)) cnv = nullptr;
        RoadPose trailer;
        if (cnv && cnv->get_vehicle_count() > 1 && roadTrailerPosition(vehicle, cnv, trailer)) {
            if (forward) *forward = trailer.forward;
            if (coupledGrade) *coupledGrade = trailer.rise;
            if (followedId && trackedRoadId && cnv->self.get_id() == trackedRoadId)
                return trailer.position + roadTracking.offset;
            return trailer.position;
        }
        if (cnv && cnv->get_vehicle_count() == 2 && cnv->front() != vehicle) {
            auto cab = cnv->front();
            const std::string_view rear = vehicle->get_desc()->get_name();
            const std::string_view lead = cab->get_desc()->get_name();
            auto joint=rules("vehicle",lead).get("jointFront");
            if (!joint.empty() && rules("vehicle",rear).is("jointRear",joint)) {
                if (auto headGround = map->lookup(cab->get_pos())) {
                    RoadPose head;
                    head.position = vehiclePosition(cab, headGround, &head.forward);
                    Vec3 tailDir;
                    nativeVehiclePosition(v, g, &tailDir);
                    const auto tail = articulatedRear(head, tailDir, modelLength(cab->get_desc()),
                                                       modelLength(vehicle->get_desc()));
                    if (forward)
                        *forward = tail.forward;
                    return tail.position;
                }
            }
        }
        if (followedId && trackedRoadId && cnv && cnv->self.get_id() == trackedRoadId) {
            // A simulation tick can occur between camera sampling and a
            // query or draw. Keep the lead vehicle on the camera's sample.
            if (cnv->front() == v) {
                if (forward)
                    *forward = roadTracking.heading;
                return roadTracking.position();
            }
            return nativeVehiclePosition(v, g, forward) + roadTracking.offset;
        }
    }
    return nativeVehiclePosition(v, g, forward);
}
const char *vehicleCategory(const vehicle_desc_t *d) {
    const auto wt = d->get_waytype();
    return wt == road_wt          ? (d->get_freight_type()->get_index() == 0 ? "@bus" : "@truck")
           : wt == water_wt       ? "@ship"
           : wt == air_wt         ? "@aircraft"
           : wt == monorail_wt    ? "@monorail"
           : wt == maglev_wt      ? "@maglev"
           : wt == narrowgauge_wt ? "@narrowgauge"
           : wt == tram_wt        ? "@tram"
                                  : "@train";
}
void trafficModel(Mesh &mesh, const vehicle_base_t *v, Vec3 pos, float heading) {
    if (v->get_typ() == obj_t::pedestrian) {
        // The descriptor stays constant as this pedestrian crosses tile boundaries.
        auto desc = static_cast<const pedestrian_t *>(v)->get_desc();
        if (pakSprites) {
            if (desc && pakHasModel(desc->get_name()))
                asset(mesh,desc->get_name(),"@person",pos,{1,1,1},heading);
            else pakTraffic(mesh,v,pos,heading,desc?desc->get_name():"");
            return;
        }
        const auto id=desc?desc->get_name():"";
        std::string kind(rules("person",id).get("fallback","@person"));
        asset(mesh,id,modelVariant(kind,desc?std::hash<std::string_view>{}(id):0),pos,{1,1,1},heading);
    } else {
        auto car = dynamic_cast<const private_car_t *>(v);
        std::string name =
            car && car->get_desc() ? std::string("@citycar-") + car->get_desc()->get_name() : "";
        if (pakSprites && !assets.count(name)) return pakTraffic(mesh,v,pos,heading);
        asset(mesh, name, "@car", pos, {1, 1, 1}, heading);
    }
}
float modelReversal(const vehicle_t *v) {
    const auto *c=v ? v->get_convoi() : nullptr;
    if (!c || c==reinterpret_cast<const convoi_t *>(1) || !c->is_reversed()) return 0.f;
    // The pushback flag is set before the outbound route exists. At that
    // point the heading still describes the arrival, so keep the nose and
    // port door at the gate until the new route takes over.
    if (v->get_waytype() == air_wt && c->get_state() == convoi_t::ROUTING_1) return 0.f;
    return 3.14159265f;
}
void vehicleModel(Mesh &mesh, const vehicle_desc_t *d, Vec3 position, float angle,
                  bool flying = false, const vehicle_t *v=nullptr) {
    const float reversal=modelReversal(v);
    // As in vehicle_t::get_image_direction(), the body turns even when
    // get_image_id() selects a Reverse livery (e.g. switched tail lights).
    angle+=reversal;
    if (pakSprites && !pakHasModel(d->get_name())) {
        const auto wt = d->get_waytype();
        const float size = (wt == air_wt || wt == water_wt) ? 0.f : modelLength(d);
        pakVehicle(mesh,d,v,position,angle,size,reversal>0);
        return;
    }
    unsigned ends=(v && v->is_leading() ? 1u : 0u) | (v && v->is_last() ? 2u : 0u) |
                  (reversal>0 ? 4u : 0u);
    const auto wt = d->get_waytype();
    const float length = (wt == air_wt || wt == water_wt) ? 0.f : modelLength(d);
    std::string key = d->get_name();
    if (pakSprites && &mesh==&dynamicMesh) pakCache.namedVehicles.insert(key);
    if (auto load = vehicleLoad(d,v)) {
        const auto base = assets.find(key);
        auto variant = assets.find(std::string("@loaded/") + load->get_name() + "/" + key);
        if (base!=assets.end()) {
            if (variant==assets.end() || variant->second.package!=base->second.package)
                variant = assets.find("@loaded/" + key);
            if (variant!=assets.end() && variant->second.package==base->second.package)
                key = variant->first;
        }
    }
    if (flying) {
        auto base = assets.find(key), airborne = assets.find("@airborne/" + key);
        if (base != assets.end() && airborne != assets.end() &&
            airborne->second.package == base->second.package)
            key = airborne->first;
    }
    const auto first=movingModels.size();
    if (!asset(mesh, key, vehicleCategory(d), position, {1, 1, 1}, angle, length, ends,
               flying ? nullptr : v, v ? v->get_owner_nr() : map->get_active_player_nr())) {
        const auto &style=rules("fallback","vehicle");
        PartFrame frame;
        frame.origin=position;
        frame.depth=std::max(style.num("minLength"),length);
        drawParts(mesh,style.get("partsShape"),style,frame);
    } else if (wt==air_wt && v && &mesh==&dynamicMesh && movingModels.size()>first) {
        auto model=assets.find(key);
        if (model==assets.end() || !model->second.geometry->hasRotors ||
            model->second.geometry->hasDoors) return;
        const auto c=v->get_convoi();
        if (!c || c==reinterpret_cast<const convoi_t *>(1)) return;
        const auto plane=dynamic_cast<const air_vehicle_t *>(v);
        const bool running=flying || (plane && !plane->is_on_ground()) || c->get_akt_speed()>0;
        // Use the same fractional field as a door. Its integer lamp flags
        // stay intact, and the two mechanisms cannot share an aircraft.
        auto &pose=movingModels[first].pose;
        pose.hidden-=.5f*rotorMotion[v].sample(now(),running,map->is_paused());
    }
}
#include "plume.inc"
size_t movingMesh() {
    plumes.clear();
    RailFrames visibleTrains;
    movingModels.clear();
    movingVertices = 0;
    dynamicMesh.clear();
    headlights.clear();
    annotations.clear();
    // A circuit at the end of a runway can face entirely beyond the map.
    // Extend the water to the horizon in the cockpit only. No extra world
    // tiles, picking targets or changes to the edges of the playable map.
    if (cabSource && cabKind == CabKind::Aircraft && camera.eye.y > .035f) {
        const float w = map->get_size().x, h = map->get_size().y, range = Camera::farClip;
        const auto sea = [](float x0, float z0, float x1, float z1) {
            quad(dynamicMesh, {x0, .035f, z0}, {x0, .035f, z1}, {x1, .035f, z1},
                 {x1, .035f, z0}, color(0x4f9baa), material(Water));
        };
        sea(-range, -range, w + range, 0);
        sea(-range, h, w + range, h + range);
        sea(-range, 0, 0, h);
        sea(w, 0, w + range, h);
    }
    overlays.roadArrows = overlays.previewArrows = 0;
    overlays.routes = overlays.arrows = overlays.ways = overlays.coverage = overlays.marks =
        overlays.grid = overlays.owners = overlays.cities = overlays.search = 0;
    auto city = city_info_t::get_highlighted_city();
    if (city && !win_get_magic(reinterpret_cast<ptrdiff_t>(city)))
        city = nullptr;
    int x0, z0, x1, z1;
    region(x0, z0, x1, z1);
    for (int z = z0; z < z1; z++)
        for (int x = x0; x < x1; x++) {
            auto plan = map->access(koord(x, z));
            if (!plan)
                continue;
            for (unsigned l = 0; l < plan->get_boden_count(); l++) {
                auto g = plan->get_boden_bei(l);
                if (!photo && g->ist_karten_boden())
                    paintTransformer(g);
                if (!visibleGround(g))
                    continue;
                if (!photo && g->is_visible())
                    paintGround(plan, g, city);
                for (unsigned k = 0; k < g->get_top(); k++) {
                    auto o = g->obj_bei(uint8(k));
                    if (o && o->get_typ()==obj_t::sync_wolke) {
                        emitPlume(static_cast<const wolke_t *>(o),g);
                        continue;
                    }
                    if (!o || o->get_typ() < 64 || o->get_typ() > obj_t::air_vehicle)
                        continue;
                    auto v = dynamic_cast<vehicle_base_t *>(o);
                    if (!v)
                        continue;
                    // Rendering, picking and debug observations share the same
                    // physical position, including road lanes and turn tangents.
                    Vec3 heading;
                    std::optional<float> coupledGrade;
                    Vec3 pos = vehiclePosition(v, g, &heading, &coupledGrade,&visibleTrains);
                    const auto begin = dynamicMesh.size();
                    const auto firstModel = movingModels.size();
                    const auto tilt = [&](Vec3 pivot, Vec3 forward, float slope) {
                        for (size_t i = firstModel; i < movingModels.size(); ++i)
                            movingModels[i].tilt(pivot, forward, slope);
                        // The unregistered-model fallback is a procedural box.
                        if (begin < dynamicMesh.size())
                            incline(dynamicMesh, begin, pivot, forward, slope);
                    };
                    auto vehicle = dynamic_cast<vehicle_t *>(o);
                    const bool own = cabSource && vehicle && vehicle->get_convoi() &&
                                     vehicle->get_convoi()->self.get_id() == cabSource;
                    if (vehicle && !own) {
                        auto plane = dynamic_cast<air_vehicle_t *>(vehicle);
                        // OTRP reverses the consist order and flips each
                        // body. Heading, track grade and cab still face travel.
                        vehicleModel(dynamicMesh, vehicle->get_desc(), pos,
                                     std::atan2(heading.x, heading.z),
                                     plane && plane->get_render_flying_height() > 0, vehicle);
                        if (plane && followedId && trackedAircraftId && plane->get_convoi() &&
                            plane->get_convoi()->self.get_id() == trackedAircraftId &&
                            plane->get_convoi()->front() == plane) {
                            Vec3 pivot = pos + Vec3{0, .08f, 0};
                            tilt(pivot, cross(heading, {0, 1, 0}), aircraftTracking.bankSlope);
                            tilt(pivot, heading, aircraftTracking.pitchSlope);
                        }
                    } else if (!vehicle)
                        trafficModel(dynamicMesh, v, pos, std::atan2(heading.x, heading.z));
                    if (!photo && obj_t::show_owner && v->get_owner_nr() != PLAYER_UNOWNED &&
                        v->get_owner()) {
                        const Vec3 tint =
                            overlayColor(color_idx_to_rgb(v->get_owner()->get_player_color1() + 2));
                        for (size_t i = firstModel; i < movingModels.size(); ++i) {
                            movingModels[i].pose.tint = tint;
                            movingModels[i].pose.tintWeight = .75f;
                        }
                        for (size_t i = begin; i < dynamicMesh.size(); i++)
                            dynamicMesh[i].c = dynamicMesh[i].c * .25f + tint * .75f;
                    }
                    if (v->get_waytype() == air_wt || v->get_waytype() == water_wt ||
                        dot(heading, heading) < .1f)
                        continue;
                    auto dir = normalize(heading);
                    const float rise = coupledGrade ? *coupledGrade : vehicleGrade(g,dir);
                    if (rise != 0) tilt(pos, dir, rise);
                    if (night && dot(pos - camera.eye, pos - camera.eye) < 256 &&
                        ((vehicle && vehicle->get_convoi() &&
                          vehicle->is_leading()) ||
                         dynamic_cast<private_car_t *>(v))) {
                        float nose = vehicle ? .5f * modelLength(vehicle->get_desc()) : .09f;
                        if (vehicle && coupledGrade && railVehicleType(v->get_waytype())) {
                            const float front=rules("vehicle",vehicle->get_desc()->get_name()).num("railFront",nose);
                            nose=modelReversal(vehicle)>0 ? 2*nose-front : front;
                        }
                        const float lampHeight = v->get_waytype() == road_wt ? .034f : .072f;
                        const Vec3 grade = normalize(dir + Vec3{0, rise, 0});
                        headlights.push_back({pos + grade * nose + Vec3{0, lampHeight, 0},
                                              normalize(grade - Vec3{0, .108f, 0})});
                    }
                }
            }
        }
    if (!photo) {
        auto mini = minimap_t::get_instance();
        paintRoute(mini->get_highlighted_route());
        paintSearchResults(*mini);
        // A query used to select a plane can leave an opaque square across
        // the runway while following it. Keep construction cursors visible.
        const auto tool = map->get_tool(map->get_active_player_nr());
        const bool orbit = followedId && tool && tool->get_id() == (TOOL_QUERY | GENERAL_TOOL);
        if (auto pointer = map->get_zeiger(); !orbit && pointer && pointer->get_pos() != koord3d::invalid) {
            if (auto g = map->lookup(pointer->get_pos()); g && g->is_visible()) {
                if (pointer->get_yoff() == Z_PLAN)
                    overlayTile(g, overlayColor(env_t::cursor_overlay_color), .23f);
                tileBorder(g, color(0xffd476), .98f, .024f);
            }
        }
    }
    for (auto it=rotorMotion.begin();it!=rotorMotion.end();) {
        if (!it->second.visible) it=rotorMotion.erase(it);
        else {it->second.visible=false; ++it;}
    }
    for (auto it = passengerDoors.begin(); it != passengerDoors.end();) {
        if (!it->second.visible) it = passengerDoors.erase(it);
        else {
            it->second.visible = false;
            ++it;
        }
    }
    for (const auto &item : movingModels)
        movingVertices += size_t(item.bounds.count);
    if (dynamicMesh.empty())
        return 0;
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(dynamicMesh.size() * sizeof(Vertex)),
                 dynamicMesh.data(), GL_STREAM_DRAW);
    return dynamicMesh.size();
}
bool overUI() {
    float mx, my;
    SDL_GetMouseState(&mx, &my);
    int w, h;
    SDL_GetWindowSize(window, &w, &h);
    int x = int(mx * float(uiW) / w), y = int(my * float(uiH) / h);
    if (y < env_t::iconsize.h || y > uiH - 36)
        return true;
    for (uint32 i = 0; i < win_get_open_count(); i++) {
        auto f = win_get_index(i);
        auto p = win_get_pos(f);
        auto s = f->get_windowsize();
        if (x >= p.x && y >= p.y && x < p.x + s.w && y < p.y + s.h)
            return true;
    }
    return false;
}
float movementSpeed() {
    const auto p = koord(sint16(camera.eye.x), sint16(camera.eye.z));
    auto ground = map ? map->lookup_kartenboden(p) : nullptr;
    const float altitude = ground ? camera.eye.y - surface(ground, .5f, .5f) : camera.eye.y;
    return std::clamp(.08f + altitude * .7f, .12f, 10.f);
}
void leaveCab() {
    if (cabSource)
        cab.leave(camera, followCamera);
    cabId = cabSource = 0;
}
void stopFollowing() {
    leaveCab();
    if (map)
        map->get_viewport()->set_follow_convoi(convoihandle_t());
    followedId = 0;
}

// Sample the actual way under the seat. At the beginning of a bridge the
// driver's seat can already be climbing while the vehicle centre is level.
float seatSurface(grund_t *g, waytype_t wt, Vec3 p) {
    const auto tile = g->get_pos();
    const auto dir = p.x < tile.x        ? ribi_t::west
                     : p.x >= tile.x + 1 ? ribi_t::east
                     : p.z < tile.y      ? ribi_t::north
                     : p.z >= tile.y + 1 ? ribi_t::south
                                         : ribi_t::none;
    grund_t *next = nullptr;
    if (dir != ribi_t::none && g->get_neighbour(next, wt, dir))
        g = next;
    return surface(g, std::clamp(p.x - g->get_pos().x, 0.f, 1.f),
                   std::clamp(p.z - g->get_pos().y, 0.f, 1.f), true);
}
void updateCab(convoihandle_t c, grund_t *g, Vec3 shown, Vec3 heading, float dt) {
    auto v = c->front();
    const auto d = v->get_desc();
    const auto wt = v->get_waytype();
    const bool entering = !cabSource, changed = cabSource != c.get_id();
    const std::string_view name = d->get_name();
    cabVehicle = name;
    cabSource = c.get_id();
    cabSpeed = speed_to_kmh(c->get_akt_speed());
    cabLoading = c->is_loading() && c->get_akt_speed() == 0;
    const bool air = wt == air_wt, water = wt == water_wt;
    float ahead, lateral, above;
    if (air) {
        cabKind = CabKind::Aircraft;
        auto a = assets.find(d->get_name());
        if (a == assets.end())
            a = assets.find("@aircraft");
        const float length = a == assets.end() ? .85f : a->second.length() * a->second.scale;
        ahead = length * .41f;
        lateral = -.012f;
        above = .105f;
        heading = aircraftTracking.heading;
    } else if (water) {
        cabKind = CabKind::Ship;
        const bool cargo = d->get_freight_type()->get_index() > 1;
        ahead = cargo ? -.37f : .15f;
        lateral = 0;
        above = cargo ? .163f : .21f;
    } else if (wt == road_wt) {
        cabKind = CabKind::Road;
        ahead = .40f * modelLength(d);
        lateral = map->get_settings().is_drive_left() ? .019f : -.019f;
        above = d->get_freight_type()->get_index() == 0 ? .067f : .078f;
    } else {
        cabKind = CabKind::Rail;
        const float length=modelLength(d);
        const float front=pakHasModel(d->get_name()) ?
                          rules("vehicle",name).num("railFront",.5f*length) : .5f*length;
        ahead=(modelReversal(v)>0 ? length-front : front)-.065f*length;
        lateral = -.012f;
        above = .103f;
    }
    const auto &seat=rules("vehicle",name);
    ahead=seat.num("eyeForward",ahead);
    lateral=seat.num("eyeSide",lateral);
    above=seat.num("eyeHeight",above);
    if (water) {
        // Ships still use sprite positions outside the cab. Rail already
        // uses the exact same sub-tile pose as the exterior model.
        shown = nativeVehiclePosition(v, g, &heading, true);
        if (changed)
            cabTracking.reset(shown);
        shown = cabTracking.update(shown, dt, normalize(heading));
    }
    const Vec3 dir = normalize(heading);
    float pitch = 0, roll = 0;
    if (air) {
        pitch = std::atan(aircraftTracking.pitchSlope);
        roll = std::atan(aircraftTracking.bankSlope) * .52f;
    } else if (!water) {
        // Use a short length of road on both sides of the windscreen so a
        // grade change is gradual and tied to travel, even at low speeds.
        const auto front = seatSurface(g, wt, shown + dir * (ahead + .36f));
        const auto rear = seatSurface(g, wt, shown + dir * (ahead - .32f));
        pitch = std::atan((front - rear) / .68f);
    }
    cab.depression = air ? .21f : .105f;
    if (entering)
        cab.enter(camera, dir, pitch, roll);
    else
        cab.update(dir, pitch, roll, dt);
    Vec3 eye = shown + cab.body.horizontalForward() * ahead + cab.body.right() * lateral;
    if (!air && !water) {
        const float deck = wt == road_wt       ? roadSurface
                           : wt == monorail_wt ? .09f
                           : wt == maglev_wt   ? .075f
                                               : railSurface;
        eye.y = seatSurface(g, wt, eye) + deck;
    }
    if (air)
        eye.y += std::sin(cab.body.pitch) * ahead;
    cab.body.eye = eye + Vec3{0, above, 0};
    cab.apply(camera);
}

void updateFollow(float dt) {
    auto selected = map->get_viewport()->get_follow_convoi();
    auto c = selected;
    if (c.is_bound() && c->is_shipped() && c->get_shipping_carrier().is_bound())
        c = c->get_shipping_carrier();
    if (!c.is_bound() || !c->get_vehicle_count() || c->in_depot()) {
        stopFollowing();
        return;
    }
    auto v = c->front();
    auto g = map->lookup(v->get_pos());
    if (!g) {
        stopFollowing();
        return;
    }
    Vec3 heading;
    const uint32 aircraftId = v->get_waytype() == air_wt ? c.get_id() : 0;
    Vec3 raw = nativeVehiclePosition(v, g, &heading);
    const uint32 roadId = v->get_waytype() == road_wt ? c.get_id() : 0;
    const bool changed = followedId != selected.get_id();
    const uint32 railId = railVehicleType(v->get_waytype()) ? c.get_id() : 0;
    const bool sameLead = railId && !changed && railFrame.id == railId &&
                          !railFrame.cars.empty() && railFrame.cars.front().key == v &&
                          railFrame.reversed == c->is_reversed();
    const Vec3 previous = sameLead ? railFrame.cars.front().position : raw;
    railFrame.cars.clear();
    railFrame.id = railId;
    if (railId) {
        railFrame.reversed = c->is_reversed();
        if (coupledFrame(v->get_convoi(),railFrame)) {
            raw=railFrame.cars.front().position;
            heading=railFrame.cars.front().heading;
        } else {
            railFrame.cars.push_back({v, raw, heading});
            for (uint16 i = 1; i < c->get_vehicle_count(); ++i) {
                auto car = c->get_vehikel(i);
                if (auto ground = map->lookup(car->get_pos())) {
                    Vec3 dir;
                    const Vec3 pos = nativeVehiclePosition(car, ground, &dir);
                    railFrame.cars.push_back({car, pos, dir});
                }
            }
        }
    }
    if (cabId && cabId != selected.get_id())
        leaveCab();
    if (changed || trackedRoadId != roadId)
        roadTracking.reset(raw);
    trackedRoadId = roadId;
    if (changed || trackedAircraftId != aircraftId)
        aircraftTracking.reset(raw, heading);
    trackedAircraftId = aircraftId;
    const float clearance = aircraftId ? raw.y - height(v->get_pos().z) - .06f : 0;
    const Vec3 shown = aircraftId ? aircraftTracking.update(raw, dt, heading, clearance)
                       : roadId   ? roadTracking.update(raw, dt, heading)
                                  : raw;
    const Vec3 aim{0, .12f, 0};
    const Vec3 target = shown + aim;
    if (changed) {
        followedId = selected.get_id();
        followCamera.reset(target);
        camera.verticalFov = Camera::fov;
        camera.yaw = std::atan2(heading.z, heading.x);
        camera.pitch = -.5f;
        nextCache = 0;
    } else if (roadId || aircraftId) {
        followCamera.target = target;
        followCamera.velocity = {};
    } else if (railId) {
        followCamera.trackRail(previous + aim, target, dt, sameLead);
    } else {
        followCamera.update(target, dt);
    }
    if (cabId)
        updateCab(c, g, shown, heading, dt);
    else
        followCamera.apply(camera);
}

#include "world_inventory.inc"

// Inspect any descriptor without constructing a dummy building or changing
// the map. An unplaced example has no road or depot connections to follow.
bool galleryBuildingModel(const building_desc_t *d, int layout) {
    if (!d || assets.empty() || layout<0 || layout>=d->get_all_layouts()) return false;
    if (pakHasModel(d->get_name())) return true;
    return assets.count("@layout/"+std::to_string(layout)+"/"+d->get_name());
}
pak::Sprite galleryBuildingImage(const building_desc_t *d, int layout) {
    if (!d || layout<0 || layout>=d->get_all_layouts()) return {};
    return pakBuildingView(d,uint8(layout),0,map->get_active_player_nr(),get_base_tile_raster_width());
}
void galleryBuildingPreview(Mesh &mesh, const building_desc_t *d, int layout, bool forceGenerated) {
    if (!d || layout<0 || layout>=d->get_all_layouts() || !d->get_area()) return;
    const auto *tile = d->get_tile(uint8(layout),0,0);
    if (!tile) return;
    auto choice = buildingModel(tile);
    if (forceGenerated || !choice.base) {
        pakBuilding(mesh,tile,nullptr,{0,0,0},1e9f,0,1);
        return;
    }
    Vec3 scale{1,buildingHeightFactor(d),1};
    float rotation = float(layout%4)*1.5707963f;
    if (choice.whole) {
        auto base = d->get_size(choice.oriented ? uint8(layout) : uint8(0));
        scale = {float(base.x),float(std::min(base.x,base.y)),float(base.y)};
    } else if (d->get_type()==building_desc_t::generic_stop) {
        rotation = layout&1 ? (d->get_extra()==road_wt ? -1.5707963f : 1.5707963f) : 0;
    }
    asset(mesh,choice.key,"",{0,0,0},scale,choice.oriented ? 0.f : rotation,
          0,0,nullptr,map->get_active_player_nr());
}
#include "pak_gallery.inc"
void rotateCamera(float dx, float dy) {
    if (cabSource) {
        cab.look(dx, dy);
        cab.apply(camera);
    } else {
        camera.yaw += dx;
        camera.pitch = std::clamp(camera.pitch + dy, -Camera::pitchLimit, Camera::pitchLimit);
        if (followedId)
            followCamera.apply(camera);
    }
}
void updateCamera() {
    double t = now();
    float dt = float(std::min(.1, t - lastTime));
    lastTime = t;
    if (dt > 0)
        fps = fps * .9f + (.1f / dt);
    if (map->get_viewport()->get_follow_convoi().is_bound())
        updateFollow(dt);
    else {
        leaveCab();
        followedId = 0;
    }
    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
        return;
    if (editing_text() && (looking || dragLook)) {
        looking = dragLook = false;
        SDL_SetWindowRelativeMouseMode(window, false);
    }
    if (editing_text())
        return;
    auto keys = SDL_GetKeyboardState(nullptr);

    rotateCamera((keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * dt * 1.2f,
                 (keys[SDL_SCANCODE_UP] - keys[SDL_SCANCODE_DOWN]) * dt * 1.2f);
    Vec3 forward = camera.horizontalForward(), right = camera.right();
    float speed =
        movementSpeed() * ((keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) ? 3.f : 1.f);
    Vec3 motion;
    if (keys[SDL_SCANCODE_W])
        motion = motion + forward;
    if (keys[SDL_SCANCODE_S])
        motion = motion - forward;
    if (keys[SDL_SCANCODE_D])
        motion = motion + right;
    if (keys[SDL_SCANCODE_A])
        motion = motion - right;
    if (keys[SDL_SCANCODE_E])
        motion.y += 1;
    if (keys[SDL_SCANCODE_Q])
        motion.y -= 1;
    if (dot(motion, motion) > 0)
        stopFollowing();
    if (cabSource)
        return; // The seat follows the exact deck, including inside tunnels.
    if (!followedId)
        camera.eye = camera.eye + motion * (speed * dt);
    camera.eye.x = std::clamp(camera.eye.x, -Camera::mapMargin, map->get_size().x + Camera::mapMargin);
    camera.eye.z = std::clamp(camera.eye.z, -Camera::mapMargin, map->get_size().y + Camera::mapMargin);
    camera.eye.y = std::clamp(camera.eye.y, -64.f, Camera::maxHeight);
    if (grund_t::underground_mode == grund_t::ugm_none) {
        if (auto g = map->lookup_kartenboden(koord(int(camera.eye.x), int(camera.eye.z)))) {
            float eyeFloor = surface(g, .5f, .5f) + .065f;
            auto plan = map->access(g->get_pos().get_2d());
            for (unsigned i = 0; i < plan->get_boden_count(); i++) {
                auto tunnel = plan->get_boden_bei(i);
                const float base = height(tunnel->get_hoehe());
                if (tunnel->ist_tunnel() && camera.eye.y >= base + .1f &&
                    camera.eye.y < base + crossingHeight) {
                    eyeFloor = base + .20f;
                    break;
                }
            }
            if (followedId && camera.eye.y < eyeFloor) {
                // Keep the vehicle centred when an orbit would go underground.
                // Raising only eye.y would leave the camera looking into the sky.
                const float allowedPitch = std::asin(std::clamp(
                    (followCamera.target.y - eyeFloor) / followCamera.distance, -1.f, 1.f));
                camera.pitch = std::min(camera.pitch, allowedPitch);
                followCamera.apply(camera);
            } else {
                camera.eye.y = std::max(camera.eye.y, eyeFloor);
            }
        }
    }
}
float configuredRenderScale() {
    const char *value = std::getenv("SIM3D_RENDER_SCALE");
    if (!value)
        return 1.f;
    char *end;
    const float scale = std::strtof(value, &end);
    return !*end && scale > 0.f && scale <= 1.f ? scale : 1.f;
}
void ensureFrame(int w, int h) {
    // Scale only the 3D passes. Text and native GUI use the full drawable.
    const int rw = std::max(1, int(std::round(w * renderScale)));
    const int rh = std::max(1, int(std::round(h * renderScale)));
    const bool resized = w != screenW || h != screenH;
    if (!resized && rw == renderW && rh == renderH)
        return;
    screenW = w;
    screenH = h;
    renderW = rw;
    renderH = rh;
    auto attachTexture = [](GLuint tex, GLenum point, GLenum format, GLint filter, int tw, int th) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, format, tw, th, 0,
                     point == GL_DEPTH_ATTACHMENT ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                        filter == GL_NEAREST ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_2D, tex, 0);
    };
    glActiveTexture(GL_TEXTURE0);
    if (resized) {
        glBindFramebuffer(GL_FRAMEBUFFER, frameFbo);
        attachTexture(frameTexture, GL_COLOR_ATTACHMENT0, GL_RGBA8, GL_LINEAR, w, h);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("3D framebuffer incomplete");
    }
    if (scaledFbo && (rw != w || rh != h)) {
        glBindFramebuffer(GL_FRAMEBUFFER, scaledFbo);
        glBindRenderbuffer(GL_RENDERBUFFER, scaledColor);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, renderW, renderH);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, scaledColor);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Scaled framebuffer incomplete");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo);
    attachTexture(radianceTexture, GL_COLOR_ATTACHMENT0, GL_RGBA16F, GL_LINEAR_MIPMAP_LINEAR,
                  renderW, renderH);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
    attachTexture(surfaceTexture, GL_COLOR_ATTACHMENT1, GL_RGBA8, GL_NEAREST, renderW, renderH);
    attachTexture(depthTexture, GL_DEPTH_ATTACHMENT, GL_DEPTH_COMPONENT24, GL_NEAREST,
                  renderW, renderH);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("HDR framebuffer incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    auto attachSamples = [&](GLuint rb, GLenum point, GLenum format) {
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaaSamples, format, renderW, renderH);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, rb);
    };
    attachSamples(sceneColor, GL_COLOR_ATTACHMENT0, GL_RGBA16F);
    attachSamples(sceneSurface, GL_COLOR_ATTACHMENT1, GL_RGBA8);
    attachSamples(sceneDepth, GL_DEPTH_ATTACHMENT, GL_DEPTH_COMPONENT24);
    // Some drivers round an unsupported request up to the next sample count.
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &msaaSamples);
    const GLenum targets[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, targets);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("MSAA framebuffer incomplete");
}
void finishLighting(Vec3 r, Vec3 u, Vec3 f) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
    for (int i = 0; i < 2; i++) {
        glReadBuffer(GL_COLOR_ATTACHMENT0 + i);
        glDrawBuffer(GL_COLOR_ATTACHMENT0 + i);
        glBlitFramebuffer(0, 0, renderW, renderH, 0, 0, renderW, renderH,
                          GL_COLOR_BUFFER_BIT | (i == 0 ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
    }
    const bool upscale = renderW != screenW || renderH != screenH;
    glBindFramebuffer(GL_FRAMEBUFFER, upscale ? scaledFbo : frameFbo);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(finishProgram);
    const GLuint textures[] = {radianceTexture, depthTexture, surfaceTexture};
    const char *names[] = {"radiance", "depthBuffer", "surfaces"};
    for (int i = 0; i < 3; i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        if (i == 0)
            glGenerateMipmap(GL_TEXTURE_2D);
        glUniform1i(glGetUniformLocation(finishProgram, names[i]), i);
    }
    const float basis[] = {r.x, r.y, r.z, u.x, u.y, u.z, f.x, f.y, f.z};
    glUniformMatrix3fv(glGetUniformLocation(finishProgram, "eyeBasis"), 1, GL_FALSE, basis);
    float t = std::tan(camera.verticalFov * .5f);
    glUniform2f(glGetUniformLocation(finishProgram, "lens"), t * float(screenW) / screenH, t);
    glUniform2f(glGetUniformLocation(finishProgram, "clip"), camera.nearClip, Camera::farClip);
    glUniform1f(glGetUniformLocation(finishProgram, "exposure"), exposure);
    glUniform1f(glGetUniformLocation(finishProgram, "flip"), 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (upscale) {
        // Resolve MSAA at its original size and upscale only the tone-mapped colour.
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameFbo);
        glBlitFramebuffer(0, 0, renderW, renderH, 0, 0, screenW, screenH,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glViewport(0, 0, screenW, screenH);
    }
}
// Cache small GPU-rendered images, then use the existing clipped GUI blitter.
// This preserves normal window z-order, scroll clipping, labels and selection
// bars. Previews never punch holes through other windows or alter world state.
bool previewVisible(int x, int y, int w, int h) {
    const auto clip = display_get_clip_wh();
    return w > 0 && h > 0 && x < clip.xx && y < clip.yy && x + w > clip.x && y + h > clip.y;
}
uint64_t previewRenders = 0;
bool drawPreview(Mesh &mesh, int x, int y, int w, int h, float yaw, float pitch) {
    if (!active())
        return false;
    if (!previewVisible(x, y, w, h))
        return true;
    if (w > 1024 || h > 768 || mesh.empty())
        return false;
    uint64_t key = 1469598103934665603ull;
    auto hashBytes = [&](const void *ptr, size_t n) {
        const auto bytes = static_cast<const unsigned char *>(ptr);
        for (size_t i = 0; i < n; i++) {
            key ^= bytes[i];
            key *= 1099511628211ull;
        }
    };
    hashBytes(mesh.data(), mesh.size() * sizeof(Vertex));
    hashBytes(&w, sizeof(w));
    hashBytes(&h, sizeof(h));
    hashBytes(&yaw, sizeof(yaw));
    hashBytes(&pitch, sizeof(pitch));
    auto found = previewImages.find(key);
    if (found == previewImages.end()) {
        PreviewImage result;
        const int rw = w * 2, rh = h * 2; // Supersample tiny silhouettes and rail details.
        GLint oldFbo = 0, oldViewport[4];
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
        glGetIntegerv(GL_VIEWPORT, oldViewport);
        glBindFramebuffer(GL_FRAMEBUFFER, previewFbo);
        if (previewWidth != rw || previewHeight != rh) {
            previewWidth = rw;
            previewHeight = rh;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, previewTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   previewTexture, 0);
            glBindRenderbuffer(GL_RENDERBUFFER, previewDepth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, rw, rh);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                      previewDepth);
        }
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, GLuint(oldFbo));
            return false;
        }
        glViewport(0, 0, rw, rh);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClearColor(.10f, .18f, .22f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(previewProgram);
        bindSurfaces(previewProgram);
        const auto vp = previewProjection(mesh, float(w) / h, yaw, pitch);
        glUniformMatrix4fv(glGetUniformLocation(previewProgram, "vp"), 1, GL_FALSE, vp.m);
        Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
        for (const auto &v : mesh) {
            low = {std::min(low.x, v.p.x), std::min(low.y, v.p.y), std::min(low.z, v.p.z)};
            high = {std::max(high.x, v.p.x), std::max(high.y, v.p.y), std::max(high.z, v.p.z)};
        }
        const float radius = std::max(.2f, std::sqrt(dot(high - low, high - low)) * .5f);
        const Vec3 pe = (low + high) * .5f + Vec3{std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                                  std::cos(pitch) * std::cos(yaw)} *
                                                 (radius * 3 + 2);
        glUniform3f(glGetUniformLocation(previewProgram, "eye"), pe.x, pe.y, pe.z);
        glBindBuffer(GL_ARRAY_BUFFER, previewVbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(Vertex)), mesh.data(),
                     GL_STREAM_DRAW);
        bindMesh(previewVbo, previewProgram);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(mesh.size()));
        std::vector<unsigned char> rgba(size_t(rw) * rh * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        result.pixels.resize(size_t(w) * h);
        for (int row = 0; row < h; row++)
            for (int col = 0; col < w; col++) {
                unsigned rgb[3] = {};
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++) {
                        const size_t at = (size_t(rh - 1 - row * 2 - dy) * rw + col * 2 + dx) * 4;
                        for (int c = 0; c < 3; c++)
                            rgb[c] += rgba[at + c];
                    }
                result.pixels[size_t(row) * w + col] = PIXVAL(
                    ((rgb[0] / 4 >> 3) << 11) | ((rgb[1] / 4 >> 2) << 5) | (rgb[2] / 4 >> 3));
            }
        glBindFramebuffer(GL_FRAMEBUFFER, GLuint(oldFbo));
        glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
        ++previewRenders;
        const size_t bytes = result.pixels.size() * sizeof(PIXVAL);
        while (!previewImages.empty() &&
               (previewImages.size() >= 128 || previewBytes + bytes > 8 * 1024 * 1024)) {
            auto oldest = std::min_element(
                previewImages.begin(), previewImages.end(),
                [](const auto &a, const auto &b) { return a.second.touched < b.second.touched; });
            previewBytes -= oldest->second.pixels.size() * sizeof(PIXVAL);
            previewImages.erase(oldest);
        }
        previewBytes += bytes;
        found = previewImages.emplace(key, std::move(result)).first;
    }
    found->second.touched = ++previewTick;
    display_array_wh(x, y, w, h, found->second.pixels.data());
    return true;
}
void showPakNotice(const std::string &message) {
    pakNotice = message;
    pakNoticeUntil = now()+4;
    if (map) map->set_dirty();
}

void reloadPakModels(bool prefer, bool force=false) {
    if (!force && prefer==preferModels) return;
    preferModels = prefer;
    if (!force && (!prefer || hiddenModels)) {
        resetPlacements();
        if (!prefer) hiddenModels.emplace();
        hiddenModels->swapActive();
        if (prefer) hiddenModels.reset();
        else { nativeStructures(); loadCommonCabs(); }
    } else {
        loadAssets();
    }
    std::string text = !preferModels ? "pak画像のみで表示中   F9 で3Dモデルを有効化"
        : assets.empty() && cabCatalog.entries.empty() ? "3Dモデルの登録なし   F8 で追加先を開く"
        : "3Dモデルを優先   読み込んだ定義 " + std::to_string(assets.size()) + " 件";
    if (preferModels && !cabCatalog.entries.empty())
        text += "   運転台 " + std::to_string(cabCatalog.entries.size()) + " 件";
    if (pakModelErrors) text += "   読込エラー " + std::to_string(pakModelErrors) + " 件";
    showPakNotice(text);
}

std::filesystem::path userModelDir() {
    const auto dir = std::filesystem::u8path(env_t::user_dir)/"pak3d";
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    return ec ? std::filesystem::path{} : dir;
}

void openUserModelDir() {
    const auto dir = userModelDir();
    if (!dir.empty() && dir.is_absolute()) {
        const char *digits = "0123456789ABCDEF";
        std::string url = "file://";
        if (dir.has_root_name()) url += '/';
        for (const auto c : dir.generic_u8string()) {
            const auto u = static_cast<unsigned char>(c);
            if ((u>='A' && u<='Z') || (u>='a' && u<='z') || (u>='0' && u<='9') ||
                std::strchr("-._~/:", u)) url += c;
            else {
                url += '%';
                url += digits[u>>4];
                url += digits[u&15];
            }
        }
        if (SDL_OpenURL(url.c_str())) return;
    }
    showPakNotice("モデルフォルダを開けませんでした");
}

bool exportPakModels() {
    const auto dir = userModelDir();
    std::error_code ec;
    for (int i=1; !dir.empty() && i<=9999; ++i) {
        auto file = dir/(i==1 ? "pak-models.tsv" : "pak-models-"+std::to_string(i)+".tsv");
        if (std::filesystem::exists(file,ec)) continue;
        if (ec || !writePakInventory(file)) break;
        showPakNotice("対応一覧を保存   " + file.filename().u8string() + "   F8 で開く");
        fprintf(stderr,"pak3d: exported %s\n",file.u8string().c_str());
        return true;
    }
    showPakNotice("モデル対応一覧を保存できませんでした");
    return false;
}
} // namespace
void configure_window() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
}
bool init(SDL_Window *w) {
    window = w;
    if (pakSprites && !env_t::pak_viewer)
        SDL_SetWindowTitle(w, "Simutrans Pak 3D — 3Dモード");
#ifdef _WIN32
    const double started = now();
    const std::string title = SDL_GetWindowTitle(w);
    SDL_SetWindowTitle(w, (title + "  —  Loading…").c_str());
    SDL_SetWindowProgressState(w, SDL_PROGRESS_STATE_INDETERMINATE);
#endif
    context = SDL_GL_CreateContext(w);
    if (!context) {
        logInitError("3D context", SDL_GetError());
        return false;
    }
#ifdef _WIN32
    if (!loadOpenGL()) {
        logInitError("3D driver", SDL_GetError());
        // shutdown() cannot run until all GL function pointers are valid.
        SDL_GL_DestroyContext(context);
        context = nullptr;
        return false;
    }
#endif
    // SDL's Cocoa swap can wait indefinitely when the display sleeps
    // during a long pak load. The game already paces its frames itself.
#if defined(__APPLE__)
    constexpr bool syncByDefault = false;
#else
    constexpr bool syncByDefault = true;
#endif
    SDL_GL_SetSwapInterval(SDL_GetHintBoolean(SDL_HINT_RENDER_VSYNC, syncByDefault) ? 1 : 0);
    try {
        sceneProgram = program(worldVS.c_str(), worldFS.c_str());
        cabRenderer.init();
        skyProgram = program(uiVS, skyFS.c_str());
        uiProgram = program(uiVS, uiFS);
        overlayProgram = program(overlayVS.c_str(), overlayFS);
        glGenBuffers(1, &overlayVbo);
        previewProgram = program(materialVS, objectFS.c_str());
        GLint maxSamples = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        msaaSamples = std::min(4, maxSamples);
        glGenFramebuffers(1, &sceneFbo);
        glGenRenderbuffers(1, &sceneColor);
        glGenRenderbuffers(1, &sceneDepth);
        glGenFramebuffers(1, &previewFbo);
        glGenTextures(1, &previewTexture);
        glGenRenderbuffers(1, &previewDepth);
        glGenBuffers(1, &previewVbo);
        shadowProgram = program(shadowVS.c_str(), shadowFS.c_str());
        finishProgram = program(uiVS, finishFS.c_str());
        glGenVertexArrays(1, &vao);
        glGenVertexArrays(1, &instances.emptyVao);
        glGenBuffers(1, &vbo);
        glGenTextures(1, &uiTexture);
        glGenTextures(1, &frameTexture);
        glGenFramebuffers(1, &frameFbo);
        renderScale = configuredRenderScale();
        if (renderScale < 1.f) {
            glGenFramebuffers(1, &scaledFbo);
            glGenRenderbuffers(1, &scaledColor);
        }
        glGenRenderbuffers(1, &sceneSurface);
        glGenFramebuffers(1, &resolveFbo);
        glGenTextures(1, &radianceTexture);
        glGenTextures(1, &surfaceTexture);
        glGenTextures(1, &depthTexture);
        glGenFramebuffers(1, &shadowFbo);
        glGenTextures(1, &lampGrid);
        glGenTextures(1, &shadowTexture);
        glGenTextures(1, &shadowFarTexture);
        for (int cascade = 0; cascade < shadowCascades; cascade++) {
            const int size = shadowSize >> cascade;
            glBindTexture(GL_TEXTURE_2D, cascade == 0 ? shadowTexture : shadowFarTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT,
                         GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTexture,
                               0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Shadow framebuffer incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
#ifdef _WIN32
        const double graphicsReady = now();
#endif
        // A standard interactive launch has no pak until pakselector_t
        // finishes. world_view loads its definitions with the first world.
        if (!env_t::pak_dir.empty()) loadAssets();
        lastTime = now();
#ifdef _WIN32
        SDL_SetWindowProgressState(w, SDL_PROGRESS_STATE_NONE);
        SDL_SetWindowTitle(w, title.c_str());
        fprintf(stderr, "pak3d: %s, OpenGL %s, graphics %.2fs, models %.2fs\n",
                reinterpret_cast<const char *>(glGetString(GL_RENDERER)),
                reinterpret_cast<const char *>(glGetString(GL_VERSION)),
                graphicsReady - started, lastTime - graphicsReady);
#endif
        return true;
    } catch (const std::exception &e) {
        logInitError("3D renderer", e.what());
        shutdown();
        return false;
    }
}
void shutdown() {
    hiddenModels.reset();
    cabCatalog.entries.clear();
    cabVehicle.clear();
    previewImages.clear();
    previewBytes = 0;
    previewWidth = previewHeight = 0;
    screenW = screenH = renderW = renderH = 0;
    staticMesh.clear();
    buildingHits.clear();
    dynamicMesh.clear();
    if (context) {
        GLuint textures[] = {uiTexture, frameTexture, shadowTexture, shadowFarTexture,
                             materialTexture};
        glDeleteTextures(5, textures);
        materialTexture = 0;
        glDeleteTextures(1,&pavingTexture);
        pavingTexture=0;
        glDeleteTextures(1,&pakSpriteTexture);
        pakSpriteTexture=0;
        glDeleteTextures(1, &lampGrid);
        glDeleteTextures(1, &previewTexture);
        glDeleteFramebuffers(1, &previewFbo);
        glDeleteRenderbuffers(1, &previewDepth);
        glDeleteBuffers(1, &previewVbo);
        glDeleteProgram(previewProgram);
        glDeleteProgram(skyProgram);
        glDeleteFramebuffers(1, &sceneFbo);
        glDeleteRenderbuffers(1, &sceneColor);
        glDeleteRenderbuffers(1, &sceneDepth);
        glDeleteBuffers(1, &vbo);
        clearScenery();
        instances.clear();
        pakCache = {};
        glDeleteVertexArrays(1, &instances.emptyVao);
        glDeleteVertexArrays(1, &vao);
        glDeleteFramebuffers(1, &shadowFbo);
        glDeleteFramebuffers(1, &frameFbo);
        glDeleteFramebuffers(1, &scaledFbo);
        glDeleteRenderbuffers(1, &scaledColor);
        scaledFbo = scaledColor = 0;
        glDeleteRenderbuffers(1, &sceneSurface);
        glDeleteFramebuffers(1, &resolveFbo);
        glDeleteTextures(1, &radianceTexture);
        glDeleteTextures(1, &surfaceTexture);
        glDeleteTextures(1, &depthTexture);
        glDeleteProgram(finishProgram);
        glDeleteProgram(sceneProgram);
        cabRenderer.release();
        glDeleteProgram(shadowProgram);
        glDeleteBuffers(1, &overlayVbo);
        glDeleteProgram(overlayProgram);
        glDeleteProgram(uiProgram);
        SDL_GL_DestroyContext(context);
    }
    assets.clear();
    passengerDoors.clear();
    rotorMotion.clear();
    context = nullptr;
    window = nullptr;
    map = nullptr;
    ready = false;
}
void configure_pak(const char *models, bool prefer) {
    // Every 3D session can fall back to images from the selected pak.
    pakSprites = true;
    preferModels = prefer;
    if (models && *models) {
        std::error_code error;
        chosenModels = std::filesystem::absolute(std::filesystem::u8path(models), error);
        if (error) chosenModels.clear();
    }
    help = false;
    lightOverride = 0;
}
bool explicitCameraPending = false;
WorldChange::WorldChange() {
    if (worldChanges++ != 0)
        return;
    if (!context) {
        map = nullptr;
        ready = false;
        return;
    }
    stopFollowing();
    inspectingPak = false;
    minimapPan = {};
    passengerDoors.clear();
    rotorMotion.clear();
    map = nullptr;
    ready = false;
    looking = dragLook = false;
    if (window)
        SDL_SetWindowRelativeMouseMode(window, false);
    knownX = knownY = 0;
    explicitCameraPending = false;
    nextCache = 0;
    cacheCenter = {-10000, 0, 0};
    clearScenery();
    if (context && (pakSprites || !pakCache.wayImages.empty())) {
        // Ground and road image indices can be reused by a newly loaded pak.
        instances.clear();
        pakCache = {};
    }
    staticMesh.clear();
    dynamicMesh.clear();
    buildingHits.clear();
    streetLights.clear();
    previewImages.clear();
    previewBytes = 0;
    overlays = {};
    annotations.clear();
    stationLabels = vehicleLabels = filteredStops = 0;
}
WorldChange::~WorldChange() { --worldChanges; }
void world_view(karte_t *w, int lightLevel) {
    if (worldChanges)
        return;
    map = w;
    ready = w && w->get_size().x > 0 && w->get_size().y > 0;
    if (!ready)
        return;
    if (!context) {
        // Keep world time and native framebuffer size available to diagnostics.
        // Do not discover assets or change 2D tracking.
        screenW = uiW = display_get_width();
        screenH = uiH = display_get_height();
        ++counters.frames;
        return;
    }
    if (knownX != w->get_size().x || knownY != w->get_size().y) {
        // A native pak chooser can run after creation of the GL context.
        if (loadedPakDir!=env_t::pak_dir) loadAssets();
        // With -set_pakdir, GL was initialised before the pak descriptors.
        else nativeStructures();
        knownX = w->get_size().x;
        knownY = w->get_size().y;
        if (win_get_magic(galleryMagic)) setPakGallery(false);
        writeWorldInventory();
        auto p = w->get_viewport()->get_world_position();
        if (p.x < 0 || p.y < 0)
            p = koord(knownX / 2, knownY / 2);
        auto g = w->lookup_kartenboden(p);
        if (!explicitCameraPending)
            focus(g ? g->get_pos() : koord3d(knownX / 2, knownY / 2, 0));
        nextCache = 0;
    }
    explicitCameraPending = false;
    if (active()) {
        static int previousSetting = -1;
        int currentSetting = int(env_t::night_shift) * 256 + env_t::daynight_level;
        // A scenario can explicitly select daylight before the first frame.
        if (previousSetting != -1 && previousSetting != currentSetting)
            lightOverride = -1;
        previousSetting = currentSetting;
        darkness = lightOverride < 0 ? std::clamp(float(lightLevel) / 4.f, 0.f, 1.f)
                                     : float(lightOverride);
        exposure = lightOverride < 0 ? std::exp2(-.18f * float(std::max(0, lightLevel - 4))) : 1.f;
        night = darkness >= .5f;
        updateCamera();
    }
}
bool active() { return enabled && ready && context && !worldChanges; }
bool editing_text() {
    // A read-only drop-down may keep focus after a selection. Only its
    // editable entries pass keystrokes to the embedded text field.
    if (auto box = dynamic_cast<gui_combobox_t *>(win_get_focus())) {
        auto item = box->get_selected_item();
        return !item || item->is_editable();
    }
    return win_is_textinput();
}
bool first_person() {
    return cabId && active() && map->get_viewport()->get_follow_convoi().get_id() == cabId;
}
void set_first_person(bool value) {
    if (value && first_person())
        return;
    leaveCab();
    if (value && active()) {
        auto selected = map->get_viewport()->get_follow_convoi();
        if (selected.is_bound())
            cabId = selected.get_id();
    }
}
void set_camera(float x, float y, float z, float yaw, float pitch) {
    if (env_t::classic_2d) return;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(yaw) ||
        !std::isfinite(pitch))
        return;
    stopFollowing();
    explicitCameraPending = true;
    camera.eye = {x, y, z};
    camera.yaw = yaw * .0174532925f;
    camera.pitch = std::clamp(pitch, -90.f, 90.f) * .0174532925f;
    nextCache = 0;
}
static void set3DEnabled(bool value) {
    if (!ready || enabled == value)
        return;
    if (!value)
        setPakGallery(false);
    leaveCab();
    followedId = 0;
    enabled = value;
    looking = dragLook = false;
    SDL_SetWindowRelativeMouseMode(window, false);
    nextCache = 0;
    map->set_dirty();
}
bool visual_option(const std::string &name, bool value) {
    if (env_t::classic_2d) {
        // A saved scenario may set a camera and lighting when it resumes.
        // Accept these presentation hints without modifying native 2D state.
        return name == "enabled" || name == "night" || name == "photo" ||
               name == "help" || name == "grid" || name == "shadows" ||
               name == "first_person" || name == "cab_interior";
    }
    if (name == "enabled")
        set3DEnabled(value);
    else if (name == "night")
        lightOverride = value ? 1 : 0;
    else if (name == "help")
        help = value;
    else if (name == "grid")
        grund_t::show_grid = value;
    else if (pakSprites && name == "review")
        return setPakGallery(value);
    else if (pakSprites && active() && name == "building_gallery")
        return setPakGallery(value,true);
    else if (name == "photo") {
        setPakGallery(false);
        photo = value;
    }
    else if (name == "first_person")
        set_first_person(value);
    else if (name == "cab_interior")
        showInterior = value;
    else if (name == "shadows")
        shadows = value;
    else if (pakSprites && active() && name=="prefer_models") {
        if (preferModels!=value) reloadPakModels(value);
    }
    else if (pakSprites && active() && name=="reload_models" && value)
        reloadPakModels(true,true);
    else if (pakSprites && active() && name=="export_models" && value && mcp_server_t::is_active())
        return exportPakModels();
    else
        return false;
    return true;
}
std::string camera_state() {
    counters.measure = true;
    char out[1024];
    std::snprintf(
        out, sizeof(out),
        "{\"x\":%.4f,\"y\":%.4f,\"z\":%.4f,\"yaw\":%.4f,\"pitch\":%.4f,"
        "\"fps\":%.1f,\"models\":%zu,\"triangles\":%zu,\"width\":%d,"
        "\"height\":%d,\"active\":%s,\"preview_renders\":%llu,\"preview_cache_entries\":%zu,"
        "\"night\":%s,\"photo\":%s,\"msaa\":%d,\"follow_id\":%u,\"follow_distance\":%.4f,"
        "\"station_labels\":%d,\"vehicle_labels\":%d,\"show_names\":%u,\"vehicle_states\":%u,"
        "\"only_own\":%s,\"line_colors\":%s,\"loading_bars\":%s}",
        camera.eye.x, camera.eye.y, camera.eye.z, camera.yaw * 57.29578f, camera.pitch * 57.29578f,
        fps, assets.size(), (staticVertices + dynamicMesh.size() + movingVertices) / 3, uiW, uiH,
        active() ? "true" : "false", static_cast<unsigned long long>(previewRenders),
        previewImages.size(), night ? "true" : "false", photo ? "true" : "false", context ? msaaSamples : 0,
        followedId, followCamera.distance, stationLabels, vehicleLabels, env_t::show_names,
        env_t::show_vehicle_states, env_t::show_only_own_vehicle_states ? "true" : "false",
        env_t::show_line_colors ? "true" : "false",
        env_t::show_convoy_loadinglevel ? "true" : "false");
    std::ostringstream info;
    info << std::string(out, std::strlen(out) - 1) << std::boolalpha
         << ",\"classic_2d\":" << env_t::classic_2d
         << ",\"pak_viewer\":" << env_t::pak_viewer
         << ",\"traffic_viewer\":" << env_t::is_traffic_viewer()
         << ",\"renderer_3d\":" << bool(context)
         << ",\"pak_sprites\":" << pakSprites
         << ",\"prefer_models\":" << (context && preferModels)
         << ",\"model_generation\":" << pakModelGeneration
         << ",\"model_errors\":" << pakModelErrors
         << ",\"model_vehicles\":" << pakCache.namedVehicles.size()
         << ",\"model_buildings\":" << pakCache.namedBuildings.size()
         << ",\"sprite_uploads\":" << pakCache.uploads
         << ",\"sprite_pages\":" << pakCache.atlas.pages.size()
         << ",\"sprite_dropped\":" << pakCache.dropped
         << ",\"sprite_reused\":" << pakCache.reused
         << ",\"sprite_lights\":" << pakCache.lit
         << ",\"sprite_edge\":" << pakCache.edgeLimit
         << ",\"empty_vehicles\":" << pakCache.emptyVehicles
         << ",\"empty_buildings\":" << pakCache.emptyBuildings
         << ",\"sprite_buildings\":" << pakCache.buildings.size()
         << ",\"sprite_vehicles\":" << pakCache.vehicles.size()
         << ",\"sprite_trees\":" << pakCache.trees.size()
         << ",\"sprite_ground\":" << pakCache.ground.size()
         << ",\"sprite_covers\":" << pakCache.covers.size()
         << ",\"first_person\":" << bool(cabSource)
         << ",\"filtered_stops\":" << filteredStops
         << ",\"cab_interior\":" << showInterior
         << ",\"cab_definitions\":" << cabCatalog.entries.size()
         << ",\"cab_external\":" << (cabSource && showInterior && cabRenderer.shellCount &&
                                     cabRenderer.source != pak::CabCatalog::Source::Missing)
         << ",\"cab_specific\":" << (cabSource && showInterior && cabRenderer.shellCount &&
                                     cabRenderer.source == pak::CabCatalog::Source::Vehicle)
         << ",\"cab_heading\":" << cab.body.yaw * 57.29578f
         << ",\"fov\":" << camera.verticalFov * 57.29578f
         << ",\"roll\":" << camera.roll * 57.29578f
         << ",\"route_tiles\":" << overlays.routes << ",\"grid_tiles\":" << overlays.grid
         << ",\"coverage_tiles\":" << overlays.coverage << ",\"arrow_count\":" << overlays.arrows
         << ",\"way_tiles\":" << overlays.ways << ",\"owner_tiles\":" << overlays.owners
         << ",\"marked_tiles\":" << overlays.marks << ",\"offset_labels\":" << overlays.offsets
         << ",\"factory_labels\":" << overlays.factories << ",\"text_labels\":" << overlays.text
         << ",\"search_tiles\":" << overlays.search << ",\"city_tiles\":" << overlays.cities
         << ",\"hidden_trees\":" << hiddenTrees << ",\"hidden_buildings\":" << hiddenBuildings
         << ",\"road_arrows\":" << strasse_t::show_masked_ribi
         << ",\"ribi_pak\":" << bool(skinverwaltung_t::ribi_arrow)
         << ",\"road_arrow_count\":" << overlays.roadArrows
         << ",\"preview_arrow_count\":" << overlays.previewArrows
         << ",\"oneway_only\":" << env_t::show_oneway_ribi_only
         << ",\"grid\":" << grund_t::show_grid
         << ",\"coverage\":" << bool(env_t::station_coverage_show)
         << ",\"hide_trees\":" << env_t::hide_trees
         << ",\"hide_buildings\":" << int(env_t::hide_buildings)
         << ",\"reservations\":" << schiene_t::show_reservations
         << ",\"show_owner\":" << obj_t::show_owner
         << ",\"way_offsets\":" << env_t::show_way_offset_label << ",\"darkness\":" << darkness
         << ",\"exposure\":" << exposure
         << ",\"station_transparency\":" << env_t::use_transparency_station_coverage
         << ",\"hide_transparency\":" << env_t::hide_with_transparency
         << ",\"hide_cursor\":" << env_t::hide_under_cursor
         << ",\"factory_mode\":" << int(env_t::show_factory_storage_bar)
         << ",\"shadows\":" << (context && shadows)
         << ",\"viewport_follow_id\":" << (ready ? map->get_viewport()->get_follow_convoi().get_id() : 0)
         << ",\"pixel_width\":" << screenW << ",\"pixel_height\":" << screenH
         << ",\"render_width\":" << (active() ? renderW : screenW)
         << ",\"render_height\":" << (active() ? renderH : screenH)
         << ",\"shadow_size\":" << (context ? shadowSize : 0)
         << ",\"shadow_cascades\":" << (context ? shadowCascades : 0)
         << ",\"text_input_active\":" << (window && SDL_TextInputActive(window))
         << ",\"editing_text\":" << editing_text()
         << ",\"way_height_clearance\":" << (ready ? int(map->get_settings().get_way_height_clearance()) : 0)
         << ",\"pak_height_factor\":" << int(env_t::pak_height_conversion_factor)
         << ",\"vertical_step\":" << (ready ? verticalStep() : 0)
         << ",\"time_multiplier\":" << (ready ? map->get_time_multiplier() : 0)
         << ",\"ticks\":" << (ready ? map->get_ticks() : 0)
         << ",\"frames\":" << counters.frames << std::setprecision(15)
         << ",\"mesh_cpu_seconds\":" << counters.meshCPU
         << ",\"scenery_cpu_seconds\":" << counters.sceneryCPU
         << ",\"static_instances\":" << instanceCount << ",\"meadow_tiles\":" << meadowTiles
         << ",\"smoke_instances\":" << plumes.size()
         << ",\"moving_instances\":" << movingModels.size()
         << ",\"moving_instance_vertices\":" << movingVertices
         << ",\"streamed_vertices\":" << dynamicMesh.size()
         << ",\"model_buffer_bytes\":" << modelBytes << ",\"instance_draws\":" << instanceCalls
         << ",\"overlay_cpu_seconds\":" << counters.overlayCPU
         << ",\"main_vehicle_vertices\":" << mainPass.moving
         << ",\"shadow_vehicle_vertices\":" << shadowPass.moving
         << ",\"vehicle_visible\":" << mainPass.count
         << ",\"shadow_vertex_count\":" << shadowPass.vertices
         << ",\"main_vertex_count\":" << mainPass.vertices
         << ",\"draw_cpu_seconds\":" << counters.drawCPU
         << ",\"cpu_seconds\":" << cpuSeconds(CpuClock::Process)
         << ",\"wall_seconds\":" << now()
         << ",\"underground\":" << int(grund_t::underground_mode) << "}";
    return info.str();
}
std::string transport_state() {
    std::ostringstream out;
    out << "[";
    bool first = true;
    if (map)
        for (auto c : map->convoys()) {
            if (!c.is_bound() || c->in_depot() || c->is_shipped() || !c->get_vehicle_count())
                continue;
            auto v = c->front();
            auto g = map->lookup(v->get_pos());
            if (!g)
                continue;
            Vec3 heading;
            auto pos = vehiclePosition(v, g, &heading);
            auto q = s3d::project(pos + Vec3{0, .2f, 0}, camera.vp(float(uiW) / uiH));
            auto plane = dynamic_cast<air_vehicle_t *>(v);
            if (!first)
                out << ",";
            first = false;
            out << "{\"id\":" << c.get_id() << ",\"waytype\":" << int(v->get_desc()->get_waytype())
                << ",\"x\":" << pos.x << ",\"y\":" << pos.y << ",\"z\":" << pos.z
                << ",\"reversed\":" << c->is_reversed() << ",\"model_flip\":" << modelReversal(v)
                << ",\"tile_x\":" << v->get_pos().x << ",\"tile_y\":" << v->get_pos().y
                << ",\"direction\":" << int(v->get_direction())
                << ",\"next_direction\":" << int(v->get_90direction())
                << ",\"heading_x\":" << heading.x << ",\"heading_z\":" << heading.z
                << ",\"drive_left\":" << (map->get_settings().is_drive_left() ? "true" : "false")
                << ",\"overtaking\":" << int(c->get_tiles_overtaking())
                << ",\"pitch_slope\":" << (plane && followedId && trackedAircraftId == c.get_id() ? aircraftTracking.pitchSlope : 0)
                << ",\"bank_slope\":" << (plane && followedId && trackedAircraftId == c.get_id() ? aircraftTracking.bankSlope : 0)
                << ",\"airborne\":" << (plane && !plane->is_on_ground() ? "true" : "false")
                << ",\"altitude\":"
                << (plane ? plane->get_render_flying_height() / float(TILE_HEIGHT_STEP) * verticalStep() : 0)
                << ",\"screen_x\":" << int((q.x * .5f + .5f) * uiW)
                << ",\"screen_y\":" << int((.5f - q.y * .5f) * uiH) << "}";
        }
    out << "]";
    return out.str();
}
bool vehicle_preview(const vehicle_desc_t *desc, int x, int y, int w, int h, int bearing) {
    if (!active() || !desc)
        return false;
    if (!previewVisible(x, y, w, h))
        return true;
    Mesh mesh;
    vehicleModel(mesh, desc, {0, 0, 0}, 0);
    return drawPreview(mesh, x, y, w, h, .85f + bearing * .78539816f, .36f);
}
bool vehicle_preview(const char *name, int x, int y, int w, int h, int bearing) {
    if (!active() || !name)
        return false;
    return vehicle_preview(vehicle_builder_t::get_info(name), x, y, w, h, bearing);
}
bool world_preview(const koord3d &where, const obj_t *target, int x, int y, int w, int h, float yaw,
                   float pitch) {
    if (!active() || !map)
        return false;
    if (!previewVisible(x, y, w, h))
        return true;
    Mesh mesh;
    if (auto v = dynamic_cast<const vehicle_t *>(target)) {
        auto convoy = v->get_convoi();
        float z = 0;
        const unsigned count = convoy ? convoy->get_vehicle_count() : 1;
        for (unsigned i = 0; i < count; i++) {
            const auto d = convoy ? convoy->get_vehikel(i)->get_desc() : v->get_desc();
            const float length = modelLength(d);
            if (i == 1) {
                const auto lead = convoy->front()->get_desc();
                if (lead->get_waytype() == road_wt && roadTractorLength(lead->get_name()) > 0) {
                    const RoadCoupling coupling;
                    z += (.5f - coupling.fifthWheel) * modelLength(lead) + (.5f - coupling.kingpin) * length;
                }
            }
            z -= length * .5f;
            vehicleModel(mesh, d, {0, 0, z}, 0, false, convoy ? convoy->get_vehikel(i):v);
            z -= length * .5f;
        }
    } else {
        auto g = map->lookup(where);
        if (!g)
            g = map->lookup_kartenboden(where.get_2d());
        if (!g)
            return false;
        // Show the whole lot on a matching base even if the information
        // window was opened on a non-origin tile.
        auto building = g->find<gebaeude_t>();
        if (building && (!target || target == building) && building->get_tile()) {
            const auto tile = building->get_tile();
            if (tile->get_desc()->get_area() > 1 && buildingModel(tile).whole) {
                const auto size = tile->get_desc()->get_size(tile->get_layout());
                const auto corner = building->get_pos().get_2d() - tile->get_offset();
                const Vec3 centre{corner.x + size.x * .5f, buildingGround(g, tile->get_desc(), true),
                                  corner.y + size.y * .5f};
                buildingMesh(mesh, building, g, false);
                for (auto &vertex : mesh)
                    vertex.p = vertex.p - centre;
                const auto &style=rules("fallback","preview");
                PartFrame frame;
                frame.width=float(size.x);
                frame.depth=float(size.y);
                drawParts(mesh,style.get("partsShape"),style,frame);
                return drawPreview(mesh, x, y, w, h, yaw, pitch);
            }
        }
        Vec3 p[4];
        const bool imageSpan=spriteBridge(g);
        corners(g, p, !imageSpan);
        const Vec3 col=color(rules("fallback","preview").color(g->get_typ()==grund_t::wasser?"water":"land"));
        if (!imageSpan || g->ist_karten_boden())
            quad(mesh, p[0], p[3], p[2], p[1], col,
                 material(g->get_typ() == grund_t::wasser ? Water : Grass));
        if (g->ist_karten_boden() && !g->ist_bruecke() && !g->ist_tunnel()) {
            terrainWalls(mesh, g, true);
        } else if (!imageSpan) {
            for (int edge = 0; edge < 4; edge++) {
                const auto a = p[edge], b = p[(edge + 1) % 4];
                quad(mesh, a, b, b - Vec3{0, .12f, 0}, a - Vec3{0, .12f, 0}, col * .7f);
            }
        }
        for (int i = 0; i < 2; i++)
            if (auto way = g->get_weg_nr(i))
                wayMesh(mesh, g, way);
        if (target) {
            if (auto moving = dynamic_cast<const vehicle_base_t *>(target))
                trafficModel(mesh, moving,
                             {float(where.x) + .5f, surface(g, .5f, .5f, true) + roadSurface,
                              float(where.y) + .5f},
                             0);
            else
                objectMesh(mesh, const_cast<obj_t *>(target), g, false);
        } else {
            for (unsigned i = 0; i < g->get_top(); i++)
                if (auto o = g->obj_bei(i))
                    if (o->get_typ() < 64)
                        objectMesh(mesh, o, g, false);
        }
        // Stable local coordinates make cache entries reusable across tiles.
        const Vec3 origin{float(where.x) + .5f, height(where.z), float(where.y) + .5f};
        for (auto &vertex : mesh)
            vertex.p = vertex.p - origin;
    }
    return drawPreview(mesh, x, y, w, h, yaw, pitch);
}
void present(const unsigned short *pixels, int width, int height, int pitch) {
    if (!context)
        return;
    const double startCPU = counters.threadTime();
    uiW = width;
    uiH = height;
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w < 1 || h < 1)
        return;
    ensureFrame(w, h);
    glBindVertexArray(vao);
    if (active()) {
        // Exterior views can use four times the depth resolution. Keep the
        // original near plane in the cab, close to the controls and glass.
        camera.nearClip = cabSource ? Camera::cabNear : Camera::exteriorNear;
        const float aspect = float(w) / h;
        viewProjection = camera.vp(aspect);
        const double startMesh = counters.threadTime();
        refreshScenery();
        counters.sceneryCPU += counters.threadTime() - startMesh;
        instanceCalls = 0;
        mainPass = {}; shadowPass = {};
        casterClip = ShadowClip(viewProjection, sim3d::height(map->get_minimumheight()) - 1.f);
        size_t worldCount = movingMesh();
        // No pass may see a half-recycled atlas. Retry with a smaller
        // largest sprite only when the active scene itself exceeds the cap.
        while (pakSprites && pakCache.dropped && pakCache.edgeLimit > 32) {
            const Vec3 travel = camera.eye - pakCache.origin;
            recyclePakCache(dot(travel,travel) < 64);
            refreshScenery();
            worldCount = movingMesh();
        }
        counters.meshCPU += counters.threadTime() - startMesh;
        auto ground = map->lookup_kartenboden(koord(int(camera.eye.x), int(camera.eye.z)));
        float level = ground ? surface(ground, .5f, .5f) : 0.f;
        const float extent = std::clamp(2.5f + std::abs(camera.eye.y - level) * 1.4f, 3.f, 38.f);
        auto lightMatrix = [&](float size) {
            Vec3 center = camera.eye + camera.forward() * (size * .32f);
            center.y = level;
            return mul(ortho(-size, size, -size, size, 1, 200),
                       lookAt(center + Vec3{-52, 80, 32}, center, {0, 1, 0}));
        };
        const Mat4 lightVP = lightMatrix(extent),
                   lightFarVP = lightMatrix(std::clamp(extent * 6.f, 24.f, 82.f));
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glUseProgram(shadowProgram);
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D_ARRAY, pakSpriteTexture ? pakSpriteTexture : pavingTexture);
        glUniform1i(glGetUniformLocation(shadowProgram, "spriteMaps"), 6);
        // Rasterizer slope bias also covers tiny facade features spanning PCF taps.
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(.85f, 3.f);
        for (int cascade = 0; shadows && cascade < shadowCascades; cascade++) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                   cascade == 0 ? shadowTexture : shadowFarTexture, 0);
            const int size = shadowSize >> cascade;
            glViewport(0, 0, size, size);
            glClear(GL_DEPTH_BUFFER_BIT);
            glUniformMatrix4fv(glGetUniformLocation(shadowProgram, "vp"), 1, GL_FALSE,
                               cascade == 0 ? lightVP.m : lightFarVP.m);
            drawSceneryAndInstances(cascade == 0 ? lightVP : lightFarVP, shadowProgram);
            if (worldCount) {
                bindMesh(vbo, shadowProgram);
                glDrawArrays(GL_TRIANGLES, 0, GLsizei(worldCount));
            }
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
        glViewport(0, 0, renderW, renderH);
        Vec3 sky = color(night ? 0x182739 : 0xabcbd8);
        glClearColor(sky.x, sky.y, sky.z, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_MULTISAMPLE);
        glDisable(GL_DEPTH_TEST);
        glUseProgram(skyProgram);
        const auto f = camera.forward(), r = camera.viewRight(), u = cross(r, f);
        glUniform3f(glGetUniformLocation(skyProgram, "forward"), f.x, f.y, f.z);
        glUniform3f(glGetUniformLocation(skyProgram, "right"), r.x, r.y, r.z);
        glUniform3f(glGetUniformLocation(skyProgram, "up"), u.x, u.y, u.z);
        glUniform1f(glGetUniformLocation(skyProgram, "aspect"), float(w) / h);
        glUniform1f(glGetUniformLocation(skyProgram, "tanHalfFov"), std::tan(camera.verticalFov * .5f));
        glUniform1f(glGetUniformLocation(skyProgram, "night"), darkness);
        glUniform1f(glGetUniformLocation(skyProgram, "flip"), 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEnable(GL_DEPTH_TEST);
        glUseProgram(sceneProgram);
        bindSurfaces(sceneProgram);
        glUniform1f(glGetUniformLocation(sceneProgram, "time"), float(now()));
        glUniform1i(glGetUniformLocation(sceneProgram, "shadowCascades"), shadows ? shadowCascades : 0);
        bindCamera(sceneProgram, aspect);
        glUniformMatrix4fv(glGetUniformLocation(sceneProgram, "lightVP"), 1, GL_FALSE, lightVP.m);
        glUniformMatrix4fv(glGetUniformLocation(sceneProgram, "lightFarVP"), 1, GL_FALSE,
                           lightFarVP.m);
        glUniform1f(glGetUniformLocation(sceneProgram, "night"), darkness);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, lampGrid);
        glUniform1i(glGetUniformLocation(sceneProgram, "lampGrid"), 4);
        glUniform2i(glGetUniformLocation(sceneProgram, "lampOrigin"), lampX, lampZ);
        if (night) {
            auto nearer = [](Vec3 a, Vec3 b) {
                return dot(a - camera.eye, a - camera.eye) < dot(b - camera.eye, b - camera.eye);
            };
            Beam beams[8];
            const int moving =
                int(std::partial_sort_copy(headlights.begin(), headlights.end(), beams, beams + 8,
                                           [nearer](const Beam &a, const Beam &b) {
                                               return nearer(a.origin, b.origin);
                                           }) -
                    beams);
            Vec3 sources[8], axes[8];
            for (int i = 0; i < moving; i++) {
                sources[i] = beams[i].origin;
                axes[i] = beams[i].direction;
            }
            glUniform1i(glGetUniformLocation(sceneProgram, "beamCount"), moving);
            if (moving) {
                glUniform3fv(glGetUniformLocation(sceneProgram, "beamOrigin"), moving,
                             &sources[0].x);
                glUniform3fv(glGetUniformLocation(sceneProgram, "beamDir"), moving, &axes[0].x);
            }
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, shadowTexture);
        glUniform1i(glGetUniformLocation(sceneProgram, "shadowMap"), 1);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, shadowFarTexture);
        glUniform1i(glGetUniformLocation(sceneProgram, "shadowMapFar"), 2);
        drawSceneryAndInstances(viewProjection, sceneProgram);
        if (worldCount) {
            bindMesh(vbo, sceneProgram);
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(worldCount));
        }
        drawPlumes(viewProjection);
        if (cabSource && showInterior)
            cabRenderer.draw(float(w) / h);
        finishLighting(r, u, f);
        drawAnnotations(aspect);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, frameFbo);
        glViewport(0, 0, w, h);
        glClearColor(.12f, .16f, .2f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_DEPTH_TEST);
    glUseProgram(uiProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, uiTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                 pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUniform1i(glGetUniformLocation(uiProgram, "screen"), 0);
    glUniform1f(glGetUniformLocation(uiProgram, "transparent"), active() ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(uiProgram, "flip"), 1);
    if (!photo || !active())
        glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, frameFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    SDL_GL_SwapWindow(window);
    ++counters.frames;
    counters.drawCPU += counters.threadTime() - startCPU;
}
void rotate_view(float dx, float dy) {
    if (!active())
        return;
    rotateCamera(dx * .004f, -dy * .004f);
}
bool event(const SDL_Event &e) {
    if (!context || !ready)
        return false;
    // Consume the matching release too, even when the gallery has just
    // gained focus or the user has released Option before the mouse.
    if (inspectingPak && e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.button==SDL_BUTTON_LEFT) {
        inspectingPak = false;
        return true;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        inspectingPak = false;
        looking = dragLook = false;
        SDL_SetWindowRelativeMouseMode(window, false);
        return false;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE &&
        (looking || dragLook)) {
        stopFollowing();
        looking = dragLook = false;
        SDL_SetWindowRelativeMouseMode(window, false);
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !editing_text()) {
        if (active()) {
            // A tap can begin and end between rendered frames. Preserve it;
            // held keys continue to be integrated with elapsed time below.
            const auto k = e.key.scancode;
            Vec3 step;
            if (k == SDL_SCANCODE_W)
                step = camera.horizontalForward();
            if (k == SDL_SCANCODE_S)
                step = camera.horizontalForward() * -1;
            if (k == SDL_SCANCODE_A)
                step = camera.right() * -1;
            if (k == SDL_SCANCODE_D)
                step = camera.right();
            if (k == SDL_SCANCODE_Q)
                step.y = -1;
            if (k == SDL_SCANCODE_E)
                step.y = 1;
            const float speed = movementSpeed() * ((e.key.mod & SDL_KMOD_SHIFT) ? 3.f : 1.f);
            if (dot(step, step) > 0)
                stopFollowing();
            camera.eye = camera.eye + step * (speed * .0167f);
            if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT ||
                k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN) {
                rotateCamera(((k == SDL_SCANCODE_RIGHT) - (k == SDL_SCANCODE_LEFT)) * .04f,
                             ((k == SDL_SCANCODE_UP) - (k == SDL_SCANCODE_DOWN)) * .04f);
                return true;
            }
        }

        if (e.key.scancode == SDL_SCANCODE_ESCAPE && win_get_top() &&
            win_get_top() == win_get_magic(galleryMagic))
            return setPakGallery(false);
        if (e.key.scancode == SDL_SCANCODE_ESCAPE && followedId) {
            stopFollowing();
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_F10) {
            set3DEnabled(!enabled);
            return true;
        }
        if (!enabled)
            return false;
        if (e.key.scancode == SDL_SCANCODE_F5 &&
            map->get_viewport()->get_follow_convoi().is_bound()) {
            if (first_person() && (e.key.mod & SDL_KMOD_SHIFT))
                showInterior = !showInterior;
            else
                set_first_person(!first_person());
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_TAB) {
            looking = !looking;
            dragLook = false;
            SDL_SetWindowRelativeMouseMode(window, looking);
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_ESCAPE && (looking || dragLook)) {
            looking = dragLook = false;
            SDL_SetWindowRelativeMouseMode(window, false);
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_F2) {
            lightOverride = night ? 0 : 1;
            return true;
        }
        if (pakSprites && e.key.scancode==SDL_SCANCODE_F7 && (e.key.mod & SDL_KMOD_SHIFT))
            return setPakGallery(!pakBuildingGalleryOpen(),true);
        if (pakSprites && e.key.scancode == SDL_SCANCODE_F7 &&
            !(e.key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_CTRL | SDL_KMOD_GUI)))
            return setPakGallery(!win_get_magic(galleryMagic) || pakBuildingGalleryOpen());
        if (pakSprites && active() && !(e.key.mod & (SDL_KMOD_ALT | SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
            if (e.key.scancode == SDL_SCANCODE_F8) {
                openUserModelDir();
                return true;
            }
            if (e.key.scancode == SDL_SCANCODE_F9) {
                reloadPakModels(!preferModels);
                return true;
            }
        }
        if (e.key.scancode == SDL_SCANCODE_F6) {
            visual_option("photo", !photo);
            looking = dragLook = false;
            SDL_SetWindowRelativeMouseMode(window, false);
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_F3) {
            grund_t::toggle_grid();
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_F4) {
            if (!pakSprites) loadAssets();
            else if (e.key.mod & SDL_KMOD_SHIFT) exportPakModels();
            else reloadPakModels(true,true);
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_F1) {
            help = !help;
            return true;
        }
        if (e.key.scancode == SDL_SCANCODE_HOME) {
            if (!followedId && (e.key.mod & SDL_KMOD_SHIFT)) {
                camera.verticalFov = Camera::fov;
                return true;
            }
            if (cabSource) {
                cab.center();
                cab.apply(camera);
                return true;
            }
            auto p = map->get_viewport()->get_world_position();
            auto g = map->lookup_kartenboden(p);
            if (g)
                focus(g->get_pos());
            return true;
        }
    }
    if (!active() || editing_text())
        return false;
    if (pakSprites && e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button==SDL_BUTTON_LEFT &&
        (SDL_GetModState() & SDL_KMOD_ALT) && (photo || !overUI())) {
        int w=0,h=0;
        SDL_GetWindowSize(window,&w,&h);
        inspectingPak = true;
        if (w>0 && h>0 && !inspect_pak(int(e.button.x*float(uiW)/w),int(e.button.y*float(uiH)/h)))
            showPakNotice("車両か建物を Option＋クリックすると図鑑を開きます");
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT &&
        (photo || !overUI())) {
        dragLook = true;
        SDL_SetWindowRelativeMouseMode(window, true);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT && dragLook) {
        dragLook = false;
        SDL_SetWindowRelativeMouseMode(window, looking);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && (looking || dragLook)) {
        rotate_view(e.motion.xrel, e.motion.yrel);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && (photo || !overUI())) {
        // Use the same physical direction as the 2D map, including macOS
        // natural scrolling. Horizontal swipes must not pan or change zoom.
        const float delta = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
        if (!std::isfinite(delta) || delta == 0) return true;
        if (cabSource) {
            cab.zoom(delta);
            cab.apply(camera);
        } else if (followedId) {
            const float ratio = std::exp2(-std::clamp(delta, -64.f, 64.f) / 7.f);
            followCamera.zoom(followCamera.distance * (1.f - ratio));
            followCamera.apply(camera);
        } else {
            camera.zoom(delta);
        }
        return true;
    }
    // Hidden controls cannot receive construction clicks in photo mode.
    if (photo && (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP))
        return true;
    if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
        auto k = e.key.scancode;
        if (k == SDL_SCANCODE_W || k == SDL_SCANCODE_A || k == SDL_SCANCODE_S ||
            k == SDL_SCANCODE_D || k == SDL_SCANCODE_Q || k == SDL_SCANCODE_E ||
            k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_UP ||
            k == SDL_SCANCODE_DOWN)
            return true;
    }
    if (e.type == SDL_EVENT_TEXT_INPUT && e.text.text && std::strlen(e.text.text) == 1 &&
        std::strchr("wasdqeWASDQE", e.text.text[0]))
        return true;
    return false;
}
static grund_t *pickGround(Ray r, float &closest) {
    grund_t *hit = nullptr;
    int x0, z0, x1, z1;
    region(x0, z0, x1, z1);
    for (int z = z0; z < z1; z++) {
        int begin = x0, end = x1;
        if (!rayTileRow(r, z, begin, end))
            continue;
        for (int x = begin; x < end; x++) {
            auto plan = map->access(koord(x, z));
            if (!plan)
                continue;
            for (unsigned k = 0; k < plan->get_boden_count(); k++) {
                auto g = plan->get_boden_bei(k);
                if (!visibleGround(g))
                    continue;
                Vec3 p[4];
                corners(g, p, g->hat_wege());
                for (int tri = 0; tri < 2; tri++) {
                    float t = rayTriangle(r, p[0], p[tri + 1], p[tri + 2]);
                    if (t > 0 && t < closest) {
                        closest = t;
                        hit = g;
                    }
                }
            }
        }
    }
    return hit;
}
grund_t *minimap_ground(int sx, int sy) {
    // The viewport outline follows the ground. Never run the query tool's
    // vehicle/building search, or redirect the four corners to the crosshair.
    if (!active() || uiW <= 0 || uiH <= 0)
        return nullptr;
    float closest = 1e9f;
    return pickGround(camera.ray(float(sx), float(sy), float(uiW), float(uiH)), closest);
}
struct PickedDescriptor {
    const char *id = nullptr;
    int layout = -1; // A vehicle has no building layout.
};
static grund_t *pickMap(int sx, int sy, int &tx, int &ty, bool gridPoint, PickedDescriptor *descriptor) {
    if (!active() || (photo && !descriptor))
        return nullptr;
    Ray r = camera.ray(float(sx), float(sy), float(uiW), float(uiH));
    if (looking || dragLook)
        r = camera.ray(float(uiW) * .5f, float(uiH) * .5f, float(uiW), float(uiH));
    float closest = 1e9f;
    grund_t *hit = pickGround(r, closest);
    Vec3 point = r.origin + r.dir * closest;
    if (!gridPoint && (descriptor ||
        map->get_tool(map->get_active_player_nr())->get_id() == (TOOL_QUERY | GENERAL_TOOL))) {
        for (const auto &target : buildingHits) {
            auto g = map->lookup(target.position);
            if (!visibleGround(g))
                continue;
            float t = rayBox(r, target.low, target.high);
            if (t > 0 && t < closest) {
                closest = t;
                hit = g;
                if (descriptor) *descriptor = {target.tile->get_desc()->get_name(),target.tile->get_layout()};
                point = r.origin + r.dir * t;
            }
        }
        for (auto c : map->convoys()) {
            if (!c.is_bound() || c->in_depot() || c.get_id() == cabSource)
                continue;
            for (int i = 0; i < c->get_vehicle_count(); i++) {
                auto v = c->get_vehikel(i);
                auto g = map->lookup(v->get_pos());
                if (!visibleGround(g))
                    continue;
                auto pos = vehiclePosition(v, g);
                auto wt = v->get_desc()->get_waytype();
                Vec3 half = wt == air_wt     ? Vec3{.9f, .30f, .9f}
                            : wt == water_wt ? Vec3{.7f, .30f, .7f}
                                             : Vec3{.45f, .22f, .45f};
                float t = rayBox(r, pos + Vec3{0, .20f, 0} - half, pos + Vec3{0, .20f, 0} + half);
                if (t > 0 && t < closest) {
                    closest = t;
                    hit = g;
                    if (descriptor) *descriptor = {v->get_desc()->get_name(),-1};
                    point = r.origin + r.dir * t;
                }
            }
        }
    }
    if (hit) {
        tx = hit->get_pos().x;
        ty = hit->get_pos().y;
        if (gridPoint) {
            tx = int(std::round(point.x));
            ty = int(std::round(point.z));
        }
    }
    return hit;
}
grund_t *pick(int sx, int sy, int &tx, int &ty, bool gridPoint) {
    return pickMap(sx,sy,tx,ty,gridPoint,nullptr);
}
const char *inspect_pak(int sx,int sy) {
    if (!pakSprites || !active() || sx<0 || sx>=uiW || sy<0 || sy>=uiH) return nullptr;
    int x=0,y=0;
    PickedDescriptor target;
    auto g = pickMap(sx,sy,x,y,false,&target);
    if (!target.id && g) {
        // The ground in an open yard or on a sparse lot can be visible
        // through the sides of a model. It still belongs to this building.
        if (auto b = g->find<gebaeude_t>(); b && b->get_tile())
            target = {b->get_tile()->get_desc()->get_name(),b->get_tile()->get_layout()};
    }
    if (!target.id || !setPakGallery(true,target.layout>=0)) return nullptr;
    auto frame = dynamic_cast<PakGalleryFrame *>(win_get_magic(galleryMagic));
    return frame && frame->selectDescriptor(target.id,target.layout) ? target.id : nullptr;
}
bool project(const koord3d &p, int &sx, int &sy) {
    if (!active())
        return false;
    Vec3 q = s3d::project({float(p.x) + .5f, height(p.z), float(p.y) + .5f},
                          camera.vp(float(uiW) / uiH));
    sx = int((q.x * .5f + .5f) * uiW);
    sy = int((.5f - q.y * .5f) * uiH);
    return true;
}
bool project_visible(const koord3d &p, int &sx, int &sy) {
    if (!active())
        return false;
    const auto q = s3d::project({float(p.x) + .5f, height(p.z), float(p.y) + .5f},
                                camera.vp(float(uiW) / uiH));
    if (q.z < -1 || q.z > 1 || std::abs(q.x) > 1 || std::abs(q.y) > 1)
        return false;
    return sim3d::project(p, sx, sy);
}
void pan_from_minimap(const koord &tile, bool dragging) {
    if (!active())
        return;
    auto g = map->lookup_kartenboden(tile);
    if (!g)
        return;
    if (!dragging || !minimapPan.distance || followedId) {
        float distance = followCamera.distance;
        if (!followedId) {
            distance = Camera::farClip;
            if (!pickGround({camera.eye, camera.forward()}, distance))
                distance = 0;
        }
        auto below = map->lookup_kartenboden(koord(int(camera.eye.x), int(camera.eye.z)));
        minimapPan.begin(camera, distance, below ? surface(below, .5f, .5f) : 0.f);
    }
    // Panning leaves tracking at the current bearing, including a side view
    // from the cab. Do not substitute the previous exterior orbit here.
    const auto bearing = camera;
    stopFollowing();
    camera.yaw = bearing.yaw;
    camera.pitch = bearing.pitch;
    camera.verticalFov = bearing.verticalFov;
    // The two ground triangles share their NW-SE diagonal at the tile centre.
    Vec3 p[4];
    corners(g, p, g->hat_wege());
    const auto size = map->get_size();
    camera.eye = minimapPan.eyeAt(camera, (p[0] + p[2]) * .5f, size.x, size.y);
    nextCache = 0;
}
void focus(const koord3d &p) {
    if (!enabled)
        return;
    stopFollowing();
    camera.yaw = -1.5707963f;
    camera.pitch = -.65f;
    camera.verticalFov = Camera::fov;
    camera.eye = {float(p.x) + .5f, height(p.z) + 22, float(p.y) + 30};
    nextCache = 0;
}
bool capture(std::vector<unsigned char> &rgb, int &width, int &heightOut) {
    if (!context || screenW < 1)
        return false;
    width = screenW;
    heightOut = screenH;
    std::vector<unsigned char> raw(size_t(width) * heightOut * 3);
    rgb.resize(raw.size());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, frameFbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, heightOut, GL_RGB, GL_UNSIGNED_BYTE, raw.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    for (int y = 0; y < heightOut; y++)
        std::memcpy(rgb.data() + size_t(y) * width * 3,
                    raw.data() + size_t(heightOut - 1 - y) * width * 3, size_t(width) * 3);
    return true;
}
void world_overlays() {
    stationLabels = vehicleLabels = filteredStops = 0;
    overlays.text = overlays.factories = overlays.offsets = 0;
    if (!active() || photo)
        return;
    const double startCPU = counters.threadTime();
    // Only convoys in this frame's terrain region have a corresponding model.
    // Save the lead vehicles for the native labels pass, keeping them above
    // station names and money messages. No world-wide convoy walk or lookup.
    static std::vector<std::pair<vehicle_t *,grund_t *>> labels;
    labels.clear();
    const Mat4 vp = camera.vp(float(uiW) / uiH);
    auto anchor = [&](Vec3 position, int &x, int &y) {
        if (dot(position - camera.eye, camera.forward()) < .03f)
            return false;
        const auto q = s3d::project(position, vp);
        if (q.z < -1 || q.z > 1 || std::abs(q.x) > 1 || std::abs(q.y) > 1)
            return false;
        x = int((q.x * .5f + .5f) * uiW);
        y = int((.5f - q.y * .5f) * uiH);
        return y > env_t::iconsize.h + LINESPACE && y < uiH - 52;
    };
    // Keep native pixel sizes. Limit only the stop name and status group
    // during tracking, even if a factory or way offset shares the tile.
    {
        int x0, z0, x1, z1;
        region(x0, z0, x1, z1);
        for (int z = z0; z < z1; z++)
            for (int x = x0; x < x1; x++) {
                auto plan = map->access(koord(x, z));
                if (!plan)
                    continue;
                for (unsigned i = 0; i < plan->get_boden_count(); ++i) {
                    auto g = plan->get_boden_bei(i);
                    if (!g || !g->is_visible())
                        continue;
                    for (unsigned k = 0; k < g->get_top(); ++k) {
                        auto obj = g->obj_bei(k);
                        if (!obj || obj->get_typ() < 64 || obj->get_typ() > obj_t::air_vehicle)
                            continue;
                        auto v = dynamic_cast<vehicle_t *>(obj);
                        auto c = v ? v->get_convoi() : nullptr;
                        if (c && c!=reinterpret_cast<convoi_t *>(1) && c->get_vehicle_count() &&
                            c->front()==v && !c->in_depot() && !c->is_shipped() &&
                            c->self.get_id()!=cabSource)
                            labels.emplace_back(v,g);
                    }
                    bool text = env_t::show_names && g->get_flag(grund_t::has_text);
                    auto building =
                        env_t::show_factory_storage_bar ? g->find<gebaeude_t>() : nullptr;
                    auto factory = building ? building->get_fabrik() : nullptr;
                    const bool hasOffset =
                        env_t::show_way_offset_label && g->hat_wege() &&
                        ((g->get_weg_nr(0) && g->get_weg_nr(0)->get_vehicle_offset()) ||
                         (g->get_weg_nr(1) && g->get_weg_nr(1)->get_vehicle_offset()));
                    if (!text && !factory && !hasOffset)
                        continue;
                    int px, py;
                    if (!anchor({float(x) + .5f,
                                 surface(g, .5f, .5f, true) + (text || factory ? .32f : .11f),
                                 float(z) + .5f},
                                px, py))
                        continue;
                    const auto halt = text ? g->get_halt() : halthandle_t();
                    const bool stop = halt.is_bound() && halt->get_basis_pos3d() == g->get_pos();
                    if (stop && followedId &&
                        !followCamera.stopInRange(x + .5f, z + .5f, cabSource != 0)) {
                        ++filteredStops;
                        text = false;
                        if (!factory && !hasOffset)
                            continue;
                    }
                    g->display_labels(sint16(px - get_tile_raster_width() / 2), sint16(py), true,
                                      true, text);
                    if (text && (env_t::show_names & env_t::SHOW_NAME)) {
                        if (stop)
                            ++stationLabels;
                        else
                            ++overlays.text;
                    }
                    if (factory &&
                        (env_t::show_factory_storage_bar == 1
                             ? map->get_zeiger() && map->get_zeiger()->get_pos() == g->get_pos()
                             : building->get_first_tile() == building &&
                                   (env_t::show_factory_storage_bar == 3 ||
                                    factory->is_within_players_network(map->get_active_player()))))
                        ++overlays.factories;
                    if (hasOffset)
                        ++overlays.offsets;
                }
            }
    }
    for (int i = 0; i < MAX_PLAYER_COUNT; i++)
        if (auto player = map->get_player(i);
            player && (env_t::show_money_message == 0 ||
                       (env_t::show_money_message == 1 && player == map->get_active_player())))
            player->display_messages();
    for (auto [v,g] : labels) {
        int x, y;
        if (anchor(vehiclePosition(v, g) + Vec3{0, .30f, 0}, x, y) &&
            v->display_status_at(x, y, true))
            vehicleLabels++;
    }
    counters.overlayCPU += counters.threadTime() - startCPU;
}
void hud() {
    if (!active())
        return;
    int x = 12, y = env_t::iconsize.h + 12;
    int width = std::min(pakSprites ? 510 : 490, display_get_width() - 24);
    const bool notice = pakSprites && now() < pakNoticeUntil;
    const int height = help ? (pakSprites ? 169 : 111) : 28;
    display_fillbox_wh_rgb(x, y, width, height + (notice ? 23 : 0), get_system_color(23, 39, 48), true);
    if (notice)
        display_proportional_clip_rgb(x+12, y+height, pakNotice.c_str(), ALIGN_LEFT,
                                      get_system_color(249,210,140),true);
    display_proportional_clip_rgb(x + 12, y + 6, env_t::pak_viewer ? "3D Viewer  保存なし" :
                                  pakSprites ? "SIMUTRANS  PAK 3D" : "SIMUTRANS / 3D", ALIGN_LEFT,
                                  get_system_color(229, 237, 225), true);
    char status[128];
    std::snprintf(status, sizeof(status), "%s   %.0f fps   F1: help",
                  cabSource    ? "FIRST PERSON"
                  : followedId ? "FOLLOW"
                  : looking    ? "FREE LOOK"
                               : "BUILD VIEW",
                  fps);
    if (pakSprites)
        std::snprintf(status, sizeof(status), "F7 図鑑    F9 %s    F1 操作    %.0f fps",
                      preferModels ? "3D優先" : "画像のみ",fps);
    display_proportional_clip_rgb(x + 190, y + 6, status, ALIGN_LEFT,
                                  get_system_color(136, 193, 176), true);
    if (help && pakSprites) {
        const char *lines[] = {
            cabSource ? "F5 車外へ   Shift+F5 運転台の切替   Home 正面"
            : followedId ? "F5 運転席へ   Esc 追跡を終了"
                         : "W A S D 移動   Q E 下降・上昇   Shift 高速移動",
            "右ドラッグ・矢印 見回す   スクロール ズーム",
            "F2 昼夜   F3 グリッド   F6 撮影モード   F10 2D",
            "F7 乗り物図鑑   Shift+F7 建物図鑑   P 一時停止・再開",
            "Option＋クリック   街の車両・建物を図鑑で開く",
            "F8 モデルフォルダを開く   Shift+F4 対応一覧を保存",
            "F4 モデル再読込   F9 3D優先・画像のみを切替"
        };
        for (int i=0; i<int(std::size(lines)); ++i)
            display_proportional_clip_rgb(x+12,y+28+19*i,lines[i],ALIGN_LEFT,
                                          get_system_color(211,222,222),true);
    } else if (help) {
        display_proportional_clip_rgb(
            x + 12, y + 28,
            cabSource    ? "F5: exterior view  /  Shift+F5: cab on/off"
            : followedId ? "F5: first person  /  WASD, Q/E or Esc: stop following"
                         : "W/S forward/back, A/D strafe: horizontal / Shift faster",
            ALIGN_LEFT, get_system_color(211, 222, 222), true);
        display_proportional_clip_rgb(x + 12, y + 47,
                                      cabSource
                                          ? "Right-drag or Arrows: look  /  Home: face forward"
                                      : followedId ? "Right-drag or Arrows: orbit (keeps following)"
                                                   : "Q/E down/up  /  Right-drag or Arrows: look",
                                      ALIGN_LEFT, get_system_color(211, 222, 222), true);
        display_proportional_clip_rgb(x + 12, y + 66,
                                      cabSource    ? "Scroll: zoom  /  Tab: free look  /  Esc: stop"
                                      : followedId ? "Scroll: follow distance  /  Tab: mouse orbit"
                                                   : "Scroll: zoom  /  Shift+Home: reset zoom",
                                      ALIGN_LEFT, get_system_color(211, 222, 222), true);
        display_proportional_clip_rgb(x + 12, y + 85,
                                      "F2 light / F3 grid / F4 pak / F6 photo / F10 2D",
                                      ALIGN_LEFT,
                                      get_system_color(166, 184, 186), true);
    }
    if (looking) {
        int cx = display_get_width() / 2, cy = display_get_height() / 2;
        display_fillbox_wh_rgb(cx - 5, cy, 11, 1, get_system_color(250, 233, 190), true);
        display_fillbox_wh_rgb(cx, cy - 5, 1, 11, get_system_color(250, 233, 190), true);
    }
}
} // namespace sim3d
