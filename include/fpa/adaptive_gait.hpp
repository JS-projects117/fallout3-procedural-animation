#pragma once
#include "gait.hpp"
#include "locomotion.hpp"

namespace fpa::adaptive {
// Observe the authored cycle; never generate an independent stepping clock.
// ground is a verified physical sample. Root is the actor controller position.
struct Input {
    Vec3 ankle{},toe{},root{},velocity{};
    ContactSample ground{},anchorGround{};
    double yaw{},legLength{.9},dt{};
    bool hasToe{},grounded{true},eligible{true},reset{};
};
struct State {
    GaitState cycle{};
    VecSpring correction{};
    Vec3 anchor{},previousRoot{};
    double anchorYaw{},supportWeight{};
    std::uint64_t supportId{};
    bool initialized{},locked{},canAcquire{true};
};
struct Output {
    Vec3 target{},correction{};
    GaitOutput cycle{};
    double supportWeight{};
    bool locked{},active{};
};
Output update(State&,const Input&);
} // namespace fpa::adaptive
