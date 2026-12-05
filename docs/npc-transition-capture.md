# NPC transition recording

The optional read-only recorder writes schema 2 joint samples after the NPC
parent update to LOCALAPPDATA/FalloutProceduralAnimation. It samples a bounded
set of NPCs at 30 Hz for 90 seconds. Enable only for local diagnosis with
Diagnostics/NpcCapture=1 in FalloutMesquidaMotion.ini; distribution defaults off.
No video, screenshots or input automation are required.

Analyze a recording with:

```
python tools/analyze_npc_transitions.py recording.jsonl --json report.json --html report.html
```

The report compares consecutive joint positions and orientations, normalizes
actor heading, detects gaps and teleports, and flags abrupt velocity changes
for review. Parent quaternions distinguish joint rotation from inherited motion.
Native baselines, when available, help separate authored and added motion.
High-speed motion alone is not a discontinuity. Sparse old recordings are
reported as insufficient temporal coverage rather than passing.

These numerical checks identify suspicious intervals; they cannot certify
that every animation looks natural. Test walking on inclines, stairs, turning,
weapon actions and real jumps/drops. Review selector reason logs alongside
the joint recording to distinguish false landings from native actions.

The local test launcher may start tools/watch_npc_capture.py for the new game
PID. It waits up to20minutes for a recording, then generates an HTML/JSON
report105seconds after the first flushed data. It neither controls the game
nor changes animation state. Incomplete or interrupted captures remain marked
by measured coverage rather than treated as successful tests.

## First completed capture

PID20908 recorded5368frames from3NPCs over90seconds with0recorderfaults.
Median sampling interval47ms reflects game frame cadence; the recorder requests
30Hz but cannot sample more frequently than the scene update. The analyzer
retained5354usableintervals, with11gaps. It flagged1133modified-pose and
955native-pose joint events. These are heuristic candidates, not2088proven
visual defects; most early candidates involved feet/toes. Root-height and
animation-group records directly confirmed uphill fall/landing episodes.
