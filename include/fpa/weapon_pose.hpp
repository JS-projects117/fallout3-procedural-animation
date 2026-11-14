#pragma once
#include "body.hpp"
#include <array>

namespace fpa::weapon_pose {
// Plain world-space data in the core convention: metres, +Y up. No engine
// pointers or inferred grip locations. The adapter captures authored targets
// BEFORE changing the pelvis/torso, then supplies the resulting arm chains.
struct Transform { Vec3 position{}; Quat rotation{}; double scale{1}; };
struct Arm {
    Vec3 shoulder{}, elbow{}, hand{};
    double upperLength{},lowerLength{};
    Vec3 pole{},previousBend{};
};
struct Input {
    std::array<Arm,2> arms{};
    std::array<Transform,2> authoredHands{};
    Transform authoredWeapon{};
    bool weaponPresent{true};
};
enum class Failure { none, invalidInput, unreachable, invalidSolve };
struct ArmResult {
    LimbSolution pose{};
    // Sequential WORLD swing deltas: upper at shoulder, then lower at elbow.
    // These preserve each bone's authored twist; do not replace bone rotations.
    Quat upperSwing{},lowerSwing{};
    Transform handTarget{};
};
struct Result {
    bool valid{};
    Failure failure{Failure::invalidInput};
    unsigned failedArm{2}; // 0/1 for a failed arm, 2 for non-arm/global input
    std::array<ArmResult,2> arms{};
    Transform weapon{};
    bool weaponPresent{};
};

// Transactional: either both hands can retain their authored world-space grip,
// or valid=false and the caller must revert/suppress parent-body corrections.
// Supplied lengths validate the chain; the solve uses its measured current
// lengths to tolerate native float-world quantization without stretching it.
// Restore each hand's authored orientation after the sequential arm swings;
// retain finger local rotations. Restore the weapon attachment separately,
// including its descendants, since it need not be parented beneath either hand.
// Native adapters should retain original engine transform bytes for exact restore.
Result solve(const Input& input);
}
