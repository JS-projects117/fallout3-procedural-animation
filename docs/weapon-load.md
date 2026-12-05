# Weapon gravity and inertia

Held firearms now use an effective mass, balance lever and rotational inertia
profile for pistols, compact long guns, rifles and heavy weapons. These are
authored tuning estimates, not a conversion of Fallout inventory weight to kg.
The visible body grips remain the foundation in both camera views.

Physical actor acceleration drives translation and the effective gravity load.
Turning and looking produce bounded angular lag. Exact damped-spring updates
retain position and velocity across normal aiming changes; recoil and existing
foot/landing responses remain separate. The static relaxed sag is approximately
2.6 degrees for pistols, 9.3 for rifles and up to 12.6 for heavy weapons
with the strong carry preset. Relaxed turn lag is doubled and translation
response increased 65%, with an 8.5cm total load-offset limit. Aiming uses
firmer support and compensates static gravity to retain authored sight zero.

The input is the physical actor position, excluding procedural pelvis movement
and Enhanced Camera's presentation offset. Teleports, time discontinuities,
invalid inputs and weapon changes clear history. Reload/equip/holster modes
release the load immediately. Existing arm reach, gun-stock clearance and
native rendering-bound publication remain in place. State belongs to each
actor through the existing context exchange.

The native long-gun path applies one shared transform to both hand targets;
pistol carry affects its holding hand, while pistol aim moves both hands.
This changes supported firearm carry/aim/fire response, not melee weight or
native reload choreography. Existing spring-driven landing dip is retained.

Research: [FPS-animation-POC](https://github.com/rdstrcorpse/FPS-animation-POC)
provides useful attachment-frame ideas under MIT but has prototype spring
limitations. [Jeh3no's weapon system](https://github.com/Jeh3no/Godot-simple-FPS-weapon-system)
demonstrates composed sway/tilt under MIT. Neither supplies a complete gravity
model. No third-party code or assets were copied into this change; the load
model uses independently written analytic damped-spring equations.

Validation includes gravity equilibrium, mass ordering, stationary aimed zero,
constant-speed motion, turning direction, freefall unloading/landing recovery,
30/60/120Hz agreement, input faults and lifecycle resets. Weapon CSV diagnostics
now include load pitch/yaw/roll and pistol translation. In-game acceptance must
compare pistol/rifle/heavy carry, turns, stops, jumping, aiming, reloads and
Pip-Boy use in both third person and Enhanced Camera first person. Bounds and
reach checks do not prove absence of visual clipping for every weapon mesh.

## Jump carry and weapon-switch calibration

Airborne sidearm load samples remained active in PID20908; the visible reset
was the base arm pose inherited from the native jump. Relaxed one-hand carry
now retains the last accepted pre-weight grounded arm frame relative to the
body during a genuine jump, then applies dynamic load/recoil normally. Cold
air starts, changed weapon/skeleton/session, aim/reload/equip and changed limb
lengths invalidate the carried frame.

100STYLE torso/neck directions are neutral-relative. Retargeting must retain
measured segment lengths without also inheriting the forward lean of the
armed calibration pose. Native armed/action routes retain their own handling.

Fast heading changes release foot contacts above2.5rad/s or35degrees of
accumulated locked turn; settled idle feet may replant without waiting for a
source swing phase. This bounds planted-foot twisting without changing actor
yaw or physics. Live visual validation remains required.

## Velocity-scaled shoulder support

The next layer shares visible load through the clavicles and upper arms. Its
inputs are physical actor speed/acceleration, weapon mass/balance profile,
actual foot height differences, ground state and consumed ammunition. It has
no free-running bob or per-frame random noise. Heavier weapons settle more;
steps and starts/stops alter the support response. Aiming smoothly returns
the added response to zero. Reloads and unsafe actions release it immediately.

The adapter saves both wrists and the attached gun frame, rotates the
clavicles within arm reach, then solves both arms back to those saved targets.
Existing weapon inertia/recoil remains responsible for gun movement. Shoulder
branches do not move the neck or head, preserving Enhanced Camera placement
in both views. Rotation preserves measured arm lengths; no skin/bone scaling
is used. Small shot impulses affect slower support recovery, not muzzle kick.

Research references (ideas only; no copied code/assets):
- https://www.devunallocated.com/projects/project-killhouse/procedural-weapon-animations ? separate velocity/direction, recoil and recovery layers.
- https://theorangeduck.com/page/spring-roll-call ? timestep-correct springs and continuous response.
- https://github.com/V-Sekai/RenIK/blob/master/renik.cpp ? shoulder adjustment followed by hand IK; repository MIT license.
- https://github.com/InteractiveComputerGraphics/PositionBasedDynamics ? MIT compliant-constraint implementation; a full solver is not imported here.

Future distinct work: weapon-length-aware wall retraction and aim-aware
regripping, subject to preserving native interactions. Increasing generic
sway amplitude alone is not a substitute for these mechanisms.

## Combat shotgun comparison trial

The vanilla combat shotgun (base form00004327, type5/reload3) now uses the
Fat Man's effective mass/balance/inertia during relaxed carry, plus1.5x lateral
sway and the heavy weapon step/landing weight factor. This targets slower
settling and more visible travel; it does not increase the global gravity cap.
Aimed load and recoil retain their previous response. Other forms, including
The Terrible Shotgun and Charon's variants, are excluded from this trial.

PID20608 already showed similar peak load pitch for shotgun(.219rad) and
Fat Man(.220rad), so peak sag alone was not a useful distinction. The test
instead emphasizes the inertia and sway the user preferred. Compare walking,
stopping, turning, aiming, firing and reloading before promoting it elsewhere.

Current one-handed melee investigation: PID20608 relaxed baton torso tilt
was approximately3-8degrees; larger bends occurred during native equip,
block, attack or transition intervals. This does not prove those actions look
correct. Additional action-group/phase diagnostics are needed to distinguish
stale routing from undesirable authored poses; attacks are not blanket-disabled.

Further PID20608 analysis isolated a distinct relaxed melee defect:217samples
had median upper-arm shoulder yaw39.9degrees versus hip yaw-0.35degrees
(relative to physical actor heading). Captured armed torso/shoulder references
retained axial twist even after the forward-lean correction. The corrective
retarget must remove captured axial bias only for relaxed one-hand movement,
retain source motion, and leave native attack/block ownership intact.

The shotgun trial sway multiplier eases over120ms when entering/leaving
relaxed carry; it is not switched abruptly on aim.

## Accepted firearm carry preset

After user approval of the shotgun trial, relaxed sway is reduced from1.5x
to1.35x (10percent below the trial) and applied across firearms. Long guns
use the accepted heavy effective load. Pistols and compact guns receive
moderately increased, lighter support profiles rather than a launcher mass.
The per-actor sway gain eases back to1 when aiming/firing. Aimed gravity
compensation, recoil, native reloads and the separate melee posture system
retain their existing ownership. This supersedes the exact-form shotgun gate.
