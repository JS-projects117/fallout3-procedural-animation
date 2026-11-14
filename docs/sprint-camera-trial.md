# Temporary sprint and first-person motion trial

Baseline pushed on main: cdbfbd0d94122a3d8fac4d7feb97378f0c454294. Local complete runtime backup is recorded in out/weapon-research/pre-sprint-camera-backup.txt.

Hold Left Shift while moving forward to sprint at up to 5.8 m/s. Forward diagonals share the same resultant speed. No sprint from rest, backwards, strafing, crouching, aiming, swimming or airborne movement. The ground filter retains its existing action exclusions. This trial has no AP drain. Left Shift also has Fallout's native walk/run binding; the sprint target compensates while forward movement is eligible, and other movement retains that binding.

Enhanced Camera 1.4a is now installed separately for the visible first-person body. It was obtained from the Bethplanet mirror credited to LogicDragon: https://bethplanet.ru/fallout-3/mods/gameplay/fallout-3-enhanced-camera (download https://bethplanet.ru/mods/0-0-1-1081-20). DLL SHA256: 650d2030084c8b90634ccf2ffd18f3ed7099651ddf4096dadf50043432c3139a. Checked archive contents, 32-bit PE, FOSE exports and import table; these checks do not cryptographically authenticate the mirror. The third-party DLL is local only and is not redistributed in this repository.

Enhanced Camera's own head-bob is disabled; our camera adapter supplies 2 cm bob, 0.8 cm sway and 0.45 degree roll. The procedural third-person body is allowed in first person only when Enhanced Camera is loaded and View VisibleBody=1. Native first-person weapon arms remain enabled (experimental third-person arms off). Forced first-person sitting/death/knockout is off for this trial.

A per-actor landing gate now ignores jump-loop/landing animation layers during small supported ground gaps. A native jump state or sustained unsupported drop still yields to the real airborne/landing animation. Supported step gaps also count as grounded for procedural weapon landing weight. Tests cover declines, jumps and falls at 30/60/120 Hz; visible live behavior still requires playtesting.

Disable individually in Data/FOSE/Plugins/FalloutMesquidaMotion.ini using Sprint Enabled=0 or View Enabled=0, then restart. To fully restore the installed checkpoint, exit the game and run scripts/restore-sprint-camera-trial.ps1. It restores the original DLL/config and status record, and disables the separately added Enhanced Camera files. Source remains on the experiment branch.

Validation: movement/sprint direction, no idle injection, diagonal speed cap, release, and crouch exclusion checks; build passed. Live sprint speed and camera feel remain user playtest items.

## Head-relative full-body camera revision

Enhanced Camera now uses head-relative position (bEnableHeadBob=1) with X/Y/Z offsets all zero instead of the original 14 forward/6 up. bUseThirdPersonArms=1; bTPArmsEnableIronSights=0 and bTPArmsPipboyAnim=0 prevent switching back to the first-person arms for those actions. The experimental third-person-arms path needs live verification for weapon aiming and Pip-Boy readability.

Our synthetic vertical bob is zero to avoid adding a second bob to body-driven head motion; lateral sway and roll remain configured. Exact final camera/neck alignment and interaction between both plugins remain visual playtest items.

## Camera ownership / clipping correction

Zero head-node offsets were an incorrect trial: the head bone pivot is not an eye position. Restored Enhanced Camera's original Y=14/Z=6 offsets with head-relative motion still on. Our Camera1st before/after callbacks now explicitly abstain when Enhanced Camera head-bob mode owns the view. This avoids reconstructing the native first-person parent/local transform over an external head-relative camera. Body animation and full-body arms remain active; sway now comes from the animated body through Enhanced Camera, not an additional camera transform writer.

Source research: original Fallout 3 source archive 1.4a is listed at https://www.nexusmods.com/fallout3/mods/20183?tab=files (14KB). Download remains unavailable to the tools; source code was NOT obtained or copied. The author's permissions at https://www.nexusmods.com/fallout3/mods/20183?file_id=1000005539&nmm=1 allow credited modifications and asset use, prohibit commercial asset use and unmodified reuploads, and require permission for donation points. These permissions do not constitute a permissive license for unrelated ports. Current compatibility correction is original code in our adapter; the third-party DLL remains a separate local dependency.

Build and existing camera/decline regressions pass. Final render alignment and clipping remain live playtest items; offline camera math does not prove Enhanced Camera hook ordering in game.

## Missing-parts diagnostic pass

The earlier pose capture omits visibility flags and excludes zero-scale transforms, so absence of zero-scale bones in that file does not rule out hiding. The observer now writes visibility-PID.jsonl at 4 Hz with the full third-person scene and first-person tree: names, flags, local/world scales and world position. It explicitly records zero-scale/culled nodes; tests verify it does not modify them. Sampling is after skeleton updates, not the final rendering pass.

For the next playtest, user Fallout.ini fNearDistance was reduced from 5 to 1 game unit (about 7.1 cm to 1.4 cm). This targets near-plane clipping only; it does not repair deliberately hidden parts and may reduce distant depth precision. Head hiding remains unchanged. Which parts disappear is still awaiting user clarification. Rollback restores the old near plane and pose observer as well as camera/movement files.

## Visible-body pose persistence trial

The user still reports held-weapon clipping with the smaller near plane. The player previously published only world transforms, whereas NPCs also publish matching parent-local transforms. With Enhanced Camera loaded and the visible-body adapter enabled, the player now uses the same local publication and guarded native-local restoration. This prevents a subsequent parent-local scene evaluation from rebuilding the body and weapon from a conflicting native pose. It also covers third/first-person transitions while the visible-body mode is enabled. Enhanced Camera remains the sole camera-position owner; offsets and visibility rules are unchanged.

The new `--player-body-persistence` regression verifies world reconstruction from the published local pose and restoration before native evaluation. NPC persistence, camera feedback and actor isolation checks pass. These checks establish transform consistency, not final rendered weapon clearance: the exact cause of the user's clipping is still unconfirmed without a final-view capture. Current visibility logs are sampled at skeleton update, not final render.
