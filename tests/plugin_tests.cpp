#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
using UInt32 = std::uint32_t;
#include "fose/PluginAPI.h"
#include "fose_common/fose_version.h"

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    HMODULE dll = LoadLibraryA(argv[1]);
    if (!dll) { printf("LoadLibrary failed: %lu\n", GetLastError()); return 1; }
    auto query = reinterpret_cast<_FOSEPlugin_Query>(GetProcAddress(dll, "FOSEPlugin_Query"));
    auto load = reinterpret_cast<_FOSEPlugin_Load>(GetProcAddress(dll, "FOSEPlugin_Load"));
    int failures = 0;
    auto check = [&](bool success) { if (!success) ++failures; };
    check(query && load);
    if (query && load) {
        FOSEInterface api{};
        api.foseVersion = PACKED_FOSE_VERSION;
        api.runtimeVersion = FALLOUT_VERSION_1_7;
        PluginInfo info{};
        check(query(&api, &info));
        check(info.infoVersion == PluginInfo::kInfoVersion && info.version == 6);
        check(info.name && strcmp(info.name, "FalloutProceduralAnimation") == 0);
        // Valid FOSE metadata cannot authorize patching an unrelated process.
        check(!load(&api));
        check(!query(nullptr, &info));
        check(!query(&api, nullptr));
        check(!load(nullptr));
        api.isEditor = 1;
        check(!query(&api, &info) && !load(&api));
        api.isEditor = 0;
        api.runtimeVersion = MAKE_FALLOUT_VERSION(1, 7, 4);
        check(!query(&api, &info) && !load(&api));
        api.runtimeVersion = FALLOUT_VERSION_1_7;
        api.foseVersion = 0;
        check(!query(&api, &info) && !load(&api));
        api.foseVersion = MAKE_FALLOUT_VERSION(1, 1, 0);
        check(!query(&api, &info) && !load(&api));
    }
    FreeLibrary(dll);
    printf("Plugin DLL checks: %d failures (synthetic host, not Fallout validation)\n", failures);
    return failures ? 1 : 0;
}
