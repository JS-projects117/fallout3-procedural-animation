#pragma once
#include "fpa/body.hpp"
namespace fpa::enhanced_camera {
// EC writes WorldRoot CameraNode (NiNode), not its NiCamera child.
// This parent rig frame is -Z forward, +Y up, +X right in core coordinates.
struct CameraFrame {
 Vec3 position{};Quat rotation{};double scale{1};unsigned long long tick{};
 void* player{};void* bodyRoot{};void* firstPersonRoot{};
 Vec3 bodyPosition{};Quat bodyRotation{};double bodyScale{1};
 Vec3 actorPosition{};double actorYaw{};bool valid{};
};
void setWeaponReferenceCapture(void(*callback)()) noexcept;
bool install() noexcept;
bool latestView(CameraFrame& output) noexcept;
}
