#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../src/plugin/game_test_input.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace fpa::game_test::input;
void check(bool value, const char* message) {
    if (!value) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
void fallback(bool active, Sample sample, ULONGLONG now, unsigned control, unsigned mode) {
    int result = 73;
    check(!resolve(active, sample, now, control, mode, result), "Expected original query fallback");
    check(result == 73, "Fallback must not fabricate a released key");
}
int main() {
    // Sustained direction is visible on every frame without repeated press edges.
    for (unsigned direction = 0; direction < 4; ++direction) {
        Sample sample{direction, 1000, 6000};
        for (ULONGLONG now = 1000; now < 6000; now += 37) {
            for (unsigned control = 0; control < 4; ++control) {
                int value = -1;
                check(resolve(true, sample, now, control, 0, value), "Valid lease must override held state");
                check(value == (direction == control ? 1 : 0), "Only requested direction may be held");
                check(resolve(true, sample, now, control, 1, value) && value == 0,
                      "Sustained movement must not create repeated press edges");
            }
        }
        fallback(true, sample, 999, direction, 0);
        fallback(true, sample, 6000, direction, 0);
        fallback(true, sample, 6001, direction, 0);
        // A stop/menu/disabled callback rejects the still-valid previous lease.
        fallback(false, sample, 2500, direction, 0);
        fallback(true, sample, 2500, direction, 2);
        fallback(true, sample, 2500, direction, 3);
        fallback(true, sample, 2500, 4, 0);
        fallback(true, sample, 2500, 0xFFFFFFFFu, 0);
        fallback(true, sample, 2500, direction, 0xFFFFFFFFu);
    }
    // Inclusive start, exclusive expiry; malformed leases never synthesize input.
    int value = -1;
    check(resolve(true, Sample{0, 10, 11}, 10, 0, 0, value) && value == 1, "One-ms lease start");
    fallback(true, Sample{0, 10, 11}, 11, 0, 0);
    fallback(true, Sample{0, 1000, 6001}, 1000, 0, 0);
    fallback(true, Sample{0, 1000, 1000}, 1000, 0, 0);
    fallback(true, Sample{0, 1000, 999}, 1000, 0, 0);
    fallback(true, Sample{4, 1000, 2000}, 1500, 0, 0);
    fallback(true, Sample{0, 0, std::numeric_limits<ULONGLONG>::max()}, 10, 0, 0);
    fallback(true, Sample{0, std::numeric_limits<ULONGLONG>::max() - 5, 4}, 0, 0, 0);
    // Replacement commands must not leave the previous direction held.
    check(resolve(true, Sample{3, 2000, 2100}, 2050, 0, 0, value) && value == 0, "Old direction released");
    check(resolve(true, Sample{3, 2000, 2100}, 2050, 3, 0, value) && value == 1, "Replacement direction held");
    std::puts("Native movement query lease and edge checks passed");
}
