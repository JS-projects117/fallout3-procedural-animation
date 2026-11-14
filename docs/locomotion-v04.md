# Locomotion 0.4 research and acceptance

Status: implemented in the 0.4 test build; all seven automated suites pass.
Native visual acceptance is ongoing. This document records design references and
acceptance criteria; it does not certify modern-animation-sample quality.

Initial live run: the player movement hook executed and logged acceleration /
braking adjustments. Body telemetry recorded 49 clip transitions, 9 landings,
and directional compensation near -45 degrees during user play. Corrected
transforms survived to the next update with no intervening overwrites recorded.
These observations confirm that the new paths execute; they are not a substitute
for judging smoothness, responsiveness, foot sliding and jump/landing appearance.

The runtime now selects the live movement sequence (slot 1) and ignores retained
inactive sequence pointers. It applies 21 bone-relative rotation residuals and
an 8 cm bounded actor-relative root translation residual before foot IK. Root
translation smoothing is confined to clip boundaries. Scalar/vector springs use
an exact critical-damping solution; transition derivatives compensate for the
incoming clip's velocity. Repeated passes evaluate residuals against the fresh
base without advancing them twice.

Directional compensation is limited to 45 degrees relative to the authored
cardinal direction, with smaller upper-body sharing and head counterrotation.
Torso lean is bounded to 12.6 degrees, arm inertia to 13.8 degrees, horizontal
weight shift to 4.5 cm, and landing compression to 12 cm. Moving, jumping,
landing and clip-boundary visual acceptance remain required. No full procedural
gait, motion-matching database or replacement animation assets are bundled.

## Examples informing the work

