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

## Enhanced Camera pose ownership correction (2026-11-15)

The temporary native first-person-arms fallback was rejected and reverted. Third-person arms remain enabled; no native weapon-viewmodel fallback is part of this correction. The original INI backup remains in `out/baselines/camera-native-arms-20261115/FOSE_EnhancedCamera.ini`.

The custom adapter had a concrete ownership bug: `commitPose` copied the world transform into the local transform and recomputed local scale. Enhanced Camera can change world scale to hide a head or attachment, so publication could bake that external visibility scale into native local input. Restoration compared the entire transform; an external scale-only change prevented our position and rotation from being restored before the next native animation evaluation.

The adapter now publishes only translation and orientation, leaving local scale untouched. Restoration compares translation and rotation independently, preserving external scale and independent native edits. It does not change culling flags. An explicit hard bypass for active PipBoy (167) and PipBoyChild (178) clips on either player animation graph also covers menu opening/closing before MenuMode, preventing that pose from entering the special-animation impact overlay.

Player/NPC persistence regressions exercise later world reconstruction, EC hide/unhide scales, native edits to one component, inactive cached menu clips and both active Pip-Boy groups. This verifies transform ownership and menu classification, not final in-game rendering. The latest capture had normal weapon/Pip-Boy scales but mixed root culling at the skeleton-update stage; final visibility needs the next test.

The subsequent 28684 capture also showed UI handoff states 1 and 5 while MenuMode was false. The adapter now yields for the complete nonzero Pip-Boy UI state at InterfaceManager+0x4BC, as used by the installed Enhanced Camera, before considering ordinary animation or impacts. Prior owned transforms are still restored before the native update. Enhanced Camera retains camera ownership even when F8 disables the animation adapter; the disabled `before` callback can no longer reconstruct a native camera over the external head-relative pose. Camera ownership and inactive/opening/open/closing UI regression cases cover these branches.


## Downhill landing classification correction (2026-11-26)

The landing gate previously counted cumulative actor height loss even while a
nearby static support plane descended with the actor. A controller remaining in
falling state on a continuous decline could exceed the 0.28 m fall threshold,
latch flight and impose the 0.45 s landing recovery, interrupting walking.
The earlier movement log includes `ground flight=1 controller=2 nearby=1` at
PID 20400, tick 1058531; it does not record support height and therefore cannot
by itself distinguish a real drop from this classifier defect.

Both the native player landing guard and per-actor animation gate now receive
measured support height. Consecutive terrain descent that follows actor descent
is removed from accumulated fall distance. Missing support, a stationary floor,
an abrupt plane change greater than 0.28 m, and explicit native jump state remain
conservative. Reacquiring ground never clears already established flight. Side
probes are evaluated at the actor-centred plane height. No native physics state,
animation hook address, Chase pose or camera setting was changed by this fix.

The reference https://github.com/momusdigital/f3_decomp at commit
f5bac1b54fc8fde16294c1d6779f27407d0a117b was inspected locally. Its reconstructed
0x00461690 routine confirms four PlayGroup arguments and immediate/queued paths;
0x0045DB50 deactivates a selected sequence and clears its group bookkeeping.
This supports retaining the existing native transition/completion handling;
no decompilation source was copied into the plugin or distributable.

New standalone downhill regressions pass at 30/60/120 Hz, including four seconds
of continuous supported falling-state descent at 0.2, 1 and 2.5 m/s, real drops,
short jumps, lost/reacquired support and abrupt ledges. Existing landing, crawler,
creepy-run, native-chase exclusion, actor-context, player-body persistence and
camera-feedback regressions pass. Built in isolated build/downhill-20261126.
In-game visual confirmation on the user's particular decline remains pending;
these tests establish classifier behavior, not a live visual acceptance result.

The unsupported-air timer now counts consecutive missing support only. A one-frame
ray miss after prolonged supported descent does not establish flight; the new
regression also verifies walking resumes when the next support sample succeeds.

### Downhill selector and startup calibration revision (2026-11-26)
The previous terrain-relative patch did not eliminate repeated landing in the user's test. The revised adapter intercepts only the validated player animation-selector query before landing action/clip side effects, with a shared support probe. See docs/landing-selector.md. Startup calibration now waits for stable advancing frames; same-skeleton clock rewind and F8 re-enable invalidate stale calibration. Three landing and eight focused bridge regressions passed in an isolated build based on the installed source. Concurrent crawler development was preserved; the exact installed source and DLL rollback are archived in out/backups/landing-startup-20261126-021848. Live downhill and cold-load visual acceptance remain pending.
