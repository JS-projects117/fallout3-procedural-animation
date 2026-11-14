#include "../src/plugin/probe_math.hpp"
#include <cstdio>
#include <limits>
using namespace fpa::probe;
int main() {
    int failures = 0;
    auto check = [&](bool ok) { if (!ok) ++failures; };
    const Matrix identity{{{1,0,0},{0,1,0},{0,0,1}}};
    check(validRotation(identity));
    auto invalid = identity;
    invalid.m[0][0] = std::numeric_limits<float>::quiet_NaN();
    check(!validRotation(invalid));
    invalid = identity;
    invalid.m[0][0] = 2;
    check(!validRotation(invalid));
    invalid = identity;
    invalid.m[1][0] = 1; invalid.m[1][1] = 0;
    check(!validRotation(invalid));
    auto base = rotateLocalZ(identity, 0.7f);
    auto local = base;
    Matrix world{};
    for (int i = 0; i < 10000; ++i) {
        withCorrection(local, 0.261799388f, [&] { world = local; });
        check(memcmp(&local, &base, sizeof(base)) == 0);
        check(validRotation(world));
    }
    check(std::abs(world.m[1][1] - std::cos(0.7f + 0.261799388f)) < 0.00001f);
    check(memcmp(&world, &local, sizeof(local)) != 0);
    // Disabled update uses the untouched pose, no retained correction.
    world = local;
    check(memcmp(&world, &base, sizeof(base)) == 0);
    printf("Pose probe: %d failures; 10000 corrected updates restored exactly\n", failures);
    return failures ? 1 : 0;
}
