# In-game pose test (v0.2)

This build is ready for a manual **bone-control test**. It is not terrain-aware
foot placement yet. The purpose is to establish that a controlled correction
survives the game's update pipeline before connecting the IK solver.

## Test now

The DLL is already installed in this machine's Fallout 3 GOTY folder.

1. Launch Fallout 3 normally through the patched `Fallout3.exe`.
2. Load the downloaded test save: **Save 4 - Chordian, The Capital Wasteland**.
   Its installed filename is `fpatest.fos`. Alternatively open the console with
   the grave/tilde key and enter `load fpatest`, then close the console.
3. Dismiss any DLC notifications and switch to third person with **F**.
4. Stand still where the character's legs are visible. **Hold F6** for a few
   seconds. The test adds a fixed 15-degree local-Z rotation to the left calf.
   The lower leg/foot should change pose. Release F6 to return to base animation.
5. Repeat while walking briefly. Check that the correction does not grow over
   time and that release removes it. This is an intentionally fixed test offset,
   not an attempt to match the ground.
6. Press **F7** to log the bone's ancestry and transforms. If F6 has no visible
   effect, the log distinguishes a missing callback from a correction overwritten
   later in the engine.

The effect starts off on every launch and requires holding F6 while the game has
focus. No script commands, save records, or persistent animation changes are
registered. Only the current living player's third-person skeleton is selected;
NPCs and first-person arms are excluded by ancestry. The probe is a diagnostic
override, not the eventual action-aware movement policy. Test in ordinary standing
and walking, not during scripted scenes, VATS, or ragdoll transitions.

Logs:

- `%LOCALAPPDATA%/FalloutProceduralAnimation/bootstrap.log`: plugin acceptance.
- `%LOCALAPPDATA%/FalloutProceduralAnimation/pose-probe.log`: callback heartbeat,
  thread ID, held/released state, ownership, transforms, and local-pose restoration.

To disable completely, close Fallout and rename/remove
`Data/FOSE/Plugins/FalloutProceduralAnimation.dll`. The executable backup and
compatibility rollback instructions are in [windows-bootstrap.md](windows-bootstrap.md).

## Downloaded test save

Source: [PC Savegames: Fallout 3](https://pcsavegames.fr/en/index.php?id=fallout3),
checkpoint 4, contributed by **Chordian**. Downloaded from
`https://pcsavegames.fr/en/public/download.php?jeu=fallout3&dl=004`.

Original filename: `Save 4 - Chordian, The Capital Wasteland, 01.44.07.fos`.
SHA256: `D24152EC4102A780C3276191E900BFF65DA165700FC0E66E5D3A7401AD32FDD2`.
Its embedded plugin list references `Fallout3.esm`; it loaded successfully here.
The original ZIP and its unmodified attribution/readme are kept in
`out/downloads/wasteland-save.zip`. Existing saves were backed up under
`out/backups/saves-before-test` before adding the test save. Do not overwrite
personal saves during this test.

## Implementation and evidence

The supported executable is the Anniversary-patched English 1.7.0.3 runtime
documented in windows-bootstrap.md. Load validates the host name, image base,
PE timestamp `4A40F18B`, image size `F6C000`, NiNode vtable entry, and the
transform function's original instruction bytes. A mismatch rejects the plugin.

Reverse-engineering references: official FOSE 1.2 beta 2 source and
[ButcherPeteFOSE](https://github.com/c6-dev/ButcherPeteFOSE/tree/8b42fee05e474396dfa90de7d88381d53181c13b),
particularly GameObjects.h, GameObjects.cpp, and netimmerse.h. That project's
GPL source is not vendored or linked. Runtime layout facts were checked through
disassembly and read-only inspection of the installed game's process.

Confirmed observations for this executable:

- Player singleton: `0107A104`; player form ID: `00000014`.
- Player loaded-data pointer: `+5C`; render root: loaded-data `+14`.
- NiAVObject name: `+08`, parent: `+18`, local transform: `+34`, world: `+68`.
- Actual hierarchy: Scene Root / Bip01 / Bip01 NonAccum / Bip01 Pelvis /
  Bip01 L Thigh / Bip01 L Calf / Bip01 L Foot.
- NiNode vtable: `00E213CC`; slot 46 points to `00833110`, which dispatches
  through a collision object when present. Living animated limbs also have
  collision objects, so presence alone cannot identify a ragdoll.
- `008330A0` calculates a fresh world transform from the parent's world and the
  current local pose. The probe intercepts this calculation, temporarily rotates
  the calf's local matrix, calls the original, and restores the exact local bytes.
  The original calculation retains the corrected world transform for descendants.
- The five replaced bytes are complete instructions: `sub esp,34h; push esi;
  push edi`. A trampoline preserves them and resumes at `008330A5`. No New Vegas
  addresses or assumed post-animation messaging API are used.

The callback selects by name and current render-root ancestry each time. It does
not retain engine object pointers between frames. An atomic guard prevents
simultaneous/reentrant correction state updates. The callback was observed on the
game thread during this test, but broader threading behavior remains unverified.

## Validation and remaining work

- MSVC Win32 Release: all three CTest suites pass.
- Portable IK/contact suite: 195 numerical checks.
- Pose math: 10,000 correction cycles preserve orthonormal rotations and restore
  the original local matrix exactly; invalid matrices are rejected.
- DLL host tests: exported entry points, metadata, editor/runtime/version rejection,
  and refusal to patch a non-Fallout host.
- Actual game: plugin accepted; downloaded save loaded; correct living player
  hierarchy identified; more than 1,500 transform callbacks observed.
- The user confirmed that exits during testing were deliberate, not observed crashes.

**Update:** the user confirmed F6 visibly moves the left calf slightly forward.
Release behavior and broader walking/reload acceptance remain under test. Automated tests
and callback counts do not establish these visual results. Game foreground/input
automation was stopped at the user's request so it would not capture their mouse.

The v3 whole-body alpha now implements rotation conversion, static terrain
queries, action policy, stance inference and pelvis/body corrections. See
[the current test guide](whole-body-test.md) for scope and outstanding acceptance.
