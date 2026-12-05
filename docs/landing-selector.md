# Supported-ground animation selection

The prior guard started `PlayGroup` and then called `ResetSlot(1, .06)`.
That sequence did not prevent a landing: `PlayGroup(0x461690)` immediately
starts its sequence through `0x460AF0` and updates it through `0x45F220`.
`ResetSlot(0x45DB50)` then clears the current sequence, group and queued group;
it does not release queued walking. Repeated selection could therefore restart
landing and discard locomotion repeatedly.

The verified Actor animation selector at `0x71F3C0` chooses landing groups
170/179-182 before PlayGroup, sets pending action 12, and calls `0x6C5B70`.
Suppressing PlayGroup is too late to prevent those earlier side effects.

The replacement patches only the CALL at **0x72038A**. Its original target,
`0x919EF0`, is `mov eax,[ecx+0x10]; ret`. The caller supplies controller+0x260,
so the value is the native state at controller+0x270. The immediate caller
switch at `0x72038F` handles 0 (landing), 1/2 (fall), and otherwise branches to
`0x720474`, continuing ordinary directional animation selection.

For the exact current player controller, supported ground previously observed,
no real flight, no queued jump, and native state 0 or 2, the adapter returns 3
**to this one animation-selector call**. This is a default-branch sentinel;
it is never stored as a physics state. Real jumps, unsupported falls, landing
cooldown, disabled/menu policy, NPC contexts and unknown states retain the
original getter value. The shared landing gate and bounded support probe remain
the authority for ground classification.

Install signatures verify the caller's `lea/call/sub/branch` sequence and the
original getter. Neither global PlayGroup nor the footstep call is patched.
No clip, action, controller or queued-animation data is written by this adapter.
A restart is required when replacing a build containing the earlier hooks.

Evidence: local `out/research/f3_decomp` revision `f5bac1b54fc8fde16294c1d6779f27407d0a117b`,
`src/f3staging/f3blk_00700000_o2.cpp` (Actor selector),
`f3blk_00460000_o2_2.cpp` (PlayGroup), and `f3blk_00440000_o2.cpp`
(ResetSlot), cross-checked against the installed Fallout 1.7.0.3 executable.
Caller bytes at `0x720384`:

```text
8D 8D 60 02 00 00 E8 61 9B 1F 00 83 E8 00 74 56
83 E8 01 74 44 83 E8 01 0F 85 D2 00 00 00
```

`tests/landing_selector_tests.cpp` exercises the production selector helper
with owned controller buffers. It verifies no memory changes, exact ownership,
native fallback, 30/60/120 Hz supported declines without landing side effects,
and preserved real-jump landing grace. Standalone MSVC execution passed. Live
downhill animation acceptance remains necessary after integration.
