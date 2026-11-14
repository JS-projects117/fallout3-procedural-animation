#pragma once
#include "fpa/impact.hpp"
#include <cstdint>
namespace fpa::hit_events {
struct Event {
    impact::Region region{impact::Region::torso};
    Vec3 directionWorld{}; // core +Y up; source-to-impact estimate, not measured momentum
    double strength{};
    bool meleeStrike{}; // reaction delivered back to the attacker on a confirmed melee hit
    std::uint64_t serial{},timestampMs{};
    bool energy{};
    Vec3 pointWorld{}; // candidate HitData +0x38, core meters; validated against victim skeleton
    bool hasPoint{};
};
struct Telemetry {std::uint64_t calls{},queued{},consumed{},expired{},dropped{},faults{};bool installed{};
std::uint64_t rejected[8]{}; // target,base,missing,projectile,weapon,damage,region,direction
std::uint32_t lastProjectileTable{},lastWeaponKind{},lastLimb{},lastMissingMask{};float lastDamage{},lastArgumentDamage{};};
bool install() noexcept;
void setEnabled(bool enabled) noexcept;
void setMeleeEnabled(bool enabled) noexcept;
bool take(void* actor,std::uint32_t formId,Event& event) noexcept;
Telemetry telemetry() noexcept;
}
