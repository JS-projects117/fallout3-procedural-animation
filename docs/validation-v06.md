# 0.6 validation ledger

## Captured procedural/native switching: 2026-11-12

Player trace for process 21112 contains 2,125 rows through animation time
35.681965 seconds. Reset-counter increments total 139: 79 initial-ground misses,
36 landing-ground misses, 23 landing-projection bound failures and one support
height change. Consecutive recorded frames (<0.1 seconds apart) include 61
per-foot weight decreases greater than 0.4, including full 1-to-0 drops on reset.
This substantiates the reported procedural/native switching; it does not identify
the geometry behind every failed query. The recorded session was unarmed.

0.6.3-alpha adds a 0.20-second retry cooldown after failed ground validation and
a 0.14-second quintic rotational handoff when a reset removes an influenced leg
pose. The handoff operates on thigh/calf/foot rotations, preserves segment lengths,
does not retain unverified ground targets, and does not mark failed contacts as
supported. Airborne/reset lifecycle clears it; a large actor yaw change suppresses
capture of a stale orientation. Safety fades from reach/torsion alone are unchanged.
This addresses abrupt fallback and rapid retrying, not all terrain misses or
all 61 weight drops. Visual effectiveness requires another captured test.

All 20 native suites pass, including release continuity at 30/60/120 FPS,
hierarchical bone-length preservation, no invented support, airborne clearing
and ground-query retry cooldown. Logging remains enabled for comparison.

## Player IK diagnostic capture: 2026-11-12

User reported visible flicks into position. Detailed motion tracing was disabled
during that session, so the existing five-second heartbeat cannot establish the
frame-level cause. Enabled local `Diagnostics.MotionTrace=1` for the next test.
The new `motion-trace-v2.csv` extends the existing player trace with aiming,
step duration/elapsed/carry, retarget flags, cumulative resets and last reset
reason, plus both rendered knee positions relative to the actor. Existing columns
retain native/rendered feet, IK targets/weights, endpoint errors and hip shift.
The reset reason is historical unless the reset counter changes on that row.

Capture is third-person player locomotion only: first-person, excluded native
actions and impact-only paths are not recorded here. Gaps must not be treated as
consecutive animation frames. Compare native foot motion with corrected foot and
target deltas using dt, then correlate weight changes, resets and step duration;
fast foot motion alone is not proof of a bug. CSV is in
`%LOCALAPPDATA%/FalloutProceduralAnimation/motion-trace-v2.csv`.

All 20 native suites passed (0.89 seconds), including a CSV write/read schema
check. No movement parameters changed in this diagnostic revision. Logging can
add disk overhead and should be disabled after a short reproduction. The earlier
reported flick is not yet attributed to a specific cause.

## Turn and cautious-gait follow-up: 2026-11-12

User observed leg twisting during rapid turns and wide, rapid steps while aiming
or backing uphill. The 0.6.2-alpha revision caps captured half-stance width at
16% of leg length. Contact influence fades between 0.55 and 1.05 radians of
actor-to-foot heading mismatch; turning beyond 0.35 radians requests a replant.
This deliberately yields to native motion during excessive torsion rather than
forcing a locked foot to follow a rapidly turning knee. Knee poles follow foot
heading within 0.45 radians of the actor, with reduced lateral pole offset.

Aiming, backward travel and verified uphill motion use a shorter touchdown lead
(at most 32% of leg length) and lower lift (at most 5.5%). Their nominal step
interval is at least 0.40 seconds through 2.4 m/s. Acceleration and reach safety
may still shorten acquisition steps; this is not an unconditional cadence cap.
Native actor speed is unchanged. Rough-ground vertical reach remains limited.

All 20 MSVC Win32 Release suites passed (2.28 seconds). New tests cover sharp
turn release and recovery, wide authored stance, aimed backward uphill cadence
at 30/60/120 FPS, bounded knee heading and shortest-path heading wraparound.
Visual acceptance remains pending. User preference: launch Fallout windowed;
retain the existing 1176 by 664 window size.

## Armed follow-through validation: 2026-11-12

After the user disabled Smart App Control, rebuilt with MSVC Win32 Release:
all 20 CTest suites passed (4.35 seconds), including the new armed carry,
weapon action-slot, first-person eligibility and smooth swing regression checks.
The build script staged the updated DLL successfully. Prior signing-policy
failures below are historical. These tests validate synthetic adapter behavior;
in-game visual acceptance of the new weapon overlay remains pending user testing.

## Validation retry: 2026-11-12

Re-ran the current Win32 Release suite: two passed, 17 executables could not
start, and plugin bootstrap failed with load error 4551. Code Integrity event
3077 still identifies policy `0283ac0f-fff1-49ae-ada1-8a933130cad6`.
Read-only `CiTool -lp -json` identifies that enforced policy as
`VerifiedAndReputableDesktop` (Smart App Control); the built DLL is unsigned.
This is an operating-system execution block, not evidence of a test assertion
failure. Installation and game launch remain pending successful validation.

