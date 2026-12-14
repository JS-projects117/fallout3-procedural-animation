#pragma once
#include <algorithm>
#include <cstdint>

namespace fpa::npc_sprint {
inline bool forwardRun(unsigned flags) {
    return (flags & 0xF) == 1 && (flags & 0x700) == 0x200;
}
struct Run {
    std::uintptr_t actor{};
    unsigned form{};
    std::uint64_t start{}, last{};
    bool reported{};
    float scale(std::uintptr_t current, unsigned id, std::uint64_t now, bool eligible) {
        if (!eligible) { *this = {}; return 1.f; }
        if (actor != current || form != id || now < last || now - last > 200) {
            actor = current;
            form = id;
            start = now;
            reported = false;
        }
        last = now;
        const float ramp = std::clamp((float(now - start) - 450.f) / 650.f, 0.f, 1.f);
        return 1.f + .45f * ramp;
    }
};
}
