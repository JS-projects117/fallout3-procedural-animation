#pragma once
#include "body.hpp"

namespace fpa {
// Exact critically damped springs. omega is angular frequency (rad/sec).
// Invalid inputs clear state; zero dt freezes it. No frame-rate-scaled lerps.
struct Spring { double value{}, velocity{}; };
struct VecSpring { Vec3 value{}, velocity{}; };
void spring(Spring& state, double target, double omega, double dt);
void spring(VecSpring& state, Vec3 target, double omega, double dt);

// Rotation vectors use a unit axis multiplied by the full rotation angle.
Vec3 rotationVector(Quat rotation);
Quat rotationExp(Vec3 vector);
struct RotationInertia {
    bool initialized{}, derivativePending{};
    Quat previousBase{}, output{};
    Vec3 angularVelocity{}, offset{}, offsetVelocity{};
};
// Evaluate the stored residual over a freshly evaluated authored base without
// advancing time or mutating history. Use for repeated native passes in one
// frame: freezing the spring must not freeze the engine's authored pose.
Quat evaluateInertia(const RotationInertia& state, Quat authoredLocal);
// Authored LOCAL rotation in the current parent's basis. Call after evaluating
// animation and before world FK/IK. Normal gait frames pass through; only clip
// transitions carry a decaying residual from the previous output. No bone
// translations/scales are interpolated, so the adapter preserves limb lengths.
Quat inertialize(RotationInertia& state, Quat authoredLocal, bool transition,
                 double dt, bool reset=false, double duration=.20);

// Signed direction relative to the supplied forward/right basis. authoredAngle
// describes the selected cardinal clip (forward=0, right=pi/2, back=pi).
// Slow/invalid movement produces no warp. Backward motion uses the backward clip
// instead of turning a forward clip through 180 degrees.
double directionWarp(Vec3 velocity, Vec3 forward, Vec3 right,
                     double authoredAngle, double limitRadians=.785398163397);

struct DynamicsInput {
    Vec3 velocity{}, acceleration{}; // measured world metres/sec and metres/sec²
    Vec3 forward{0,0,-1}, right{1,0,0};
    double turnRate{}, dt{};
    bool grounded{true}, reset{};
};
struct DynamicsConfig {
    double massKg{80}, gravity{9.81}, maxLean{.22}, maxCompression{.12};
};
struct DynamicsState {
    bool initialized{}, wasGrounded{true};
    double airTime{}, fastestFall{};
    VecSpring acceleration{}, lean{}, armLag{};
    Spring turn{}, compression{}, knee{};
};
struct DynamicsOutput {
    Quat torso{}, head{}, leftArm{}, rightArm{}; // additive WORLD rotations
    Vec3 pelvisOffset{}; // bounded weight shift and landing compression, metres
    double compression{}, kneeFlex{}, airTime{}; // kneeFlex in radians
    bool landed{}, tookOff{};
};
// Gravity is used for force/weight ratios and landing-energy response. The game
// remains authoritative for vertical velocity, jump impulses and collision.
DynamicsOutput dynamics(DynamicsState& state, const DynamicsInput& input,
                        const DynamicsConfig& config={});
} // namespace fpa
