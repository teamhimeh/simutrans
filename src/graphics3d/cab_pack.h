#pragma once
#include "cab_instruments.h"
#include <charconv>
#include <cstdio>
#include <map>
#include <optional>

namespace s3d::pak {
inline constexpr const char *cabNames[] = {"road", "rail", "aircraft", "ship"};
inline constexpr const char *cabFinishes[] = {"cab-vinyl", "cab-leather", "cab-seal", "cab-satin",
                                               "cab-wood", "cab-fabric", "cab-lacquer", "cab-dial"};
inline int cabSurface(const std::string &name) {
    for (int i = Vinyl; i <= DialGlass; ++i)
        if (name == cabFinishes[i - Vinyl]) return i;
    return surfaceKind(name);
}

// Panel and moving readings share the same local frame. The windscreen is
// already in eye space. Units are metres, +Y up, looking along -Z.
struct CabPanel {
    std::optional<CabKind> readings;
    Vec3 offset{0, 0, -.88f};
    float tilt = 32, scale = 1;
    struct Gauge {
        enum Type { Needle, Speed, Clock, DoorLamp } type;
        Vec3 center;
        float size, start, end, limit;
        unsigned tint;
    };
    std::vector<Gauge> gauges;

    void place(Mesh &m, size_t begin) const {
        const float a = tilt * instruments::rad, c = std::cos(a), s = std::sin(a);
        auto rotate = [&](Vec3 v) { return Vec3{v.x, v.y*c + v.z*s, v.z*c - v.y*s}; };
        for (size_t i = begin; i < m.size(); ++i) {
            m[i].p = rotate(m[i].p * scale + offset);
            m[i].n = rotate(m[i].n);
        }
    }
    void update(Mesh &m, int kmh, float pitch, float bank, float yaw,
                unsigned seconds, bool loading) const {
        const size_t begin = m.size();
        if (readings) cabInstruments(m, *readings, kmh, pitch, bank, true, yaw);
        for (auto &g : gauges) {
            if (g.type == Gauge::Needle) {
                float t = std::clamp(float(kmh) / g.limit, 0.f, 1.f);
                instruments::pointer(m, g.center, (g.start + (g.end-g.start)*t)*instruments::rad,
                                     g.size, color(g.tint));
            } else if (g.type == Gauge::Speed) {
                instruments::legend(m, g.center, std::to_string(kmh).c_str(), g.size, color(g.tint));
            } else if (g.type == Gauge::Clock) {
                auto hand = [&](unsigned period, float length, float width, unsigned tint) {
                    float angle = cab_detail::tau * float(seconds % period) / float(period);
                    instruments::stroke(m, g.center, g.center + instruments::polar(angle, g.size*length),
                                        width*g.size, color(tint));
                };
                hand(43200,.52f,.075f,g.tint);
                hand(3600,.78f,.056f,g.tint);
                hand(60,.85f,.028f,0xb22018);
            } else if (!loading) {
                cabRod(m, g.center, g.center+Vec3{0,0,.001f},g.size,
                       color(g.tint),instruments::phosphor,24);
            }
        }
        place(m, begin);
    }
};

struct CabDefinition {
    std::filesystem::path shell, panel;
    CabPanel layout;
    bool disabled = false;

