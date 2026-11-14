# Procedural locomotion preview (0.6)

This pass changes the source of grounded leg motion. Instead of only smoothing
the stock pose, an independent planner places supported feet and generates the
other foot's lift, travel and landing. Native movement, collision, gravity and
airborne animation remain authoritative. This is an experimental native FOSE
plugin, not a replacement engine or a finished animation library.

## Movement

Each supported humanoid owns its own step state. Actual movement and facing
determine when to step and where to land. Measured positive acceleration predicts
the root position at touchdown, followed by a bounded support lead. The predicted
velocity increase is capped at 2 m/s; the lead is capped at 55% of leg length.
A shortened first accelerating step protects support reach while easing out of
rest. Turning,
backward travel and strafing use the same world-space support anchors. Only one
foot swings at a time. This constraint favors a grounded gait; it does not model
the flight phase of a realistic fast run.

Normal swing targets remain fixed after launch. Detected braking may replace the
remaining path once, using a quintic Hermite curve that matches the current foot
position, velocity and acceleration, including its existing lift arc. This C2
continuity avoids snapping a landing target backward when the actor stops.
The adapter explicitly reprojects the revised landing onto terrain; the new
endpoint basis preserves those starting derivatives. Foot orientation starts
from the previously blended heading, slope and pitch. The remaining foot then
takes a final settling step if needed.

Landing prediction uses the most recent verified support plane, including its
slope. The actual endpoint is then raycast once per original or braking-adjusted
path interval; the residual height guard remains unchanged. A busy physics world
can freeze an established plan for at most 50 ms. A real missing-ground result
still releases it immediately. Braking retains the original remaining descent
time, avoiding an extended downward arc that could dip below the floor. A stable knee pole
and an analytic leg solve replace the incoming leg pose as influence reaches
one. Segment lengths remain fixed. Influence fades when a target exceeds the
planner's reach envelope. Unsupported movement, missing ground, jumps, teleports
and scene changes yield to the native animation. Terrain references come from
ground samples rather than a possibly elevated stock swing pose.

Procedural support allows a 30 cm vertical pelvis correction budget (the stock-gait
pass retains 8 cm). Dynamics and lateral balance enter the final reach solve.
Planted legs take priority; a spring accommodates swing reach within the remaining
support interval. If support cannot be fully reached, the solver retains the best
bounded correction instead of suddenly dropping it. The spring tracks displayed
height through support changes and rebases against authored hip bob. This remains
a visual pose solver, not a physical body-height simulation.

Nominal steady swing intervals are 0.40 seconds at 1 m/s, 0.35 at 2 m/s,
0.285 at 3 m/s and 0.23 at 4 m/s. A first accelerating step can shorten to
0.14-0.28 seconds; trajectory reach can also shorten an otherwise valid swing.
These are procedural gait parameters, not adjustments to native clip playback.
World-space stride distance is not capped as though the root were stationary:
the planner checks the path relative to the moving root and fades influence
when actual motion departs from its prediction.

Weapon carry translates both authored hand targets, finger articulation and the
weapon attachment together with whole-body settling. A reach failure restores
authored upper-body articulation, reapplies the shared carry translation, and
reconstructs the legs. This keeps grip preservation transactional. Aim orientation
is preserved; the rendered weapon position may shift with the body.
First-person arm/weapon sway is smaller and leaves the camera unchanged.
These are visual response parameters, not weapon-specific physical masses.

## Bullet impacts

Fresh native bullet-hit events drive bounded angular impulses at supported body
regions. The original hit handler still processes damage, stagger and death.
Events are copied into a bounded queue, consumed once and expire after 250 ms.
Direction is estimated from attacker position to impact position; it is not a
measured projectile momentum. Melee, explosions and unsupported projectile types
are excluded. Native stagger/death and unsupported scripted states remain in
control. The additive layer must not replace those animations.

Capture now observes the genuine native delivery path at `0x0071CA90`, after
hit deferral, on the supported executable. The earlier incorrect virtual-slot
hook was removed. In live process 13324, the delivery hook observed 39 calls,
queued 21 supported bullet events and consumed all 21, with zero faults, expiry
or drops; non-bullet events were rejected. The player recorded 18 impulses over
367 active response frames, and humanoid NPC `000C6E91` recorded one impulse
over three response frames. These counters establish event delivery and adapter
execution, not visible reaction quality or a complete mapping of every queued
event to those two actors. Visual combat acceptance remains separate.

