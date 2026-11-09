#include "fpa/core.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
Vec3 operator*(Vec3 a, double s) { return {a.x*s, a.y*s, a.z*s}; }
double dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double length(Vec3 a) { return std::hypot(a.x, a.y, a.z); }
bool finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
namespace {
bool positive(double x) { return std::isfinite(x) && x > 0; }
Vec3 perpendicular(Vec3 v, Vec3 axis) { return v-axis*dot(v, axis); }
Vec3 unit(Vec3 v) { return v*(1.0/length(v)); }
}
LimbSolution solveTwoBone(const LimbInput& i) {
    if (!finite(i.root) || !finite(i.target) || !finite(i.pole) ||
        !finite(i.previousBend) || !finite(i.fallbackDirection) ||
        !positive(i.upper) || !positive(i.lower)) return {};
    const double scale = std::max(i.upper, i.lower);
    const double u = i.upper/scale, l = i.lower/scale;
    // Reject proportions beyond the supported numerical conditioning range.
    if (std::min(u,l) < 1e-8) return {};
    const Vec3 delta = i.target-i.root;
    const double requested = length(delta);
    if (!std::isfinite(requested)) return {};
    Vec3 direction = requested > scale*1e-10 ? unit(delta) : i.fallbackDirection;
    if (!finite(direction) || !positive(length(direction))) return {};
    direction = unit(direction);
    // Interior reach avoids fully folded/straight singularities.
    const double margin = std::min(u,l)*1e-7;
    const double wanted = requested/scale;
    const double d = std::clamp(wanted, std::abs(u-l)+margin, u+l-margin);
    Vec3 bend = perpendicular((i.pole-i.root)*(1.0/scale), direction);
    if (!finite(bend)) return {};
    if (length(bend) < 1e-7) bend = perpendicular(i.previousBend, direction);
    if (length(bend) < 1e-7) {
        // Deterministic last resort; callers should supply a transformed bend hint.
        const Vec3 axis = std::abs(direction.y) < 0.9 ? Vec3{0,1,0} : Vec3{1,0,0};
        bend = perpendicular(axis, direction);
    }
    bend = unit(bend);
    const double along = (u*u-l*l+d*d)/(2*d);
    const double height = std::sqrt(std::max(0.0, u*u-along*along));
    LimbSolution out;
    out.status = d == wanted ? SolveStatus::solved : SolveStatus::clamped;
    out.joint = i.root + direction*(along*scale) + bend*(height*scale);
    out.end = i.root + direction*(d*scale);
    out.bend = bend;
    if (!finite(out.joint) || !finite(out.end)) return {};
    return out;
}

bool updateFoot(FootState& s, const FootInput& i, const FootConfig& c) {
    if (!std::isfinite(i.dt) || i.dt < 0 || !finite(i.root) ||
        !positive(c.fadeInSeconds) || !positive(c.fadeOutSeconds) ||
        !positive(c.maxReach) || !std::isfinite(c.minUpDot) ||
        c.minUpDot < -1 || c.minUpDot > 1 || !finite(s.target) ||
        !finite(s.normal) || !std::isfinite(s.weight) || s.weight < 0 || s.weight > 1 ||
        (i.candidate.hit && (!finite(i.candidate.point) || !finite(i.candidate.normal) ||
                             !positive(length(i.candidate.normal))))) {
        s = {}; return false;
    }
    if (i.reset) { s = {}; return true; }
    // A paused update must not acquire/release contacts.
    if (i.dt == 0) return true;
    if (s.phase == ContactPhase::planted &&
        (!i.eligible || !i.stance || !i.anchorSupported ||
         length(s.target-i.root) > c.maxReach)) s.phase = ContactPhase::releasing;
    if (s.phase == ContactPhase::releasing) {
        s.weight = std::max(0.0, s.weight-i.dt/c.fadeOutSeconds);
        if (s.weight == 0) s = {};
        return true; // No target switching partway through a release.
    }
    if (s.phase == ContactPhase::free && i.eligible && i.stance && i.candidate.hit &&
        length(i.candidate.point-i.root) <= c.maxReach) {
        const Vec3 normal = unit(i.candidate.normal);
        if (normal.y >= c.minUpDot) {
            s.phase = ContactPhase::planted;
            s.target = i.candidate.point;
            s.normal = normal;
            s.supportId = i.candidate.supportId;
        }
    }
    if (s.phase == ContactPhase::planted)
        s.weight = std::min(1.0, s.weight+i.dt/c.fadeInSeconds);
    return true;
}

LegCorrection solveLeg(const LegFrame& f, FootState& state, Vec3& previousBend,
                       const FootConfig& config) {
    FootInput input = f.contact;
    input.root = f.hip;
    if (input.reset) previousBend = {};
    if (!updateFoot(state, input, config) || state.weight == 0) return {};
    LimbInput limb{f.hip, state.target, f.pole, f.upperLength, f.lowerLength,
                   previousBend, f.ankle-f.hip};
    auto pose = solveTwoBone(limb);
    if (pose.status == SolveStatus::invalid) { state = {}; previousBend = {}; return {}; }
    previousBend = pose.bend;
    return {pose, state.weight};
}
} // namespace fpa
