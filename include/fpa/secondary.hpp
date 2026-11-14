#pragma once
#include "body.hpp"

namespace fpa::secondary {
// Each articulated joint owns its own state. Quaternions and torque are in the
// current PARENT basis, not world coordinates. No translation or bone scale changes.
struct Config {
    double frequencyHz{3.0};
    double dampingRatio{.85};
    double maxLag{.20}; // radians; hard bound relative to the current authored pose
    double maxAngularSpeed{12.}; // radians/sec, free spring motion (not authored motion)
};
struct Input {
    Quat authored{};
    // Optional angular acceleration, rad/sec^2, in parent axes. Zero means the
    // authored pose is the muscle-supported equilibrium: no automatic gravity sag.
    Vec3 accelerationTorque{};
    double dt{};
    bool reset{};
};
struct State {
    bool initialized{};
    Quat previousBase{}, output{};
    Vec3 angularVelocity{};
};

// Re-express prior orientation/velocity in the NEW parent basis before one
// time-advancing update. basisDelta = inverse(newParentWorld)*oldParentWorld.
// Transporting previousBase as well preserves the old target's world orientation;
// update then sees the target move toward the new parent's authored pose.
// Do not repeat this for additional native passes of the same frame.
void transport(State& state,Quat basisDelta);

// Evaluate a frozen residual on fresh animation without advancing history.
Quat evaluate(const State& state,Quat authored,const Config& config={});
// Returns the complete parent-relative joint rotation, not an additive delta.
// Independently damped joints create overlapping action along head/arm chains.
// Large authored gestures remain authoritative through the maxLag constraint.
Quat update(State& state,const Input& input,const Config& config={});

// Optional torque construction for a caller with measured acceleration. Supply
// parent-relative segment and effective acceleration vectors. Gravity contributes
// only if explicitly included by the caller; parallel segment/force gives no torque.
Vec3 segmentTorque(Vec3 segment,Vec3 effectiveAcceleration,double response=.06);
}