## Armed animation follow-up: 2026-11-11 (not installed)

User reported native weapon animations suppressing procedural motion. Source
inspection identified explicit suppression, rather than establishing a later
renderer overwrite:

- Active weapon actions previously forced the entire third-person adapter into
  impact-only mode. The exception now distinguishes AnimData slots 2 through 6
  (arms/hands/weapon layers) from base, movement and special-idle slots. Upper
  weapon actions retain the independent locomotion pass. Base/movement actions,
  excluded groups, stagger, knockdown and death retain their existing protections.
- Non-aimed carry now transforms both authored hand targets, fingers, weapon and
  muzzle by the same procedural spine delta. This keeps the current native
  weapon action underneath the overlay instead of world-locking the assembly and
  cancelling torso follow-through and bullet response. Aiming retains authored
  weapon axes. Bone-length validation and transactional fallback remain active.
- First-person rigid assembly sway now admits weapon action groups 23 through
  163, including firing/reloading. Camera transforms and authored local animation
  remain untouched. First-person aiming still disables sway; this change does
  not add first-person bullet impulses.

Added native adapter regressions for attached and separate weapons, relative
grip, torso angular response, aim preservation and action-slot classification.
Updated first-person eligibility coverage. The integrated DLL and test targets
compile with MSVC Win32 Release. Native execution remains blocked: two suites
passed, 17 could not start, and the plugin bootstrap reported load error 4551.
Windows Code Integrity event 3077 identifies signing-policy rejection under
policy `{0283ac0f-fff1-49ae-ada1-8a933130cad6}`. No policy settings were changed.
No updated plugin was installed and Fallout was not launched as a ready test.

Required before installing: complete native CTest in an authorized environment
that permits these binaries, then test idle/walk/fire/reload with a drawn weapon,
third-person incoming hits, aim transitions and F8 comparisons. This source
change is not yet runtime-validated and the historical results below do not
validate it.

## Follow-up source change: 2026-11-11 (not installed)

Resumed the animation-feel work from the prior conversation. The ordinary swing
lift now uses `64*t^3*(1-t)^3` instead of `sin(pi*t)^2`. The new curve preserves
the requested midpoint clearance and has zero velocity and acceleration at both
support boundaries. Analytic derivatives also feed the existing braking retarget.
Timing, horizontal endpoints, support ownership and reach limits are unchanged.
This removes a mathematical acceleration discontinuity; visual improvement has
not yet been established. Rough-terrain reach remains unresolved.

Added regression checks for support-boundary position, velocity, acceleration,
apex clearance and bounded lift at 0.14, 0.23 and 0.40 second swing durations.
MSVC Win32 Release compilation and linking succeeded. Native validation is blocked:
CTest passed two suites, could not start 17 executables, and the plugin bootstrap
test failed with `LoadLibrary` error 4551. Directly launching the planner test
reported "An Application Control policy has blocked this file". These are not
passing regression results. The build script stopped before package staging;
the installed plugin and existing release archive were not replaced.

Next: run the full native suite in an environment permitted to execute these
build artifacts, then compare takeoff, touchdown and braking in-game before
installation/release acceptance. The historical results below apply to the
previous build, not this follow-up.

Recorded 2026-11-09. This is an experimental preview; numerical execution and
visual acceptance are separate checks.

## Automated checks

- All **20 MSVC Win32 Release CTest suites passed** in the current integrated
  build, including the native step adapter, scene restoration, armed grips,
  ground-query filter, hit-event queue and inline-hook preservation tests.
- All **10 portable mathematical suites passed** with independent Clang/WASI
  compilation. These checks do not exercise Fallout's renderer or native ABI.
- Re-run native coverage with `ctest --test-dir build/win32 -C Release --output-on-failure`.

The final pelvis/plane and step-bridge build also completed the local runtime
checks below. Subjective visual acceptance and broad compatibility remain open.
The separate combat run deliberately used `ProceduralSteps=0`; its evidence is
about hit delivery, not gait quality.

## Verified bullet delivery

The supported executable's actual delivery routine is `0x0071C930`: ECX is the
actor and its one stack argument is a live `HitData` record; it returns with
`RET 4`. The observer at `0x0071CA90` runs after the deferred-hit branch and the
process `SetLastHitData` call. ESI is the actor and EDI is the record. It preserves
registers, flags and full x87/SSE state, then replays `mov eax,[edi]; push 0x80`
and continues at `0x0071CA97`. A synthetic harness exercises this exact observer,
including a nonempty x87 stack.

Executable disassembly and the projectile caller at `0x007CE948` establish the
record's lifetime: native delivery precedes release of its reference count at
`+0x60`. Capture copies fields immediately; queue consumers never dereference
retained actor/source/projectile pointers. Events expire after 250 ms.

