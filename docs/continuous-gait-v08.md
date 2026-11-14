# Continuous procedural gait preview (0.8)

The 0.7 native-cycle approach was rejected after user testing: its authored walk
was still visibly rigid. The default now uses the independent step planner.
AdaptiveGait=0 and ProceduralSteps=1. F8 disables the mod; F9 disables procedural
legs for diagnosis. Native walking is not the automatic terrain/reach fallback.

Procedural ownership stays active through terrain misses and excessive reach or
heading differences. Targets are bounded to 65% of leg length horizontally;
foot heading is limited to 0.45 radians from actor heading. Pelvis direction
warping is disabled with procedural legs. Terrain rays start at controller-floor
height, preventing an elevated authored foot from seeding the probe height.

Missing terrain uses a visual floor estimate tied to controller height, without
marking it as a verified collision. This may float or penetrate on uneven terrain.
Jumping, excluded actions, invalid data, teleports and disabling the mod still
release ownership; this changes grounded locomotion, not all game animations.
Native skeleton dimensions and upper-body actions remain inputs. No animation
assets are deleted. Existing cadence and swing curves still need visual testing.

Regression coverage includes sustained missed rays with full procedural weights,
sharp turns, backward uphill travel and bounded target reach at 30/60/120 FPS.

## 0.8.1 trace-driven corrections

Session 1904 (899 frames) showed brief controller-state flickers and stale target
heights on slopes. The planner now bounds target height around the current
controller floor, and the runtime projects requests into each actual hip's reach
before both normal and weapon-recovery solves. Reach is 97% of total leg length,
with a minimum radius to avoid the folded singularity. This can sacrifice ground
contact when the requested pose is impossible; it does not prove natural gait.

Procedural pelvis accommodation is capped at 8 cm (previously 30 cm). Brief
support losses get up to 60 ms grace only after established grounding and while
absolute vertical speed stays at or below 1 m/s. Jump animations bypass grace;
sustained falls release it. Ground rays remain actual queries, not fabricated hits.

Logging now uses motion-trace-v4.csv, preserving v3. New reach-clamp distances
keep requested-target corrections visible independently of solver endpoint error;
ground_grace identifies retained support frames. All 21 suites pass, including
30/60/120 FPS ground continuity, real fall/jump release, descending-floor bounds
and reachable solver endpoint regressions. In-game visual acceptance is pending.

## 0.8.2 planning and reset diagnostics

The planner now uses measured hip height and a 6 cm pelvis allowance to determine
horizontal reach before selecting the landing lead. Lead is capped at 20% of leg
length (and 65% of the available horizontal reach), rather than the previous
55% leg-length forward allowance. The final IK safety projection remains.

Zero-time render updates preserve simulation state instead of treating them as
invalid timing. Player runtime resets now record source line, prior animation
time, controller state and last status in body-runtime.log. This addresses a
known reset path but does not establish the cause of both session-26560 drops;
the next run is needed to identify any remaining lifecycle resets.

Tests exercise continuous ownership and identical foot targets across zero-time
updates, as well as upright hip-height constraints during turns and descents.
The build script supports -Clean for rebuilding when source/binary timestamps
cannot be trusted after a system-clock change. Final installation is hash checked.
