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

struct PathBend {
    Vec3 a,b,c,d;
    RoadPose sample(float t) const {
        // Evaluate in local coordinates. Return exact endpoints at seams.
        const float u=1-t;
        const Vec3 first=(c-a)*u+(d-c)*t, last=(d-c)*u+(b-d)*t;
        return { t==1 ? b : a + ((c-a)*(3*u*u*t)+(d-a)*(3*u*t*t)+(b-a)*(t*t*t)),
                 normalize(first*u+last*t) };
    }
};

// A curve confined to the diagonal tile would have to overshoot 45°
// to reach its far endpoint with a 45° tangent. Instead, start at the
// adjacent straight's centre. Both tiles evaluate the same cubic relative
// to their shared edge, including the exact same cross-section there.
struct DiagonalCurve {
    Vec3 seam;
    PathBend path;
    // Half a straight tile followed by one diagonal chord.
    static constexpr float split=.5f/(.5f+.70710678f);
    DiagonalCurve(Vec3 seam,Vec3 in,Vec3 turn) :
        seam(seam), path{in*-.5f,(in+turn)*.5f,in*-.10f,(in+turn)*.20f} {}


    RoadPose sample(float t,bool reverse=false) const {
        auto p=path.sample(t);
        p.position=p.position+seam;
        if (reverse) p.forward=p.forward*-1;
        return p;
    }
};

// The bend is traversable from either end. Two opposite corners sharing
// a tile edge continue on the same diagonal. At either end of a run, blend
// back to the cardinal tangent of the next straight road.
struct RoadBend {
    bool express = false;
    int diagonalEdges = 0;
    // Outgoing transverse edge plus one. Each half of a straight can
    // join a different curve, including opposite turns in a short S.
    int turns[4] = {};
    // A junction keeps a flat central square and has less room to turn.
    // On both sides of the edge, mark which joins use the shorter arc.
    int junctionEdges = 0;
    static constexpr float junctionStart=.35f;

    // Two 45° edges meeting in a hairpin need a common transverse
    // position. Each diagonal contributes this fraction of a tile.
    static constexpr float trim=(1-.70710678f)*.5f;
    float inset[4] = {};
    int stub = 0; // Single disconnected branch on a tile shared with a bend.

    // A circular fillet with short tangents before or after the arc.
    // x and z are distances to the intersection of the two tangents.
    static RoadPose fillet(Vec3 start,Vec3 in,Vec3 out,float x,float z,float t,bool shallow) {
        const float q=std::min(x,z);
        const float radius=shallow ? q*2.41421356f : q;
        const float arc=radius*(shallow ? .7853981634f : 1.570796327f);
        const float s=(arc+x+z-2*q)*t;
        const Vec3 corner=start+in*x;
        if (s<=x-q) return {start+in*s,in};
        if (s>=x-q+arc) return {corner+out*(s-x+2*q-arc),out};
        const Vec3 normal=shallow ? out*1.41421356f-in : out;
        const float angle=(s-x+q)/radius;
        const float u=std::sin(angle),v=std::cos(angle);
        return {start+in*(x-q+radius*u)+normal*(radius*(1-v)),in*v+normal*u};
    }

    static RoadPose junctionTurn(Vec3 seam,Vec3 in,Vec3 out,float distance,bool reverse=false) {
        constexpr float reach=.5f-junctionStart;
        constexpr float chord=.70710678f;
        RoadPose p=distance<=-reach ? RoadPose{seam+in*distance,in} :
            fillet(seam-in*reach,in,(in+out)*chord,reach,chord,(distance+reach)/(reach+chord),true);
        if (reverse) p.forward=p.forward*-1;
        return p;
    }

    static int index(Vec3 v) {
        return v.x > 0 ? 1 : v.x < 0 ? 3 : v.z > 0 ? 2 : 0;
    }
    RoadPose approach(Vec3 center,Vec3 in,float t,bool reverse=false) const {
        const Vec3 axes[]={{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}};
        const auto turn=turns[index(in)];
        if (!turn) return {center+in*(.5f*t),reverse ? in*-1 : in};
        const Vec3 seam=in*.5f;
        auto p=(junctionEdges & (1<<index(in))) ?
            junctionTurn(seam,in,axes[turn-1],.5f*(t-1),reverse) :
            DiagonalCurve(seam,in,axes[turn-1]).sample(DiagonalCurve::split*t,reverse);
        p.position=p.position+center;
        return p;
    }

    RoadPose sample(Vec3 center, Vec3 in, Vec3 out, float t) const {
        auto p=localSample(in,out,t);
        p.position=p.position+center;
        return p;
    }

