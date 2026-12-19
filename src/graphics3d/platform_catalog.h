#pragma once
#include "platform_geometry.h"
#include <array>
#include <iomanip>
#include <map>
#include <sstream>

namespace s3d {
// A single descriptor can have a different side, bed or roof for each
// layout. Look up on static rebuilds and once when a passenger car stops.
struct PlatformCatalog {
    std::map<std::string, std::array<PlatformStyle, 112>, std::less<>> rows;

    PlatformStyle get(std::string_view name, int layout) const {
        const auto it = rows.find(name);
        if (it == rows.end() || layout < 0 || size_t(layout) >= it->second.size())
            return {};
        return it->second[size_t(layout)];
    }

    bool parse(const std::string &line) {
        if (line.empty() || line[0] == '#') return true;
        std::istringstream in(line);
        std::string name, kind;
        int layout, sides, fit;
        if (!(in >> std::quoted(name) >> layout >> sides >> kind >> fit) ||
            name.empty() || layout < 0 || layout >= 112 || sides < 0 || sides > 3 || fit < 0)
            return false;
        using K = PlatformKind;
        static const std::map<std::string, K> kinds{
            {"Default", K::Default}, {"Bare", K::Bare}, {"Open", K::Open}, {"Slab", K::Slab},
            {"Brown", K::Brown}, {"Light", K::Light}, {"Glass", K::Glass},
            {"Footbridge", K::Footbridge}, {"Yard", K::Yard}, {"Goods", K::Goods},
            {"Bus", K::Bus}, {"Canopy", K::Canopy}};
        const auto it = kinds.find(kind);
        if (it == kinds.end()) return false;
        rows[name][size_t(layout)] = {sides, it->second, fit};
        return true;
    }
};
} // namespace s3d
