#include "fpa/secondary.hpp"
#include "fpa/locomotion.hpp"
#include <algorithm>
#include <cmath>

namespace fpa::secondary {
namespace {
constexpr double pi=3.14159265358979323846;
bool valid(Quat q) {
    return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)
        &&q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z>1e-12;
}
bool valid(const Config& c) {
    return std::isfinite(c.frequencyHz)&&c.frequencyHz>=.25&&c.frequencyHz<=20
        &&std::isfinite(c.dampingRatio)&&c.dampingRatio>=.35&&c.dampingRatio<=2
        &&std::isfinite(c.maxLag)&&c.maxLag>=0&&c.maxLag<=.7
        &&std::isfinite(c.maxAngularSpeed)&&c.maxAngularSpeed>0&&c.maxAngularSpeed<=60;
}
Vec3 bounded(Vec3 v,double bound) {
    double magnitude=length(v);
    return magnitude>bound?v*(bound/magnitude):v;
}
// Exact scalar damped oscillator for a constant equilibrium during a substep.
// Rotation-vector coordinates approximate the tangent space; small substeps and
// bounded lag keep that approximation local even for large authored gestures.
void oscillator(double& x,double& v,double equilibrium,double omega,double damping,double dt) {
    double e=x-equilibrium;
    if(std::abs(damping-1.)<1e-5) {
        double b=v+omega*e, decay=std::exp(-omega*dt);
        x=equilibrium+(e+b*dt)*decay;
        v=(v-omega*b*dt)*decay;
    } else if(damping<1) {
        double decayRate=damping*omega, frequency=omega*std::sqrt(1-damping*damping);
        double c=std::cos(frequency*dt),s=std::sin(frequency*dt),decay=std::exp(-decayRate*dt);
        x=equilibrium+decay*(e*c+(v+decayRate*e)*s/frequency);
        v=decay*(v*c-(decayRate*v+omega*omega*e)*s/frequency);
    } else {
        double root=std::sqrt(damping*damping-1);
        double r1=-omega*(damping-root),r2=-omega*(damping+root);
        double a=(v-r2*e)/(r1-r2),b=e-a;
        double e1=std::exp(r1*dt),e2=std::exp(r2*dt);
        x=equilibrium+a*e1+b*e2;
        v=a*r1*e1+b*r2*e2;
    }
}
Quat constrain(Quat output,Quat base,double maxLag) {
    return normalize(limit(output*inverse(base),maxLag)*base);
}
}

void transport(State& s,Quat basisDelta) {
    if(!s.initialized)return;
    if(!valid(basisDelta)||!valid(s.output)||!valid(s.previousBase)||!finite(s.angularVelocity)) {s={};return;}
    basisDelta=normalize(basisDelta);
    s.output=normalize(basisDelta*s.output);
    s.previousBase=normalize(basisDelta*s.previousBase);
    s.angularVelocity=rotate(basisDelta,s.angularVelocity);
}
Quat evaluate(const State& state,Quat authored,const Config& config) {
    if(!valid(authored))return {};
    authored=normalize(authored);
    if(!state.initialized||!valid(config)||!valid(state.output)||!valid(state.previousBase))return authored;
    return normalize(limit(state.output*inverse(state.previousBase),config.maxLag)*authored);
}
Quat update(State& s,const Input& i,const Config& c) {
    if(!valid(i.authored)||!valid(c)||!finite(i.accelerationTorque)
        ||!std::isfinite(i.dt)||i.dt<0||i.dt>.1) {
        s={};return valid(i.authored)?normalize(i.authored):Quat{};
    }
    const Quat base=normalize(i.authored);
    if(i.reset||!s.initialized||!valid(s.previousBase)||!valid(s.output)||!finite(s.angularVelocity)) {
        s={true,base,base,{}};return base;
    }
    if(i.dt==0)return evaluate(s,base,c);
    if(c.maxLag==0) {s={true,base,base,{}};return base;}
    const double omega=2*pi*c.frequencyHz;
    // Force response cannot use all the lag budget indefinitely, leaving room
    // for authored motion. Input impulses cannot grow an unbounded spring state.
    const Vec3 equilibrium=bounded(i.accelerationTorque*(1/(omega*omega)),c.maxLag*.8);
    const unsigned steps=static_cast<unsigned>(std::ceil(i.dt*240.));
    const double dt=i.dt/steps;
    for(unsigned step=0;step<steps;++step) {
        Quat target=blend(s.previousBase,base,(step+.5)/steps);
        Vec3 error=rotationVector(s.output*inverse(target));
        oscillator(error.x,s.angularVelocity.x,equilibrium.x,omega,c.dampingRatio,dt);
        oscillator(error.y,s.angularVelocity.y,equilibrium.y,omega,c.dampingRatio,dt);
        oscillator(error.z,s.angularVelocity.z,equilibrium.z,omega,c.dampingRatio,dt);
        s.angularVelocity=bounded(s.angularVelocity,c.maxAngularSpeed);
        const double magnitude=length(error);
        if(magnitude>c.maxLag) {
            Vec3 axis=error*(1/magnitude);
            // Remove spring velocity trying to push further outside the bound.
            double outward=dot(s.angularVelocity,axis);
            if(outward>0)s.angularVelocity=s.angularVelocity-axis*outward;
            error=axis*c.maxLag;
        }
        Quat candidate=normalize(rotationExp(error)*target);
        Vec3 increment=rotationVector(candidate*inverse(s.output));
        s.output=normalize(rotationExp(bounded(increment,c.maxAngularSpeed*dt))*s.output);
        // The authored-motion bound takes priority over the free spring speed
        // bound: a deliberate large gesture must not leave a limb behind.
        s.output=constrain(s.output,target,c.maxLag);
    }
    s.output=constrain(s.output,base,c.maxLag);
    s.previousBase=base;
    return s.output;
}
Vec3 segmentTorque(Vec3 segment,Vec3 effectiveAcceleration,double response) {
    if(!finite(segment)||!finite(effectiveAcceleration)||!std::isfinite(response)||response<0)return {};
    const double n=length(segment);
    if(n<1e-8)return {};
    segment=segment*(1/n);
    Vec3 cross={segment.y*effectiveAcceleration.z-segment.z*effectiveAcceleration.y,
        segment.z*effectiveAcceleration.x-segment.x*effectiveAcceleration.z,
        segment.x*effectiveAcceleration.y-segment.y*effectiveAcceleration.x};
    return cross*response;
}
}
