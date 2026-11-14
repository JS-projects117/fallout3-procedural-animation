#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
using UInt32 = std::uint32_t;
#include "fose/PluginAPI.h"
#include "fose_common/fose_version.h"
#include "pose_probe.hpp"
#include "body_runtime.hpp"

static_assert(sizeof(void*) == 4, "Fallout 3 is a 32-bit process");
static_assert(sizeof(FOSEInterface) == 32, "Unexpected SDK ABI");

namespace {
// Logging is performed only from Query/Load, never under DllMain's loader lock.
void log(const char* text, const FOSEInterface* fose) noexcept {
    wchar_t directory[MAX_PATH]{};
    const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, MAX_PATH);
    if (count == 0 || count >= MAX_PATH - 80) return;
    wcscat_s(directory, L"\\FalloutProceduralAnimation");
    CreateDirectoryW(directory, nullptr);
    wcscat_s(directory, L"\\bootstrap.log");
    FILE* file = nullptr;
    if (_wfopen_s(&file, directory, L"a") != 0 || !file) return;
    SYSTEMTIME time{};
    GetSystemTime(&time);
    fprintf(file, "%04u-%02u-%02uT%02u:%02u:%02uZ pid=%lu %s FOSE=%u runtime=%08X editor=%u\n",
        time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
        GetCurrentProcessId(), text, fose ? fose->foseVersion : 0,
        fose ? fose->runtimeVersion : 0, fose ? fose->isEditor : 0);
    fclose(file);
}

bool compatible(const FOSEInterface* fose) noexcept {
    return fose && !fose->isEditor && fose->foseVersion >= PACKED_FOSE_VERSION
        && fose->runtimeVersion == FALLOUT_VERSION_1_7;
}
}

extern "C" __declspec(dllexport) bool FOSEPlugin_Query(
    const FOSEInterface* fose, PluginInfo* info) noexcept {
    if (!info) return false;
    info->infoVersion = PluginInfo::kInfoVersion;
    info->name = "FalloutProceduralAnimation";
    info->version = 6;
    const bool accepted = compatible(fose);
    log(accepted ? "Query accepted (procedural locomotion alpha v6)" : "Query rejected", fose);
    return accepted;
}

extern "C" __declspec(dllexport) bool FOSEPlugin_Load(const FOSEInterface* fose) noexcept {
    if (!compatible(fose)) {
        log("Load rejected", fose);
        return false;
    }
    if (!fpa::probe::install()) {
        log("Load rejected: pose hook validation failed", fose);
        return false;
    }
    if (!fpa::runtime::install()) {
        log("Body runtime rejected; calf diagnostic remains available", fose);
        return true;
    }
    log("Load succeeded; experimental whole-body runtime; F8 toggles, F6 calf diagnostic", fose);
    return true;
}
