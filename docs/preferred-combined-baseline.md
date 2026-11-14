# Preferred combined-animation baseline

## Current user-selected Mesquida baseline

The user requested installation of the tuned Mesquida preview as the new baseline.
The installed build is FalloutMesquida.dll plus a frozen local Node helper,
using tools/gait-lab/preferred-settings.json and early foot release.
out/mesquida-baseline.json records hashes and the previous-build backup.
Launch with scripts/launch-mesquida.ps1 or the desktop Mesquida shortcut.
The previous animation and observer DLLs are disabled, not deleted. F8 toggles.

This is a first in-game retargeting, pending user visual validation. It controls
player third-person locomotion, preserves native upper-body weapon poses, and
yields to native first-person, crouch, airborne and special actions. Terrain ray
integration is not implemented: support is flat and follows actor elevation.
The adapter preserves bone lengths and local transforms, retargeting generated
segment directions instead of copying incompatible mannequin bone axes.
Missing/stale localhost helper responses leave native animation in control.

The older notes below describe the preserved rollback build.


The user prefers the procedural walking in the combined native/procedural version.
Preserve its gait, stride, foot placement and body movement. The 0.7 native-cycle
and 0.8 continuous-ownership experiments regressed subjective visual quality.
Future changes should isolate sharp steps/odd transitions, one change per visual
comparison, rather than replacing this gait or optimizing solely for trace metrics.

Restored candidate: the archived DLL and INI in
out/backups/adaptive-gait-20261112-011318, saved immediately before installing 0.7.
DLL SHA256: 7B945ADBE1C9763A3862FAE9EFF72189B5386AED5EECBAF41BDED2016EC64C98.
ProceduralSteps=1, MotionTrace=1. This is the pre-native-cycle combined build;
user confirmation that this exact revision is the preferred look is pending.
No new gait changes were included in the restoration.

IMPORTANT: working source and out/package still contain the later experimental
implementation, not this archived binary's exact source revision. Do not deploy
a rebuild over this baseline without reconstructing and visually comparing the
combined behavior. Preserve the archived DLL/INI as the reference. The superseded
installed DLL/INI were backed up under out/backups/before-combined-restore-*.

## Earlier rollback requested after visual test

The first restored candidate still did not look right to the user. Current
installed candidate is now out/backups/ik-handoff-20261112-005834/FalloutProceduralAnimation.dll,
the next older saved revision, before the handoff-smoothing changes.
SHA256: 5F5EBBABE1E8F2F4B14FB1B60BC263652B2CF5618453D3C5C9805D2E60513942.
This backup contains no INI; the existing pre-0.7 settings are retained with
ProceduralSteps=1 and MotionTrace=1. Preferred visual revision remains unconfirmed.
