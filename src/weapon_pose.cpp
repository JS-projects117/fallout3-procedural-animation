#include "fpa/weapon_pose.hpp"
#include <algorithm>
#include <cmath>

namespace fpa::weapon_pose {
namespace {
bool valid(Quat q) {
    if(!std::isfinite(q.w)||!std::isfinite(q.x)||!std::isfinite(q.y)||!std::isfinite(q.z))return false;
    // Authored transforms must already describe rotations. Do not silently
    // normalize a malformed target and report preservation of its aim axes.
    const double n=q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z;
    return std::isfinite(n)&&std::abs(n-1)<.002;
}
bool valid(const Transform& t) {return finite(t.position)&&valid(t.rotation)&&std::isfinite(t.scale)&&t.scale>0;}
bool positive(double v) {return std::isfinite(v)&&v>1e-6;}
Result fail(Failure reason,unsigned arm=2) {Result result{};result.failure=reason;result.failedArm=arm;return result;}
}

Result solve(const Input& input) {
    if(input.weaponPresent&&!valid(input.authoredWeapon))return fail(Failure::invalidInput);
    Result result{};
    for(unsigned k=0;k<2;++k) {
        const auto& arm=input.arms[k];const auto& target=input.authoredHands[k];
        if(!finite(arm.shoulder)||!finite(arm.elbow)||!finite(arm.hand)
            ||!finite(arm.pole)||!finite(arm.previousBend)||!positive(arm.upperLength)
            ||!positive(arm.lowerLength)||!valid(target))return fail(Failure::invalidInput,k);
        // Parent rotations/translations cannot change bone lengths. Reject
        // mismatched chains instead of stretching a hand into an apparent grip.
        const double scale=std::max(arm.upperLength,arm.lowerLength);
        const double chainTolerance=std::max(1e-5,scale*.002);
        const double measuredUpper=length(arm.elbow-arm.shoulder),measuredLower=length(arm.hand-arm.elbow);
        if(std::abs(measuredUpper-arm.upperLength)>chainTolerance
            ||std::abs(measuredLower-arm.lowerLength)>chainTolerance)return fail(Failure::invalidInput,k);
        const double reach=length(target.position-arm.shoulder);
        if(!std::isfinite(reach)||reach>measuredUpper+measuredLower
            ||reach<std::abs(measuredUpper-measuredLower))return fail(Failure::unreachable,k);
        // Native world coordinates are floats. After a rigid torso rotation,
        // their quantization can differ from the supplied prior-frame lengths by
        // a fraction of a millimetre. Solve the measured current segments so the
        // actual sequential swings preserve their lengths and hit the grip.
        auto pose=solveTwoBone({arm.shoulder,target.position,arm.pole,measuredUpper,measuredLower,
            arm.previousBend,arm.hand-arm.shoulder});
        const double endpointTolerance=std::max(1e-6,scale*1e-5);
        if(pose.status==SolveStatus::invalid||length(pose.end-target.position)>endpointTolerance)return fail(Failure::invalidSolve,k);
        Quat upper=swing(arm.elbow-arm.shoulder,pose.joint-arm.shoulder);
        Vec3 elbowAfterUpper=arm.shoulder+rotate(upper,arm.elbow-arm.shoulder);
        Vec3 handAfterUpper=arm.shoulder+rotate(upper,arm.hand-arm.shoulder);
        Quat lower=swing(handAfterUpper-elbowAfterUpper,pose.end-pose.joint);
        Vec3 achieved=elbowAfterUpper+rotate(lower,handAfterUpper-elbowAfterUpper);
        // Also validate the actual sequential swings, not just the ideal solve.
        // This catches inconsistent lengths at the adapter boundary.
        if(!valid(upper)||!valid(lower)||!finite(achieved)||length(achieved-target.position)>endpointTolerance)
            return fail(Failure::invalidSolve,k);
        result.arms[k]={pose,upper,lower,target};
    }
    result.valid=true;result.failure=Failure::none;
    result.weapon=input.authoredWeapon;result.weaponPresent=input.weaponPresent;
    return result;
}
}
