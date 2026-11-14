#pragma once
#include "core.hpp"
#include <array>
namespace fpa::step {
enum class Phase { support,lift,swing,landing };
struct Input {
    Vec3 root{},velocity{},forward{0,0,-1},right{1,0,0};
    std::array<Vec3,2> feet{};
    // Verified static support planes, optional. Points are ankle/sole-offset
    // support positions (same convention as projectLanding), not bare terrain.
    std::array<Vec3,2> groundPoints{},groundNormals{};
    std::array<bool,2> groundValid{};
    std::array<double,2> legLength{.9,.9},hipHeight{};
    double turnRate{},dt{};
    bool grounded{true},eligible{true},reset{},aiming{},continuous{};
};
struct State {
    bool continuous{},initialized{},moving{},firstStep{true},projected{},brakeAdjusted{},retargeted{};
    int swinging{-1}; unsigned next{};
    std::array<Vec3,2> anchors{},nominal{};
    std::array<double,2> legLength{.9,.9},width{},height{},horizontalReach{.585,.585};
    Vec3 previousRoot{},previousVelocity{},start{},landing{},startVelocity{},startAcceleration{};
    double elapsed{},carry{},duration{},lift{},travel{},blend{},retargetFromProgress{};
    std::array<double,2> supportYaw{};
    double facingYaw{},swingStartYaw{},swingEndYaw{};
};
struct Output {
    std::array<Vec3,2> targets{},landingTargets{},startTargets{};
    std::array<double,2> weights{},progress{};
    std::array<bool,2> swing{};
    std::array<Phase,2> phase{};
    bool active{};
    bool retargeted{}; // braking remainder began this update; reproject landing
    double retargetFromProgress{}; // old swing phase after this update's dt
};
// World metres/seconds, +Y up. Independent actor state; no engine gravity or
// locomotion displacement is altered. Reference feet establish stance width.
Output update(State&,const Input&);
Output evaluate(const State&);
// Call immediately after swing acquisition OR output.retargeted, then evaluate
// again. Contact is an ankle/sole-offset landing point. Horizontal endpoint is
// immutable within each path interval; braking may explicitly create a new C2
// interval. One bounded vertical projection per interval persists into stance.
bool projectLanding(State&,unsigned foot,Vec3 contact);
} // namespace fpa::step
