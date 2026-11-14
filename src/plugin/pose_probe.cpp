#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include "pose_probe.hpp"
#include "probe_math.hpp"

namespace fpa::probe {
namespace {
// Runtime layout observations; see docs/pose-probe.md for evidence and provenance.
struct Transform { Matrix rotation; float position[3]; float scale; };
struct Object {
    void** vtable;
    std::uint32_t refs;
    const char* name;
    unsigned char reserved0[0x0C];
    Object* parent;
    void* collision;
    unsigned char reserved1[0x14];
    Transform local;
    Transform world;
};
static_assert(offsetof(Object, parent) == 0x18);
static_assert(offsetof(Object, local) == 0x34);
static_assert(offsetof(Object, world) == 0x68);
static_assert(sizeof(Object) == 0x9C);
constexpr std::uintptr_t tableAddress = 0xE213CC;
constexpr std::uintptr_t originalAddress = 0x8330A0;
constexpr std::uintptr_t playerAddress = 0x107A104;
using Update = void(__thiscall*)(Object*);
Update original = nullptr;
std::atomic_flag busy = ATOMIC_FLAG_INIT;
std::uintptr_t lastRoot = 0;
bool lastActive = false, lastDump = false;
unsigned long samples = 0;
std::uint64_t lastReport = 0;
wchar_t logPath[MAX_PATH]{};

void report(const char* text) noexcept {
    FILE* file = nullptr;
    if (_wfopen_s(&file, logPath, L"a") != 0 || !file) return;
    fprintf(file, "tick=%llu pid=%lu thread=%lu %s\n", GetTickCount64(),
        GetCurrentProcessId(), GetCurrentThreadId(), text);
    fclose(file);
}

// No skeleton pointer is retained between callbacks. Ownership is rechecked
// against the current player render root on the engine's update thread.
Object* playerRoot(Object* bone) noexcept {
    __try {
        auto player = *reinterpret_cast<unsigned char**>(playerAddress);
        if (!player || *reinterpret_cast<std::uint32_t*>(player + 0x0C) != 0x14)
            return nullptr;
        if (!*reinterpret_cast<void**>(player + 0x3C)) return nullptr;
        if (*reinterpret_cast<std::uint32_t*>(player + 0xFC) != 0) return nullptr;
        auto loaded = *reinterpret_cast<unsigned char**>(player + 0x5C);
        if (!loaded) return nullptr;
        auto root = *reinterpret_cast<Object**>(loaded + 0x14);
        if (!root) return nullptr;
        auto cursor = bone;
        for (unsigned depth = 0; cursor && depth < 64; ++depth) {
            if (cursor == root) return root;
            cursor = cursor->parent;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    return nullptr;
}

bool target(Object* object) noexcept {
    __try {
        return object && object->name
            && strcmp(object->name, "Bip01 L Calf") == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void snapshot(Object* bone, Object* root, bool active) noexcept {
    char line[512]{};
    sprintf_s(line, "sample=%lu active=%d root=%p bone=%p name=%s local=(%.3f %.3f %.3f) world=(%.3f %.3f %.3f) scale=%.4f",
        samples, active, root, bone, bone->name,
        bone->local.position[0], bone->local.position[1], bone->local.position[2],
        bone->world.position[0], bone->world.position[1], bone->world.position[2], bone->world.scale);
    report(line);
    auto cursor = bone;
    for (unsigned depth = 0; cursor && depth < 32; ++depth) {
        sprintf_s(line, "parent[%u]=%p name=%.100s vtable=%p", depth, cursor,
            cursor->name ? cursor->name : "<unnamed>", cursor->vtable);
        report(line);
        if (cursor == root) break;
        cursor = cursor->parent;
    }
}

void __fastcall updateHook(Object* object, void*) noexcept {
    if (!target(object)) { original(object); return; }
    auto root = playerRoot(object);
    if (!root || busy.test_and_set(std::memory_order_acquire)) {
        original(object);
        return;
    }
    ++samples;
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    const bool focused = foregroundPid == GetCurrentProcessId();
    const bool active = focused && (GetAsyncKeyState(VK_F6) & 0x8000)
        && validRotation(object->local.rotation);
    const bool dump = focused && (GetAsyncKeyState(VK_F7) & 0x8000);
    const bool changed = lastRoot != reinterpret_cast<std::uintptr_t>(root) || active != lastActive;
    const Matrix baseRotation = object->local.rotation;
    if (active) {
        withCorrection(object->local.rotation, 0.261799388f,
            [&] { original(object); }); // 15 degrees; local pose restored immediately.
    } else {
        original(object);
    }
    if (changed || (dump && !lastDump)) {
        snapshot(object, root, active);
        char result[256]{};
        sprintf_s(result, "pose-check localRestored=%d worldRotationValid=%d worldRotationRow0=(%.6f %.6f %.6f)",
            memcmp(&baseRotation, &object->local.rotation, sizeof(Matrix)) == 0,
            validRotation(object->world.rotation), object->world.rotation.m[0][0],
            object->world.rotation.m[0][1], object->world.rotation.m[0][2]);
        report(result);
        report(active ? "F6 held: temporary 15-degree calf rotation" : "F6 released: base animation passes through");
    }
    if (GetTickCount64() - lastReport > 5000) {
        char line[160]{};
        sprintf_s(line, "heartbeat samples=%lu active=%d localRestored=1", samples, active);
        report(line);
        lastReport = GetTickCount64();
    }
    lastRoot = reinterpret_cast<std::uintptr_t>(root);
    lastActive = active;
    lastDump = dump;
    busy.clear(std::memory_order_release);
}
}

bool install() noexcept {
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", logPath, MAX_PATH);
    if (!length || length >= MAX_PATH - 80) return false;
    wcscat_s(logPath, L"\\FalloutProceduralAnimation");
    CreateDirectoryW(logPath, nullptr);
    wcscat_s(logPath, L"\\pose-probe.log");
    auto module = GetModuleHandleW(nullptr);
    if (module != GetModuleHandleW(L"Fallout3.exe")
        || reinterpret_cast<std::uintptr_t>(module) != 0x400000) {
        report("Hook rejected: host is not the supported Fallout3 executable");
        return false;
    }
    auto base = reinterpret_cast<unsigned char*>(module);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != 0x4A40F18B
        || nt->OptionalHeader.SizeOfImage != 0xF6C000) {
        report("Hook rejected: executable header mismatch");
        return false;
    }
    auto slot = reinterpret_cast<void**>(tableAddress + 46 * sizeof(void*));
    const unsigned char signature[] = {0x83,0xEC,0x34,0x56,0x57,0x8B,0xF9,0x8B,0x47,0x18,0x85,0xC0,0x74,0x41};
    if (*slot != reinterpret_cast<void*>(0x833110)
        || memcmp(reinterpret_cast<void*>(originalAddress), signature, sizeof(signature))) {
        report("Hook rejected: transform function or NiNode vtable changed");
        return false;
    }
    // The first five bytes are three complete instructions, with no relative
    // operands: sub esp,34h; push esi; push edi. Preserve them in the trampoline.
    auto trampoline = static_cast<unsigned char*>(VirtualAlloc(nullptr, 10, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!trampoline) return false;
    memcpy(trampoline, signature, 5);
    trampoline[5] = 0xE9;
    const auto back = static_cast<std::uint32_t>(originalAddress + 5 - reinterpret_cast<std::uintptr_t>(trampoline + 10));
    memcpy(trampoline + 6, &back, 4);
    DWORD protection = 0;
    if (!VirtualProtect(trampoline, 10, PAGE_EXECUTE_READ, &protection)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    original = reinterpret_cast<Update>(trampoline);
    auto entry = reinterpret_cast<unsigned char*>(originalAddress);
    if (!VirtualProtect(entry, 5, PAGE_EXECUTE_READWRITE, &protection)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        original = nullptr;
        return false;
    }
    const auto displacement = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&updateHook) - originalAddress - 5);
    entry[0] = 0xE9;
    memcpy(entry + 1, &displacement, 4);
    DWORD unused = 0;
    VirtualProtect(entry, 5, protection, &unused);
    FlushInstructionCache(GetCurrentProcess(), trampoline, 10);
    FlushInstructionCache(GetCurrentProcess(), entry, 5);
    report("Installed transform calculation probe at 008330A0; player left calf only; HOLD F6 to rotate, F7 to log ancestry; disabled by default");
    return true;
}
}