    // Evaluate tangents, fillets and control points before rounding to
    // world coordinates, so opposite directions use the same curve.
    RoadPose localSample(Vec3 in,Vec3 out,float t) const {
        const Vec3 center{};
        auto edge = [](Vec3 v) { return v.x > 0 ? 2 : v.x < 0 ? 8 : v.z > 0 ? 4 : 1; };
        const Vec3 a = center - in * .5f, b = center + out * .5f;
        // A turn inside a junction must take the same entry and exit
        // sections as through traffic, whichever way the vehicle arrives.
        if (!express && junctionEdges) {
            constexpr float start=.5f-junctionStart;
            const auto approachEdge=[&](Vec3 v,float f,bool back) {
                return approach(center,v,1-2*f,back);
            };
            if (t<=start) return approachEdge(in*-1,t,true);
            if (t>=1-start) return approachEdge(out,1-t,false);
            const Vec3 entry=center-in*junctionStart, exit=center+out*junctionStart;
            return PathBend{entry,exit,entry+in*.23f,exit-out*.23f}.sample((t-start)/(1-2*start));
        }
        if (junctionEdges & edge(in*-1))
            return junctionTurn(a,in,out,.70710678f*t);
        if (junctionEdges & edge(out))
            return junctionTurn(b,out*-1,in*-1,.70710678f*(1-t),true);
        const float split=DiagonalCurve::split;
        if (turns[index(in*-1)])
            return DiagonalCurve(a,in,out).sample(split+(1-split)*t);
        if (turns[index(out)])
            return DiagonalCurve(b,out*-1,in*-1).sample(split+(1-split)*(1-t),true);
        const float u0=inset[index(in*-1)],u1=inset[index(out)];
        if (u0>0 || u1>0) {
            const auto tangent=(in+out)*.70710678f;
            if (diagonalEdges & edge(in*-1))
                return fillet(a,tangent,out,(.5f-u1)*1.41421356f,u1,t,true);
            if (diagonalEdges & edge(out))
                return fillet(a+out*u0,in,tangent,u0,(.5f-u0)*1.41421356f,t,true);
            return fillet(a+out*u0,in,out,.5f-u1,.5f-u0,t,false);
        }
        const Vec3 diag = (b - a) * (1.f / 3.f);
        const auto sides=diagonalEdges & (edge(in*-1) | edge(out));
        const float arm = express ? (sides ? .2357f : .27614f) : .4f;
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
    } else if (direction.x==0 || direction.z==0) {
        float progress=dot(position-tileCenter,forward);
        if (bend.stub) {
            const float sign=(bend.stub & (1<<RoadBend::index(forward))) ? 1.f : -1.f;
            progress=sign*std::clamp(progress*sign,RoadBend::junctionStart,.5f);
            position=tileCenter+forward*progress;
        }
        const Vec3 out=progress<0 ? forward*-1 : forward;
        if (bend.turns[RoadBend::index(out)]) {
            const auto pose=bend.approach(tileCenter,out,std::min(1.f,2*std::abs(progress)),progress<0);
            position={pose.position.x,position.y,pose.position.z};
            forward=pose.forward;
        }
    }

    float lane = roadLaneOffset * (driveLeft ? -1.f : 1.f);
    if (overtaking > 0)
        lane = -lane;
    else if (overtaking < 0)
        lane *= 1.2f; // A vehicle being passed yields slightly toward the kerb.
    return {position + cross(forward, {0, 1, 0}) * lane, forward};
}
// A pedestrian makes a short turn on the inside pavement, or takes
// a full step interval to cross to the opposite side. The game's own
// phase accounts for descriptor-specific sprite offsets and reversals.
inline RoadPose walkPose(Vec3 center,Vec3 in,Vec3 out,float t,float side,bool changeSide,
                         RoadBend bend) {
    const float alignment=dot(in,out);
    auto sample=[&](float u) {
        RoadPose pose;
        if (alignment>.5f) {
            const bool reverse=u<.5f;
            pose=bend.approach(center,reverse ? in*-1 : out,std::abs(2*u-1),reverse);
        } else if (alignment<-.5f) {
            // Reverse at the end without stepping through the cap.
            pose=bend.approach(center,out,1-.8f*u*(1-u));
        } else {
            auto curve=bend;
            if (!bend.junctionEdges) curve.express=true;
            pose=curve.sample(center,in,out,u);
        }
        const float s=(changeSide && alignment>=-.5f) ? 2*u*u*(3-2*u)-1 : 1;
        pose.position=pose.position+cross(pose.forward,{0,1,0})*(side*s);
        return pose;
    };
    auto p=sample(t);
    if (changeSide || alignment<-.5f) {
        const auto a=sample(std::max(t-.005f,0.f)),b=sample(std::min(t+.005f,1.f));
        const auto heading=normalize(b.position-a.position);
        if (dot(heading,heading)>.5f) p.forward=heading;
    }
    return p;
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
