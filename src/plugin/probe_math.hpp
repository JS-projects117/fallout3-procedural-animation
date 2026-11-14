#pragma once
#include <cmath>
#include <cstring>

namespace fpa::probe {
struct Matrix { float m[3][3]; };
// A rotation in the bone's local basis. Translation and scale are untouched.
inline Matrix rotateLocalZ(const Matrix& base, float radians) noexcept {
    Matrix result = base;
    const float c = std::cos(radians), s = std::sin(radians);
    for (int row = 0; row < 3; ++row) {
        result.m[row][0] = base.m[row][0] * c + base.m[row][1] * s;
        result.m[row][1] = base.m[row][1] * c - base.m[row][0] * s;
    }
    return result;
}
inline bool validRotation(const Matrix& value) noexcept {
    for (int row = 0; row < 3; ++row) {
        float norm = 0;
        for (float v : value.m[row]) {
            if (!std::isfinite(v)) return false;
            norm += v * v;
        }
        if (std::abs(norm - 1.f) > 0.02f) return false;
    }
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b) {
            float dot = 0;
            for (int i = 0; i < 3; ++i) dot += value.m[a][i] * value.m[b][i];
            if (std::abs(dot) > 0.02f) return false;
        }
    return true;
}
template<class Update>
inline void withCorrection(Matrix& local, float radians, Update update) {
    const Matrix base = local;
    local = rotateLocalZ(base, radians);
    update();
    // Exact restoration, including floating-point bit patterns; no inverse drift.
    local = base;
}
}
