# Portable core contract

The C++17 library has no third-party dependencies and does not access the filesystem, clock, game, or renderer. The caller supplies time and owns all state.

## Coordinates and solver

Use a right-handed coordinate system with +Y up, metres, and seconds. Inputs to a solve share one coordinate space. The Fallout adapter must convert positions, directions, units, and rotations consistently; Fallout's actual mapping is not established yet.

`solveTwoBone` returns joint and endpoint positions, not skeleton rotations. Segment lengths must be finite and positive. Ratios below 1e-8 are rejected as ill-conditioned. Reach is clamped slightly inside the geometric limits using a scale-relative margin. Invalid inputs return `invalid` and finite default output; callers must inspect status.

The pole is a position controlling the bend plane. A singular pole uses the previous bend direction; without a usable previous direction, a deterministic axis is chosen. That last-resort axis is coordinate-dependent, so rotational covariance is only expected with usable transformed hints. Arbitrarily discontinuous poles can still cause a bend flip; temporal pole filtering is future work.

## Foot planting

The caller creates a separate `FootState` for each foot and each actor/skeleton generation. A candidate terrain contact is acquired only while eligible and in stance, within reach, and on an accepted slope. The captured target stays fixed in world space. A fresh candidate does not move an already planted foot.

While planted, `anchorSupported` must describe the old anchor's support. The adapter uses `supportId` and a query near that old position; a successful query under the moving actor is insufficient. Moving supports are outside this first version.

Loss of stance, eligibility, support, or reach starts a timed release. Weight fades linearly in seconds. No reacquisition happens during release, including its completion frame. The next eligible frame may acquire a new target. Threshold crossings remain sampled events; linear blend weights are frame-rate independent for equal elapsed times with the same transitions, not a promise of identical contact decisions at every sample rate.

A zero timestep preserves contacts. A reset clears them immediately, even at zero timestep, without reacquiring. Use reset for teleport, save load, actor reuse, and skeleton replacement. Invalid numeric inputs clear state and return false. Disabling the whole plugin should stop applying corrections immediately; fading eligibility is for ordinary movement transitions.

## Adapter output

`solveLeg` combines contact state and IK, deriving its root from the hip. Zero output weight means use the base animation unchanged. A clamped solution is usable but may miss the terrain target; the adapter must not stretch bones to hide that difference.

The adapter will convert the solved chain into local bone rotations while preserving lengths and twist, then blend against the base pose. The stored normal is available for future sole alignment. Pelvis compensation, foot orientation, animation stance detection, and native transform writes are not implemented.

The base knee position is included in the frame contract for future bend-hint derivation and diagnostics; this version uses the explicit pole. `previousBend` is caller-owned per leg. Discard it together with contact state on actor/skeleton lifecycle resets.
