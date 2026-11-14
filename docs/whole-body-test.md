# Locomotion and whole-body preview (0.6)

0.6 adds independent grounded foot trajectories, measured-acceleration touchdown
prediction, a shorter first accelerating step, settling steps and static terrain
queries independent of the camera. Player and humanoid NPCs own separate state.
The previous transition, body-inertia and first-person sway passes remain, with
shared weapon/hand translation during body settling and bounded native bullet-hit
reactions. F8 switches movement and animation modifications together; F9 compares
procedural steps with the previous stock-gait enhancement. Numerical and local runtime checks pass; subjective visual acceptance and broader
compatibility remain to be tested. See the [validation ledger](validation-v06.md).
See [the 0.6 notes](procedural-v06.md) for implementation and limits.

The modules use Fallout's current animation assets. They do not include a new
motion-capture library, motion matching, new weapon animations, or a rewritten
vertical physics controller. Native jump height, gravity and collision remain
authoritative; procedural mass/gravity settings affect the visual response.

Locomotion INI: Transitions, Directional, Dynamics, Startup, Secondary and
FirstPerson, ProceduralSteps and Impacts are independent 0/1 switches;
TransitionSeconds is 0.05..0.5 (default .22), MassKg 40..160 (default 80), and
ResponseGravity 3..25 (default 9.81). Movement INI: Enabled is 0/1, Acceleration
and Braking are 5..120 m/s^2 (defaults 10/18). Profile exclusions affect both
animation and movement. Conflicting hooks are logged rather than patched over.
Disable Movement independently to compare animation-only changes.

This is an experimental test build, not a validated public release. The user
confirmed the earlier F6 calf diagnostic is visible. The new whole-body pass
requires separate terrain, animation, and lifecycle acceptance in Fallout.

## Install and remove

Requirements: Fallout 3 GOTY runtime 1.7.0.3, official FOSE 1.2 beta 2, Windows
x86 game process. The plugin rejects other executable layouts. Steam's original
1.7.0.4 executable requires a separately obtained compatible downgrade; neither
game executables nor patch data nor FOSE binaries are distributed with this mod.
New Vegas, TTW, VR, alternate runtimes and creature skeletons are unsupported.
Humanoid NPCs use independent visual state; their AI movement remains native.

Extract the package's Data directory into the game directory, or install it
through a mod manager preserving Data/FOSE/Plugins. Launch through a working FOSE
setup. No ESP activation or new save is required. The C++ runtime is statically
linked; this mod does not require a separate VC++ redistributable.

To uninstall, close Fallout and remove only FalloutProceduralAnimation.dll and
FalloutProceduralAnimation.ini from Data/FOSE/Plugins. It stores no plugin data
in saves. Keep your game-runtime/FOSE installation unless deliberately reverting
those separately. Back up saves before testing any native-code alpha.

## Controls and configuration

The whole-body pass starts enabled. F8 toggles it while the game has focus.
F6 remains a hold-to-test, 15-degree left-calf diagnostic, separate from F8.
Do not hold F6 while comparing normal IK. F7 records the calf's ancestry.

Native HUD notifications show OFF, ON (waiting), ACTIVE, or PAUSED with a reason.
Feet L/R means that foot currently has a weighted, nonzero correction; Body
adjusting means a non-neutral torso/head/arm correction is being applied.
Body neutral means no meaningful upper-body adjustment is currently being applied.
F8 provides immediate feedback; other state changes are coalesced to avoid a
message every footfall. A reminder appears every eight seconds, for three seconds.
This is a notification, not a permanently drawn HUD widget. Set HUD StatusMessages=0
to disable it, or adjust RefreshSeconds (3..60). Existing HUD messages can delay
notifications because the game's own message queue is used.

The HUD wrapper at 0x61B850 returns zero unconditionally, even after queueing;
the adapter throttles submissions independently of that return value. Live logs
confirmed ON/waiting and ACTIVE/L+R/body-adjusting submissions after this fix.

The INI uses Profile Version=1. Modules Enabled, Feet, Pelvis, Torso, Head, Arms
accept 0 or 1; restart to reload. ExcludeGroups is an optional comma-separated
list of decimal animation group IDs (0..255). Malformed profiles disable the
body pass. Unknown skeleton layouts and unclassified actions pass through.

Living actors with supported humanoid skeletons receive locomotion corrections.
Menus, VATS, swimming, forced camera states, sitting/sleeping, knockdown,
scripted idles and unknown active sequence groups suppress corrections.
First-person sway yields while aiming, firing, reloading or equipping. It moves
both arms and the weapon together without changing the camera or aim controller.
Attack/reload/equip actions suppress locomotion and follow-through; the isolated
bullet-response path may still add bounded corrections while preserving grip.
Verified airborne/jump states now receive transition and dynamics updates while
foot anchors release immediately. Grounded movement filtering yields in the air.

## Implementation

- Static ground samples feed independent left/right stance hysteresis and
  world-space contact anchors. Old anchors are probed independently before reuse.
