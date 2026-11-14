#pragma once
#include "core.hpp"

namespace fpa {
enum class GaitPhase { unknown, support, toeOff, swing, landing };
struct GaitInput {
    Vec3 ankle{}, toe{};
    ContactSample ground{}; // static support plane under this foot, before sole offset
    Vec3 actorVelocity{};
    double dt{};
    bool hasToe{}, grounded{true}, eligible{true}, reset{};
};
struct GaitConfig {
    double soleHeight{.045}, toeClearance{.015};
    double enterHeight{.075}, exitHeight{.14}, minUpDot{.65};
    double acquireSeconds{.025}, releaseSeconds{.025};
};
struct GaitState {
    bool initialized{}, hadToe{};
    Vec3 previousAnkle{}, previousToe{};
    double horizontalSpeed{}, verticalSpeed{}, toeVerticalSpeed{};
    double stableTime{}, releaseTime{}, contactWeight{}, supportHeight{};
    GaitPhase phase{GaitPhase::unknown};
};
struct GaitOutput {
    GaitPhase phase{GaitPhase::unknown};
    bool stance{};
    double contactWeight{}, horizontalSpeed{}, verticalSpeed{};
};
// Independent observed foot phases, never a fixed gait clock. Positive ankle
// heights are signed distances from the candidate support plane minus soleHeight.
// Toe-off releases the ankle anchor even while the toe remains near the ground,
// allowing heel lift. The caller must still validate OLD support anchors and
// enforce actual leg reach. contactWeight is a soft hint, not a second IK solver.
GaitOutput gait(GaitState& state,const GaitInput& input,const GaitConfig& config={});
} // namespace fpa
