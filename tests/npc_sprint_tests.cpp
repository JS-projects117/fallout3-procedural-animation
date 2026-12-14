#include "../src/plugin/npc_sprint.hpp"
#include <cstdio>
using namespace fpa::npc_sprint;
int main() {
    if (!forwardRun(0x201)) return 1;
    for (unsigned flags : {0x101u, 0x202u, 0x204u, 0x208u, 0x601u, 0u})
        if (forwardRun(flags)) return 2;
    Run run;
    for (unsigned t=0; t<=1200; t+=20) {
        const auto gain=run.scale(1, 7, t, true);
        if (t<=450 && gain!=1.f) return 3;
        if (t==800 && (gain<1.2f || gain>1.3f)) return 4;
        if (t>=1100 && gain!=1.45f) return 5;
    }
    if (run.scale(2, 7, 1220, true)!=1.f || run.scale(2, 7, 1800, true)!=1.f) return 6;
    if (run.scale(2, 7, 1820, false)!=1.f || run.scale(2, 7, 1840, true)!=1.f) return 7;
    std::puts("Sustained NPC running, native direction, interruption and identity checks passed");
}
