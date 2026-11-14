# Read-only pose capture and comparison

ZZ_FalloutPoseCapture.dll is a separate diagnostic FOSE plugin. It chains the
three existing FPA NiNode update hooks after FalloutProceduralAnimation.dll has
installed them. Load rejects a different host image or hooks owned by another
module. It never writes bone transforms or changes the animation DLL/config.

The observer records the player's third-person Bip01 NonAccum subtree, bounded
to 256 nodes / 48 levels, after the installed animation pass returns. Each sample
contains actor position and yaw, animation time, monotonic tick, node names and
parents, final world and engine local positions/rotations/scales. Coordinates are
converted to metres, Y up; world positions are relative to the actor root and
quaternions are [x,y,z,w]. Local transforms are engine locals, not a reconstructed
pre-IK world pose. Raw quaternions from different rigs are not directly comparable
without aligning their rest bases; the viewer's RGB axes expose those bases.

Output: %LOCALAPPDATA%/FalloutProceduralAnimation/full-pose-PID.jsonl.
Capture begins after a third-person player skeleton updates, samples at roughly
30 Hz, and stops after 3600 samples per game process. Pause/repeated-time frames
are skipped; new roots and clock rewinds start segments. Output is flushed per
sample. A scene-access error stops the observer without altering animation.
Remove just ZZ_FalloutPoseCapture.dll while the game is closed to disable it.

The exporter joins existing motion-trace-v*.csv rows by PID and nearest monotonic
tick within 25 ms. Missing internal IK samples remain null. This captures existing
logged targets, weights, timing and errors, not inaccessible internal calculations
from an archived DLL. The game DLL remains the exact older binary.

After recording, run tools/gait-lab/export-traces.py, then npm run build in that
directory and refresh the local preview. Full-pose sessions appear first in the
Movement selector. Panel C uses recorded body/arm/toe positions instead of the
older synthetic upper body. The bone selector displays captured quaternion axes;
Save comparison includes all raw local/world transforms plus matched diagnostics.
The comparison remains a flat-ground root-path projection, not a terrain replay.

Checks: native coordinate conversion, JSON escaping, read-only hook chaining;
Python importer preserves exact transforms, null unmatched diagnostics, load
segments and partial trailing lines; existing gait replay/determinism checks.
Installation/load verified separately from capturing a live gameplay session.
