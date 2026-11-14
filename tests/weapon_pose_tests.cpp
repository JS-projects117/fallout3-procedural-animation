#include "fpa/weapon_pose.hpp"
#include "fpa/locomotion.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
using namespace fpa;
namespace wp=fpa::weapon_pose;
void check(bool condition,const char* message) {if(!condition){std::fprintf(stderr,"FAILED: %s\n",message);std::exit(1);}}
bool near(Vec3 a,Vec3 b,double tolerance=1e-7) {return length(a-b)<tolerance;}
wp::Input fixture() {
    wp::Input input{};
    input.arms[0].shoulder={-.22,1.4,0};input.arms[0].elbow={-.32,1.13,-.16};input.arms[0].hand={-.12,1.05,-.4};
    input.arms[1].shoulder={.22,1.4,0};input.arms[1].elbow={.35,1.12,-.12};input.arms[1].hand={.06,1.08,-.38};
    for(unsigned k=0;k<2;++k) {
        auto& arm=input.arms[k];arm.upperLength=length(arm.elbow-arm.shoulder);arm.lowerLength=length(arm.hand-arm.elbow);
        arm.pole=arm.elbow;input.authoredHands[k]={arm.hand,rotationExp({.1,.2, k?.3:-.3}),1};
    }
    input.authoredWeapon={{0,1.05,-.5},rotationExp({.12,.08,.03}),1.1};
    return input;
}
void moveBody(wp::Input& input,Quat rotation,Vec3 translation) {
    Vec3 pivot={0,1.2,0};
    for(auto& arm:input.arms) {
        arm.shoulder=pivot+rotate(rotation,arm.shoulder-pivot)+translation;
        arm.elbow=pivot+rotate(rotation,arm.elbow-pivot)+translation;
        arm.hand=pivot+rotate(rotation,arm.hand-pivot)+translation;
        arm.pole=pivot+rotate(rotation,arm.pole-pivot)+translation;
        arm.previousBend=rotate(rotation,arm.previousBend);
    }
}
int main() {
    for(double yaw:{-.15,0.,.15})for(double shift:{-.025,0.,.025}) {
        auto input=fixture();moveBody(input,rotationExp({.05,yaw,-.04}),{shift,-.03,.015});
        auto result=wp::solve(input);check(result.valid,"translated/rotated shoulders preserve reachable two-hand grip");
        Vec3 endpoints[2]{};
        for(unsigned k=0;k<2;++k) {
            const auto& arm=input.arms[k];const auto& corrected=result.arms[k];
            Vec3 elbow=arm.shoulder+rotate(corrected.upperSwing,arm.elbow-arm.shoulder);
            Vec3 intermediate=arm.shoulder+rotate(corrected.upperSwing,arm.hand-arm.shoulder);
            endpoints[k]=elbow+rotate(corrected.lowerSwing,intermediate-elbow);
            check(near(endpoints[k],input.authoredHands[k].position),"actual sequential rotations reach authored hand target");
            check(std::abs(length(elbow-arm.shoulder)-arm.upperLength)<1e-9,"upper arm length preserved");
            check(std::abs(length(endpoints[k]-elbow)-arm.lowerLength)<1e-9,"forearm length preserved");
            for(Vec3 axis:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}})
                check(near(rotate(corrected.handTarget.rotation,axis),rotate(input.authoredHands[k].rotation,axis)),"authored hand orientation preserves aim axes");
            check(corrected.handTarget.scale==input.authoredHands[k].scale,"hand scale target preserved");
        }
        check(near(endpoints[1]-endpoints[0],input.authoredHands[1].position-input.authoredHands[0].position),"relative two-handed grip remains fixed");
        check(result.weaponPresent&&near(result.weapon.position,input.authoredWeapon.position)&&result.weapon.scale==1.1,"separate weapon attachment target retained");
        for(Vec3 axis:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}})
            check(near(rotate(result.weapon.rotation,axis),rotate(input.authoredWeapon.rotation,axis)),"weapon aim axes unchanged");
    }
    auto input=fixture();
    auto quantize=[](Vec3 p){return Vec3{double(float(p.x*70))/70,double(float(p.y*70))/70,double(float(p.z*70))/70};};
    Vec3 distant={1000,0,-900};
    for(unsigned k=0;k<2;++k) {
        auto& arm=input.arms[k];
        arm.shoulder=quantize(arm.shoulder+distant);arm.elbow=quantize(arm.elbow+distant);
        arm.hand=quantize(arm.hand+distant);arm.pole=quantize(arm.pole+distant);
        input.authoredHands[k].position=arm.hand;
    }
    input.authoredWeapon.position=input.authoredWeapon.position+distant;
    auto quantized=wp::solve(input);
    check(quantized.valid,"large-world float quantization preserves reachable grip");
    for(unsigned k=0;k<2;++k)check(near(quantized.arms[k].pose.end,input.authoredHands[k].position),"quantized chain ends on authored hand target");
    input=fixture();
    auto& unreachable=input.arms[1];unreachable.shoulder.x+=3;unreachable.elbow.x+=3;unreachable.hand.x+=3;unreachable.pole.x+=3;
    auto result=wp::solve(input);
    check(!result.valid&&result.failure==wp::Failure::unreachable&&result.failedArm==1,"one unreachable hand rejects complete body adjustment");
    check(result.arms[0].pose.status==SolveStatus::invalid,"failure returns no partially valid first-arm correction");
    check(finite(result.arms[0].pose.end)&&finite(result.arms[1].pose.end),"failure output remains finite");
    input=fixture();input.arms[0].upperLength*=2;result=wp::solve(input);
    check(!result.valid&&result.failure==wp::Failure::invalidInput,"inconsistent bind lengths rejected rather than stretched");
    input=fixture();input.authoredHands[0].position.x=std::numeric_limits<double>::quiet_NaN();
    check(!wp::solve(input).valid,"nonfinite hand target rejected");
    input=fixture();input.authoredWeapon.rotation={0,0,0,0};
    check(!wp::solve(input).valid,"invalid weapon orientation rejected");
    input.weaponPresent=false;
    check(wp::solve(input).valid,"optional absent attachment does not invalidate valid arms");
    std::puts("Weapon grip reach, sequential rotation, arm length, aim orientation and all-or-nothing fallback tests passed");
}