See the [0.6 validation ledger](validation-v06.md) for the verified ABI, final
rejection counts and reproducible live-test scope. Bullet reactions cover the
third-person player and supported humanoid NPCs; first-person assembly sway is
a separate feature.

## Controls and comparison

- F8 switches the movement and procedural passes together.
- F9 compares procedural stepping with the previous stock-gait enhancement.
- F6 is only the separate calf diagnostic; leave it released for normal testing.
- `Locomotion.ProceduralSteps=0` selects stock gait plus the other enhancements.
- `Locomotion.Impacts=0` disables additive bullet reactions.
- No new save or animation assets are required.

Use a focused comparison: stand, start walking, turn, stop, then repeat with a
weapon drawn. Also test backward and diagonal travel, slopes, steps, jumping,
aiming, reloads, cell transitions and first-/third-person switching. Logs establish
which paths execute; they do not by themselves establish visual quality.

## Lifecycle correction

The camera collision phantom can remain allocated after being detached from its
physics world. The former ground query checked the outer pointers but then
entered native code with a null world. Diagnostics reproduced an access violation
at `0x0099EC12`. The guarded query now checks the phantom's world and collision
input before entering the native cast. Missing physics state yields an unavailable
sample instead of permanently disabling every actor's body pass.

The active terrain path now casts against the actor cell's physics world directly,
without moving or depending on a camera phantom. A local collector rejects dynamic
and actor bodies before closest-hit reduction. The world's own critical section is
acquired without waiting and released on every exit; busy worlds yield no sample.
No collision masks or scene visibility are changed. The older camera query remains
guarded. See [verified world-query ABI and limits](world-ground-query.md).

Current validation includes successful live player terrain and armed-NPC static
samples, plus idle settling without repeated camera-induced resets. All 20 native
CTest suites pass; ten portable mathematical suites also pass an independent
Clang/WASI build. Native coverage includes the procedural-step adapter suite.
Planner tests cover 30, 60 and 120 FPS, forward/backward/strafe
travel, reversals, terrain projection and irregular updates.

At 3–4 m/s the four-second test traces require 11–21 alternating steps, preventing
the previous approximately eight-step-per-second shuffle. Separate steady 4 m/s
traces require targets inside 85% of leg length relative to the current root and
full procedural influence for over 80% of samples. In the 10 m/s² acceleration
traces, first-swing maximum reach is 0.265, 0.276 and 0.286 leg lengths at
30/60/120 FPS; the corresponding 30 m/s² edge traces reach 0.162, 0.093 and
0.108 leg lengths. First-swing influence remains 1.0 after its initial blend in
all six cases. Braking at 18 m/s² completes settling within the three-second
start/run/stop test. Derivative tests verify the braking remainder's C2 boundary
and its preservation after terrain projection.

Those synthetic results do not establish final visual quality. Live checks of
the latest cadence, braking retarget, support-prioritized hip solve and shared
armed carry have completed the local runtime checks in the [validation ledger](validation-v06.md).
Subjective visual acceptance remains separate. In particular, the one-swing support model cannot
reproduce a running flight phase, and unexpected terrain/controller transitions
can still require a return to native animation. These observations are not a
release acceptance claim.

## References and provenance

The implementation is original project code informed by these primary references:

- [RenIK placement](https://github.com/V-Sekai/renik/blob/gdscript/renik_placement.gd):
  explicit support/lift/apex/drop phases and movement-dependent foot placement.
  Code is MIT; sample models have separate terms and are not included.
- [UnityProceduralBiped](https://github.com/pickles976/UnityProceduralBiped/blob/master/LegController.cs):
  velocity prediction, alternating support and settling steps. MIT experiment;
  no Unity source or assets are bundled.
- [Runevision LocomotionSystem](https://github.com/runevision/LocomotionSystem):
  adapting existing cycles to actual movement and terrain. MPL-2.0 code and
  separate asset terms; used as a design comparison, not compiled into this mod.
- [Overgrowth](https://github.com/WolfireGames/overgrowth): mixing authored poses
  with procedural motion. Apache-2.0 source, separately licensed game assets;
  no game assets are included.

Motion matching was considered but is not implemented. It requires a suitable,
redistributable animation dataset. Native footstep sound events still follow
Fallout's animation system, so exact sound-to-procedural-contact synchronization
is a known limitation of this preview. Other-mod compatibility and broad visual
acceptance remain separate from numerical tests and local runtime checks.
