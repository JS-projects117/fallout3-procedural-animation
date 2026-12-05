#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

// Diagnostic-only, Fallout 3 1.7.0.3 player movement control interception.
// Install on the game thread before enabling the provider. No desktop input,
// DirectInput buffer, FOSE tap queue, actor displacement, or animation is written.
namespace fpa::game_test::input {
struct Sample {
    unsigned direction{}; // 0 forward, 1 backward, 2 left, 3 right
    ULONGLONG started{}, deadline{};
};
// False means preserve the original engine query, including its edge semantics.
// On false, result is untouched so callers cannot confuse fallback with key-up.
inline bool resolve(bool active, const Sample& sample, ULONGLONG now,
                    unsigned control, unsigned mode, int& result) noexcept {
    if (!active || control >= 4 || mode >= 2 || sample.direction >= 4 ||
        sample.started > now || now >= sample.deadline ||
        sample.deadline <= sample.started || sample.deadline - sample.started > 5000)
        return false;
    result = mode == 0 && control == sample.direction ? 1 : 0;
    return true;
}
// Return false whenever testing is inactive, menus/loading are present, the
// player is invalid, or the caller is not the authorized game update thread.
using Provider = bool (*)(Sample&) noexcept;
using Query = int (__thiscall*)(void*, unsigned, unsigned);
inline constexpr std::uintptr_t queryAddress = 0xBE97A0;
inline constexpr std::uintptr_t sites[] = {
    0x78990E, 0x78991B, 0x789963, 0x789971,
    0x7899B9, 0x7899C7, 0x789A0F, 0x789A1D
};
inline Provider provider{};
inline bool installed{};
inline unsigned long long queryCount{}, syntheticCount{};
inline ULONGLONG lastQueryTick{}, lastSyntheticTick{};
inline unsigned char originalBytes[8][5]{}, replacementBytes[8][5]{};

inline int __fastcall query(void* object, void*, unsigned control, unsigned mode) noexcept {
    ++queryCount;
    lastQueryTick = GetTickCount64();
    Sample sample{};
    const bool active = provider && control < 4 && mode < 2 && provider(sample);
    // The provider may process a stop command or perform mailbox I/O. Check the
    // lease against time after it returns, never against stale entry time.
    const auto now = GetTickCount64();
    int result{};
    if (resolve(active, sample, now, control, mode, result)) {
        ++syntheticCount;
        lastSyntheticTick = now;
        // Native player code tests rising edge (1) followed by held (0).
        // Held-only controls avoid repeated edges during a sustained test.
        return result;
    }
    return reinterpret_cast<Query>(queryAddress)(object, control, mode);
}

inline bool matches(std::uintptr_t address, const void* expected, SIZE_T size) noexcept {
    unsigned char actual[32]{};
    SIZE_T read{};
    return size <= sizeof(actual) &&
        ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), actual, size, &read) &&
        read == size && std::memcmp(actual, expected, size) == 0;
}

inline bool install(Provider callback) noexcept {
    if (installed) return provider == callback;
    if (!callback || sizeof(void*) != 4) return false;
    constexpr unsigned char querySignature[] = {0x51,0x53,0x8B,0x5C,0x24,0x0C,0x83,0xFB,0x1C,0x56,0x8B,0xF1};
    constexpr unsigned char keySignature[] = {0x8B,0x54,0x24,0x08,0x56,0x33,0xF6,0x83,0xFA,0x03,0x0F,0x87};
    constexpr std::uint32_t modeTargets[] = {0xBE8427,0xBE8440,0xBE8463,0xBE8486};
    if (!matches(queryAddress, querySignature, sizeof(querySignature)) ||
        !matches(0xBE8410, keySignature, sizeof(keySignature)) ||
        !matches(0xBE84A8, modeTargets, sizeof(modeTargets))) return false;
    for (unsigned i = 0; i < 8; ++i) {
        originalBytes[i][0] = replacementBytes[i][0] = 0xE8;
        auto oldOffset = static_cast<std::int32_t>(queryAddress - sites[i] - 5);
        auto newOffset = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&query) - sites[i] - 5);
        std::memcpy(originalBytes[i] + 1, &oldOffset, 4);
        std::memcpy(replacementBytes[i] + 1, &newOffset, 4);
        if (!matches(sites[i], originalBytes[i], 5)) return false;
    }
    // All eight sites are on one page. Acquire protection before any mutation;
    // no partial install can result from a later per-site protection failure.
    auto page = reinterpret_cast<void*>(0x789000);
    DWORD previous{};
    if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READWRITE, &previous)) return false;
    provider = callback;
    for (unsigned i = 0; i < 8; ++i)
        std::memcpy(reinterpret_cast<void*>(sites[i]), replacementBytes[i], 5);
    if (!FlushInstructionCache(GetCurrentProcess(), page, 0x1000)) {
        for (unsigned i = 0; i < 8; ++i)
            std::memcpy(reinterpret_cast<void*>(sites[i]), originalBytes[i], 5);
        FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
        provider = nullptr;
        DWORD ignored{};
        VirtualProtect(page, 0x1000, previous, &ignored);
        return false;
    }
    DWORD ignored{};
    if (!VirtualProtect(page, 0x1000, previous, &ignored)) {
        for (unsigned i = 0; i < 8; ++i)
            std::memcpy(reinterpret_cast<void*>(sites[i]), originalBytes[i], 5);
        FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
        VirtualProtect(page, 0x1000, previous, &ignored);
        provider = nullptr;
        return false;
    }
    installed = true;
    return true;
}
} // namespace fpa::game_test::input
