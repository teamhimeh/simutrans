#pragma once
#include "display_rules.h"
#include "pak_sprite.h"

namespace s3d::pak {
// A descriptor can override one property of its transport/lot profile.
// Resolve this when building the cached mesh, never for each draw call.
struct Reconstruction {
    const DisplayRule &profile, &object;
    Reconstruction(std::string_view kind, std::string_view category, std::string_view name)
        : profile(rules("reconstruction",kind)), object(rules(category,name)) {}

    float number(std::string_view key, float fallback, float lo, float hi) const {
        return std::clamp(object.num(key,profile.num(key,fallback)),lo,hi);
    }
    int integer(std::string_view key, int fallback, int lo, int hi) const {
        return std::clamp(object.integer(key,profile.integer(key,fallback)),lo,hi);
    }
    unsigned color(std::string_view key, unsigned fallback) const {
        return object.color(key,profile.color(key,fallback));
    }
    std::string_view get(std::string_view key, std::string_view fallback={}) const {
        return object.get(key,profile.get(key,fallback));
    }
    bool enabled(std::string_view key) const {
        if (!object.get(key).empty()) return object.has(key);
        return profile.get(key).empty() || profile.has(key);
    }
    unsigned views(unsigned all) const {
        const unsigned bits=unsigned(object.integer("spriteViews",profile.integer("spriteViews",all))) & all;
        return bits ? bits : all;
    }
    // Keep UV coordinates in the original sprite's pixel space. Stretching
    // the source before measuring it would change silhouettes and roof cuts.
    void scale(Mesh &mesh) const {
        const float x=number("spriteScaleX",1,.01f,16);
        const float y=number("spriteScaleY",1,.01f,16);
        const float z=number("spriteScaleZ",1,.01f,16);
        if (x==1 && y==1 && z==1) return;
        for (auto &v : mesh) {
            v.p={v.p.x*x,v.p.y*y,v.p.z*z};
            v.n=normalize({v.n.x/x,v.n.y/y,v.n.z/z});
        }
    }
};
} // namespace s3d::pak
