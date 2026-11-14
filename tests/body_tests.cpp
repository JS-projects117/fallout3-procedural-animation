#include "fpa/body.hpp"
#include "../src/plugin/collision_layers.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
void check(bool ok,const char* name) {if(!ok){std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1);}}
bool near(Vec3 a,Vec3 b) {return length(a-b)<1e-7;}
int main() {
    check(runtime::staticSupportLayer(13),"regression: Fallout terrain supports feet");
    check(runtime::staticSupportLayer(1)&&runtime::staticSupportLayer(17),"static and ground supports");
    for(unsigned layer:{2u,4u,8u,11u,12u,30u,33u})check(!runtime::staticSupportLayer(layer),"moving objects, actors, water, triggers and camera excluded");
    auto nan=std::numeric_limits<double>::quiet_NaN();
    for(auto a:{Action::unknown,Action::weapon,Action::scripted,Action::airborne,Action::ragdoll}) {
        auto w=policy({a,1,true,true,false});check(w.feet==0&&w.pelvis==0&&w.arms==0,"action exclusion");
    }
    auto w=policy({Action::weapon,1,true,true,true});check(w.feet==1&&w.pelvis==0&&w.torso==0&&w.head==0&&w.arms==0,"weapon ancestors protected");
    check(policy({Action::walk,nan,true,true}).feet==0,"invalid confidence");
    check(policy({Action::walk,.79,true,true}).feet==0,"uncertain action");
    check(policy({Action::walk,1,false,true}).feet==0,"unsupported skeleton");
    for(int fps:{30,60,144}) {
        StanceState s{}; double dt=1./fps;
        for(int n=0;n<fps;++n) stance(s,{{0,0,0},0,dt,true,true,false});
        check(s.planted,"standing acquires across frame rates");
        check(stance(s,{{0,0,0},0,0,true,true,false}),"pause freezes stance");
        check(!stance(s,{{0,.2,0},.2,dt,true,true,false}),"swing releases");
        for(int n=0;n<fps;++n) stance(s,{{0,0,0},0,dt,false,true,false});
        check(!s.planted,"kick ineligible");
        for(int cycle=0;cycle<3;++cycle) {
            for(int n=0;n<fps/3;++n) stance(s,{{0,0,0},0,dt,true,true,false});
            check(s.planted,"walk/limp stance reacquires");
            check(!stance(s,{{0,.2,.1},.2,dt,true,true,false}),"walk/limp swing releases");
        }
        stance(s,{{0,0,0},0,dt,true,true,true}); check(!s.initialized,"clip transition reset");
    }
    auto p=pelvis({PelvisLeg{{0,1,0},{0,0,0},1,1},PelvisLeg{{.2,1,0},{.2,-.04,0},1,1}});
    check(!p.conflict&&std::abs(p.offset+.06)<1e-8,"two-foot reach compensation");
    FootState foot{};FootConfig acquisition{};acquisition.maxReach=1.08;
    FootInput contact{.1,{0,1.03,0},true,true,false,true,{true,{0,0,0},{0,1,0},1}};
    check(updateFoot(foot,contact,acquisition)&&foot.weight==1,"contact can acquire within available hip travel");
    auto reachable=pelvis({PelvisLeg{contact.root,foot.target,1,1},PelvisLeg{{.2,1.03,0},{.2,0,0},1,1}},.08);
    check(!reachable.conflict&&length(contact.root+Vec3{0,reachable.offset,0}-foot.target)<=1,"hip solves acquired target without stretching leg");
    // Native locomotion can raise both hips abruptly while procedural feet are
    // planted. The legacy additive offset budget cannot satisfy this geometry.
    std::array<PelvisLeg,2> raised={PelvisLeg{{-.12,1.13,0},{-.12,0,0},1,1},
        PelvisLeg{{.12,1.13,0},{.12,0,0},1,1}};
    auto smallBudget=pelvis(raised,.08),proceduralBudget=pelvis(raised,.30);
    check(smallBudget.conflict,"legacy hip budget cannot compensate authored .15m lift above .98m stance");
    check(!proceduralBudget.conflict&&std::abs(proceduralBudget.offset+.15)<1e-8,"procedural hip budget restores supported stance");
    for(const auto& leg:raised) {
        Vec3 hip=leg.hip+Vec3{0,proceduralBudget.offset,0};
        auto solved=solveTwoBone({hip,leg.target,hip+Vec3{0,-.3,-.4},.5,.5});
        check(solved.status==SolveStatus::solved&&near(solved.end,leg.target),"compensated hip reaches exact planted ankle without leg stretch");
        check(std::abs(length(solved.joint-hip)-.5)<1e-8&&std::abs(length(solved.end-solved.joint)-.5)<1e-8,"hip compensation preserves both bone lengths");
    }
    p=pelvis({PelvisLeg{{0,1,0},{3,0,0},1,1},PelvisLeg{{}, {},1,0}});
    check(p.conflict&&p.offset==0,"unreachable conflict yields no pelvis displacement");
    for(Vec3 v:{Vec3{1,0,0},Vec3{-1,0,0},Vec3{0,1,0},Vec3{.3,.5,.7}}) {
        auto q=swing({1,0,0},v); check(near(rotate(q,{1,0,0}),v*(1/length(v))),"minimal swing direction");
        check(near(rotate(inverse(q),rotate(q,{.2,.3,.4})),{.2,.3,.4}),"rotation inverse");
    }
    auto twist=Quat{std::cos(.4),std::sin(.4),0,0};
    auto q=swing({1,0,0},{0,1,0});
    check(near(rotate(q*twist,{0,1,0}),rotate(q,rotate(twist,{0,1,0}))),"swing composes without replacing authored twist");
    check(near(rotate(limit(q,0),{1,0,0}),{1,0,0}),"zero limit identity");
    BodyState s{}; BodyInput i{};i.policy={Action::walk,1,true,true};i.dt=1./60;i.acceleration={3,0,2};
    for(int n=0;n<10000;++n){auto b=body(s,i);check(std::abs(length(rotate(b.torso,{1,0,0}))-1)<1e-8,"body rotation stays normalized");}
    i.policy.action=Action::weapon;auto b=body(s,i);check(b.torso.w==1&&b.head.w==1&&b.leftArm.w==1,"body immediate weapon bypass");
    std::puts("Body policy, stance, pelvis, quaternion and follow-through tests passed");
}
