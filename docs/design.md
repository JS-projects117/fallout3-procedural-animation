# Proposed design

## Initial visual target

One humanoid character keeps its feet against uneven static terrain while the existing animation supplies the base pose. Use bounded pelvis adjustment when needed to keep targets reachable. Blend the effect out during airborne motion and unsupported states.

Foot placement during standing is the first IK demonstration. Walking adds stance detection and world-space foot locking; it is a separate milestone. Climbing, active ragdolls, combat reactions, and all-creature support are later possibilities.

## Accepted direction: animation-aware whole-body corrections

Preserve the current animation's intent, including replacement animations from other mods. Each update starts from the freshly evaluated base pose. Apply bounded corrections rather than imposing a separate gait or accumulating offsets from previous frames.

The longer-term scope includes hips, torso, head, and arms as well as feet. Introduce these modules independently after foot placement is validated. Preserve authored stride, posture, gestures, and weapon actions. Whole-body coordination matters: changing a chest or pelvis also affects descendant bones, even when direct arm corrections are disabled.

Combine pose movement with action state and animation metadata where the engine exposes reliable signals. Pose alone cannot reliably distinguish a step from a kick. Uncertainty reduces correction weight; unknown actions and unsupported skeletons default to no correction.

| Situation | Planned policy |
| --- | --- |
| Recognized standing/walking | Ground contact and limited hip adjustment first; restrained body follow-through later |
| Aiming, reloading, attacking | Initially preserve the upper-body chain and suppress parent adjustments that disturb weapon alignment; leg corrections require separately verified support |
| Sitting, terminals, scripted scenes | Fade corrections out when the transition is known; bypass immediately when pose validity is uncertain |
| Jumping, falling, ragdoll | Release contact state and bypass inappropriate grounded corrections |
| Unknown animation or skeleton | Pass through the base pose until classified or enabled by a tested profile |

Compatibility levels: conservative corrections during recognized locomotion by default; stronger adaptive behavior only with reliable contact/action signals; explicit profiles for unusual animations and skeletons. Provide per-module controls and animation/skeleton exclusions. Native hook conflicts require separate investigation and cannot be solved by pose blending alone.

The portable policy, stance, pelvis and rotation utilities are implemented in
body.hpp/body.cpp. The 0.3 native adapter classifies a conservative stock animation
subset and protects weapon/unsupported actions. See whole-body-test.md for the
implemented scope and remaining in-game acceptance; this design is not a claim
that all compatibility cases are validated.

## Implementation plan (portable items completed; native acceptance ongoing)

1. Implement a portable action/confidence policy producing weights for feet, pelvis, torso, head, and arms. Cover parent-chain restrictions and unknown-state fallback with synthetic tests.
2. Prototype stance inference from supplied pose samples, with acquisition/release thresholds and hysteresis. Gate it with action eligibility; test walk, run, limp, kick, pause, and abrupt clip transitions using synthetic traces.
3. Add bounded pelvis compensation for two feet, with explicit handling for conflicting/unreachable targets. Preserve limb lengths and blend back to the base pose.
4. Add quaternion correction/blending utilities, rotation limits, and a documented adapter contract for preserving bone twist. Actual Fallout bind-axis conversion remains a Windows task.
5. Create an offline pose visualization comparing base and corrected poses on synthetic ground. It should expose contact state and correction weights and must be labelled a synthetic demonstration, not Fallout validation.
6. Define a versioned compatibility profile format and validation rules once the policy inputs are stable. Reserve engine identifiers until they can be observed rather than inventing IDs or addresses.

These six portable/configuration items now have implementations and synthetic
checks. Numerical and synthetic visual results do not prove in-game compatibility.

## Separation of responsibilities

1. Fallout adapter reads the base pose, actor state, timing, and terrain contacts.
2. Portable contact logic chooses or retains targets and blends their weights.
3. Portable IK solves joint positions from limb lengths, targets, and bend hints.
4. Fallout adapter converts the solution into skeleton-local rotations and applies it at a validated update point.

