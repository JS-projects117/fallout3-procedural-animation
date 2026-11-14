#pragma once
#include "locomotion.hpp"
#include <array>

namespace fpa::impact {
enum class Region : unsigned { torso,head,leftArm,rightArm,leftLeg,rightLeg,pelvis,leftForearm,rightForearm,leftHand,rightHand,leftCalf,rightCalf,leftFoot,rightFoot,neck,face,count };
constexpr unsigned regionCount=unsigned(Region::count);
struct Event {
    Region region{Region::torso};
    Vec3 directionLocal{}; // projectile travel direction in actor basis; normalized internally
    double strength{1}; // dimensionless visual severity, clamped to [0,1], NOT physical force
};
struct State { std::array<VecSpring,regionCount> joints{}; };
struct Output { std::array<Quat,regionCount> rotations{}; bool active{}; };
// Caller owns one State per actor identity and feeds each verified bullet event
// exactly once. No engine pointers, damage alteration, root motion or gravity
// integration. This is a small angular impulse, not simulated bullet momentum.
bool add(State& state,const Event& event);
// Radians and seconds. Evaluate additive rotations over current native pose;
// translate actor-basis axes into each joint's parent frame in the adapter.
// Native stagger/death/action exclusions must pass eligible=false to clear.
Output update(State& state,double dt,bool eligible=true,bool reset=false);
} // namespace fpa::impact
