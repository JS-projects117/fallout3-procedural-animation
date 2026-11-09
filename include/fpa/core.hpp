#pragma once
#include <cstdint>

namespace fpa {
// Right-handed, +Y up, metres, seconds. Adapter converts ALL engine inputs.
struct Vec3 { double x{}, y{}, z{}; };
Vec3 operator+(Vec3 a, Vec3 b);
Vec3 operator-(Vec3 a, Vec3 b);
Vec3 operator*(Vec3 a, double s);
double dot(Vec3 a, Vec3 b);
double length(Vec3 a);
bool finite(Vec3 a);

enum class SolveStatus { solved, clamped, invalid };
struct LimbInput {
    Vec3 root, target, pole; // Pole is a position, not a direction.
    double upper{1}, lower{1};
    Vec3 previousBend{}; // Optional direction for singular pole configurations.
    Vec3 fallbackDirection{0, -1, 0}; // Used at coincident root/target.
};
struct LimbSolution {
    SolveStatus status{SolveStatus::invalid};
    Vec3 joint{}, end{}, bend{};
};
LimbSolution solveTwoBone(const LimbInput& input);

enum class ContactPhase { free, planted, releasing };
struct ContactSample {
    bool hit{};
    Vec3 point{}, normal{0, 1, 0};
    std::uint64_t supportId{};
};
struct FootConfig {
    double fadeInSeconds{0.10}, fadeOutSeconds{0.12};
    double maxReach{1.0}, minUpDot{0.5};
};
struct FootInput {
    double dt{};
    Vec3 root{};
    bool eligible{}, stance{}, reset{};
    // While planted this must validate the OLD anchor, not a new probe location.
    bool anchorSupported{};
    ContactSample candidate{};
};
struct FootState {
    ContactPhase phase{ContactPhase::free};
    Vec3 target{}, normal{0, 1, 0};
    std::uint64_t supportId{};
    double weight{};
};
// Returns false and clears state on invalid numeric input/configuration.
// reset also clears state, without acquiring a new contact in the same frame.
bool updateFoot(FootState& state, const FootInput& input, const FootConfig& config = {});

// Engine boundary: one adapter-owned instance per actor and skeleton generation.
// No engine pointers, native bone names, or memory layouts cross this boundary.
struct LegFrame {
    Vec3 hip{}, knee{}, ankle{}, pole{}; // Base animation pose in core world space.
    double upperLength{}, lowerLength{};
    FootInput contact{};
};
struct LegCorrection {
    LimbSolution pose{};
    double weight{}; // Adapter blends with base pose; zero means leave it untouched.
};
LegCorrection solveLeg(const LegFrame& frame, FootState& state,
                       Vec3& previousBend, const FootConfig& config = {});
} // namespace fpa
