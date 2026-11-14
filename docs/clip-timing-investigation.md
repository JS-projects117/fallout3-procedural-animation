# Scoped locomotion timing investigation

Read-only native inspection, 2026-11-09. No timing hook or sequence-field write
was installed during this investigation. Addresses refer only to the supported
local Fallout 3 executable layout.

## Common consumption point

Rechecked `0x49CAC0`: it accepts sequence states 1 through 3, adds sequence
`+0x48` to input time, and calls `0x8AA930` with history storage enabled.
Hooking this wrapper alone does not cover pose evaluation.

A scan of relative calls in the executable text section found the following
calculator callsites (each listed instruction was checked in disassembly):

| Callsite | Role / evidence |
| --- | --- |
| `0x49CAE0` | Active-sequence wrapper described above |
| `0x49CCEE`, `0x49CE08` | Other game sequence paths; exact semantics still require investigation |
| `0x8ABF8E` | History disabled; subsequent code reads sequence text-key data at `+0x20` |
| `0x8AEBFA` | History enabled; resulting scaled time passed to pose evaluator `0x8AC200` |

The pose path at `0x8AEBC0` also follows `partnerSequence +0x58`, invokes
text-key mapping at `0x8ABF70`, and divides mapped time by its own frequency.
Partner sequences therefore need separate synchronization validation; exclude
them from an initial implementation.

`0x8AA968` is the common frequency read (`fld dword ptr [esi+0x28]`). The next
instruction multiplies by the elapsed input time. The subsequent addition uses
weighted previous time. At `0x8AAA48`, the native history flag controls writes
to weighted time `+0x38`, input time `+0x34`, and scaled time `+0x3C`.

## Concrete implementation proposal

Intercept the common frequency load, supplying **native frequency times a
bounded per-sequence ratio**, while leaving original frequency, input time,
cycle handling, history writes, and pose/event consumers native. This avoids
temporarily modifying a shared field, and cannot accidentally leave an altered
frequency after a sequence is released. It also covers history-disabled text
queries, which must agree with history-enabled pose queries.

The patch span begins with `D9 46 28 D8 4C 24 04` at `0x8AA968` (seven bytes,
frequency load and elapsed-time multiply); resume at `0x8AA96F`. A bridge must
reproduce both instructions using the original stack-relative elapsed-time
operand. Preserve all registers, stack layout, and x87 state. **Preserve EFLAGS**:
the comparison of cycle type at `0x8AA960` is consumed by the branch at
`0x8AA97F` after this floating-point work. A C++ helper cannot simply be called
with the existing x87 stack exposed; use a correctly aligned FP save/restore
area and explicit result storage, or another proven bridge preserving the full
floating-point environment. Signature mismatch must disable this feature.

Compute/update the ratio once per actor simulation sample, never once per
calculator call. Publish only value snapshots keyed to the current live owner,
process, manager, sequence identity, and animation group. Duplicate pose/text
queries use the same ratio. A changing ratio must not reset native history.

The local ButcherPete headers identify sequence `+0x40` as manager owner,
manager's inherited `+0x2C` as target scene object, AnimData `+0xD8` as manager,
and `+0xE4` as locomotion sequence. These establish a promising ownership route:
resolve the manager target through the existing bounded `binding::findOwner`,
obtain current process AnimData, require manager and sequence equality, and
require active locomotion group 3 through 10. The offsets still need runtime
cross-checks at this new entry point; SDK declarations alone do not establish
safe lifetime or callback timing. Do not dereference cached actor/sequence
pointers merely because an old snapshot contains them.

Use ratio 1 for unsupported owners, first-person trees, non-locomotion slots,
partners, jumps, transitions not yet validated, excluded upper-body actions,
menus/VATS, stale measurements, or identity/lifecycle changes. Existing body
and movement eligibility should agree with the timing adapter. Do not change
global time or a controller manager's rate, which would retime attacks too.

An initial conservative range could be 0.65 to 1.15, smoothly approached over
roughly 0.10 seconds. These are proposed tuning values, not measured authored
stride speeds. Player measured horizontal velocity and existing desired-motion
telemetry can support a startup/braking ratio. Full cadence matching requires
authored distance per cycle or a validated steady-state baseline per clip.
NPC requested velocity is not established by current player telemetry.

## Required evidence before enabling

Log native frequency, effective ratio, input/weighted/scaled time, active group,
partner identity, actor/manager/sequence identity, and calculator callsite.
First confirm whether native frequency or AnimData's documented movement speed
multiplier already tracks the same speed change; blindly multiplying that
correction again would over-slow movement. Validate one shared ratio across
event and pose queries, unchanged loop boundaries, and unchanged attack/reload
timing. Verify transitions, pauses, blocked movement, repeated passes, unload,
and save/load. FP/register preservation needs an isolated bridge test before a
game run. Timing can reduce speed mismatch; it cannot supply missing authored
directional poses, anticipation, or turn-in-place assets.