The earlier virtual-slot candidate `0x468 -> 0x006FE160` was removed. Its first
argument has a vtable and is **not HitData**, despite an incorrect external header
declaration. Native instructions, rather than that declaration, determine the
adapter's ABI.

Capture accepts the verified MissileProjectile primary vtable `0x00E1C4BC` and
ballistic weapon kinds 3, 5 and 6. Stock humanoid limb IDs were checked against
`PlayerBodyPartData` and `DefaultBodyPartData` in Fallout3.esm. Direction is an
attacker-position-to-impact estimate; severity is bounded damage-derived visual
response, not simulated projectile momentum.

## Live combat: process 13324

Test DLL SHA-256:
`1127FCF9D3E91EA19A9B2AFF7A602004E3A17F93E3022620B7CC3CBE0D131543`.

1. Load the existing outside-Megaton checkpoint in third person, with procedural
   stepping disabled. Temporarily increase player health for the test.
2. Use an armed nearby NPC and normal `StartCombat player` processing. No
   `DamageAV` substitute or direct event injection is used.
3. Introduce a temporary stock gun-equipped raider for NPC-to-NPC combat.
4. Inspect event/actor telemetry, then reload the original checkpoint. Do not
   overwrite user saves.

The local checkpoint is `fpa_hud_20261108_23005qqq6`. The temporary setup used
`player.setav health 10000`, `player.moveto 3b26`, `prid 3b26`,
`setav aggression 3`, and `startcombat player`, followed by a short backward
step to create firing distance. `player.placeatme 0002f6d9 1` introduced the
stock gun-equipped raider. Reloading that checkpoint discarded these changes.
These reference IDs and the checkpoint belong to this local test setup.

Final observed totals: **39 deliveries, 21 queued, 21 consumed; zero faults,
expiry or drops**. Fifteen dead/invalid-target deliveries and three unsupported
projectile deliveries were rejected. A rifle hit reported kind 5, the expected
MissileProjectile table, torso region and 12.937 damage. A launcher event with
kind 9 and table `0x00E195FC` was excluded.

Player `00000014` recorded 18 impulses over 367 response frames. Humanoid NPC
`000C6E91` recorded one impulse over three response frames, then native combat
killed that NPC and the adapter entered its dead-state bypass. These per-actor
samples demonstrate overlay execution, not an exhaustive attribution of all 21
consumed events or subjective animation quality. The game remained responsive;
no adapter exception occurred. The original checkpoint was restored.

Evidence is retained locally in ignored `out/traces/bullet-qa-pid13324.log`
(SHA-256 `C87A1AAD962EEFB6EEC023184C7804B9633F20431986985E54C5C22AE73E05FE`)
and `%LOCALAPPDATA%/FalloutProceduralAnimation/body-runtime.log`.

Bullet reactions currently cover the **third-person player and supported
humanoid NPCs**. First-person arm/weapon assembly sway is a separate feature;
this run does not establish first-person bullet reactions. Native stagger,
death and excluded scripted actions remain authoritative.

## Final locomotion and lifecycle run

Process 24112 ran the integrated DLL with SHA-256
`CAE836EF19C179805763F26884252A2FEAA8F23BCE462F4513C5EB8F2950217B`,
procedural steps enabled, acceleration 10 and braking 18 m/s^2.

Four 0.8-second forward/back/strafe inputs with settling intervals produced
1,255 recorded frames in the initial outside-Megaton segment. Among grounded,
active, fully influenced feet while actor speed exceeded 0.2 m/s, 288 endpoint
samples had 5.074 mm 95th-percentile error. The 149 consecutive planted-foot
samples had 0.0010 m/s 95th-percentile vertical drift (maximum 0.01394 m/s).
These are short diagnostic samples, not population-wide accuracy guarantees.

The worst swinging-foot endpoint error was 0.159 m on uneven uphill travel with
the pelvis correction at its 0.30 m cap. One missing landing sample released the
planner. Reach clamping and terrain fallback remain visible limitations on rough
terrain; the implementation does not stretch bones or enlarge its safety bounds
to disguise them. Fast running still lacks a flight phase, and native footstep
sound timing is not driven by procedural contact.

Subsequent checks covered armed forward/backward movement, jump/landing,
first/third-person switches, loading the copied Megaton save and returning to the
original outside checkpoint, and F8/F9 off/on comparisons. Armed grip telemetry
reported 2,831 successful corrections and no grip fallbacks in the sampled run;
first-person sway recorded 450 corrections with zero errors. Multiple town NPCs
advanced their own step planners (for example actor 00003B5C reached 256 steps).
No adapter fault or permanent disabled state was recorded. Scene transitions
produced 15 detected external world-transform changes; the restoration guard
left those changed transforms alone rather than overwriting them.

Raw local evidence is retained under ignored `out/traces/`:
`locomotion-initial-pid24112.csv`, its JSON metrics, and the three
`acceptance-pid24112-*-runtime.log` files. No screenshots were required and no user
save was overwritten. Test traces and saves are excluded from the package.
