# Animation timing 0.5 research

Historical 0.5 findings below describe that build. For the newer terrain-query
and additive bullet-response implementation and evidence, see the
[0.6 validation ledger](validation-v06.md).

Status: 0.5 alpha integration and live validation. Thirteen MSVC Win32 Release
CTest suites pass. New portable components cover startup amplitude, articulated
secondary motion, observed foot phase and two-arm grip preservation. Native
integration adds per-actor state for supported humanoid NPCs and restrained
first-person arm/weapon sway. Tests also cover native scene restoration and armed
adapter rollback. Live telemetry confirms player gait events and successful
armed grip corrections for both player and a nearby humanoid NPC, with no
intervening transform overwrites in the observed run. NPC ground probes currently
encounter an actor collider (layer 8) and reject it; terrain foot IK for that NPC
is not yet verified. First-person visual acceptance remains pending.

Startup shaping blends from an observed rest pose over at least 0.30 seconds of
actual movement, gated by distance traveled and achieved speed. It does not
retime the native animation clock. Secondary motion adds bounded joint lag and
acceleration response, with reduced apparent weight in free fall. Weapon-specific
mass, directional bullet-hit flinches and new animation clips are not implemented.
Native attack, reload, stagger and death animations remain authoritative.

## Animation references

The user referred to a guide as "thwip". Searches did not identify a reliable
primary animation guide with that name; its identity remains unresolved.
The following are confirmed references, not an attribution of that term.

Anthony Wong's [Overlap and Pendulum Motion tutorial](https://www.animationmentor.com/blog/tutorial-overlap-pendulum-motion-animation/)
explains drag when a moving base leads its joints, followed by catch-up and
continued motion when the base slows. Successive joints have different timing,
and the base path must already be smooth. For this mod, that suggests separate
bounded responses along the torso/arm chains, driven by player acceleration,
braking and turns. Convert artistic frame offsets to seconds; do not make delay
depend on rendering FPS. This adaptation is a design inference, not code from
the tutorial or a complete physical pendulum simulation.

Kevin Koch's [Slow In and Slow Out](https://www.animationmentor.com/blog/Slow-in-and-slow-out-the-12-basic-principles-of-animation/)
describes progressive spacing changes at starts and stops and warns that generic
curve smoothing does not establish appropriate character motion. Different body
parts need different spacing. For the mod, movement acceleration, clip
transitions, and torso settling should agree while input remains responsive.
Indiscriminately smoothing every gait frame would erase the contact rhythm.

Alejandro Garcia's [Weight Gain and Loss](https://www.animatorisland.com/physics-in-animation-weight-gain-and-loss/)
relates apparent weight to vertical acceleration and support, rather than
vertical direction alone. Decelerating a fall loads the body; free fall removes
support. His walk examples show changing load through contact and passing poses.
For the mod, landing response should depend on incoming vertical speed and
ground support; airborne motion should not retain planted-foot constraints.
Mass influences the response to force, but is not a reason to multiply free-fall
acceleration by character mass. These are design implications; native collision
and gravity remain authoritative unless a separately verified movement change
explicitly documents otherwise.

## Native playback timing: read-only findings

Addresses below refer to the locally inspected supported Fallout 3 executable
(1.7.0.3 layout, image base `0x00400000`). They are evidence for engineering, not
portable offsets for other executables. No game memory was changed in this
research. Local FOSE/ButcherPete headers supplied layout hypotheses; native
instructions were used to verify the following fields and uses.

| Object / location | Verified role |
| --- | --- |
| `NiControllerSequence + 0x28` | Sequence frequency; constructor `0x8AC9E0` initializes it to `1.0` |
| `NiTimeController + 0x0C` | Separate controller frequency field; do not confuse it with sequence frequency |
| Sequence `+0x24`, `+0x2C`, `+0x30` | Cycle mode and start/end key times used by native time calculation |
| Sequence `+0x34`, `+0x38`, `+0x3C` | Last input time, accumulated weighted time, last scaled time |
| Sequence `+0x44`, `+0x48` | State and input-time offset used by wrapper `0x49CAC0` |

Native time calculator `0x8AA930` computes an incremental weighted time using
`previousWeightedTime + (inputTime - previousInputTime) * frequency`, then applies
cycle handling. Its second argument controls whether it stores the updated
time history. Initialization with an unset last time follows a separate path.
This is not simply absolute animation time multiplied by frequency.

Wrapper `0x49CAC0` permits states 1 through 3, adds the sequence time offset, and
calls that calculator with history updates enabled. Animation processing can
consume the time before the late body-pose hook. Writing a frequency only around
the post-animation body transform therefore does not establish a correctly
scoped rate change for that evaluated pose.

Native binding at `0x8AE90F` reads sequence `+0x28` and stores controller `+0x0C`
at `0x8AE918`. Conversion code at `0x8AF2B3` / `0x8AF2B6` copies the other way.
These pathways make it unsafe to assume that changing one live field adjusts
every controller, or that later native operations will preserve the change.

The verified movement animation is slot 1 (`AnimData + 0xE4` sequence pointer,
`+0x4E` group). Slot 0 is idle, and retained inactive sequence pointers are not
proof that a clip is currently contributing. Any future rate modification must
respect active state, owner and sequence lifetime, and the existing exclusions.

## What remains unverified for gait-rate control

No safe playback-rate setter or complete scoped update hook was established.
Before enabling it, trace controller evaluation, group transitions and partner
sequences; determine whether root displacement, event/text keys and foot-contact
phase consume the same scaled time. Establish which native paths overwrite
frequency, and restore only values still owned by this mod. Never restore into
a released/reused sequence pointer or overwrite another plugin's newer value.

A possible future design is a bounded ratio between actual horizontal speed
and the authored gait's speed, smoothly returned to the native rate on pause or
exclusion. That ratio requires measured authored speed and a verified evaluation
stage. It is a proposal, not an implemented feature or evidence that rate alone
can supply missing directional poses and modern start/stop animation assets.

## Acceptance additions

- Compare slow start, fast start, braking and reversal with the feature enabled
  and disabled. The pelvis should lead, with restrained sequential settling of
  torso and arms; persistent wobble, stretching and delayed input are failures.
- Compare small drops, running jumps and landings. Compression should reflect
  impact and settle; check ground reacquisition without retained airborne locks.
- Exercise diagonal travel, quick direction changes and crouch/weapon/menu/VATS
  exclusions. No old residual should resume after load, teleport or actor reset.
- Replay identical synthetic motion at 30, 60 and 120 Hz and irregular intervals;
  compare extrema and settling in seconds. Test repeated scene evaluation with
  zero elapsed time for no extra state advancement or compounded transforms.
- If playback rate is added later, log active sequence identity, native/base
  frequency, applied ratio, scaled time and contact phase. Verify event timing,
  transitions and save/load restoration, plus no cumulative foot sliding.

Only original code and documentation belong in the distribution. References
inform the design; their videos, sample animation assets and research repositories
are not included in the release.
