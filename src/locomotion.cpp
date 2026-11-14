#include "fpa/locomotion.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
namespace {
constexpr double pi=3.14159265358979323846;
bool valid(double v) {return std::isfinite(v);}
bool valid(Quat q) {return valid(q.w)&&valid(q.x)&&valid(q.y)&&valid(q.z)
    &&q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z>1e-16;}
Vec3 bounded(Vec3 v,double maximum) {double n=length(v);return n>maximum&&n>0?v*(maximum/n):v;}
Vec3 horizontal(Vec3 v) {v.y=0;return v;}
Vec3 unit(Vec3 v) {double n=length(v);return n>1e-8?v*(1/n):Vec3{};}
Vec3 cross(Vec3 a,Vec3 b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
}
void spring(Spring& s,double target,double omega,double dt) {
    if(!valid(target)||!valid(omega)||omega<=0||!valid(dt)||dt<0
        ||!valid(s.value)||!valid(s.velocity)){s={};return;}
    if(dt==0)return;
    double error=s.value-target;
    double c=s.velocity+omega*error;
    double decay=std::exp(-omega*dt);
    s.value=target+(error+c*dt)*decay;
    s.velocity=(s.velocity-omega*c*dt)*decay;
    if(!valid(s.value)||!valid(s.velocity))s={};
}
void spring(VecSpring& s,Vec3 target,double omega,double dt) {
    if(!finite(s.value)||!finite(s.velocity)||!finite(target)){s={};return;}
    Spring x{s.value.x,s.velocity.x},y{s.value.y,s.velocity.y},z{s.value.z,s.velocity.z};
    spring(x,target.x,omega,dt);spring(y,target.y,omega,dt);spring(z,target.z,omega,dt);
    s.value={x.value,y.value,z.value};s.velocity={x.velocity,y.velocity,z.velocity};
}
Vec3 rotationVector(Quat q) {
    if(!valid(q))return {};
    q=normalize(q);if(q.w<0)q={-q.w,-q.x,-q.y,-q.z};
    double sine=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z);
    if(sine<1e-10)return Vec3{q.x,q.y,q.z}*2.;
    return Vec3{q.x,q.y,q.z}*(2*std::atan2(sine,std::clamp(q.w,0.,1.))/sine);
}
Quat rotationExp(Vec3 v) {
    if(!finite(v))return {};
    double angle=length(v);if(!valid(angle))return {};
    if(angle<1e-10)return normalize({1,v.x*.5,v.y*.5,v.z*.5});
    double scale=std::sin(angle*.5)/angle;
    return normalize({std::cos(angle*.5),v.x*scale,v.y*scale,v.z*scale});
}
Quat evaluateInertia(const RotationInertia& s,Quat base) {
    if(!valid(base))return {};
    base=normalize(base);
    return s.initialized&&finite(s.offset)?normalize(rotationExp(s.offset)*base):base;
}
Quat inertialize(RotationInertia& s,Quat base,bool transition,double dt,bool reset,double duration) {
    if(!valid(base)||!valid(dt)||dt<0||dt>.1||!valid(duration)||duration<=0
        ||!finite(s.offset)||!finite(s.offsetVelocity)||!finite(s.angularVelocity)) {s={};return valid(base)?normalize(base):Quat{};}
    base=normalize(base);
    if(reset||!s.initialized) {s={};s.initialized=true;s.previousBase=base;s.output=base;return base;}
    if(dt==0)return s.output;
    Quat old=s.output;
    if(transition) {
        s.offset=rotationVector(old*inverse(base));
        // A new clip's first sample has no trustworthy derivative. Continue the
        // prior output velocity instead of interpreting its discontinuity as speed.
        s.offsetVelocity=bounded(s.angularVelocity,20.);
        s.derivativePending=true;
        s.previousBase=base;
        return old;
    }
    if(s.derivativePending) {
        // The first later sample provides the new clip's trustworthy derivative.
        // Output = residual * base, so cancel the base's contribution once; using
        // the old output velocity as residual velocity would add both velocities.
        Vec3 baseVelocity=bounded(rotationVector(base*inverse(s.previousBase))*(1/dt),20.);
        s.offsetVelocity=bounded(s.offsetVelocity-rotate(rotationExp(s.offset),baseVelocity),40.);
        s.derivativePending=false;
    }
    VecSpring residual{s.offset,s.offsetVelocity};
    spring(residual,{},4.6/std::clamp(duration,.04,.8),dt);
    s.offset=residual.value;s.offsetVelocity=residual.velocity;
    if(length(s.offset)<1e-6&&length(s.offsetVelocity)<1e-5){s.offset={};s.offsetVelocity={};}
    s.output=evaluateInertia(s,base);
    s.angularVelocity=bounded(rotationVector(s.output*inverse(old))*(1/dt),20.);
    s.previousBase=base;
    return s.output;
}
double directionWarp(Vec3 velocity,Vec3 forward,Vec3 right,double authored,double maximum) {
    if(!finite(velocity)||!finite(forward)||!finite(right)||!valid(authored)||!valid(maximum)||maximum<0)return 0;
    velocity=horizontal(velocity);forward=unit(horizontal(forward));right=unit(horizontal(right));
    if(length(velocity)<.12||length(forward)<.5||length(right)<.5||std::abs(dot(forward,right))>.02)return 0;
    double angle=std::atan2(dot(velocity,right),dot(velocity,forward));
    return std::clamp(std::remainder(angle-authored,2*pi),-maximum,maximum);
}
DynamicsOutput dynamics(DynamicsState& s,const DynamicsInput& i,const DynamicsConfig& c) {
    DynamicsOutput o{};
    if(!finite(i.velocity)||!finite(i.acceleration)||!finite(i.forward)||!finite(i.right)
        ||!valid(i.turnRate)||!valid(i.dt)||i.dt<0||i.dt>.1||!valid(c.massKg)||c.massKg<10||c.massKg>500
        ||!valid(c.gravity)||c.gravity<=.1||c.gravity>100||!valid(c.maxLean)||c.maxLean<0||c.maxLean>.7
        ||!valid(c.maxCompression)||c.maxCompression<0||c.maxCompression>.3) {s={};return o;}
    Vec3 forward=unit(horizontal(i.forward)),right=unit(horizontal(i.right));
    if(length(forward)<.5||length(right)<.5||std::abs(dot(forward,right))>.02){s={};return o;}
    if(i.reset||!s.initialized){s={};s.initialized=true;s.wasGrounded=i.grounded;return o;}
    if(i.dt>0) {
        double inertiaScale=std::sqrt(80/c.massKg);
        double compressionOmega=15*inertiaScale;
        if(!i.grounded) {
            s.airTime+=i.dt;s.fastestFall=std::max(s.fastestFall,-i.velocity.y);
            o.tookOff=s.wasGrounded&&i.velocity.y>.25;
        } else if(!s.wasGrounded) {
            o.landed=s.airTime>.08&&s.fastestFall>.7;
            if(o.landed) {
                // A bounded fraction of measured fall energy becomes leg travel.
                // Mass affects compliance and recovery, not the game's gravity.
                double depth=std::min(c.maxCompression,.08*s.fastestFall*s.fastestFall/(2*c.gravity)*std::sqrt(c.massKg/80));
                s.compression.velocity+=depth*compressionOmega*std::exp(1.);
            }
            s.airTime=0;s.fastestFall=0;
        }
        Vec3 a=bounded(horizontal(i.acceleration),c.gravity*3);
        spring(s.acceleration,a,18*inertiaScale,i.dt);
        Vec3 target=bounded(s.acceleration.value*(1/c.gravity),std::tan(c.maxLean));
        if(!i.grounded)target=target*.25;
        spring(s.lean,target,10*inertiaScale,i.dt);
        spring(s.armLag,s.lean.value,6*inertiaScale,i.dt);
        spring(s.turn,std::clamp(i.turnRate,-4.,4.),9*inertiaScale,i.dt);
        spring(s.compression,0.,compressionOmega,i.dt);
        if(s.compression.value>c.maxCompression){s.compression.value=c.maxCompression;s.compression.velocity=std::min(s.compression.velocity,0.);}
        if(s.compression.value<0){s.compression.value=0;s.compression.velocity=std::max(s.compression.velocity,0.);}
        double airKnee=i.grounded?0.:.12+.22*std::clamp(i.velocity.y/4.,0.,1.);
        spring(s.knee,airKnee,12*inertiaScale,i.dt);
        s.wasGrounded=i.grounded;
    }
    Vec3 lean=bounded(s.lean.value,std::tan(c.maxLean));
    o.torso=limit(swing({0,1,0},Vec3{0,1,0}+lean),c.maxLean);
    o.head=blend({},inverse(o.torso),.65);
    // Arms trail acceleration and turn with their own lower-frequency response.
    Vec3 armAxis=cross({0,1,0},s.armLag.value)*-.7;
    double turn=std::clamp(s.turn.value*.035,-.14,.14);
    o.leftArm=limit(rotationExp(armAxis+forward*turn+right*(s.knee.value*.22)),.24);
    o.rightArm=limit(rotationExp(armAxis-forward*turn+right*(s.knee.value*.22)),.24);
    o.compression=std::clamp(s.compression.value,0.,c.maxCompression);
    Vec3 shift=bounded(lean*.18,.045);
    o.pelvisOffset={shift.x,-o.compression,shift.z};
    o.kneeFlex=std::clamp(s.knee.value+o.compression*3,0.,.55);
    o.airTime=s.airTime;
    return o;
}
} // namespace fpa
