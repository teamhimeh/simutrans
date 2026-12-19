#pragma once
#include "math.h"
#include "display_rules.h"
#include <string_view>

namespace s3d {
inline constexpr float roadWidth = .40f;
inline constexpr float roadLaneOffset = roadWidth * .25f;

struct RoadPose {
    Vec3 position, forward;
    float rise = 0;
    // Apply the same pitch about the axle plane as InstancePose::tilt.
    Vec3 point(float along, float height) const {
        const float c = 1.f / std::sqrt(1.f + rise*rise);
        return position + forward*((along-height*rise)*c) + Vec3{0,(height+along*rise)*c,0};
    }
};

// The bend is traversable from either end. Two opposite corners sharing
// a tile edge continue on the same diagonal. At either end of a run, blend
// back to the cardinal tangent of the next straight road.
struct RoadBend {
    bool express = false;
    int diagonalEdges = 0;

    RoadPose sample(Vec3 center, Vec3 in, Vec3 out, float t) const {
        auto edge = [](Vec3 v) { return v.x > 0 ? 2 : v.x < 0 ? 8 : v.z > 0 ? 4 : 1; };
        const Vec3 a = center - in * .5f, b = center + out * .5f;
        const Vec3 diag = (b - a) * (1.f / 3.f);
        const float arm = express ? (diagonalEdges ? .2357f : .27614f) : .4f;
        const Vec3 c1 = a + (diagonalEdges & edge(in * -1.f) ? diag : in * arm);
        const Vec3 c2 = b - (diagonalEdges & edge(out) ? diag : out * arm);
        const float u = 1 - t;
        return {a * (u * u * u) + c1 * (3 * u * u * t) + c2 * (3 * u * t * t) + b * (t * t * t),
                normalize((c1-a) * (u*u) + (c2-c1) * (2*u*t) + (b-c2) * (t*t))};
    }
};

// Use native sub-tile progress. Projecting into the 64-pixel sprite raster
// first rounds 256 straight-line steps down to 16 visible positions.
// A turn crosses half a tile on each axis over the pak's diagonal step count.
inline Vec3 roadProgress(Vec3 entry, Vec3 direction, unsigned steps, unsigned straightSteps,
                         unsigned diagonalSteps) {
    const bool corner = direction.x != 0 && direction.z != 0;
    const float count = corner ? 2.f * float(diagonalSteps) : float(straightSteps);
    return count > 0 ? entry + direction * (float(steps) / count) : entry;
}

// Simulation supplies tile progress and its entry/exit directions. Sprite
// anchors and the pak's pixel offsets are not physical lane positions.
inline RoadPose roadPose(Vec3 position, Vec3 tileCenter, Vec3 direction, Vec3 exitDirection,
                         bool driveLeft, int overtaking, RoadBend bend = {}) {
    direction.y = exitDirection.y = 0;
    Vec3 forward = normalize(direction);
    if (dot(forward, forward) < .5f)
        forward = normalize(exitDirection);
    if (dot(forward, forward) < .5f)
        return {position, {0, 0, 1}};

    // On a turning tile the engine travels along the diagonal chord between
    // two edge midpoints. Round it through the junction, keeping the entry
    // and exit positions and headings continuous with the adjacent straights.
    const Vec3 incoming = direction - exitDirection;
    if (std::abs(dot(incoming, incoming) - 1.f) < .001f &&
        std::abs(dot(exitDirection, exitDirection) - 1.f) < .001f &&
        std::abs(dot(incoming, exitDirection)) < .001f) {
        const Vec3 entry = tileCenter - incoming * .5f;
        const Vec3 exit = tileCenter + exitDirection * .5f;
        const Vec3 chord = exit - entry;
        const float t = std::clamp(dot(position - entry, chord) / dot(chord, chord), 0.f, 1.f);
        const float elevation = position.y;
        const auto pose = bend.sample(tileCenter, incoming, exitDirection, t);
        position = pose.position;
        position.y = elevation;
        forward = pose.forward;
    }

    float lane = roadLaneOffset * (driveLeft ? -1.f : 1.f);
    if (overtaking > 0)
        lane = -lane;
    else if (overtaking < 0)
        lane *= 1.2f; // A vehicle being passed yields slightly toward the kerb.
    return {position + cross(forward, {0, 1, 0}) * lane, forward};
}
// The engine spaces road units by the preceding vehicle's tile length.
// Models use centre origins, so a short trailer needs its own centre offset.
inline RoadPose articulatedRear(RoadPose front, Vec3 trailerDirection, float frontLength,
                                float rearLength) {
    if (dot(front.forward, trailerDirection) < 0)
        trailerDirection = front.forward; // The cab has just reversed at a terminus.
    const Vec3 hinge = front.position - front.forward * (.49f * frontLength);
    return {hinge - trailerDirection * (.45f * rearLength), trailerDirection};
}

// A tractor can extend beyond the anchor used for spacing its trailer.
inline float roadTractorLength(std::string_view name) {
    return std::clamp(rules("vehicle",name).num("tractorLength"),0.f,4.f);
}
inline bool roadTrainTrailer(std::string_view name) {
    return rules("vehicle",name).has("trailer");
}

// The simulation locates successive anchors one preceding unit length
// apart, not at mesh centres. Resolve rigid trailers from their hitch
// towards their native rear axle path, preserving the chain in bends.
struct RoadCoupling {
    const DisplayRule &style=rules("profile","roadTrain");
    const float kingpin=std::clamp(style.num("kingpin",.5f),0.f,1.f);
    const float fifthWheel=std::clamp(style.num("fifthWheel",.5f),0.f,1.f);
    const float tableHeight=std::clamp(style.num("tableHeight"),0.f,1.f);
    const float drawbarHeight=std::clamp(style.num("drawbarHeight"),0.f,1.f);
    const float axleInset=std::clamp(style.num("axleInset"),0.f,1.f);
    const float rearAxle=std::clamp(style.num("rearAxle",.5f),.01f,1.f);
};

struct RoadTrain : RoadCoupling {
    Vec3 hitch, heading;
    bool first = true;
    RoadTrain(RoadPose cab, float length) : hitch(cab.point(-fifthWheel * length, tableHeight)),
                                            heading(cab.forward) {}

