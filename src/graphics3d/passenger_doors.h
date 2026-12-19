#pragma once
#include "platform_geometry.h"
#include <cstdint>

namespace s3d {
// A closed diagonal tile may carry an independent station on either leg.
// A passenger halt may also contain tiles that handle only freight.
inline bool boardingPlatform(PlatformStyle style, int platformLeg, int vehicleLeg, bool passengers) {
    using K = PlatformKind;
    if (!passengers) return false;
    if (platformLeg && vehicleLeg && !(platformLeg & vehicleLeg)) return false;
    return style.hasFloor() && style.kind != K::Yard && style.kind != K::Goods;
}

// The platform catalogue is in map coordinates. The model's X axis
// includes both the pak rotation and any reversal of the consist.
inline unsigned doorSides(int sides, int bits, Vec3 modelX) {
    if (sides != 1 && sides != 2) return 3;
    return dot(PlatformPath(bits, sides).across, modelX) < 0 ? 1 : 2;
}

// Local +X is port when +Z points ahead. A bow-on berth can be
// ambiguous. Always use one gangway, preferring the port side on ties.
struct Quay {
    float port = 0, starboard = 0;
    void consider(Vec3 offset, Vec3 modelX, bool station) {
        const float distance = dot(offset, offset);
        const float lateral = dot(modelX, offset);
        if (distance < .01f || std::abs(lateral) < .2f) return;
        const float weight = std::abs(lateral) / distance + (station ? 2.f : 0.f);
        float &best = lateral > 0 ? port : starboard;
        best = std::max(best, weight);
    }
    unsigned side() const { return port >= starboard ? 2u : 1u; }
};

struct PassengerDoors {
    static constexpr unsigned openTicks = 480, closeTicks = 900;
    uint32_t arrival = 0, closingSince = 0;
    unsigned sides = 0;
    float extent = 0;
    bool closing = false, visible = false;

    bool needsPlatform(uint32_t arrived) const {
        return !knownPlatform || arrival != arrived;
    }

    void setPlatform(uint32_t arrived, unsigned boarding) {
        arrival = arrived;
        sides = boarding;
        knownPlatform = true;
        lastX = {};
    }

    // On a turnback the consist reversal and the new heading usually
    // cancel. Follow the actual car axis if only one switches in this frame.
    void alignVehicle(Vec3 modelX) {
        if (sides == 1 || sides == 2) {
            if (dot(lastX, modelX) < -.7f) sides = 3 - sides;
            lastX = modelX;
        }
    }

    // Absolute simulation ticks keep the animation still while paused,
    // even if the camera changes or a train first comes into view mid-stop.
    float sample(uint32_t now, bool loading) {
        if (loading) {
            closing = false;
            extent = std::min(1.f, float(now-arrival)/openTicks);
        } else if (!closing) {
            closing = true;
            closingSince = now;
        }
        // Reverse from the last visible position on a short stop, including
        // when routing lasted less than a frame and the vehicle has left.
        const float t = closing ? std::max(0.f, extent-float(now-closingSince)/closeTicks) : extent;
        return t*t*(3.f-2.f*t);
    }
private:
    Vec3 lastX{};
    bool knownPlatform = false; // Cache a zero result on short platforms too.
};
} // namespace s3d
