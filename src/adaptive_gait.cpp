#include "fpa/adaptive_gait.hpp"
#include <algorithm>
#include <cmath>

namespace fpa::adaptive {
namespace {
Vec3 horizontal(Vec3 v){return {v.x,0,v.z};}
Vec3 bounded(Vec3 v,double maximum){double n=length(v);return n>maximum?v*(maximum/n):v;}
bool usable(const ContactSample& g) {
    const double n=length(g.normal);
    return g.hit&&finite(g.point)&&finite(g.normal)&&std::isfinite(n)&&n>.5&&n<1.5&&g.normal.y/n>=.65;
}
Output result(const State& s,Vec3 ankle,GaitOutput phase) {
    return {ankle+s.correction.value,s.correction.value,phase,s.supportWeight,s.locked,length(s.correction.value)>.0001};
}
void followCorrection(State& s,Vec3 desired,double dt) {
    if(dt<=0)return;
    Vec3 previous=s.correction.value;
    spring(s.correction,desired,24.,dt);
    Vec3 delta=s.correction.value-previous;
    const double maximum=.8*dt;
    if(length(delta)>maximum) {
        delta=bounded(delta,maximum);s.correction.value=previous+delta;
        s.correction.velocity=delta*(1/dt);
    }
}
}
Output update(State& s,const Input& i) {
    if(!finite(i.ankle)||!finite(i.root)||!finite(i.velocity)||(i.hasToe&&!finite(i.toe))
        ||!std::isfinite(i.yaw)||!std::isfinite(i.dt)||i.dt<0||i.dt>.1
        ||!std::isfinite(i.legLength)||i.legLength<.25||i.legLength>2.5
        ||!i.eligible||i.reset) {
        s={};return {finite(i.ankle)?i.ankle:Vec3{}};
    }
    if(s.initialized&&length(i.root-s.previousRoot)>1.5){s={};return {i.ankle};}
    if(!i.grounded) {
        // Release physical ownership immediately, but let the small visual
        // offset decay over the moving airborne animation instead of popping.
        s.cycle={};s.locked=false;s.canAcquire=true;s.supportWeight=0;
        s.previousRoot=i.root;s.initialized=true;
        followCorrection(s,{},i.dt);
        return result(s,i.ankle,{});
    }
    const bool ground=usable(i.ground);
    // Phase observation uses the ORIGINAL animation's vertical displacement
    // relative to the controller floor, not a corrected foot or a sloped ray.
    // This is an animation reference plane, never evidence for physical support.
    GaitInput observation{};
    observation.ankle=i.ankle;observation.ankle.y-=i.root.y;
    observation.toe=i.toe;observation.toe.y-=i.root.y;
    observation.ground={true,{i.ankle.x,0,i.ankle.z},{0,1,0},0};
    observation.actorVelocity=horizontal(i.velocity);observation.dt=i.dt;observation.hasToe=i.hasToe;
    auto phase=gait(s.cycle,observation);
    if(i.dt==0)return result(s,i.ankle,phase);
    s.initialized=true;s.previousRoot=i.root;
    if(!phase.stance){s.locked=false;s.canAcquire=true;}
    const double horizontalLimit=std::min(.10,.12*i.legLength);
    const double verticalLimit=std::min(.18,.20*i.legLength);
    if(s.locked) {
        const bool anchorSupported=usable(i.anchorGround)&&i.anchorGround.supportId==s.supportId
            &&std::abs(i.anchorGround.point.y+.045-s.anchor.y)<.035;
        if(!ground||!anchorSupported||length(horizontal(s.anchor-i.ankle))>horizontalLimit
            ||std::abs(std::remainder(i.yaw-s.anchorYaw,6.283185307179586))>.35) {
            s.locked=false;s.canAcquire=false;
        }
    }
    // A slip or fast turn releases until the next observed swing, rather than
    // repeatedly grabbing a fresh anchor on every frame of the same stance.
    if(phase.stance&&s.canAcquire&&!s.locked&&ground
        &&std::abs(i.ground.point.y+.045-i.ankle.y)<verticalLimit) {
        s.anchor={i.ankle.x,i.ground.point.y+.045,i.ankle.z};
        s.anchorYaw=i.yaw;s.supportId=i.ground.supportId;s.locked=true;
    }
    Vec3 desired{};
    if(ground) {
        // Offset the existing swing by the ground's elevation: do not replace
        // its trajectory, lateral stance width, cadence or foot heading.
        const double elevation=i.ground.point.y-i.root.y;
        if(std::abs(elevation)<=verticalLimit)desired.y=elevation;
        if(s.locked)desired=s.anchor-i.ankle;
        desired.x=std::clamp(desired.x,-horizontalLimit,horizontalLimit);
        desired.z=std::clamp(desired.z,-horizontalLimit,horizontalLimit);
        auto side=bounded(horizontal(desired),horizontalLimit);
        desired.x=side.x;desired.z=side.z;
        desired.y=std::clamp(desired.y,-verticalLimit,verticalLimit);
    }
    // Smooth the small correction, never the authored animation itself. A ray
    // miss changes the desired correction to zero but cannot swap gait sources.
    followCorrection(s,desired,i.dt);
    const double targetWeight=s.locked&&ground?phase.contactWeight:0.;
    s.supportWeight+=std::clamp(targetWeight-s.supportWeight,-i.dt/.10,i.dt/.10);
    return result(s,i.ankle,phase);
}
} // namespace fpa::adaptive
