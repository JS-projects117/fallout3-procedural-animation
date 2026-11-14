#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
namespace fpa {
namespace {
Vec3 cross(Vec3 a, Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Vec3 unit(Vec3 v) { double n=length(v); return n>1e-10 && finite(v)?v*(1/n):Vec3{}; }
bool valid(double x) { return std::isfinite(x); }
double saturate(double x) { return valid(x)?std::clamp(x,0.,1.):0.; }
}
Quat normalize(Quat q) {
    double n=std::sqrt(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z);
    return valid(n)&&n>1e-12?Quat{q.w/n,q.x/n,q.y/n,q.z/n}:Quat{};
}
Quat operator*(Quat a, Quat b) {
    return {a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z,
        a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
        a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
        a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w};
}
Quat inverse(Quat q) { q=normalize(q); return {q.w,-q.x,-q.y,-q.z}; }
Vec3 rotate(Quat q, Vec3 v) { q=normalize(q); auto r=q*Quat{0,v.x,v.y,v.z}*inverse(q); return {r.x,r.y,r.z}; }
Quat swing(Vec3 from, Vec3 to) {
    from=unit(from); to=unit(to);
    if(length(from)<.5||length(to)<.5) return {};
    double d=std::clamp(dot(from,to),-1.,1.);
    Vec3 c=cross(from,to);
    if(d<-.999999) { c=unit(cross(from,std::abs(from.x)<.8?Vec3{1,0,0}:Vec3{0,1,0})); return {0,c.x,c.y,c.z}; }
    return normalize({1+d,c.x,c.y,c.z});
}
Quat blend(Quat a, Quat b, double t) {
    a=normalize(a); b=normalize(b); t=saturate(t);
    double d=a.w*b.w+a.x*b.x+a.y*b.y+a.z*b.z;
    if(d<0) { b={-b.w,-b.x,-b.y,-b.z}; d=-d; }
    double u=1-t,v=t;
    if(d<.9995) { double theta=std::acos(std::clamp(d,0.,1.)); u=std::sin((1-t)*theta)/std::sin(theta); v=std::sin(t*theta)/std::sin(theta); }
    return normalize({a.w*u+b.w*v,a.x*u+b.x*v,a.y*u+b.y*v,a.z*u+b.z*v});
}
Quat limit(Quat q, double radians) {
    q=normalize(q); double angle=2*std::acos(std::clamp(std::abs(q.w),0.,1.));
    return blend({},q, valid(radians)&&angle>1e-10?std::clamp(radians/angle,0.,1.):0.);
}
Weights policy(const PolicyInput& i) {
    if(!i.skeletonSupported||!i.grounded||!valid(i.confidence)||i.confidence<.8) return {};
    double w=saturate(i.confidence);
    switch(i.action) {
    case Action::idle: case Action::walk: case Action::run: case Action::sneak: return {w,w,w,w,w};
    case Action::weapon: return {i.weaponLegsVerified?w:0.,0,0,0,0};
    default: return {};
    }
}
bool stance(StanceState& s, const StanceInput& i) {
    if(i.reset||!i.eligible||!i.support||!finite(i.ankle)||!valid(i.dt)||i.dt<0||i.dt>.1||!valid(i.groundDistance)) {s={};return false;}
    if(i.dt==0) return s.planted;
    if(!s.initialized) {s.previous=i.ankle;s.initialized=true;return false;}
    double speed=length(i.ankle-s.previous)/i.dt; s.previous=i.ankle;
    if(speed>.8||i.groundDistance>.13||i.groundDistance<-.08) {s.planted=false;s.stableTime=0;}
    else if(!s.planted) {
        if(speed<.35&&i.groundDistance<.07&&i.groundDistance>=-.04) s.stableTime+=i.dt; else s.stableTime=0;
        if(s.stableTime>=.035) s.planted=true;
    }
    return s.planted;
}
PelvisResult pelvis(const std::array<PelvisLeg,2>& legs, double maximum) {
    if(!valid(maximum)||maximum<0) return {0,true};
    double low=-maximum,high=maximum;
    for(auto& l:legs) {
        if(!valid(l.weight)||l.weight<0||l.weight>1||!finite(l.hip)||!finite(l.target)||!valid(l.reach)||l.reach<=0) return {0,true};
        if(l.weight<.01) continue;
        Vec3 d=l.hip-l.target; double r=l.reach*.98;
        double vertical2=r*r-d.x*d.x-d.z*d.z;
        if(vertical2<0) return {0,true};
        double extent=std::sqrt(vertical2);
        low=std::max(low,-extent-d.y); high=std::min(high,extent-d.y);
    }
    if(low>high) return {0,true};
    return {std::clamp(0.,low,high),false};
}
BodyCorrection body(BodyState& s, const BodyInput& i) {
    BodyCorrection o{}; o.weights=policy(i.policy);
    if(i.reset||!finite(i.acceleration)||!finite(i.supportNormal)||!valid(i.turnRate)||!valid(i.dt)||i.dt<0||i.dt>.1) {s={};o.weights={};return o;}
    if(o.weights.torso==0) {s={};return o;}
    Vec3 desired={std::clamp(-i.acceleration.x*.012,-.08,.08),0,std::clamp(-i.acceleration.z*.012,-.08,.08)};
    desired=desired+Vec3{i.supportNormal.x,0,i.supportNormal.z}*.12;
    double a=1-std::exp(-i.dt/.14);
    s.lean=s.lean+(desired-s.lean)*a;
    s.turn+=(std::clamp(i.turnRate*.025,-.06,.06)-s.turn)*a;
    o.torso=blend({},limit(swing({0,1,0},Vec3{0,1,0}+s.lean),.105),o.weights.torso);
    o.head=blend({},inverse(o.torso),.7*o.weights.head);
    Quat lag=limit(swing({0,-1,0},{s.turn,-1,-s.lean.z*.5}),.07);
    o.leftArm=blend({},lag,o.weights.arms);o.rightArm=o.leftArm;
    return o;
}
}
