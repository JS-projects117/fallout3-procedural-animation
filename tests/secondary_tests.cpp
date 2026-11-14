#include "fpa/secondary.hpp"
#include "fpa/locomotion.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
using namespace fpa;
namespace sec=fpa::secondary;
void check(bool condition,const char* message) {if(!condition){std::fprintf(stderr,"FAILED: %s\n",message);std::exit(1);}}
double angle(Quat a,Quat b={}) {return length(rotationVector(a*inverse(b)));}
void unit(Quat q) {check(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1)<1e-9,"output remains a unit quaternion");}
Quat trajectory(int fps,double duration,sec::Config config) {
    sec::State state{};
    sec::update(state,{{},{},0,true},config);
    Quat output{};
    for(int frame=1;frame<=int(duration*fps+.5);++frame) {
        double t=double(frame)/fps;
        Quat target=rotationExp({.35*std::sin(4*t),.2*std::sin(3*t),.1*std::cos(2*t)});
        output=sec::update(state,{target,{.7,-.3,.5},1./fps,false},config);
        unit(output);check(angle(output,target)<=config.maxLag+1e-8,"moving authored pose always bounds lag");
    }
    return output;
}
int main() {
    for(double damping:{.65,.85,1.,1.4})for(int fps:{30,60,144}) {
        sec::Config config{3,damping,.20,12};sec::State state{};
        sec::update(state,{{},{},0,false},config);
        for(int frame=0;frame<fps;++frame) {
            auto q=sec::update(state,{{},{},1./fps,false},config);
            check(angle(q)<1e-10,"neutral authored pose has no gratuitous gravity sag");
        }
        Quat gesture=rotationExp({1.5707963267948966,0,0});
        auto output=sec::update(state,{gesture,{},1./fps,false},config);
        check(angle(output,gesture)<=.2+1e-9,"ninety degree gesture remains authoritative");
        check(angle(output)>1.3,"large gesture is not frozen by follower");
        for(int frame=0;frame<3*fps;++frame)output=sec::update(state,{gesture,{},1./fps,false},config);
        check(angle(output,gesture)<1e-5,"all damping modes settle after gesture");unit(output);
    }
    for(sec::Config config:{sec::Config{5,.95,.10,12},sec::Config{3,.85,.20,12},sec::Config{2.5,.9,.14,12}}) {
        auto low=trajectory(30,2,config),medium=trajectory(60,2,config),high=trajectory(144,2,config);
        check(angle(low,high)<.015&&angle(medium,high)<.01,"continuous motion comparable at 30/60/144 Hz");
    }
    sec::State state{};sec::Config config{};
    sec::update(state,{{},{},0,false},config);
    for(int frame=0;frame<120;++frame)sec::update(state,{{},{8,0,0},1./60,false},config);
    check(angle(state.output)>.005&&angle(state.output)<.2,"optional force gives finite bounded response");
    auto snapshot=state;
    Quat fresh=rotationExp({0,.4,0});
    auto paused=sec::update(state,{fresh,{},0,false},config);
    check(angle(state.output,snapshot.output)<1e-12&&angle(state.previousBase,snapshot.previousBase)<1e-12,"pause does not mutate history");
    check(angle(paused,sec::evaluate(snapshot,fresh,config))<1e-12,"repeat pass evaluates residual over fresh authored animation");
    auto reset=sec::update(state,{fresh,{},1./60,true},config);
    check(angle(reset,fresh)<1e-12&&length(state.angularVelocity)==0,"reset instantly returns authored pose");
    sec::update(state,{fresh,{},.2,false},config);check(!state.initialized,"time discontinuity clears history");
    sec::update(state,{fresh,{std::numeric_limits<double>::quiet_NaN(),0,0},.01,false},config);
    check(!state.initialized,"invalid torque clears history");
    check(length(sec::segmentTorque({0,-1,0},{0,-9.81,0}))==0,"vertical hanging segment has no gravity torque");
    check(sec::segmentTorque({1,0,0},{0,-9.81,0}).z<0,"horizontal segment gravity torque has expected direction");
    check(length(sec::segmentTorque({}, {0,-9.81,0}))==0,"missing segment produces no torque");
    sec::State head{},hand{};
    sec::update(head,{{},{},0,false});sec::update(hand,{{},{},0,false});
    Quat target=rotationExp({.1,0,0});
    auto fast=sec::update(head,{target,{},1./30,false},{5,.95,.10,12});
    auto slow=sec::update(hand,{target,{},1./30,false},{2.5,.85,.20,12});
    check(angle(fast,target)<angle(slow,target),"independent frequencies create articulated follow-through");
    sec::State transported{};
    sec::update(transported,{{},{},0,false});
    Quat parent=rotationExp({0,1.5707963267948966,0});
    sec::transport(transported,inverse(parent));
    check(angle(parent*transported.output)<1e-9,"basis transport preserves old world output");
    check(angle(parent*transported.previousBase)<1e-9,"basis transport preserves old world target");
    auto local=sec::update(transported,{{},{},1./60,false});
    unit(local);unit(parent*local);
    check(angle(parent*local,parent)<=.2+1e-9&&angle(local)>.05,"turning parent induces bounded world-space lag");
    for(int frame=0;frame<180;++frame)local=sec::update(transported,{{},{},1./60,false});
    check(angle(local)<1e-5,"parent-induced lag settles into authored local pose");
    transported.angularVelocity={1,0,0};
    sec::transport(transported,parent);
    check(length(transported.angularVelocity-Vec3{0,0,-1})<1e-9,"angular velocity follows parent basis change");
    sec::transport(transported,{0,0,0,0});
    check(!transported.initialized,"invalid parent basis clears follower history");
    std::puts("Secondary quaternion inertia, bounded gestures, force response, pause/reset and frame-rate tests passed");
}