Epic's Lyra example combines directional starts, animation transitions and
motion-aware playback. Its developer article also distinguishes a strafing
character from one that faces its travel direction. The useful lesson for this
mod is to coordinate movement intent, actual travel and the chosen animation,
rather than apply a larger foot correction and expect the whole gait to change.
The article's videos provide a visual comparison target for starts, stops and
turns. See [Adapting Lyra animation to your UE5 game](https://www.unrealengine.com/tech-blog/adapting-lyra-animation-to-your-ue5-game).

Epic's pose-warping documentation describes directional compensation between an
animation's authored direction and actual travel, together with bounded stride
and slope adjustment. Fallout's cardinal forward/back/left/right animations can
serve as bases for smaller residual rotations during diagonal movement. This is
an adaptation of the idea, not an Unreal plugin port or a claim that Fallout
has Unreal's animation graph. See [Pose Warping](https://dev.epicgames.com/documentation/en-us/unreal-engine/pose-warping-in-unreal-engine).

Daniel Holden's spring reference explains why fixed per-frame interpolation
changes behavior with frame rate, and discusses spring controllers,
inertialization and quaternion smoothing. The intended implementation uses
time-based damped state to carry a prior pose's motion into a new animation,
then decay the residual; it should not constantly blur every frame of a walk
cycle. See [Spring-It-On](https://theorangeduck.com/page/spring-roll-call).

These references supply concepts, not redistributed animation assets or source
code. The release must not include Unreal sample animations, research clones,
Fallout executables or the FOSE SDK. New original animation assets, if later
added, need a separate licensing and export/retargeting workflow.

## Intended behavior

- Smooth bounded horizontal acceleration and braking at the player's native
  movement handoff. Native collision handling and vertical movement remain
  authoritative; do not integrate gravity a second time in the pose solver.
- Carry rotational pose offsets across recognized clip changes, then decay them
  toward the new authored animation. Keep limb translations/lengths intact.
- Align lower-body motion to the residual between authored cardinal direction
  and actual movement. Forward diagonals, backward diagonals and pure strafes
  need separate checks; camera facing is not automatically travel direction.
- Use acceleration, support and vertical velocity to drive bounded weight
  transfer, torso response and arm inertia. Configured mass/gravity parameters
  describe the procedural response; they do not imply a simulated ragdoll.
- Release foot anchors when airborne, preserve airborne history, and use the
  descent/landing signal for a damped compression and recovery. A short step
  down must not produce the same response as a jump or long fall.

Motion responsiveness is part of acceptance: smoothing must not create a long
slide after releasing input, additional movement into furniture, lost jump
height, or an unrequested camera turn. Effects must yield during weapon actions,
scripted scenes, knockdown, death, swimming, menus, VATS and unknown states until
those cases have their own verified profile.

## Verified runtime data and its limits

The following names were read from the locally installed supported executable's
animation group table at `0xF5ACA0` (record stride `0x24`, name pointer at `+0`).
This verifies identifier-to-name mapping for that executable, not callback order
or the timing at which a particular animation begins.

| IDs | Names |
| --- | --- |
| 0 | Idle |
| 3, 4, 5, 6 | Forward, Backward, Left, Right |
| 7, 8, 9, 10 | FastForward, FastBackward, FastLeft, FastRight |
| 15, 16 | TurnLeft, TurnRight |
| 168, 169, 170 | JumpStart, JumpLoop, JumpLand |
| 174, 175, 176, 177 | JumpLoopForward, JumpLoopBackward, JumpLoopLeft, JumpLoopRight |
| 179, 180, 181, 182 | JumpLandForward, JumpLandBackward, JumpLandLeft, JumpLandRight |

Do not accept the entire numeric range 168..182: 171..173 are HandGrip1..3,
and 178 is PipBoyChild. DynamicIdle (1), SpecialIdle (2), dodges (11..14),
Stagger (164), Death (165), Talking (166), and PipBoy (167) are not ordinary
locomotion. Unknown IDs remain excluded.

The local Fallout3-FLOW source provides the following runtime layout evidence:

- Character-controller pointer from process virtual function offset `0x288`;
  controller state at `+0x270`: 0 grounded, 1 jumping, 2 airborne. Treat other
  values as unsupported. This source interpretation needs live transition logs.
- Player movement vtable `0xE18114`, method offset `0x250`, points to `0x709320`
  in the installed executable. PlayerMover call return address is `0x7E8C8E`.
  Calls from other sites can move actors for scripts/furniture and must not be
  smoothed indiscriminately.
- Movement vector arguments at that handoff are local displacements, not a
  world-space velocity. Frame delta `0x1090BAC` and actor heading are required
  for a velocity filter that remains consistent while turning.
- Direction bits: forward 1, backward 2, left 4, right 8; turn bits 0x10/0x20;
  keyboard marker 0x40; sneak 0x400. Do not infer undocumented airborne bits by
  simply disabling the existing movement-mask check.

The local ButcherPeteFOSE layout describes AnimData group IDs at `+0x4C`,
sequence pointers at `+0xE0`, and time at `+0xD0`. Full group identifiers and
sequence identity can help detect transitions that share the same low-byte
group. Their semantics and lifetime must be checked in the adapter, not assumed
from the existence of the fields.

## Integration constraints

Foot eligibility and animation/body eligibility must be separate. The 0.3 pass
returns early when foot policy is zero and clears all history, which prevents
takeoff/landing continuity. An airborne update should release foot contacts while
keeping only the safe motion and transition history needed for landing.

Transition smoothing runs before contact IK; smoothing after IK would loosen
the planted target. Use bone-relative rotations, not retained world rotations,
so actor turns do not drag limbs toward yesterday's world orientation. Apply
parent transforms before descendants and preserve the freshly evaluated authored
pose as the base. Do not feed last frame's procedural output back as new authored
input.

Repeated animation passes with zero simulation delta must not trigger events a
second time. Teleports, skeleton replacement, death, save load and unknown actions
reset or bypass state. Stair/collision position jumps must not become unbounded
acceleration or landing impulses. Cap both dynamic responses and the input spikes
that generate them.

## Acceptance checklist

Automated/offline:

- Equivalent acceleration, stop, direction changes and spring decay at 30, 60
  and 144 Hz; no NaNs or divergence after repeated state changes.
- All eight movement directions; backward direction crossing the -pi/pi seam;
  zero-speed heading remains well-defined; correction stays within its limit.
- Clip transitions preserve initial continuity, decay toward the new clip and
  keep bone lengths; repeated zero-delta passes do not advance the transition.
- Takeoff, apex, descent, landing and recovery; step-down rejection; harder
  impacts increase response only up to the configured bound; landing settles.
- Invalid/nonfinite inputs, long hitches, reset during a transition, and loss of
  eligibility restore a defined unmodified pose/state.
- Movement output leaves vertical displacement unchanged, respects speed limits,
  stops promptly, and excludes other actors and unintended call sites.

In Fallout, compare F8 enabled/disabled from the same checkpoint:

1. Stand, walk, run and sneak in all eight directions. Inspect feet, knee
   direction, torso facing and diagonal starts/stops. Turn the camera while
   moving, stop while turning, and reverse direction rapidly.
2. Jump from rest and while moving in each direction. Check height, airtime,
   momentum and collisions against vanilla; inspect landing compression and
   recovery without foot skating or repeated bouncing.
3. Walk over flat ground, slopes, rubble, steps and a low ledge. Small step-downs
   should not fire a hard-landing pose. Stop against a wall and release input.
4. Draw/holster, aim, reload, open/close Pip-Boy and menus, use furniture, enter
   VATS, change equipment, save/load, cross a cell boundary, die and reload.
   No stale motion, foot anchors or altered weapon/furniture alignment may remain.
5. Verify HUD status corresponds to actual active modules and exclusions. Record
   simulation delta, group transitions, movement changes and landing events in
   logs. Numeric activity is evidence of execution, not proof of visual quality.

Publication requires completed visual/lifecycle checks and a tested compatibility
matrix. Build/test success alone is not a claim of modern sample-level quality.
