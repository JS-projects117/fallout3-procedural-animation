#pragma once
#include "fpa/locomotion.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
// Smooth accents on the holstered run. Change the swing gain once per weight
// transfer, so an uneven step carries through the arm without frame-to-frame jitter.
struct FistRunAccent {
    unsigned session{}, step{};
    int lead{};
    double time{-1}, gain[2]{1.,1.}, target[2]{1.,1.};
    void update(unsigned id,double now,double footLead) {
        const double dt=now-time;
        if (session!=id || time<0 || dt<0 || dt>.15) {
            *this={}; session=id; time=now; return;
        }
        if (dt==0) return;
        const int next=footLead>.09 ? 1 : footLead<-.09 ? -1 : lead;
        if (next && next!=lead) {
            lead=next;
            ++step;
            for (unsigned arm=0;arm<2;++arm) {
                unsigned bits=(step*2654435761u) ^ ((arm+1)*2246822519u);
                bits^=bits>>16; bits*=2246822519u; bits^=bits>>13;
                target[arm]=.72+.56*double(bits&255u)/255.;
            }
        }
        for (unsigned arm=0;arm<2;++arm)
            gain[arm]+=(target[arm]-gain[arm]) * -std::expm1(-dt*14.);
        time=now;
    }
};
// Signed foot separation follows the actual gait through starts, stops and direction changes.
struct ArmedStride {
    unsigned session{};
    const void* weapon{};
    double time{-1}, swing{}, lift{};
    double meanBend{}, chestY{}, nod{}, runWeight{};
    bool sampledBend{};
    Vec3 previousRoot{}, velocity{};
    void update(unsigned id, const void* form, double now, Vec3 root, Vec3 left, Vec3 right, double supportBend = -1.) {
        const double dt = now - time;
        if (id != session || form != weapon || time < 0 || dt < 0 || dt > .15 ||
            !finite(root) || !finite(left) || !finite(right) || length(root - previousRoot) > .75) {
            *this = {};
        } else if (dt > 0) {
            Vec3 measured = (root - previousRoot) * (1. / dt);
            measured.y = 0;
            velocity = velocity + (measured - velocity) * -std::expm1(-dt * 15.);
            const double speed = length(velocity);
            const double run = std::clamp((speed - 1.5) / 1.6, 0., 1.);
            const double separation = speed > .01 ? dot(left - right, velocity) / speed : 0.;
            const double blend = -std::expm1(-dt * 25.);
            runWeight += (run - runWeight) * blend;
            swing += (run * std::clamp(separation / .63, -1., 1.) - swing) * blend;
            // A planted leg shortens under load. Work in limb-length fractions so
            // stairs or a taller skeleton do not change the neutral chest height.
            double drop = 0.;
            if (supportBend >= 0. && std::isfinite(supportBend)) {
                if (!sampledBend) meanBend = supportBend;
                sampledBend = true;
                meanBend += (supportBend - meanBend) * -std::expm1(-dt * 4.);
                drop = run * std::clamp((supportBend - meanBend) * .32, -.026, .026);
            }
            chestY += (-drop - chestY) * blend;
            nod += (2.4 * chestY - nod) * -std::expm1(-dt * 18.);
            lift += (run * std::clamp((left.y - right.y) / .22, -1., 1.) - lift) * blend;
        }
        session = id; weapon = form; time = now; previousRoot = root;
    }
};
}
