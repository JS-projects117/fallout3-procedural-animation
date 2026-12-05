# Cell transitions and jump momentum

The PID 24232 playtest contained 254 player frames reporting `native: settling
initial skeleton calibration`. Several windows align with crossing exterior
cell boundaries. `contextFor` previously discarded an actor's entire context
when its cell pointer changed, even when actor and loaded skeleton were unchanged.
This repeatedly discarded calibration and helper state during ordinary walking.
Active helper responses were fresh (0–32 ms); these observations do not indicate
a stopped helper process.

The movement filter separately cleared its velocity on airborne bypass. The
replacement retains horizontal takeoff momentum through the normal movement-input
path. Native gravity, vertical motion and collision resolution remain in charge.
The Fallout 1.7.0.3 path was checked in the local f3_decomp reference: ActorMove
0x709320 delegates to 0x767F10; the supplied displacement reaches the controller's
Move 0x8EFE30 and is converted to desired velocity before native state handling.

Shared releases now record the DLL hash and exact source archive in the Chase
project's `build/animation-build.json`. Its installer checks the bundled DLL
against that record before copying files. A new shared build must update that
record together with the DLL, preserving both projects' changes.

Verification: six focused CTest cases and nine bridge/Chase modes passed in
the isolated `build/jump-dropout` Release build. Coverage includes startup and
cell migration, 30/60/120 Hz momentum, queued/aimed launches, yaw, collision
cancellation, landing/reset, crawler/surface traversal, and camera stability.
The installer accepted a matching build and rejected a replaced DLL in a
temporary fixture. The installed and bundled DLL hashes match; backups and
exact build source are in `out/backups/jump-dropout-20261125-194415`.

Live acceptance remains pending: walk across exterior boundaries, jump while
moving (also while aiming), release movement keys in the air, turn the camera,
and jump into a wall. `movement-runtime.log` now records one takeoff vector and
landing velocity per jump. Offline tests do not establish visual acceptance.

## Collision and landing follow-up

PID 13216 exposed two takeoff estimates of 11.977 and 11.226 m/s against normal
sprint motion near 5.8 m/s. Single-frame position differencing could count a
delayed two-frame update as one frame. The movement adapter now uses the native
Move delta time, aggregates position over 80 ms, and bounds normal takeoff by
the recent filtered command. Fresh collision observations reconcile stored
velocity; ordinary ground input can accelerate again after contact.

Landing animation groups previously rejected the movement filter before its
landing branch ran. Active carry and a 450 ms landing interval now admit those
groups. Touchdown retains collision-limited carry instead of replacing it with
a potentially zero position sample; held movement bridges zero root-motion
landing frames, and releasing movement applies normal braking.

The bridge also used its canonical base pose before the first matching helper
response after a reset. It now keeps current native motion during that wait.
No broad collision gait change was made without evidence: active helper ages
were 0–31 ms, and longer recorded gaps correlated with native special actions
or menus rather than repeated exterior-cell calibration.

Seven focused CTest cases and nine compatibility modes passed in the isolated
`build/collision-recovery` build, including delayed-position reproduction,
both movement profiles' landing continuity, collision recovery and helper
session handoff. Installed and bundled DLL SHA256:
`d42962854b241793b267571c3c5bda67facc037f30fc948b17b2802c76c1da4f`.
Exact source and rollback: `out/backups/collision-recovery-20261125-202035`.
Live feel and remaining collision cutoffs still require playtest confirmation.
