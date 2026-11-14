#include "fpa/locomotion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace fpa;
namespace {
constexpr double pi=3.14159265358979323846;
void check(bool ok,const char* name) {if(!ok){std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1);}}
double angle(Quat a,Quat b) {return length(rotationVector(a*inverse(b)));}
bool near(double a,double b,double tolerance=1e-8){return std::abs(a-b)<=tolerance;}
DynamicsInput frame(double dt) {DynamicsInput i{};i.dt=dt;return i;}
}
int main() {
    double nan=std::numeric_limits<double>::quiet_NaN();
    Spring reference{.7,-.3};spring(reference,2.,9.,1.);
    for(int fps:{30,60,144}) {
        Spring s{.7,-.3};for(int n=0;n<fps;++n)spring(s,2.,9.,1./fps);
        check(near(s.value,reference.value)&&near(s.velocity,reference.velocity),"spring exact frame-rate invariance");
        auto previous=s;spring(s,100,9,0);check(s.value==previous.value&&s.velocity==previous.velocity,"paused spring freezes");
        VecSpring v{};for(int n=0;n<fps;++n)spring(v,{1,2,-3},9,1./fps);
        check(near(v.value.y,v.value.x*2)&&near(v.value.z,v.value.x*-3),"vector spring axes agree");
    }
    Spring bad{1,2};spring(bad,nan,10,.01);check(bad.value==0&&bad.velocity==0,"invalid spring reset");
    for(Vec3 v:{Vec3{},Vec3{.3,-.8,.2},Vec3{0,pi,0},Vec3{0,-pi,0}}) {
        auto q=rotationExp(v);check(angle(q,rotationExp(rotationVector(q)))<1e-8,"rotation log-exp roundtrip");
        auto negative=Quat{-q.w,-q.x,-q.y,-q.z};check(length(rotationVector(q)-rotationVector(negative))<1e-8,"quaternion hemisphere equivalence");
    }
    for(int fps:{30,60,144}) {
        double dt=1./fps;RotationInertia s{};
        inertialize(s,{},false,dt);
        Quat target=rotationExp({0,pi/2,0});
        check(angle(inertialize(s,target,true,dt),{})<1e-8,"transition starts from prior pose without snap");
        auto paused=s.output;check(angle(inertialize(s,target,false,0),paused)<1e-8,"zero dt freezes inertialization");
        double previous=angle(s.output,target);
        for(int n=0;n<fps;++n) {
            auto q=inertialize(s,target,false,dt);double error=angle(q,target);
            check(error<=previous+1e-7,"stationary target transition approaches monotonically");previous=error;
        }
        check(angle(s.output,target)<1e-5,"transition settles within one second");
        auto before=s.output;auto opposite=rotationExp({0,-pi*.75,0});
        check(angle(inertialize(s,opposite,true,dt),before)<1e-8,"interrupted transition stays continuous");
        check(angle(inertialize(s,{},false,dt,true),{})<1e-8,"skeleton reset bypasses history");
        for(int n=0;n<fps;++n) {
            auto base=rotationExp({std::sin(n*dt*4)*.4,0,0});
            check(angle(inertialize(s,base,false,dt),base)<1e-8,"ordinary gait is not continuously filtered");
        }
    }
    RotationInertia invalid{};inertialize(invalid,{},false,.01);
    check(inertialize(invalid,{nan,0,0,0},false,.01).w==1&&!invalid.initialized,"invalid quaternion fails closed");
    for(double nextSpeed:{.6,.3,-.4}) {
        RotationInertia moving{};double dt=1./60,oldSpeed=.6;
        for(int n=0;n<60;++n)inertialize(moving,rotationExp({0,oldSpeed*n*dt,0}),false,dt);
        auto oldOutput=moving.output;auto newBase=rotationExp({0,1.2,0});
        inertialize(moving,newBase,true,dt);
        Spring expected{rotationVector(oldOutput*inverse(newBase)).y,oldSpeed-nextSpeed};
        spring(expected,0,4.6/.20,dt);
        auto nextBase=rotationExp({0,1.2+nextSpeed*dt,0});
        auto actual=inertialize(moving,nextBase,false,dt);
        check(angle(actual,rotationExp({0,expected.value,0})*nextBase)<1e-8,"moving clip transition cancels new base velocity rather than adding it twice");
        check(!moving.derivativePending,"clip velocity cancellation applied once");
    }
    RotationInertia duplicate{};inertialize(duplicate,{},false,.016);
    auto freshBase=rotationExp({.2,.1,-.3});
    check(angle(evaluateInertia(duplicate,freshBase),freshBase)<1e-8,"duplicate native pass keeps newly evaluated base when residual is zero");
    duplicate.offset={.1,-.05,0};auto frozenHistory=duplicate;
    auto freshOutput=evaluateInertia(duplicate,freshBase);
    check(angle(freshOutput,rotationExp(duplicate.offset)*freshBase)<1e-8,"duplicate pass composes frozen residual onto fresh base");
    check(angle(duplicate.output,frozenHistory.output)==0&&length(duplicate.offset-frozenHistory.offset)==0,"duplicate evaluation does not advance history");
    Vec3 forward{0,0,-1},right{1,0,0};
    for(int sector=0;sector<8;++sector) {
        double desired=sector*pi/4;
        Vec3 velocity=forward*std::cos(desired)+right*std::sin(desired);
        double cardinal=std::round(desired/(pi/2))*(pi/2);
        double residual=directionWarp(velocity,forward,right,cardinal);
        check(near(std::remainder(cardinal+residual-desired,2*pi),0,1e-6),"all eight direction sectors preserve intended heading");
        check(std::abs(residual)<=pi/4+1e-6,"cardinal clip warp stays bounded");
    }
    check(near(directionWarp({-.01,0,1},forward,right,pi),.009999666686665,1e-6),"backward wrap uses short residual");
    check(directionWarp({},forward,right,0)==0,"standing has no direction warp");
    check(directionWarp({nan,0,0},forward,right,0)==0,"invalid direction has no warp");
    double peakMin=1,peakMax=0;
    for(int fps:{30,60,144}) {
        double dt=1./fps;DynamicsState s{};auto i=frame(dt);dynamics(s,i);
        i.acceleration={0,0,-3};i.velocity={0,0,-2};
        for(int n=0;n<fps;++n)dynamics(s,i);
        auto leaning=dynamics(s,i);
        check(rotate(leaning.torso,{0,1,0}).z<-.1,"acceleration generates substantial forward weight response");
        check(length(rotationVector(leaning.torso))<=.2200001,"torso stays within angle cap");
        check(length(leaning.pelvisOffset)<=.0450001,"horizontal weight shift bounded");
        i.acceleration={};i.velocity={};for(int n=0;n<fps*3;++n)dynamics(s,i);
        check(length(rotationVector(dynamics(s,i).torso))<1e-6,"body settles after stop");
        i.grounded=false;i.velocity.y=4;auto takeoff=dynamics(s,i);check(takeoff.tookOff,"takeoff edge detected once");
        i.velocity.y=3;check(!dynamics(s,i).tookOff,"takeoff not repeated midair");
        for(int n=0;n<fps/2;++n){i.velocity.y=3-9.81*n*dt;dynamics(s,i);}
        i.velocity.y=-5;for(int n=0;n<fps/4;++n)dynamics(s,i);
        auto air=dynamics(s,i);check(air.kneeFlex>.05&&air.airTime>.5,"airborne knee pose tracks jump state");
        i.grounded=true;i.velocity.y=0;auto landing=dynamics(s,i);check(landing.landed,"landing detected from prior downward velocity");
        double peak=landing.compression;
        for(int n=0;n<fps;++n){auto output=dynamics(s,i);peak=std::max(peak,output.compression);check(output.compression<=.1200001&&output.compression>=0,"landing travel bounded");check(!output.landed,"landing impulse only once");}
        peakMin=std::min(peakMin,peak);peakMax=std::max(peakMax,peak);
        check(peak>.08,"fall energy produces visible landing compression");
        for(int n=0;n<fps*2;++n)dynamics(s,i);
        auto settled=dynamics(s,i);check(settled.compression<1e-7&&settled.kneeFlex<1e-7,"landing and knee recover");
        auto before=s;auto pause=i;pause.dt=0;auto frozen=dynamics(s,pause);
        check(s.compression.value==before.compression.value&&s.airTime==before.airTime,"paused dynamics freeze state");
        check(std::isfinite(frozen.torso.w),"paused output finite");
    }
    check(peakMax-peakMin<.004,"landing response comparable at 30/60/144Hz");
    DynamicsState heavy{},light{};auto i=frame(1./60);dynamics(heavy,i);dynamics(light,i);i.acceleration={3,0,0};
    DynamicsConfig hc{};hc.massKg=160;DynamicsConfig lc{};lc.massKg=40;
    for(int n=0;n<10;++n){dynamics(heavy,i,hc);dynamics(light,i,lc);}
    check(length(light.lean.value)>length(heavy.lean.value),"heavier body responds with greater inertia");
    DynamicsState invalidState{};i.acceleration.x=nan;dynamics(invalidState,i);check(!invalidState.initialized,"invalid dynamics reset");
    DynamicsState stairs{};i=frame(.016);dynamics(stairs,i);i.grounded=false;i.velocity.y=-.2;dynamics(stairs,i);i.grounded=true;
    check(!dynamics(stairs,i).landed,"small step does not trigger landing bounce");
    std::puts("Locomotion springs, transitions, eight directions, gravity/mass and landing tests passed");
}
