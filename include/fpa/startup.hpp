#pragma once

namespace fpa {
enum class StartupPhase { idle, starting, moving, stopping };
struct StartupInput {
    double measuredSpeed{}, intendedSpeed{}, dt{}; // metres/sec, metres/sec, seconds
    bool grounded{true}, reset{};
};
struct StartupState {
    StartupPhase phase{StartupPhase::idle};
    double weight{}, fromWeight{}, elapsed{}, travel{}, blockedTime{};
    bool initialized{}, hadIntent{};
};
struct StartupOutput {
    double poseWeight{1}; // Blend captured rest-local rotations -> authored pose.
    bool starting{}, stopping{}, captureRest{};
};
// Grounded pose-amplitude envelope, not playback-rate or phase synchronization.
// Caller owns captured rest LOCAL rotations. Do not replace that reference while
// starting/stopping; captureRest permits refresh only during settled rest.
// Startup needs >=.30s actual movement, travel, and achieved/intended speed.
// Directional clip IDs are deliberately absent: changing direction mid-stride
// cannot restart the envelope. Stop blend lasts .18s; retap preserves weight.
// Unknown/airborne/invalid input bypasses (weight 1) and clears history. A reset
// already in motion also bypasses, since no observed rest pose exists yet.
StartupOutput startup(StartupState& state,const StartupInput& input);
} // namespace fpa
