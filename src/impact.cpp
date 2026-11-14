#include "fpa/impact.hpp"
#include <algorithm>
#include <cmath>

namespace fpa::impact {
namespace {
constexpr double omega=22,velocityLimit=2.6;
constexpr double limits[regionCount]={.09,.075,.13,.13,.10,.10,.08,.12,.12,.10,.10,.08,.08,.06,.06,.07,.075};
bool valid(const State& s) {
    for(const auto& j:s.joints)if(!finite(j.value)||!finite(j.velocity))return false;
    return true;
}
Vec3 capped(Vec3 value,double limit) {
    double size=length(value);return size>limit?value*(limit/size):value;
}
void impulse(State& s,unsigned region,Vec3 axis,double amount) {
    s.joints[region].velocity=capped(s.joints[region].velocity+axis*amount,velocityLimit);
}
}
bool add(State& s,const Event& e) {
    if(!valid(s)){s={};return false;}
    const unsigned region=unsigned(e.region);
    double magnitude=length(e.directionLocal);
    if(region>=regionCount||!finite(e.directionLocal)||!std::isfinite(magnitude)
        ||magnitude<1e-6||!std::isfinite(e.strength)||e.strength<=0)return false;
    Vec3 direction=e.directionLocal*(1/magnitude);
    // Lever is the segment's longitudinal axis in the actor basis. Arm side
    // offsets contribute a small twist for flank impacts; direct axial hits
    // correctly produce less rotation, rather than inventing a random flinch.
    Vec3 lever{0,1,0};
    if(region==unsigned(Region::leftArm))lever={-.35,-1,0};
    if(region==unsigned(Region::rightArm))lever={.35,-1,0};
    if(region>=unsigned(Region::leftLeg))lever={0,-1,0};
    lever=lever*(1/length(lever));
    Vec3 axis{lever.y*direction.z-lever.z*direction.y,
        lever.z*direction.x-lever.x*direction.z,
        lever.x*direction.y-lever.y*direction.x};
    const double strength=std::min(e.strength,1.);
    impulse(s,region,axis,2.2*strength);
    if(region!=unsigned(Region::torso))impulse(s,unsigned(Region::torso),axis,.35*strength);
    return true;
}
Output update(State& s,double dt,bool eligible,bool reset) {
    Output out{};
    if(reset||!eligible||!valid(s)||!std::isfinite(dt)||dt<0||dt>.1){s={};return out;}
    for(unsigned j=0;j<regionCount;++j) {
        auto& joint=s.joints[j];
        spring(joint,{},omega,dt);
        double angle=length(joint.value);
        if(angle>limits[j]) {
            Vec3 axis=joint.value*(1/angle);joint.value=axis*limits[j];
            const double outward=dot(joint.velocity,axis);
            if(outward>0)joint.velocity=joint.velocity-axis*outward;
        }
        out.rotations[j]=rotationExp(joint.value);
        out.active=out.active||length(joint.value)>.0001||length(joint.velocity)>.002;
    }
    return out;
}
} // namespace fpa::impact
