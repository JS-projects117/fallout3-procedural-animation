#pragma once
#include "fpa/core.hpp"
#include <cmath>

namespace fpa::movement {
// Horizontal velocity integration, independent of native pointers and units.
// Vector interpolation bounds resultant speed for diagonals and reversals.
inline Vec3 limitVelocityChange(Vec3 current,Vec3 target,double dt,double acceleration,double braking) {
    if(!finite(current)||!finite(target)||!std::isfinite(dt)||dt<0||dt>.1
        ||!std::isfinite(acceleration)||acceleration<=0||!std::isfinite(braking)||braking<=0)return {};
    if(dt==0)return current;
    Vec3 delta=target-current;
    bool slowing=length(target)<length(current)||dot(target,current)<0;
    double maximum=(slowing?braking:acceleration)*dt, distance=length(delta);
    return distance<=maximum?target:current+delta*(maximum/distance);
}
}