    template <typename RoadHeight>
    RoadPose attach(Vec3 axle, float span, bool longDrawbar, RoadHeight heightAt) {
        Vec3 direction = hitch - axle;
        direction.y = 0;
        // At a terminus the driving direction can change before the
        // trailers turn. Keep the joint behind its parent during that step.
        if (dot(direction, direction) > 1e-8f && dot(direction, heading) > 0) {
            auto next = normalize(direction);
            // Keep the inner corners of successive boxes clear. The short
            // coupler on the original bulk/tank trailers allows less swing.
            const float limit = std::clamp(style.num(longDrawbar ? "longDrawbarCos" : "drawbarCos"),0.f,1.f);
            if (!first && dot(next, heading) < limit) {
                const Vec3 side{heading.z, 0, -heading.x};
                next = heading*limit + side*std::copysign(std::sqrt(1-limit*limit),dot(next,side));
            }
            heading = next;
        }
        // The first box projects forward over the fifth wheel. Later
        // drawbars meet end to end, without accumulating this offset.
        const float pin = (first ? kingpin : .5f) * span;
        const float height = first ? tableHeight : drawbarHeight;
        // Sample under the rear bogie, not the tile occupied by the
        // simulation anchor. Preserve the pin exactly across grade changes.
        const float run = pin + rearAxle*span;
        const float delta = hitch.y - height - heightAt(hitch - heading*run);
        const float rise = std::abs(delta)<1e-5f ? 0 : std::clamp(delta/run, -.5f, .5f);
        RoadPose pose{{},heading,rise};
        pose.position = hitch - pose.point(pin,height);
        hitch = pose.point(-.5f*span,drawbarHeight);
        first = false;
        return pose;
    }
};
} // namespace s3d
