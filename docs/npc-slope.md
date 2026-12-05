# NPC supported-slope animation selection

The previous animation-selector guard was explicitly player-only. Humanoid
NPCs could therefore select native fall/landing animations on small supported
terrain steps even while the pose adapter classified the same surface as
walkable. Blending the resulting pose does not prevent the selector's earlier
animation/action side effects.

This follow-up extends supported-ground selection to verified humanoid NPCs.
It preserves the native result for real flight, queued jumps, unsupported
ground, excluded actor states and unknown ownership. Controller state, AI
movement commands and collision are not changed.

The supported executable keeps the current actor in ESI at the existing
selector call. A small adapter passes that live identity alongside the original
controller context and verifies that the actor's current process returns the
same controller. NPC support history is bounded and kept separately per actor;
replacement identities, teleports and observation gaps invalidate old evidence.
The first ground sample seeds history rather than cancelling an unknown landing.

The prior session also recorded repeated scripted-action handoffs for several
NPCs. Those logs alone do not establish which animation looked like tripping.
New `NPC native action entry` records include controller state, support,
flight classification and active animation groups. Genuine scripted actions
remain native; these diagnostics distinguish a remaining scripted interruption
from the supported-slope case.

Visual acceptance requires NPCs walking uphill/downhill and over steps, plus
a genuine drop or jump. Check that normal walking continues on slopes while
real landing and knockdown behavior remains intact. The preceding landing
blend and Enhanced Camera visibility repair are retained.

## Native idle layout correction

The earlier guard incorrectly read AnimData+128 as a queued idle. In Fallout
3 1.7.0.3 this is a replay-history linked list, proven by native463650 and
serialization45EE95. Primary active/pending idle pointers are118/11C; other
channels120/124 remain conservative. The shared native_idle helper mirrors
45E180 completion handling. Neither adapter nor selector treats history128
as an active action.

Separate per-NPC selector JSONL logs report rejection reasons, suppression
counts and actual idle pointers. The old player/NPC shared log throttle could
hide NPC suppression messages, so absence of those old messages is not proof
that no suppression occurred. Landing/fall locomotion layers may preserve
established support history; cold starts and actual jump evidence still retain
native landings.

## Worker-thread bypass confirmed

PID2452 entry counters proved39523NPC selector calls ran on worker25808,
while player calls and the guard owner ran on3940. All NPC calls were rejected
before ownership checks; NPC dispatch was0 and ownership/exception counts0.
The prior main-thread-only gate therefore prevented the NPC extension from
executing. This is distinct from the independently verified idle-history bug.

PID20908 high-rate capture independently records uphill fall/landing:
actor3B46 at tick3296359 rose178.707?179.140?179.657metres over approximately
one second while selecting174?179. Actor14F1A at3313859 similarly rose
172.080?172.451?172.826. These are observed uphill episodes, not conclusions
from absence of earlier log messages.

The correction publishes verified actor/controller/support decisions from the
main-thread scene callback to a bounded atomic cache. Worker selection only
reads copied decisions and current native controller state; it does not run
physics queries or traverse actor/scene graphs. Decisions expire after75ms,
require matching state and ownership, and preserve current/latched jump
evidence. Main-publication and worker acceptance/rejection counters make the
new path observable in live tests.


## Concurrent special idle on moving NPCs

PID10228 records actor00014F1A entering fall174/landing179 repeatedly while
its measured height rises from168.656 to173.266metres (ticks226937 through
236343). The corresponding selector decisions all return `native_idle`:
active idle pointer369999752, no pending/120/124 channels, directional
locomotion in slot1 and special idle group2 in slot7. The early idle veto
prevented any terrain support history for this case. This is evidence of a
remaining policy exclusion, not evidence that the worker hook stopped running.

The selector now permits support observation only when an installed active
idle (state2) owns the exact active group2 sequence in slot7, lower locomotion
is directional/fall/landing, and no pending or unknown idle channels exist.
The existing per-layer/action exclusions, physical support history, queued
jump latch, real-flight handling and cold-history landing grace still apply.
Pose eligibility continues using the original blocking policy: this does not
replace a scripted idle's pose or manipulate animation state.

The local f3_decomp implementation of0045DDD0 confirms that installing the
sequence at idle+18 changes state1 to state2;0045E180 retains state3 completion
handling. Future selector records include idleState and idleSequence so the
exact ownership condition can be checked in-game. Older records lack these
two fields, so visual success and coverage of every incline case still require
another user-run session. No game launch is part of this change.