    static CabDefinition parse(std::istream &in, const std::filesystem::path &dir) {
        CabDefinition def;
        auto file = [&]() {
            std::string s;
            if (!(in >> std::quoted(s)) || s.empty() || s.find('\0') != s.npos)
                throw std::runtime_error("Missing cab OBJ");
            return childAsset(dir, s);
        };
        auto number = [&](float lo, float hi) {
            std::string s;
            float v;
            if (!(in >> s) || !objNumber(s,v) || !(v >= lo && v <= hi))
                throw std::runtime_error("Invalid instrument parameter");
            return v;
        };
        auto position = [&]() { return Vec3{number(-10,10), number(-10,10), number(-10,10)}; };
        def.shell = file();
        auto &p = def.layout;
        std::string key;
        while (in >> key && key.front() != '#') {
            if (key == "panel") {
                def.panel = file();
            } else if (key == "readings") {
                std::string style;
                in >> style;
                auto kind = std::find(std::begin(cabNames), std::end(cabNames), style);
                if (kind == std::end(cabNames)) throw std::runtime_error("Unknown cab readings");
                p.readings = CabKind(kind - std::begin(cabNames));
            } else if (key == "pose") {
                p.offset = position();
                p.tilt = number(-180,180);
                p.scale = number(.001f,100);
            } else if (key == "needle" || key == "speed" || key == "clock" || key == "doorlamp") {
                using G = CabPanel::Gauge;
                const auto type = key=="needle" ? G::Needle : key=="speed" ? G::Speed :
                                  key=="clock" ? G::Clock : G::DoorLamp;
                const unsigned tint = type == G::Needle ? 0xffdd54 : type == G::Speed ? 0xe5faff :
                                      type == G::Clock ? 0x17181a : 0xffac24;
                G gauge{type, position(), number(.0001f,2), 0, 0, 0, tint};
                if (type == G::Needle) {
                    gauge.start = number(-720,720);
                    gauge.end = number(-720,720);
                    gauge.limit = number(1,10000);
                }
                if (p.gauges.size() >= 16) throw std::runtime_error("Too many cab gauges");
                p.gauges.push_back(gauge);
            } else if (key == "tint") {
                std::string hex;
                unsigned value;
                if (p.gauges.empty() || !(in >> hex) || hex.size()!=6 ||
                    std::from_chars(hex.data(),hex.data()+6,value,16).ptr!=hex.data()+6)
                    throw std::runtime_error("Expected a gauge followed by tint RRGGBB");
                p.gauges.back().tint = value;
            } else {
                throw std::runtime_error("Unknown cab option: " + key);
            }
        }
        return def;
    }
    Mesh load() const {
        Mesh mesh = loadObj(shell, nullptr, cabSurface);
        if (!panel.empty()) {
            const size_t start = mesh.size();
            auto dash = loadObj(panel, nullptr, cabSurface);
            mesh.insert(mesh.end(), dash.begin(), dash.end());
            layout.place(mesh, start);
        }
        return mesh;
    }
};

// Keep only the tab rows in memory. Parse the actual OBJ/MTL on entering a
// cab. A broken add-on must not mask an earlier working row or a shared cab.
struct CabCatalog {
    std::map<std::string, std::vector<CabDefinition>, std::less<>> entries;

    unsigned read(const std::filesystem::path &path) {
        std::ifstream in(path);
        if (!in) {
            std::fprintf(stderr, "pak3d: cannot open %s\n", path.u8string().c_str());
            return 1;
        }
        unsigned errors = 0, row = 0;
        std::map<std::string,CabDefinition> presets;
        std::string line;
        while (std::getline(in,line)) {
            if (++row == 1 && line.compare(0,3,"\xef\xbb\xbf") == 0) line.erase(0,3);
            std::istringstream fields(line);
            fields >> std::ws;
            if (fields.eof() || fields.peek() == '#') continue;
            std::string name;
            try {
                if (line.size() > 65536 || !(fields >> std::quoted(name)) || name.empty() ||
                    name.find('\0') != name.npos) throw std::runtime_error("Invalid cab ID");
                // Presets are local to this file. A pack can replace one
                // vehicle without accidentally rebinding a different pack.
                fields >> std::ws;
                if (name == "@define") {
                    std::string key;
                    if (!(fields >> key)) throw std::runtime_error("Missing cab preset name");
                    presets[key] = CabDefinition::parse(fields, path.parent_path());
                } else if (fields.peek() == '=') {
                    fields.get();
                    std::string key, extra;
                    if (!(fields >> key) || !presets.count(key) || (fields >> extra && extra[0]!='#'))
                        throw std::runtime_error("Invalid cab preset reference");
                    entries[name].push_back(presets.at(key));
                } else {
                    auto def = CabDefinition::parse(fields, path.parent_path());
                    entries[name].push_back(std::move(def));
                }
            } catch (const std::exception &e) {
                ++errors;
                std::fprintf(stderr,"pak3d: %s:%u: %s\n",path.u8string().c_str(),row,e.what());
            }
        }
        return errors;
    }

    // A missing common pack leaves the outside view unobstructed.
    enum class Source { Missing, Common, Vehicle };
    Source resolve(std::string_view id, CabKind kind, Mesh &mesh, CabPanel &layout, unsigned &errors) {
        auto load = [&](std::string_view key) {
            auto it = entries.find(key);
            if (it == entries.end()) return false;
            auto &defs = it->second;
            for (auto d = defs.rbegin(); d != defs.rend(); ++d) {
                if (d->disabled) continue;
                try {
                    mesh = d->load();
                    layout = d->layout;
                    return true;
                } catch (const std::exception &e) {
                    d->disabled = true;
                    ++errors;
                    std::fprintf(stderr,"pak3d: cab %s (%s): %s\n", it->first.c_str(),
                                 d->shell.u8string().c_str(), e.what());
                }
            }
            return false;
        };
        if (load(id)) return Source::Vehicle;
        if (load(std::string("@") + cabNames[int(kind)])) return Source::Common;
        mesh.clear();
        layout = {};
        return Source::Missing;
    }
};
} // namespace s3d::pak
