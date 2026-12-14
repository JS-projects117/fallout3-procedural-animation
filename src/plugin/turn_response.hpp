#pragma once
#include <algorithm>
#include <cmath>

namespace fpa {
struct TurnResponse {
    unsigned session{};
    double time{-1}, yaw{}, lead{};
    double update(unsigned currentSession, double now, double facing) {
        const double dt = now - time;
        if (session != currentSession || time < 0 || dt < 0 || dt > .1) {
            lead = 0;
        } else if (dt > 0) {
            const double rate = std::remainder(facing - yaw, 6.283185307179586) / dt;
            // Compensate a short part of the controller's heading response only during rapid turns.
            const double fast = std::max(0., std::abs(rate) - 1.5);
            const double target = std::copysign(std::min(.18, .035 * fast), rate);
            lead += (target - lead) * -std::expm1(-dt * 32.);
        } else {
            return lead;
        }
        time = now;
        yaw = facing;
        session = currentSession;
        return lead;
    }
};
}
