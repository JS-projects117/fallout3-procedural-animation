#pragma once
#include "fpa/core.hpp"
#include <cstdint>

namespace fpa::binding {struct Owner;}
namespace fpa::movement {
struct Telemetry {
    bool installed{}, enabled{}, active{}, valid{};
    // Requested and filtered horizontal WORLD velocities, core axes, m/s.
    Vec3 desiredVelocity{}, outputVelocity{};
    std::uint64_t calls{}, corrected{}, bypassed{};
    const char* reason{"not installed"};
};

// Requires the supported Fallout host. Installation never changes any game setting.
bool install() noexcept;
// The whole-body F8 toggle should call this. INI Enabled=0 always wins.
void setEnabled(bool enabled) noexcept;
// Signal a discontinuity (load, teleport, etc.) without removing the hook.
void reset() noexcept;
// Publish copied NPC support/policy only on the installation/main thread.
// Call after native update and live owner revalidation, before procedural edits.
void observeNpc(const binding::Owner& owner) noexcept;
// Query from the same game update thread as the pose adapter.
Telemetry telemetry() noexcept;
// Optional bounded game-only diagnostic interface.
void testControlTick() noexcept;
}
