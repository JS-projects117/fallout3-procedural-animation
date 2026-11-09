# Fallout 3 Procedural Animation

An experimental Fallout 3 mod exploring terrain-aware limb placement and procedural motion layered over existing animations.

Status: portable C++ prototype with numerical tests. No working Fallout plugin, engine hooks, or in-game validation yet.

## Direction

- Use a native C++ FOSE plugin for Fallout integration.
- Keep the IK mathematics and contact-state logic independent of FOSE and the game engine.
- Adapt concepts from existing local Minecraft and Unity projects.
- Prove reliable control of one rendered bone before expanding to full limb IK.
- Start with one humanoid and grounded foot placement; expand to NPCs and creature-specific movement after validation.

## Work now

The first portable solver, contact-state logic, and deterministic numerical tests are implemented. They were tested with the existing system compiler without installing tools or setting up an environment. Windows integration remains the next engine-specific milestone.

See [the design](docs/design.md) for proposed interfaces, source candidates, and acceptance criteria.

## Windows milestone

Identify the exact Fallout executable and compatible FOSE version, configure a 32-bit C++ build, load a logging-only plugin, and establish a safe pose-update hook. Then demonstrate a small bone adjustment that survives to rendering before integrating IK.

The official [FOSE site](https://fose.silverlock.org/) documents executable compatibility. FOSE loads native code; it does not by itself supply a complete procedural animation API.

No game files, SDK files, or third-party source are included. No redistribution license has been selected yet.

## Portable prototype

Implemented: analytic two-bone IK, static world-space foot anchors, timed blending and release, and a plain-data leg adapter contract. This is a mathematical prototype, not an installable Fallout mod.

- [Core API](include/fpa/core.hpp)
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

These commands assume a Visual Studio CMake generator. The portable core also supports other C++17 compilers and host architectures; the future Fallout plugin must target the game's 32-bit process.

On a machine with an existing C++17 compiler, no package installation is needed:

```sh
mkdir -p build
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude src/core.cpp tests/core_tests.cpp -o build/fpa_core_tests
./build/fpa_core_tests
```

Validation on 2026-11-08: built with the existing GCC 15.2 compiler and passed 195 numerical checks. CMake configuration, MSVC compilation, and Fallout integration have not yet been exercised.
