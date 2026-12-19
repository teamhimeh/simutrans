#pragma once
#include "viaduct.h"
#include "display_rules.h"
#include <map>
#include <string>
#include <string_view>

namespace s3d {
struct Structure {
    std::string kind;
    EdgePair sides;
    unsigned tone = 0;
    bool spriteTile = false;
    int piece = 0; // 1 foreground, 2 background, 3 middle, 4 standalone
    std::string family;
    std::map<int,int> layers;
    bool authored = false; // Explicit geometry supplied by infrastructure.tab.
    int paving(int bits, bool diagonal) const {
        if (layers.empty()) return -1;
        if (diagonal) {
            auto d=layers.find(bits+16);
            if (d!=layers.end()) return d->second;
        }
        auto it=layers.find(bits);
        if (it==layers.end()) it=layers.find(0);
        return it==layers.end() ? -1 : it->second;
    }
};

// Keep purpose separate from the simulation waytype. For example a rule
// describing paint on tram rails must never turn regular rails into paint.
inline Structure nativeStructure(std::string_view category,std::string_view name,
                                 bool road=false,bool tram=false) {
    const auto &r=rules(category,name);
    Structure v;
    if ((r.is("requires","tram") && !tram) || (r.is("requires","road") && !road)) return v;
    v.kind=r.get("kind");
    v.spriteTile=r.has("spriteTile");
    v.family=r.get("family");
    v.piece=std::clamp(r.integer("piece"),0,4);
    v.sides={std::clamp(r.integer("front"),0,7),std::clamp(r.integer("back"),0,7),
             r.color("tint",v.sides.tint)};
    v.tone=r.color("tone");
    return v;
}
inline Structure nativeWayForm(std::string_view name,bool road,bool tram) {
    return nativeStructure("way",name,road,tram);
}
inline Structure nativeRoadEdge(std::string_view name) {
    return nativeStructure("wayobject",name);
}
} // namespace s3d
