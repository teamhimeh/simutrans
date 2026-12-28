#pragma once
#include "math.h"
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace s3d {
enum Surface {
    Plain,
    Grass,
    Asphalt,
    Gravel,
    Concrete,
    Brick,
    Roof,
    Glass,
    Metal,
    Water,
    Foliage,
    Bark,
    Paint,
    Emissive,
    Snow,
    Soil,
    Window,
    DirtRoad,
    GravelRoad,
    Pavers,
    GrassBlade,
    CabinWindow,
    RailLamp, RailHead, RailTail, Blooms, PakPaving, PakDecal, Doorway, RailWarm, CabWindscreen,
    PakSprite
};
// Only the instanced shader needs the slide parameters. Keep the five
// packed attributes and reconstruct the original local UVs from position.
constexpr int slidingSurface = 32;
constexpr int rotorSurface = 64;
static_assert(PakSprite == 31 && PakSprite < slidingSurface);
inline Vec3 material(Surface kind) {
    switch (kind) {
    case Glass:
    case Window:
    case CabinWindow:
    case CabWindscreen:
        return {.12f, .25f, float(kind)};
    case Metal:
        return {.28f, .85f, float(kind)};
    case Water:
        return {.10f, .0f, float(kind)};
    case Paint:
        return {.32f, .12f, float(kind)};
    default:
        return {.85f, .0f, float(kind)};
    }
}
inline Surface surfaceKind(const std::string &name) {
    if (name == "rail-warm") return RailWarm;
    if (name == "cab-windscreen") return CabWindscreen;
    const char *names[] = {"plain",       "grass",       "asphalt",   "gravel",      "concrete",
                           "brick",       "roof",        "glass",     "metal",       "water",
                           "foliage",     "bark",        "paint",     "emissive",    "snow",
                           "soil",        "window",      "dirt-road", "gravel-road", "pavers",
                           "grass-blade", "cabin-window", "rail-lamp", "rail-head", "rail-tail", "blooms"};
    for (int i = 0; i <= Blooms; i++)
        if (name == names[i])
            return Surface(i);
    return Plain;
}
struct Vertex {
    Vec3 p, n, c;
    Vec3 mat{.85f, 0, 0};
    Vec3 tex; // Object-local coordinates keep surface detail fixed to moving models.
};
using Mesh = std::vector<Vertex>;
inline Vec3 color(unsigned rgb) {
    return {float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f,
            float(rgb & 255) / 255.f};
}
inline void triangle(Mesh &m, Vec3 a, Vec3 b, Vec3 c, Vec3 col, Vec3 mat = material(Plain)) {
    Vec3 n = normalize(cross(b - a, c - a));
    m.push_back({a, n, col, mat, a});
    m.push_back({b, n, col, mat, b});
    m.push_back({c, n, col, mat, c});
}
inline void quad(Mesh &m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 col, Vec3 mat = material(Plain)) {
    triangle(m, a, b, c, col, mat);
    triangle(m, a, c, d, col, mat);
}
inline void box(Mesh &m, Vec3 c, Vec3 s, Vec3 col, Vec3 mat = material(Plain)) {
    Vec3 a = c - s * .5f, b = c + s * .5f;
    quad(m, {a.x, b.y, a.z}, {a.x, b.y, b.z}, {b.x, b.y, b.z}, {b.x, b.y, a.z}, col, mat);
    quad(m, {a.x, a.y, b.z}, {a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, a.y, b.z}, col, mat);
    quad(m, {a.x, a.y, a.z}, {a.x, b.y, a.z}, {b.x, b.y, a.z}, {b.x, a.y, a.z}, col, mat);
    quad(m, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}, {a.x, a.y, b.z}, col, mat);
    quad(m, {a.x, a.y, b.z}, {a.x, b.y, b.z}, {a.x, b.y, a.z}, {a.x, a.y, a.z}, col, mat);
    quad(m, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {b.x, b.y, b.z}, {b.x, a.y, b.z}, col, mat);
}
inline void cone(Mesh &m, Vec3 c, float radius, float height, Vec3 col, int sides = 7) {
    for (int i = 0; i < sides; i++) {
        float a = float(i) * 6.2831853f / sides, b = float(i + 1) * 6.2831853f / sides;
        triangle(m, {c.x + std::cos(a) * radius, c.y, c.z + std::sin(a) * radius},
                 {c.x, c.y + height, c.z},
                 {c.x + std::cos(b) * radius, c.y, c.z + std::sin(b) * radius}, col);
    }
}
inline void append(Mesh &out, const Mesh &model, Vec3 pos, Vec3 scale, float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    for (const auto &v : model) {
        Vec3 p{v.p.x * scale.x, v.p.y * scale.y, v.p.z * scale.z};
        Vec3 n{v.n.x / scale.x, v.n.y / scale.y, v.n.z / scale.z};
        Vec3 mat = v.mat, tex = v.tex;
        if (mat.z >= rotorSurface) {
            mat.z=std::floor(mat.z)-rotorSurface;
            tex=v.p;
        } else if (mat.z >= slidingSurface) { // Static previews always show closed doors.
            mat.z -= slidingSurface;
            tex = v.p;
        }
        out.push_back({pos + Vec3{p.x * c + p.z * s, p.y, -p.x * s + p.z * c},
                       normalize({n.x * c + n.z * s, n.y, -n.x * s + n.z * c}), v.c, mat, tex});
    }
}
// Rotate rigid vehicles about their transverse axis on a graded way.
inline void incline(Mesh &mesh, size_t begin, Vec3 origin, Vec3 forward, float rise) {
    float c = 1.f / std::sqrt(1 + rise * rise), s = c * rise;
    auto rotate = [&](Vec3 v) {
        auto d = dot(v, forward);
        Vec3 result = v + forward * (d * (c - 1) - s * v.y);
        result.y = v.y * c + s * d;
        return result;
    };
    for (size_t i = begin; i < mesh.size(); i++) {
        mesh[i].p = origin + rotate(mesh[i].p - origin);
        mesh[i].n = rotate(mesh[i].n);
    }
}
// OBJ/MTL data only. Vertex RGB remains compatible with the original pak3d format.
struct ObjMaterial {
    Vec3 color{.8f, .8f, .8f};
    Vec3 surface = material(Plain);
};
inline std::filesystem::path childAsset(const std::filesystem::path &parent,
                                        const std::string &name) {
    const auto file = std::filesystem::u8path(name);
    if (file.has_root_path())
        throw std::runtime_error("Absolute material path");
    for (const auto &part : file)
        if (part == "..")
            throw std::runtime_error("Material path escapes pak");
    return parent / file;
}
using SurfaceLookup = int (*)(const std::string &);
inline void loadMtl(const std::filesystem::path &path,
                    std::unordered_map<std::string, ObjMaterial> &materials,
                    SurfaceLookup lookup = nullptr) {
    std::ifstream in(path);
    if (!in)
        throw std::runtime_error("Cannot read material library: " + path.u8string());
    std::string line, name;
    while (std::getline(in, line)) {
        if (line.size() > 65536)
            throw std::runtime_error("MTL line too long");
        std::istringstream ss(line);
        std::string op;
        ss >> op;
        if (op == "newmtl") {
            if (!(ss >> name))
                throw std::runtime_error("Missing material name");
            materials[name].surface = material(surfaceKind(name));
        } else if (!name.empty()) {
            auto &m = materials[name];
            if (op == "Kd" && !(ss >> m.color.x >> m.color.y >> m.color.z))
                throw std::runtime_error("Invalid material color");
            if (op == "Pr" && !(ss >> m.surface.x))
                throw std::runtime_error("Invalid roughness");
            if (op == "Pm" && !(ss >> m.surface.y))
                throw std::runtime_error("Invalid metallic factor");
            if (op == "s3d_surface") {
                std::string kind;
                if (!(ss >> kind))
                    throw std::runtime_error("Missing surface kind");
                m.surface.z = float(lookup ? lookup(kind) : int(surfaceKind(kind)));
            }
            if (!std::isfinite(m.surface.x) || !std::isfinite(m.surface.y) ||
                !std::isfinite(m.color.x) || !std::isfinite(m.color.y) || !std::isfinite(m.color.z))
                throw std::runtime_error("Non-finite material");
            m.surface.x = std::clamp(m.surface.x, .04f, 1.f);
            m.surface.y = std::clamp(m.surface.y, 0.f, 1.f);
        }
        if (materials.size() > 4096)
            throw std::runtime_error("MTL material limit");
    }
}
// Vertices and faces account for almost all OBJ lines. Parse their fields
// directly out of the line buffer without a stream or temporary substrings.
inline std::string_view nextObjField(std::string_view &line) {
    auto space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    while (!line.empty() && space(line.front())) line.remove_prefix(1);
    size_t n = 0;
    while (n < line.size() && !space(line[n])) ++n;
    auto field = line.substr(0, n);
    line.remove_prefix(n);
    return field;
}
template <class T>
inline bool objNumber(std::string_view field, T &value) {
    // OBJ permits a leading plus, which from_chars does not accept.
    if (!field.empty() && field.front() == '+') {
        field.remove_prefix(1);
        if (!field.empty() && field.front() == '-') return false;
    }
    if (field.empty()) return false;
    const auto end = field.data() + field.size();
    const auto result = std::from_chars(field.data(), end, value);
    return result.ec == std::errc() && result.ptr == end;
}
#if defined(__APPLE__) && __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ < 260000
// Apple's floating-point from_chars is available starting in macOS 26.
// Copy only the current field so strtof always has a terminating NUL.
inline bool objNumber(std::string_view field, float &value) {
    if (field.empty() || field.find_first_of("xX") != std::string_view::npos) return false;
    const std::string token(field);
    char *end;
    value = std::strtof(token.c_str(), &end);
    return end == token.c_str() + token.size();
}
#endif
inline Mesh loadObj(const std::filesystem::path &path, bool *hasDoors = nullptr,
                    SurfaceLookup lookup = nullptr) {
    // The field parser already accepts CRLF. Avoid per-line text conversion
    // when reading several hundred megabytes of models on Windows.
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read model: " + path.u8string());
    std::vector<Vec3> positions, colors, normals;
    std::vector<bool> colored;
    std::unordered_map<std::string, ObjMaterial> materials;
    ObjMaterial current;
    if (hasDoors) *hasDoors = false;
    float travel = 0, stop = 0, left = 0, right = 0, sill = 0, lintel = 0;
    float interior = 0;
    bool entry = false, rotor=false;
    Vec3 rotorCoords;
    float azimuth=0;
    Mesh mesh;
    auto index = [](std::string_view s, size_t count) {
        int value;
        if (!objNumber(s, value))
            throw std::runtime_error("Malformed OBJ index");
        const int i = value < 0 ? int(count) + value : value - 1;
        if (i < 0 || i >= int(count))
            throw std::runtime_error("Invalid OBJ index");
        return i;
    };
    struct Corner { int p, n; };
    std::vector<Corner> face;
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() > 65536)
            throw std::runtime_error("OBJ line too long");
        std::string_view fields(line);
        const auto op = nextObjField(fields);
        if (op == "g") {
            std::istringstream ss{std::string(fields)};
            std::string group;
            ss >> group;
            travel = 0;
            entry = group == "s3d-entry";
            rotor = group == "s3d-rotor";
            if (rotor) {
                // Axis line in local model space. Store the two transverse
                // coordinates, plus the Y component of the unit axis, in
                // texCoord. The unused fraction of the material index holds
                // the azimuth in turns. Preserve the finish and vertex layout.
                Vec3 center,axis;
                if (!(ss>>center.x>>center.y>>center.z>>axis.x>>axis.y>>axis.z) ||
                    !(dot(center,center)<1e6f && dot(axis,axis)>1e-8f && dot(axis,axis)<1e6f))
                    throw std::runtime_error("Invalid rotor axis");
                axis=normalize(axis);
                constexpr float tau=6.283185307f;
                const float yaw=std::atan2(axis.x,axis.z);
                azimuth=std::round(yaw*(65536.f/tau))*(1.f/65536.f);
                azimuth-=std::floor(azimuth);
                const Vec3 across{std::cos(yaw),0,-std::sin(yaw)};
                rotorCoords={dot(center,across),dot(center,cross(axis,across)),axis.y};
            } else if (group == "s3d-slide") {
                if (!(ss >> travel >> stop) || !(std::abs(travel) > 0 && std::abs(travel) <= 1 &&
                                                  std::abs(stop) <= 2))
                    throw std::runtime_error("Invalid door travel");
                if (hasDoors) *hasDoors = true;
            } else if (entry) {
                if (!(ss >> left >> right >> sill >> lintel) ||
                    !(left >= -2 && right <= 2 && right-left > 1e-6f &&
                      sill >= -2 && lintel <= 2 && lintel-sill > 1e-6f))
                    throw std::runtime_error("Invalid doorway");
                // Leave the optional interior out for an ordinary commuter saloon.
                std::string style;
                ss >> style;
                interior = style == "vestibule" ? 1 : style == "vessel" ? 2 : style == "aircraft" ? 3 : 0;
            }
        }
        if (op == "mtllib") {
            std::istringstream ss{std::string(fields)};
            std::string file;
            ss >> std::quoted(file);
            loadMtl(childAsset(path.parent_path(), file), materials, lookup);
        }
        if (op == "usemtl") {
            const std::string name(nextObjField(fields));
            auto found = materials.find(name);
            current = found != materials.end()
                          ? found->second
                          : ObjMaterial{{.8f, .8f, .8f}, material(surfaceKind(name))};
        }
        if (op == "v" || op == "vn") {
            auto readTriple = [&](Vec3 &v) {
                return objNumber(nextObjField(fields), v.x) && objNumber(nextObjField(fields), v.y) &&
                       objNumber(nextObjField(fields), v.z);
            };
            Vec3 p, c;
            if (!readTriple(p) || !std::isfinite(p.x) || !std::isfinite(p.y) ||
                !std::isfinite(p.z))
                throw std::runtime_error("Invalid OBJ vertex/normal");
            if (op == "vn") {
                if (dot(p, p) < 1e-12f)
                    throw std::runtime_error("Zero OBJ normal");
                normals.push_back(normalize(p));
            } else {
                const bool rgb = readTriple(c);
                if (rgb && (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)))
                    throw std::runtime_error("Invalid vertex color");
                positions.push_back(p);
                colors.push_back(c);
                colored.push_back(rgb);
            }
            if (positions.size() > 1000000 || normals.size() > 1000000)
                throw std::runtime_error("OBJ vertex limit");
        }
        if (op == "f") {
            face.clear();
            for (;;) {
                const auto field = nextObjField(fields);
                if (field.empty()) break;
                auto slash = field.find('/');
                Corner c{index(field.substr(0, slash), positions.size()), -1};
                if (slash != std::string_view::npos) {
                    auto second = field.find('/', slash + 1);
                    if (second != std::string_view::npos && second + 1 < field.size())
                        c.n = index(field.substr(second + 1), normals.size());
                }
                face.push_back(c);
                if (face.size() > 256)
                    throw std::runtime_error("OBJ polygon limit");
            }
            for (size_t j = 1; j + 1 < face.size(); j++) {
                const auto a = face[0], b = face[j], c = face[j + 1];
                const Vec3 flat = normalize(
                    cross(positions[b.p] - positions[a.p], positions[c.p] - positions[a.p]));
                if (dot(flat, flat) < .5f)
                    continue;
                for (auto v : {a, b, c}) {
                    const auto p = positions[v.p];
                    Vec3 mat = current.surface, tex = p;
                    if (rotor) {
                        mat.z+=rotorSurface+azimuth;
                        tex=rotorCoords;
                    } else if (travel != 0) {
                        mat.z += slidingSurface;
                        tex = {travel, stop, 0};
                    } else if (entry) {
                        mat = material(Doorway);
                        const float u = (p.z-left)/(right-left);
                        tex = {p.x > 0 ? 1-u : u, (p.y-sill)/(lintel-sill), interior};
                    }
                    mesh.push_back({p, v.n < 0 ? flat : normals[v.n],
                                    colored[v.p] ? colors[v.p] : current.color, mat, tex});
                }
            }
            if (mesh.size() > 3000000)
                throw std::runtime_error("OBJ triangle limit");
        }
    }
    if (mesh.empty())
        throw std::runtime_error("Empty OBJ model: " + path.u8string());
    return mesh;
}
} // namespace s3d
