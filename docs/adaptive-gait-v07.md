# Native-cycle terrain adaptation (0.7 alpha)

The default now keeps Fallout's authored step rhythm, swing trajectory, stance
width and knee bend. Terrain correction is an offset to that continuously running
pose, rather than a second independent gait that disappears when a ray misses.
Weapon carry, body response, first-person sway and additive bullet impacts remain.

## Reference selection and scope

The architectural reference is Rune Skovbo Johansen's
[Locomotion System](https://github.com/runevision/LocomotionSystem) and
[thesis/demos](https://runevision.com/thesis/). Its LegAnimator uses motion-derived
flight curves and limits IK displacement relative to the animation reference.
Inspected upstream LegAnimator.cs blob: `ac57b4ddb33a09244dbf2812def8af88e24a9772`.
Daniel Holden's [Code vs Data Driven Displacement](https://www.theorangeduck.com/page/code-vs-data-driven-displacement)
informs the separation between native controller movement, rendered animation
and bounded foot-lock corrections.

This is an original, limited C++ adaptation of those design principles, not a
port of Rune's Unity code or Holden's motion-matching controller. No upstream
source, models, motion data or animation assets are copied into the package.
It does not implement offline clip analysis, a motion database, native playback
retiming or animation selection. Fallout continues to select and advance clips.

## Behavior

- Observe ankle/toe phase from untouched authored transforms relative to the
  controller floor. Procedural corrections cannot feed back into phase detection.
- Use verified terrain under the current foot, sampled around controller-floor
  height rather than the elevated authored swing pose.
- Adapt the existing swing vertically while keeping its horizontal path and
  timing. Corrections are limited to 18 cm vertically and 10 cm horizontally,
  with smaller bounds on short legs. Correction changes are limited to 0.8 m/s.
- During observed stance, briefly lock to a validated static support. Release
  if support disappears, sliding exceeds the correction budget or actor heading
  changes more than 0.35 radians. Reacquire only after the next observed swing.
- Ease corrections toward zero when rays miss. There is no alternate walking
  cycle to switch to. Jumping immediately releases support and smoothly removes
  the remaining visual offset. Unsupported actions and lifecycle resets clear
  the correction state.
- Disable the old large pelvis direction warp and leg rest-pose startup scaling
  in this mode. Clip transitions and upper-body response remain available.

The reference floor is the actor controller's vertical position. Unusual custom
animations/skeletons may need calibration. This preview does not introduce new
walk clips, fully synchronized stride warping, toe roll or full foot-slope rotation.
Very uneven terrain outside its correction budget still follows native motion.

## Controls and diagnostics

Default: `Locomotion.AdaptiveGait=1`, `ProceduralSteps=0`.
F8 compares the whole mod with native motion. F9 switches between this mode and
the older experimental independent walker; the HUD names the selected mode.
Set both switches to zero for the earlier stock-gait enhancement path.

`Diagnostics.MotionTrace=1` writes `motion-trace-v3.csv` under
`%LOCALAPPDATA%/FalloutProceduralAnimation`. New columns identify adaptive mode,
each correction vector and locked state. `steps`, `active`, and procedural weights
still describe the independent planner, so they are zero in adaptive mode.

Portable tests cover authored swing preservation in forward/backward/sideways
motion, rising controller paths, stable stance, turn release, missed ground,
bounded correction speeds, pause, teleport and airborne release at 30/60/120 FPS.
The full native build has 21 test suites. Passing tests establishes invariants,
not visual acceptance in Fallout.

User preference: launch windowed, retaining the existing 1176 x 664 size.

## Validation on November 12, 2026

All 21 native test suites passed after the airborne-release fix. An earlier
in-game 0.7 trace covered 1,369 rows over 23.055 seconds: adaptive mode remained
enabled, the independent planner remained disabled, and planner resets were zero.
That trace exposed abrupt correction removal on takeoff; the final build now
decays this offset and includes a regression test. Final visual acceptance is
still pending user testing. Reach limits and terrain sampling can still prevent
the solved foot from reaching its requested target.
