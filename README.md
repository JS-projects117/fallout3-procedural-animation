# Fallout 3 Procedural Animation

An experimental Fallout 3 mod exploring terrain-aware limb placement and procedural motion layered over existing animations.

Status: design only. No working Fallout plugin, engine hooks, or in-game validation yet.

## Direction

- Use a native C++ FOSE plugin for Fallout integration.
- Keep the IK mathematics and contact-state logic independent of FOSE and the game engine.
- Adapt concepts from existing local Minecraft and Unity projects.
- Prove reliable control of one rendered bone before expanding to full limb IK.
- Start with one humanoid and grounded foot placement; expand to NPCs and creature-specific movement after validation.

## Work now

Design and source review require no development environment installation. Next portable work can include a two-bone solver, contact-state logic, and deterministic numerical test cases. These can be written before Windows integration, but must not be described as validated until executed.

See [the design](docs/design.md) for proposed interfaces, source candidates, and acceptance criteria.

## Windows milestone

Identify the exact Fallout executable and compatible FOSE version, configure a 32-bit C++ build, load a logging-only plugin, and establish a safe pose-update hook. Then demonstrate a small bone adjustment that survives to rendering before integrating IK.

The official [FOSE site](https://fose.silverlock.org/) documents executable compatibility. FOSE loads native code; it does not by itself supply a complete procedural animation API.

No game files, SDK files, or third-party source are included. No redistribution license has been selected yet.
