#pragma once
#include <algorithm>
#include <cmath>
namespace s3d {
// Presentation only. Limit the angular change to less than a quarter of
// one four-blade pitch per frame to avoid a backwards strobe at low FPS.
struct RotorMotion {
    double last=-1, turns=0, speed=0;
    bool visible=false;
    float sample(double now,bool running,bool paused) {
        visible=true;
        const double dt=last<0 || paused ? 0 : std::clamp(now-last,0.,.12);
        if (last<0) speed=running?1:0;
        last=now;
        speed=std::clamp(speed+(running?3.:-2.)*dt,0.,1.);
        turns+=std::min(.06,dt*speed*1.65);
        turns-=std::floor(turns);
        return float(turns);
    }
};
} // namespace s3d
