# Windows bootstrap

Historical bootstrap milestone. For the current animation alpha, see
[whole-body-test.md](whole-body-test.md). The build instructions below still apply.

The first Windows target was a diagnostic FOSE DLL. It exported Query/Load,
rejected the editor and unsupported runtimes, and logged successful loading.
That initial milestone did not modify bones or install hooks; current builds do.
Only the English 1.7.0.3 runtime is accepted. FOSE SDK names that runtime
`FALLOUT_VERSION_1_7` (0x01070030).

## Build

Install Visual Studio Build Tools 2022 with the C++ workload, Windows SDK,
and C++ CMake tools. Download the official FOSE 1.2 beta 2 archive from
https://fose.silverlock.org/ and extract it under `out/downloads/`.
The SDK stays outside version control; no FOSE sources or binaries are redistributed.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-windows.ps1
```

Override `-FoseSdkRoot` if the SDK's `src/fose` directory lives elsewhere.
The script builds Win32 Release, runs the numerical and DLL-host tests, and stages
`out/package/Data/FOSE/Plugins/FalloutProceduralAnimation.dll`.
The DLL test uses a synthetic host and is not proof of loading in Fallout.

Copy the staged DLL into the game's corresponding Data/FOSE/Plugins directory.
Logs append to `%LOCALAPPDATA%/FalloutProceduralAnimation/bootstrap.log`.
Each line records UTC time and process ID so test-host and game sessions can be distinguished.
To disable the bootstrap, remove its DLL from the game's Plugins directory.

## Local compatibility preparation (2026-11-08)

Detected Steam GOTY at `C:/Program Files (x86)/Steam/steamapps/common/Fallout 3 goty`.
Original executable: 1.7.0.4, SHA256
`C3F97C2255FA041A851C17CF372D69AAADD8694E2DC4230BA556001BBFBD2F3E`.
The official FOSE page requires a downgrade for this Steam version.

Used the authors' https://github.com/c6-dev/FalloutAnniversaryPatcher source,
commit `cfffc7130ece6a4d1eea317aa1dd014b36880f60`, containing xdelta3 and
`patch_steam.vcdiff`. Verified the source SHA1 against Patcher.cpp, patched a copy,
then verified the output SHA1 against its expected value:
`2E57141A77A5AEE21518755EB32245663036EEF4`.
Installed output SHA256:
`03CF5ADA02FCF789FCF4639E05127D545FF3F69363B926709B8F0C3F8AD29107`.

The untouched game executable is backed up as `Fallout3.pre-fpa.exe` alongside
Fallout3.exe, with another copy under `out/downloads/Fallout3.original.exe`.
Official FOSE `fose_1_7.dll` and `fose_loader.exe` were installed in the game root.
Launch the patched `Fallout3.exe` directly: the Anniversary patch loads FOSE automatically.
To undo the compatibility patch with the game closed, copy `Fallout3.pre-fpa.exe`
over `Fallout3.exe`. This restores the original executable, not a FOSE-compatible one.

## Next engine milestone

Query and Load were confirmed from actual Fallout process 26220 at
2026-11-09 05:06:54 UTC after rebuilding the final version guard. FOSE's own log also reported the DLL loaded correctly.
MSVC Win32 Release passed all 195 numerical checks and the synthetic DLL-host
test. This validates plugin loading, not animation or gameplay stability.

Next investigate
read-only skeleton discovery and pose update order for this exact runtime.
No animation-hook addresses or skeleton layouts are assumed by the bootstrap.
Visible foot placement is still pending.