- Two-bone IK preserves segment lengths. Procedural steps own the leg solve as
  their influence rises; the previous small thigh/calf limits apply to the stock-gait
  path. Reach weighting yields when a planned target becomes unreachable.
- Pelvis compensation intersects weighted support reach constraints. Its vertical
  feasibility budget is 30 cm for procedural support and 8 cm for stock gait; small
  dynamic/balance offsets are additional. Conflicting constraints yield.
- Torso responds to acceleration and ground normal, head partially compensates
  for torso lean, and upper arms receive small turn/acceleration follow-through.
  Holstered forearms/hands receive bounded follow-through. Armed corrections
  preserve authored grip articulation while translating hands and weapon together
  with whole-body settling. There is no procedural aim controller or finger animation.
- Native foot IK remains enabled. Stock-gait corrections retain its foot orientation;
  procedural steps blend captured foot orientation toward planned heading and terrain
  slope, with lift/landing pitch. No new animation clips are installed.
- Locals are never written by the body pass. World corrections run after the
  stock NonAccum subtree pass; previously written worlds are restored before
  its next update only when unchanged since our write. Restoration traverses
  the current graph instead of dereferencing cached node addresses.
- Teleports, root changes, animation time reversal and unsupported actions
  reset history. No game pointer is serialized.

The active terrain query uses the actor cell's physics world and accepts only
static (1), terrain (13), and ground (17) collision layers. It does not move a
camera phantom, so first-person camera detachment does not remove NPC terrain.
Busy or unavailable physics worlds yield no sample. Dynamic clutter and moving
platforms remain excluded. See [native query verification](world-ground-query.md).

## Diagnostics and acceptance

Logs: %LOCALAPPDATA%/FalloutProceduralAnimation/body-runtime.log and bootstrap.log.
The body heartbeat reports frame, successful query and leg-correction counts,
node count, bypass reason, contact weights, ground gaps, ankle speeds and measured
foot displacement. Survived/overwritten counts compare our output with the next
update's input; these are timing diagnostics, not a direct observation of skinning.
A loaded DLL alone is not proof
of active corrections. A native-adapter exception disables the pass for that
session; it must be investigated before release.

Test the same scene with F8 on/off: level ground, a slope and a step; stand,
walk, run, sneak, turn, jump, draw/holster and reload. Check that stance feet
remain stable, knees do not flip, weapon actions retain their alignment, and
disabling restores vanilla behavior. Repeat save/load, death, equipment change,
cell transition and alt-tab. Check logs for faults and invalid transforms.

Automated checks cover the portable solver/contact contracts, policy gates,
stance at 30/60/144 Hz, pelvis reach/conflicts, quaternion composition and bounded
body response, the legacy calf restoration, and plugin host/version rejection.
The suites also cover transition velocity continuity, frame-independent
mass/landing springs, eight-direction residuals, engine/core rotation conversion
through 180 degrees, and movement acceleration/braking/reversal speed bounds.
Additional 0.5 suites cover startup timing, joint lag, observed gait phases and
transactional two-hand grip preservation. They do not establish render-stage
ordering or visual animation quality. Startup shaping changes pose amplitude,
not animation playback speed. Weapon-specific mass is not implemented. Bounded additive bullet reactions now
consume verified native hit events; native damage, stagger and death remain
authoritative. The gait has no run flight phase, and native footstep sounds still
follow stock animation events rather than procedural contact timing.

Latest local live check (2026-11-08): the corrected terrain-13 filter and contact
acquisition with available pelvis travel produced both foot weights at 1.0,
about 0.048/0.049 m of endpoint displacement, and no intervening world-transform
overwrites in the measured interval. Earlier testing confirmed weapon/airborne
bypasses and F8 toggling. A separate diagnostic save was loaded successfully
after restart. These observations establish adapter activity, not visual quality,
general save compatibility or release readiness. Standing/slope/step visuals and
longer lifecycle/mod-interaction testing remain outstanding.

## Distribution and provenance

Release packaging includes only this project's DLL, configuration, documentation
and a SHA-256 manifest. It excludes the test save, game binaries, FOSE SDK,
downloaded research repositories, logs, paths and personal saves. The optional
test save remains a local testing aid. Source licensing has not yet been chosen
by the repository owner; no third-party license is being assigned to their work.

Engine-layout research consulted c6-dev/ButcherPeteFOSE and bj0urne/Fallout3-FLOW;
addresses and calling conventions were checked against the local executable.
Their implementation source is not compiled or redistributed in this plugin.
The original math and adapter code remain separate from those research trees.
FOSE headers are an external build dependency, obtained from fose.silverlock.org.

Verified NiNode table 0xE213CC slots 41/42/43: 0x82DB90, 0x82DCF0, 0x82E030.
The 0x82DEE0 function is slot 48, not the rigid downward pass. An initial test
build rejected that mismatch before installing the body hooks. The independent world ray
0x902510 is thiscall with two stack arguments and ret 8. These addresses
are supported-runtime implementation details, not cross-version APIs.
