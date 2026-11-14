#pragma once
#include "fpa/core.hpp"
#include <cmath>
#include <algorithm>

namespace fpa::movement {
// Temporary sprint trial: fixed resultant speed, forward cone only, no
// movement generated at rest. Caller enforces grounded/action eligibility.
inline Vec3 sprintTarget(Vec3 target,Vec3 forward,bool held,bool sneaking,double speed){
 const double n=length(target);
 if(!held||sneaking||!finite(target)||!finite(forward)||n<.1||!std::isfinite(speed)||speed<1||speed>9||dot(target,forward)/n<.5)return target;
 return target*(std::max(n,speed)/n);
}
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
