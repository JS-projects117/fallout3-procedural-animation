# Procedural Movement for Fallout 3 | 1.0.0-rc1

[Mod 27869](https://www.nexusmods.com/fallout3/mods/27869?tab=files) · [Installation and removal](../Install.txt) · [VirusTotal report](https://www.virustotal.com/gui/file/ed8daf392633ca9c62623e70f5229943533e5520bee1151de498551382a45e45)

The local release archive is `Fallout3-Procedural-Animation-1.0.0-rc1.zip` (223,663,665 bytes).
Its SHA-256 is `ed8daf392633ca9c62623e70f5229943533e5520bee1151de498551382a45e45`.
[File hashes](RC1-SHA256SUMS.txt) cover all 49 entries, including the original manifest itself.
Compare the archive hash before applying the report to another copy.

## What runs on the player's PC

1. [Play Fallout 3.cmd](../Play%20Fallout%203.cmd) invokes Windows PowerShell with RemoteSigned for the launcher process. [Launch.ps1](../Launch.ps1) checks for port conflicts, starts two x64 console programs with hidden windows and checks that each owns its assigned port. Both use the hold directory for model data. The launcher starts the user's installed fose_loader.exe, waits for Fallout 3 and stops the controllers it started on exit or startup failure.
2. FOSE loads FalloutMesquida.dll inside the 32-bit game. The [bridge](../../src/plugin/mesquida_bridge.cpp) installs in-process scene update hooks to apply poses and integrates movement, camera and hit reactions. It restores the memory protection after installing the scene hooks. Logs go to %LOCALAPPDATA%\FalloutProceduralAnimation.
3. The [player controller](controllers/hold/review.cpp) and [NPC controller](controllers/hold-npc/review.cpp) compute poses outside the 32-bit game using the bundled HOLD model. Separate processes let the player and NPC workloads run independently. The bridge sends 48-byte requests with session, sequence, timing, position, facing and skeleton dimensions. Each reply contains timing and pose data, including 21 joint positions. Both endpoints use IPv4 loopback (127.0.0.1), UDP 5182 for the player and 5183 for NPCs. This exchange stays on the PC. Without a helper response the bridge can retain native poses.

## Build the three native components

Use Windows x64, Visual Studio 2022 with Desktop development with C++, Windows SDK and CMake 3.21+ on PATH. Obtain FOSE 1.2 beta 2 separately. Run from the repository root in PowerShell. Replace the SDK path with the directory containing fose/PluginAPI.h.

```powershell
cmake -S . -B build/rc1-bridge -G "Visual Studio 17 2022" -A Win32 -DFPA_BUILD_PLUGIN=ON -DBUILD_TESTING=OFF "-DFOSE_SDK_ROOT=C:/path/to/src/fose"
cmake --build build/rc1-bridge --config Release --target fpa_mesquida_distribution
foreach ($name in 'hold','hold-npc') {
    cmake -S "release/source/controllers/$name" -B "build/rc1-$name" -G "Visual Studio 17 2022" -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
    cmake --build "build/rc1-$name" --config Release
}
```

| Output under build/ | Name under Data/FOSE/Plugins/ |
| --- | --- |
| rc1-bridge/Release/FalloutMesquidaDistribution.dll | FalloutMesquida.dll |
| rc1-hold/Release/hold-controller.exe | mesquida-runtime/hold/hold-controller.exe |
| rc1-hold-npc/Release/hold-npc-controller.exe | mesquida-runtime/hold-npc/hold-npc-controller.exe |

## Source provenance and scope

The [original revision](https://github.com/JS-projects117/fallout3-procedural-animation/tree/b5c1d20a68eef18307ea79292a47db01218f8b80) contains the plugin, launchers and [packaging script](../../scripts/package-mesquida.py). This review branch adds the controller sources after the script's release preparation removes trial diagnostics. Each CMake project points to the included [Daniel Holden Motion-Matching headers and MIT license](vendor/motion-matching/LICENSE).

These steps build the programs. Recreating the full ZIP also requires the trained weights, animation banks, grip data and local provenance records used by the original packager. The archive includes attribution in mesquida-runtime/Credits. Rebuilt binaries have not been established to match the original binaries byte for byte.

## Third-party rights and credits

Project and Nexus permission settings apply only to material the author controls. Third-party components retain their original terms. Preserve these notices with redistributed copies.

- Daniel Holden, [Motion-Matching](https://github.com/orangeduck/Motion-Matching), copyright 2021, [MIT](vendor/motion-matching/LICENSE). The two controller projects adapt the simulation and use the C++ headers. The upstream demo dataset is excluded.
- Pablo Mesquida, locomotion code, copyright 2026, [MIT](credits/MESQUIDA-LICENSE.txt).
- [HOLD](https://github.com/rai-opensource/hold), RAI Institute and Boston Dynamics (2026), performance by Jonathan Foster, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). [Adaptation notes](credits/HOLD-NOTICE.txt) and [license](credits/HOLD-LICENSE.txt). The recording manifest is in the runtime ZIP under mesquida-runtime/Credits/provenance.json.
- DJMaesen (Sketchfab account bumstrum), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). [Source links and adaptation notes for all seven weapon motion banks](credits/Credits.txt). The source models and their audio are excluded.
- [CMU Graphics Lab Motion Capture Database](https://mocap.cs.cmu.edu/), funded by NSF EIA-0196217. Chase-run samples adapt clip 09_01 from Bruce Hahne's BVH conversion. See the [conversion notice](../../licenses/LICENSE-CMU.txt).
