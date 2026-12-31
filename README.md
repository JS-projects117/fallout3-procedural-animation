# Procedural Movement for Fallout 3 - RC1

[RC1 source, build instructions and checksums](release/source/README.md) | [Installation and removal](release/Install.txt)

The development notes below describe older previews.

---

Current installed baseline: the earlier combined native/procedural build is restored by user preference. See [baseline identity and development constraints](docs/preferred-combined-baseline.md). The experimental builds below are superseded for gameplay testing.

# Current preview: continuous procedural gait (0.8)

The default replaces grounded leg trajectories; the native-cycle 0.7 approach below is superseded. See [behavior and limitations](docs/continuous-gait-v08.md).

# Fallout 3 Procedural Animation

Current default: **0.7 adaptive native gait alpha**. Authored walking/running
timing stays in control while bounded procedural offsets adapt foot contact and
terrain. The independent 0.6 walker remains an F9 comparison, disabled by default.
See [implementation, references, controls and limitations](docs/adaptive-gait-v07.md).
The 0.6 description below documents the earlier experimental walker.

An experimental Fallout 3 mod exploring terrain-aware limb placement and procedural motion layered over existing animations.

Status: **0.6 procedural locomotion preview in validation**, built as a native
x86 FOSE plugin. A per-humanoid planner now generates grounded foot trajectories
from measured movement, acceleration and facing, with planted support, deliberate
step cadence and settling steps. Analytic leg IK and pelvis feasibility replace
the stock leg pose as influence reaches one. Transition smoothing, body inertia,
weapon-preserving carry and bounded bullet-hit responses complement that gait.
See [0.6 implementation and limits](docs/procedural-v06.md).

**[Install and test the whole-body preview](docs/whole-body-test.md)**. Supported
player and humanoid NPC corrections run automatically; NPC AI movement remains
native. F8 toggles movement/body passes; F9 compares procedural stepping with the
previous stock-gait enhancement. F6 remains the separate calf diagnostic.
No new save or animation clips are required. Native jump trajectory and collision
remain authoritative. The planner has no running flight phase, and stock footstep
sound events are not yet synchronized to its contacts. Visual quality and broader
compatibility remain under test.

HUD notifications now show whether corrections are active, which feet are
corrected, and whether body follow-through is adjusting or neutral. F8 reports
ON/OFF, and unsupported actions show PAUSED with a reason. Configure reminders
in the INI's HUD section.

See [Windows bootstrap setup and build](docs/windows-bootstrap.md) for the new Win32 DLL target, local runtime preparation, logging, and rollback.

## Direction

- Use a native C++ FOSE plugin for Fallout integration.
- Keep the IK mathematics and contact-state logic independent of FOSE and the game engine.
- Adapt concepts from existing local Minecraft and Unity projects.
- Preserve limb lengths and validate reversible ownership of rendered transforms.
- Support player and humanoid NPC visual state independently; creature-specific movement remains outside this preview.

## Work now

The current work is validating procedural start/stop/run trajectories, terrain
sampling independent of the camera, coherent armed carry and native impact
integration. Existing numerical and graph suites cover IK, lifecycle restoration,
transitions, grip preservation and movement bounds. All 20 native CTest suites
pass, including the procedural-step adapter suite; live visual validation of
the latest planner changes passed local runtime checks; subjective visual acceptance
remains open. See the [validation ledger](docs/validation-v06.md).
The release package excludes game binaries, FOSE, research sources and saves.

See [the design](docs/design.md) for proposed interfaces, source candidates, and acceptance criteria.

## Windows milestone

The executable and FOSE version are identified, the 32-bit build passes, and the
plugin loads in-game. The body pass has observed the 124-node player subtree,
static terrain hits and active foot contact weights. A live combat run also
confirmed genuine delivered-hit capture and consumption: 21 bullet events queued
and consumed, with no queue drops, expiry or faults. This establishes execution,
not the visual quality of the reactions. Slope/step quality,
render ordering, lifecycle transitions and other-mod compatibility need further
in-game acceptance before a public release.

The official [FOSE site](https://fose.silverlock.org/) documents executable compatibility. FOSE loads native code; it does not by itself supply a complete procedural animation API.

No game files, SDK files, or third-party source are tracked in Git. Local downloads
and test artifacts are under ignored `out/`. No redistribution license has been selected yet.

## Portable prototype

Implemented: analytic two-bone IK, static world-space foot anchors, timed blending
and release, action policy, stance inference, pelvis reach constraints, quaternion
utilities and bounded whole-body response. The native adapter is separate.

- [Core API](include/fpa/core.hpp)
- [Body API](include/fpa/body.hpp)
- [Core behavior and limitations](docs/core-contract.md)
- [Research and Windows handoff](docs/research.md)
- [Numerical tests](tests/core_tests.cpp)
- [Later mod idea: persistent AI hunter with generated speech](docs/later-mod-ideas.md)

Build later on Windows with Visual Studio's C++ tools and CMake available:

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

These commands assume a Visual Studio CMake generator. The portable core also
supports other C++17 compilers and host architectures; the Fallout plugin targets
the game's 32-bit process. Build it with `scripts/build-windows.ps1`, then create
the distributable alpha ZIP with `scripts/package.ps1`.

On a machine with an existing C++17 compiler, no package installation is needed:

```sh
mkdir -p build
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude src/core.cpp tests/core_tests.cpp -o build/fpa_core_tests
./build/fpa_core_tests
```

Validation on 2026-11-09: all 20 suites pass with MSVC Win32 Release, and ten
portable mathematical suites also pass an independent Clang/WASI build. The
portable IK/contact suite includes 195 checks. Run `fpa_pose_demo output.svg` from the
build output directory for a synthetic base/corrected leg comparison. This diagram
does not substitute for Fallout testing.