The adapter owns engine pointers, actor lifetime, bone lookup, coordinate conversion, collision queries, and engine-specific state detection. The core accepts plain data and never calls Fallout, Unity, or Minecraft APIs.

## Portable contracts (implemented in include/fpa/core.hpp)

- Two-bone solver: root, target, bend hint, positive segment lengths; returns joint and reachable endpoint plus a status describing invalid or clamped input.
- Explicit coordinate convention and units at the adapter boundary; do not assume the source projects share axes or scale.
- Contact sample: hit flag, position, normal, and optional support identity. Initial scope is static terrain.
- Per-foot state: unplanted, planted, or releasing; target, blend weight, previous bend direction, and elapsed time.
- Frame input: elapsed seconds, base pose, movement, and eligibility flags. Never assume Minecraft's tick rate.
- Output: target pose corrections and weights, with explicit fallback to the unmodified base pose.

Use animation-derived stance signals where available for humanoid walking. Do not transplant the crawler's fixed diagonal-pair schedule into a biped.

## Existing local source candidates

Paths below are relative to the original machine's Documents directory. They are references, not bundled dependencies; source review has not established their redistribution terms.

| Source | Reusable part | Adaptation needed |
| --- | --- | --- |
| `murder-minecraft/src/main/java/org/murdervasion/murdervasion/client/TwoBoneIk.java` | Analytic two-segment solver, bend hint, reach clamping | C++ math types, scale-aware tolerances, invalid-input handling, bend continuity |
| `murder-minecraft/src/main/java/org/murdervasion/murdervasion/client/CoachCrawlAnimator.java` | World-space plants, terrain probes, velocity prediction, step arcs, reset conditions | Replace collision APIs and tick timing; redesign scheduling for humanoids |
| `murder-minecraft/src/main/java/org/murdervasion/murdervasion/client/CoachCrawlerPose.java` | Converting solved limb positions into a posed chain | Fallout bind axes and hierarchy; preserve bone lengths instead of copying mesh stretching |
| `TrueApocalypse/src/main/java/org/mobelution/mobelution/client/ProceduralGrips.java` | Persistent surface anchors and release when unreachable or unsupported | Fallout collision queries, actor lifetime, and transform conversion |
| `TrueApocalypse/src/main/java/org/mobelution/mobelution/animation/RuggedMotion.java` | Distance-driven gait, individual variation, limp and body sway | Tune for Fallout proportions and animation blending |
| `video-generation-project/archive/unity/Assets/Scripts/ProceduralHeadMotion.cs` | Speed-dependent procedural look targets | Replace Unity's built-in look-at solver and callback |

The Unity source documents direct bone edits being overwritten by later pose processing. This motivates validating the Fallout update point early; it is not evidence of an identical Fallout pipeline.

## Numerical acceptance cases

- Reachable targets preserve both segment lengths within a defined tolerance.
- Targets too close or too far produce finite, bounded solutions.
- Coincident root and target, collinear bend hints, and near-straight limbs avoid NaNs and unstable flips.
- Invalid lengths and non-finite inputs return a defined failure result.
- Rotating or translating the input produces the corresponding transformed solution.
- Equivalent motion sampled at different frame rates yields comparable contact transitions.
- A planted target remains fixed as the actor moves; teleport, actor reset, lost support, and airborne transitions release it safely.

The portable test suite now covers the initial solver and contact-state cases. See README for executed validation; engine and visual checks remain pending.

## Windows integration acceptance

1. Plugin loads and reports the supported executable version.
2. Read-only bone inspection identifies the intended skeleton and transforms.
3. One bounded bone adjustment is visible and can be disabled cleanly.
4. Terrain queries and transforms agree with visible ground locations.
5. Standing foot placement works on level ground, slopes, and steps.
6. Walking, animation transitions, VATS timing, equipment changes, actor unloading, death, and save loading do not leave stale state or corrupt poses.

Engine hooks, update order, collision access, and compatibility with other animation plugins remain unverified. A successful portable solver alone does not prove a working Fallout mod.
