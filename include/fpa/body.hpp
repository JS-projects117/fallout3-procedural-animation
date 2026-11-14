#pragma once
#include "core.hpp"
#include <array>
namespace fpa {
struct Quat { double w{1}, x{}, y{}, z{}; };
Quat normalize(Quat q);
Quat operator*(Quat a, Quat b);
Quat inverse(Quat q);
Vec3 rotate(Quat q, Vec3 v);
Quat swing(Vec3 from, Vec3 to);
Quat blend(Quat a, Quat b, double weight);
Quat limit(Quat q, double radians);

enum class Action { unknown, idle, walk, run, sneak, weapon, scripted, airborne, ragdoll };
struct PolicyInput {
    Action action{Action::unknown};
    double confidence{};
    bool skeletonSupported{}, grounded{}, weaponLegsVerified{};
};
struct Weights { double feet{}, pelvis{}, torso{}, head{}, arms{}; };
Weights policy(const PolicyInput& input);

struct StanceState { bool initialized{}, planted{}; Vec3 previous{}; double stableTime{}; };
struct StanceInput {
    Vec3 ankle{};
    double groundDistance{}, dt{};
    bool eligible{}, support{}, reset{};
};
// World-space ankle speeds: acquire below .35m/s for 35ms, release above .8m/s.
bool stance(StanceState& state, const StanceInput& input);

struct PelvisLeg { Vec3 hip{}, target{}; double reach{}, weight{}; };
struct PelvisResult { double offset{}; bool conflict{}; };
PelvisResult pelvis(const std::array<PelvisLeg, 2>& legs, double maxOffset = .10);

struct BodyInput {
    PolicyInput policy{};
    Vec3 acceleration{}, supportNormal{0,1,0};
    double turnRate{}, dt{};
    bool reset{};
};
struct BodyState { Vec3 lean{}; double turn{}; };
struct BodyCorrection { Quat torso{}, head{}, leftArm{}, rightArm{}; Weights weights{}; };
// World-space additive swing; adapters conjugate by each current parent rotation.
// Does not replace authored joint twist or invent hand/grip targets.
BodyCorrection body(BodyState& state, const BodyInput& input);
} // namespace fpa
