# Animation checkpoint before temporary sprint/camera experiment

Current source snapshot: HOLD locomotion bridge, human NPC routing, native weapon grips with procedural secondary motion, whole-body hit reactions, first-person view motion, and player jump trajectory tuning.

Validation and limits: compiled impact replays cover 5,280 frames with contact and bone-length assertions. Hit regions, actor isolation and late pose publication have targeted checks. Jump host signatures and reference trajectory are checked. In-game rendered impact visibility, exact hit-point refinement, and input-to-takeoff latency still require live confirmation. This is a development checkpoint, not a release-quality claim.

Build with the local FOSE SDK path and CMake Win32 configuration; see scripts/build-windows.ps1 and CMakeLists.txt. FOSE, native game geometry, motion datasets, model outputs and generated previews are local dependencies and are not included in this source checkpoint. Vendored Mesquida code includes its MIT license. Do not package the research assets as mod redistributables without their individual licenses.

The installed DLL, plugin configs, complete helper runtime and user INIs are backed up locally under out/baselines/pre-sprint-camera-*. The local pointer is out/weapon-research/pre-sprint-camera-backup.txt. Temporary sprint/camera changes belong on a separate branch.
