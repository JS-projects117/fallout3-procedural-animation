#include "../src/plugin/movement_filter.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>
using namespace fpa;
void check(bool value,const char* message) {if(!value){std::fprintf(stderr,"FAILED: %s\n",message);std::exit(1);}}
int main() {
    for(int fps:{30,60,144}) {
        Vec3 velocity{};
        const double dt=1./fps;
        for(int frame=0;frame<fps;++frame) {
            auto next=movement::limitVelocityChange(velocity,{3,0,-4},dt,30,45);
            check(length(next-velocity)<=30*dt+1e-9,"acceleration bounded at every sample rate");
            check(length(next)<=5+1e-9,"diagonal does not boost top speed");velocity=next;
        }
        check(length(velocity-Vec3{3,0,-4})<1e-9,"native desired velocity retained at steady state");
        double distance=0;
        for(int frame=0;frame<fps;++frame) {
            auto next=movement::limitVelocityChange(velocity,{},dt,30,45);
            check(length(next)<=length(velocity)+1e-9,"braking monotonically slows");
            check(length(next-velocity)<=45*dt+1e-9,"braking bounded");
            distance+=length(next)*dt;velocity=next;
        }
        check(length(velocity)<1e-9&&distance<.29,"five m/s stop bounded by braking distance");
        velocity={0,0,-5};
        for(int frame=0;frame<fps;++frame) {
            velocity=movement::limitVelocityChange(velocity,{0,0,5},dt,30,45);
            check(length(velocity)<=5+1e-9,"reversal has no speed boost");
        }
        check(length(velocity-Vec3{0,0,5})<1e-9,"reversal settles to requested direction");
    }
    const Vec3 forward{0,0,-1};
    check(length(movement::sprintTarget({},forward,true,false,5.8))==0,"sprint cannot create movement at rest");
    for(Vec3 desired:{Vec3{0,0,-2},Vec3{2,0,-2}})check(std::abs(length(movement::sprintTarget(desired,forward,true,false,5.8))-5.8)<1e-9,"sprint diagonal cap");
    for(Vec3 desired:{Vec3{0,0,2},Vec3{2,0,0}})check(length(movement::sprintTarget(desired,forward,true,false,5.8)-desired)<1e-9,"no backward or lateral sprint");
    check(length(movement::sprintTarget({0,0,-2},forward,true,true,5.8))==2,"sneak keeps native speed");
    check(length(movement::sprintTarget({0,0,-2},forward,false,false,5.8))==2,"release restores desired speed");
    Vec3 moving{1,0,-2};
    check(length(movement::limitVelocityChange(moving,{},0,30,45)-moving)<1e-12,"pause leaves velocity unchanged");
    check(length(movement::limitVelocityChange(moving,{},.2,30,45))==0,"hitch resets state");
    check(length(movement::limitVelocityChange(moving,{std::numeric_limits<double>::quiet_NaN(),0,0},.01,30,45))==0,"invalid input produces safe reset");
    std::puts("Movement acceleration, braking, reversal and diagonal tests passed at 30/60/144 Hz");
}
