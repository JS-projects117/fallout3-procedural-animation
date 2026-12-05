# Enhanced Camera compatibility

The intended profile renders the third-person body, arms and weapon through
Enhanced Camera. Switching to the separate native first-person weapon rig is
not an acceptable substitute for this integration.

With Fallout 3 closed, run `scripts/install-enhanced-camera-compat.ps1` against
the game directory. The script requires an existing Enhanced Camera installation,
backs up its INI and changes only:

```ini
[Main]
bUseThirdPersonArms=1
bVisibleBodyPipboyMenu=1
```

Head bob, shadows, camera offsets and Enhanced Camera's own Pip-Boy arm handoff
setting are preserved. The Enhanced Camera DLL is a separate dependency and is
not included in this project. The prior native-arms fallback was rejected and
has been reverted.

Evidence from the PID 10664 visibility trace: pistol meshes remained present at
normal scale, but five sampled ordinary first-person frames had both scene roots
culled. Other frames followed the experimental mode's expected ownership: body
weapon visible, native first-person tree hidden. During Pip-Boy transitions,
Enhanced Camera deliberately shrank body arms while exposing the native tree.
The adapter must not force those arms or their visibility scale back on.
These snapshots were collected during skeleton updates, BEFORE Enhanced Camera's
final culling pass. They do not establish that both roots were hidden at render
time. Subsequent disassembly identifies that final pass at EC 1.4a RVA 0x2970.

