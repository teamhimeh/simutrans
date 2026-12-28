#pragma once
#include "traffic.h"
#include <vector>

namespace s3d {
// Positions are measured in tiles. "front" is the model-space +Z coordinate
// of the front coupler. Reversing changes the model pivot, not the route.
struct RailCoupled {
    RoadPose axis;
    float length, front;
    RoadPose body{};
    Vec3 tangent() const { return normalize(axis.forward+Vec3{0,axis.rise,0}); }
    float nose(bool reverse) const { return reverse ? length-front : front; }
};

inline bool coupleRail(std::vector<RailCoupled> &train, bool reverse) {
    if (train.empty()) return false;
    float advance=0;
    for (size_t i=0;i<train.size();++i) {
        const auto &car=train[i];
        if (car.front<0 || car.length<.1f || dot(car.axis.forward,car.axis.forward)<.9f)
            return false;
        if (i==0) continue;
        // Vehicles still sharing their depot position have no valid chain.
        const auto &prev=train[i-1];
        const Vec3 delta=prev.axis.position-car.axis.position;
        const Vec3 direction=normalize(prev.tangent()+car.tangent());
        const float distance=dot(delta,direction), span=.5f*(prev.length+car.length);
        if (distance<.5f*span || distance>1.5f*span) return false;
        // Simulation steps measure tile chords. Split any longitudinal
        // difference between the two ends of the physical train.
        const auto error=delta-(prev.tangent()*prev.length+car.tangent()*car.length)*.5f;
        advance-=dot(error,direction)*.5f;
    }
    auto &lead=train.front();
    Vec3 hitch=lead.axis.position+lead.tangent()*(.5f*lead.length+std::clamp(advance,-.12f,.12f));
    for (auto &car:train) {
        // Attach at the exact previous coupler and aim at the ideal rear
        // coupler. Keep the body rigid even across a change of gradient.
        const auto back=car.axis.position-car.tangent()*(.5f*car.length);
        const auto facing=normalize(hitch-back);
        const Vec3 level{facing.x,0,facing.z};
        if (dot(facing,car.tangent())<.65f || dot(level,level)<.5f) return false;
        car.body={hitch-facing*car.nose(reverse),normalize(level),facing.y/std::sqrt(dot(level,level))};
        hitch=hitch-facing*car.length;
    }
    return true;
}
} // namespace s3d
