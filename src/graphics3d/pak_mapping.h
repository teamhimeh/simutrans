#pragma once
#include "instance_pose.h"

namespace s3d::pak {
// A mapping is independent of the mesh. Sharing the same OBJ must not
// share the placement, livery or height of two different descriptors.
struct ModelOptions {
    float scale = 1, rotation = 0, heightScale = 1;
    bool footprint = false, placementSpecified = false, byLayout = false, stacked = false;
    Livery livery;
    bool ownerPaint = false;

    bool sideways() const { return std::abs(std::cos(rotation)) < .00001f; }
    Vec3 fit(Vec3 factors, float vehicleLength, float width, float depth) const {
        // InstancePose scales in object space, before the yaw correction.
        // A bus authored along X needs the longitudinal factor on that axis.
        if (sideways()) {
            std::swap(factors.x, factors.z);
            if (vehicleLength>0) factors.x *= vehicleLength / width;
        } else if (vehicleLength>0) {
            factors.z *= vehicleLength / depth;
        }
        factors.y *= heightScale;
        return factors * scale;
    }
};

// Accept existing two-column packs as well as the documented four columns.
// Missing numbers have defaults. A malformed number must leave this ID
// available to a lower-priority pack or to native image generation.
inline ModelOptions readMapping(std::istream &in, std::string &name, std::filesystem::path &relative) {
    std::string file;
    if (!(in >> std::quoted(name) >> std::quoted(file)) || name.empty() || file.empty() ||
        name.find('\0')!=name.npos || file.find('\0')!=file.npos)
        throw std::runtime_error("Expected descriptor and model path");
    relative = std::filesystem::u8path(file);
    if (relative.has_root_path() ||
        std::find(relative.begin(), relative.end(), std::filesystem::path("..")) != relative.end())
        throw std::runtime_error("Model path must stay inside pak");
    ModelOptions o;
    auto number = [&](float &v) {
        in >> std::ws;
        if (in.eof() || in.peek()=='#') return;
        std::string token;
        if (!(in >> token) || !objNumber(token,v) || !std::isfinite(v))
            throw std::runtime_error("Invalid scale or rotation");
    };
    number(o.scale);
    number(o.rotation);
    if (!(o.scale>0 && o.scale<=100))
        throw std::runtime_error("Invalid scale");
    o.rotation = std::remainder(o.rotation,360.f) * .0174532925f;
    std::string option;
    while (in >> option && option[0]!='#') {
        if (option=="footprint" || option=="tile") {
            o.placementSpecified = true;
            o.footprint = option=="footprint";
        } else if (option=="layouts") o.byLayout = true;
        else if (option=="stacked") o.stacked = true;
        else if (option=="owner") o.ownerPaint = true;
        else if (option=="paint") {
            std::string body, stripe;
            if (!(in >> body >> stripe))
                throw std::runtime_error("Expected two colour pairs");
            o.livery.body.parse(body);
            o.livery.stripe.parse(stripe);
        } else if (option=="height") {
            std::string token;
            if (!(in >> token) || !objNumber(token,o.heightScale) ||
                !(o.heightScale>0 && o.heightScale<=20))
                throw std::runtime_error("Invalid model height factor");
        }
    }
    return o;
}
} // namespace s3d::pak