The distribution INI was inspected locally; the author also identifies the
third-person-arm mode as experimental on the [Enhanced Camera mod page](https://www.nexusmods.com/fallout3/mods/20183).
Do not interpret the profile change alone as proof of successful live rendering;
test pistol draw/aim/holster, Pip-Boy open/close and camera switching in-game.

The relaxed pistol overlay also mixed the current native wrist frame into an
already retargeted procedural arm. It now uses the accepted world hand frame;
the focused regression varies native aim orientation independently and checks
the hand and rigid gun socket. Nine focused CTest cases and nine compatibility
modes passed in `build/ec-compat`; the profile's backup and setting preservation
were tested separately. Installed source and DLL rollback are archived in
`out/backups/ec-compat-20261125-203355`. Live rendering acceptance remains pending.

## Superseded third-person body-arm implementation

The native-arms fallback above was superseded by `build/ec-body-arms`. The active
profile uses `bUseThirdPersonArms=1` and `bVisibleBodyPipboyMenu=1`; head bob and
the original EC Pip-Boy arm handoff setting remain enabled.

The body weapon/arms now use a copied, read-only native weapon-to-camera pose as
a weapon-specific target. Only the body rig is repositioned; the native rig is
not rendered or modified by this adapter. The target camera comes from EC's
actual final camera callback, reconstructed from its parent/world and local
transforms before the native world update. It is transported with the current
actor position/yaw and rejected for stale/wrong skeleton or weapon identity. The code
does not use a guessed Camera3rd transform or force visibility bits/scales.
This placement currently applies to relaxed, aiming and firing poses; native
reload and Pip-Boy choreography remain authoritative.

The production callback validates the installed EC 1.4a timestamp, image size,
wrapper/prologue bytes and native continuation pointers before installation.
The optional pose observer subscribes to it without installing a competing hook.
`enhanced-camera-runtime.log` records installation; `body-weapon-view-PID.csv`
records mapping/fallback status and camera/gun positions; `ec-camera-PID.jsonl`
records both trees after EC's visibility decision. Those later samples are
needed to diagnose the unresolved Pip-Boy report accurately.

Twelve focused CTest cases and nine compatibility modes passed, including the
actual body-placement path with a deliberately incorrect sibling camera,
temporary EC body-pass camera flags, freshness/identity rejection, read-only
observer ownership, wrist/grip behavior and earlier movement regressions.
The exported observer subscription and installed EC signatures were checked.
Installed/bundled DLL SHA256:
`5572ff239a8407f9cec59d4772435a9710e67b5c4e753b543a360f4239a8daa0`.
Backup and exact source: `out/backups/ec-body-arms-20261125-204759`.
No live success claim: user requested logging-only work, so the game was left
closed for their next test. In particular Pip-Boy correctness remains unverified.

## Reference ordering follow-up

`build/ec-handoff` samples the native weapon reference once after EC finishes its
native updates. Camera and weapon transforms are composed from their current
locals in their shared root space, avoiding a fresh weapon world transform
paired with a stale sibling camera. The feature registers its capture callback
at plugin load and retries through the camera provider, independently of the
diagnostic DLL. Native first-person arms remain hidden in normal TP-arms mode.

Regression coverage now includes stale sibling worlds, a hidden/repositioned
common root, cycles, startup without a weapon reference, and actual adapter
replay of PID10664 body joints with an unreachable target. The replay verifies
arm lengths and gun socket preservation; old logs lack enough rotations to
prove final visual alignment. Fourteen focused CTest cases, nine compatibility
modes and two log-parser tests pass.

The Pip-Boy has its own scene-manager camera; see
`enhanced-camera-pipboy-evidence.md`. Its camera, scene roots and screen are now
logged instead of inferring UI correctness from the world camera. Analyze a new
session with `python tools/analyze_enhanced_camera.py --pid PROCESS_ID`.
Missing logs are explicitly reported as unverified, never as success.

## Camera transport follow-up

The PID27748 playtest still failed. Its body weapon remained present and unhidden
in all 49 post-EC samples; 26 of 28 placement samples applied. These checks did
not prove on-screen visibility. The cached camera was incorrectly transported
with the temporarily repositioned render-body root, producing approximately
36 cm of camera error in a recorded frame. `build/ec-view-frame` transports it
with the actor position and yaw instead; temporary render-root shifts are ignored.

The callback's `WorldRoot CameraNode` is the parent of the actual NiCamera.
Its existing coordinate convention is correct and remains unchanged. Diagnostics
now identify the actual camera child and compose its pending world pose explicitly;
the analyzer reports body weapon socket distances in that camera's axes.

Hook installation retries now occur before scene eligibility checks, on the
initialization thread, so observation no longer depends on a drawn weapon.
PID27748 contained no recorded Pip-Boy transition, including earlier skeleton
samples. The Pip-Boy handoff restores owned transforms before native updates and
preserves EC visibility scales; no speculative render-time overwrite was added.
Pip-Boy correctness and the new placement remain pending live acceptance.


## Body-native holding correction

The independent audit found that the previous integration preserved third-person
meshes but replaced their gun-holding pose with a copied native first-person pose.
It also forced first-person pistols through the long-gun controller and reduced
procedural motion to 35%. Those choices failed the requested behavior.

The `ec-body-native` revision removes those production overrides. Both camera views use the
same per-weapon body controller, including the existing pistol overlay and long-gun
weight/recoil response. Native first-person camera/weapon poses do not steer the
body. Enhanced Camera continues to own the camera and visibility; its third-person
arms settings remain enabled. Tests compare actual body output across views and
wildly different first-person reference transforms, not merely the INI setting.

This holding correction does not establish a Pip-Boy fix. Earlier observations
were gated by the world camera, both skeleton roots, and a single UI state byte.
Missing menu observations were therefore inconclusive. The menu scene renders
through a separate camera and temporarily moved roots. Verification needs that
actual render path, with explicit missing-data and fault reporting.


The audited revision is installed and bundled with SHA256
`b52ae473ec59dbb3e6a718dbc2bd7137a2d40c255bac68269d85219ff61e15ef`.
All 42 CTest cases, nine additional compatibility modes and six analyzer tests
passed. Backup and exact source are in `out/backups/ec-body-native-20261125-215542`.
The independent menu observer is local diagnostic tooling, not part of the
redistributed animation DLL. Its native cull calls and original arguments are
preserved; it observes without forcing visibility or changing the menu camera.

Remaining evidence: one user-controlled Pip-Boy open, one second open, then close,
with `menu-observer-PID.jsonl` showing timer and actual pre-cull stages. This is a
diagnostic reproduction, not confirmation that the Pip-Boy has been repaired.
