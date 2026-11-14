#include "fpa/impact.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
using namespace fpa::impact;
namespace {
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAILED: %s\n",message);std::exit(1);}}
Vec3 response(unsigned fps) {
    State state{};check(add(state,{Region::torso,{0,0,-1},1}),"accept bullet direction");
    for(unsigned i=0;i<fps/2;++i)update(state,1./fps);
    return state.joints[0].value;
}
}
int main() {
    auto reference=response(60);
    for(unsigned fps:{30u,60u,144u})check(length(response(fps)-reference)<1e-12,"same elapsed-time decay at all frame rates");
    State front{},back{};
    add(front,{Region::torso,{0,0,-20},1});add(back,{Region::torso,{0,0,1},1});
    update(front,.05);update(back,.05);
    check(front.joints[0].value.x<0&&length(front.joints[0].value+back.joints[0].value)<1e-12,"opposite bullet direction reverses pitch; direction magnitude irrelevant");
    State arm{};add(arm,{Region::leftArm,{0,0,-1},1});auto armOut=update(arm,.05);
    check(armOut.active&&length(arm.joints[2].value)>length(arm.joints[0].value),"local arm response dominates transmitted torso response");
    check(length(arm.joints[3].value)==0&&length(arm.joints[1].value)==0,"unhit opposite arm and head remain authored");
    auto frozen=arm.joints;update(arm,0);
    check(length(arm.joints[2].value-frozen[2].value)==0&&length(arm.joints[2].velocity-frozen[2].velocity)==0,"duplicate pass never advances impulse");
    for(unsigned fps:{30u,60u,144u}) {
        State burst{};
        for(unsigned i=0;i<fps*2;++i){for(unsigned k=0;k<20;++k)add(burst,{Region::head,{1,0,0},100});update(burst,1./fps);check(length(burst.joints[1].value)<=.075000001,"automatic-fire and exaggerated severity bounded");}
        for(unsigned i=0;i<fps*2;++i)update(burst,1./fps);
        check(!update(burst,0).active&&length(burst.joints[1].value)<1e-10,"burst settles without lingering pose");
    }
    check(!update(arm,.01,false).active&&length(arm.joints[2].velocity)==0,"native stagger/death exclusion clears response");
    add(arm,{Region::head,{1,0,0},1});update(arm,0,true,true);
    check(length(arm.joints[1].velocity)==0,"reset clears even on duplicate pass");
    check(!add(arm,{Region::count,{1,0,0},1})&&!add(arm,{Region::head,{},1}),"unknown region and missing trajectory rejected");
    check(!add(arm,{Region::head,{1,0,0},std::numeric_limits<double>::quiet_NaN()}),"invalid severity rejected");
    add(arm,{Region::head,{1,0,0},1});update(arm,std::numeric_limits<double>::infinity());
    check(length(arm.joints[1].velocity)==0,"invalid time clears state");
    State independent{};add(arm,{Region::head,{1,0,0},1});
    check(!update(independent,.05).active,"actor states do not share events");
    std::puts("impact tests passed");
}
