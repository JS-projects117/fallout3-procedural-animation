# Enhanced Camera and PipBoy render ownership

Verified against Fallout 3 1.7.0.3 and installed Enhanced Camera 1.4a (SHA256 `650d2030084c8b90634ccf2ffd18f3ed7099651ddf4096dadf50043432c3139a`). These findings support diagnostics; they do not prove that the reported blank PipBoy has been fixed.

EC's RVA `2970` updates body/first-person root visibility and the active world camera. Its caller at RVA `2F12` runs before native camera world update `8264C0`. With third-person arms and PipboyAnim enabled, nonzero UI state at `InterfaceManager+4BC` explicitly unhides the first-person root. Skeleton-update visibility samples precede this decision and cannot establish final rendering.

The open PipBoy uses a separate rendering path. Native `6E75E0` reads the selected menu scene manager's camera at `+24`, menu root at `+4`, and world root at `+8`; it falls back to the main scene camera if the manager camera is null. It separately culls/draws the world and menu roots. Native `699230` finds `pipboyscreen` in both player rigs and initializes their screen geometry. The historical PID10664 state-2 sample at tick6223390 contains both screen meshes with visible flags and approximately unit scale.

`61A9A0` chooses `InterfaceManager+174` when `61EAD0` reports an active menu ID 1003, 1002, 1035, or 1023; otherwise it uses `+16C`. `61AC60(id,0)` reads the enabled byte of InterfaceManager and byte array `11797C4[id-1001]`. The observer reproduces only these reads, never calls scene getters, constructors, cullers, or renderers. During nonzero UI state its `pipboyManager` record contains the selected pointer offset, camera and parent transforms, menu/world roots, and bounded screen-node traversal. Null pointers remain explicit null values.

Source references: local primary decomp `out/research/f3_decomp/src/f3staging/f3blk_00600000_o2.cpp` (61A9A0, 61EAD0, 61AC60), `f3blk_00680000_o2.cpp` (699230), and `f3blk_006e0000_o2.cpp` (6E75E0); selector instructions independently checked in the installed executable. No renderer or visibility behavior is changed by this diagnostic addition.

## Early installation and camera axes

PID27748 had 75 skeleton samples from ticks8487046 through8505765, all with UI+4BC zero; its first EC camera observation was tick8500453. There is no recorded PipBoy transition in that run's earlier skeleton trace either. Installation was delayed because initial plugin load preceded EC availability and retries depended on a gun-camera request. The trial scene dispatch now polls installation before actor/name/view/menu gates on nonparallel updates. Retries are restricted to the initialization thread and throttled to250ms, independent of weapon state.

The live callback identifies `WorldRoot CameraNode` under identity `WorldRoot Node`; camera local state is current while world state has not yet been updated by native8264C0. Native NiCamera direction is world rotation column0; up is column1 (`f3blk_00760000_o2.cpp`, namespace n77d670, GetWorldDirection/GetWorldUp; independent column0 direction accessor in f3blk_00460000_o2.cpp). Those accessors describe the actual NiCamera child, NOT the callback CameraNode parent. The BSSceneGraph constructorAAF1A0 creates the separate NiNode CameraNode and NiCamera Camera, then gives the actual camera local rotation [[0,0,1],[1,0,0],[0,1,0]]. AAEF70 attaches the camera pointer at scene+AC to child0 (the CameraNode). Therefore the existing parent CameraFrame retains conventional core -Z-forward,+Y-up,+X-right semantics. The separate actualCameraPose diagnostic composes parent.world * CameraNode.local * actualCamera.local before the pending native world update. Only for this actual-camera pose are forward=rotate(q,+X), up=rotate(q,-Z), right=rotate(q,+Y). The observer checks scene+AC camera.parent==callbackNode; unknown hierarchy yields null rather than guessed axes.

## Independent and render-stage observations

FOSE1.3.2 messaging v3 has lifecycle callbacks but no MainGameLoop event. The observer uses an owner-thread Win32 timer (100ms), independent of scene visibility, the 9000-pose limit, EC installation, missing actor roots, and UI+4BC state. Its first-fire log establishes whether the timer actually runs; registration alone is not evidence of callback coverage. `menu-observer-PID.jsonl` labels these samples `timer_state`, which is never claimed as final-render geometry.

Two independently verified cdecl callsites inside6E75E0,6E791E and6E7A8F, call AEF280(camera,scene,culler). Read-only wrappers copy the actual camera/scene immediately before the original culler, after native temporary world/camera-parent translations, and always call the original exactly once. They are labelled `render_world_before_cull` and `render_menu_before_cull`. Both patch pages are preflighted before either call is modified. The observer does not catch native renderer exceptions or alter renderer arguments.

Records contain byte and word UI state separately, all visible menu IDs even if the state byte is zero, explicit nulls, selected manager roots, actual pre-cull camera/scene, bounded copied screen/left-arm descendants, and counters for faults/missing pointers. `readMask` distinguishes successfully read null pointers from unread fields: UI1,player2,body4,first-person8,menu-array16,manager32,screen-references64. Faults remain isolated and do not permanently disable the heartbeat.

Screen-parent attachment references at UI+174 manager offsetsD8/DC are verified by699230 instructions69930A/699389: native code stores found pipboyscreen+18 (NiAVObject parent), not the screen geometry itself. JSON fields firstPersonScreenParent/bodyScreenParent explicitly preserve that distinction; actual named pipboyscreen nodes are recorded separately in sceneTree. Camera frustumDC..F0 and orthographic byteF4 follow the NiCamera layout; viewport100..10C is independently confirmed by6E7833/39/3F/49 reads and6E7886..78A9 writes. These are read only from actual NiCamera render arguments, never from the CameraNode parent. Such geometry diagnostics still do not prove that pixels were rendered.

### PID 2768 activation evidence and control gate

The independent timer recorded 251 samples with zero read faults and complete legacy read mask 127. Gameplay samples contained HUD menu 1004; later samples also contained Start menu 1013. No PipBoy menu IDs, UI state transition, or primary PipBoy world/menu cull calls were observed. This establishes absence of captured activation, not whether the user attempted activation.

Installed executable verification confirms `61AC60` reads menu visibility at `byte[menuID + 0x11793DB]`, equivalent to `0x11797C4[menuID-1001]`. `61EAD0` checks IDs 1002, 1003, 1023, and 1035; `61A9A0` selects InterfaceManager+174 only when one is active, otherwise +16C. A null +16C scene manager during HUD-only gameplay therefore does not diagnose a missing PipBoy scene.

The observer additionally records `disabledControlFlags` from PlayerCharacter+5DC and `pipboyControlDisabled` from mask4, as documented and offset-asserted in the local FOSE GameObjects.h. Read-mask bit128 indicates a successful independent control read; null player or fault produces JSON null, never false. Tests cover null, invalid memory, recovery, and distinction between look mask2 and PipBoy mask4. This is read-only evidence for one possible activation gate; a clear flag does not prove an input reached the native open routine.

### Final world-render attachment bounds

The observer also samples `6EB718 -> 8338B0`, after the original thiscall frustum setup returns, before either optimized or conventional main-world culling. Installed bytes `E8 93 81 14 00` and neighboring camera assignment are validated. Camera comes from culler+C, assigned from WorldRoot scene+AC. The original takes one stack argument and returns `ret4`; no return value is consumed. This differs from the earlier Enhanced Camera pre-update stage and the separate PipBoy renderer.

`world-render-PID.jsonl` records at most five samples per second, with shared-reader access. It walks only player body/first-person attachment graphs with fixed node/depth/output limits. Exact installed NiTriShape E22D8C and NiTriStrips E2260C vtables authorize geometry data+B8 and skin+BC reads. World bound is the pointer at object+20; model bound is data+10. Skinning and fixed/native-preserved bounds are explicitly unknown policies; they do not receive a rigid expected-bound diagnosis. Native 84B2DB..84B304 checks flags 2000 and 80000 before rebuild; fixed bit2000 or absent80000 suppresses the observer's expected calculation. Deduplicated ancestor bounds are included because a parent can reject the whole attachment branch.

Native 8338F0 tests six actual culler planes at +2C (16-byte stride), using active mask+8C. Function4754D0 evaluates dot(normal,center)-constant against radius. 83ECB0 constructs near plane first, far second. The observer copies these planes after setup; normals convert `(x,z,-y)`, constants divide by70, and bound coordinates/radii use core meters. It does not infer planes from FOV. Pose metadata is a void cdecl export; a recent completed pass is metadata, not proof that procedural transforms were applied. Native rendering, bounds, visibility and controls remain untouched.


## World geometry comparison

The ec-render-bounds diagnostic observes the verified 6EB718 call to 8338B0
once native camera/frustum setup completes. It copies actual inward planes from
culler+2C and their active mask; it does not infer a field of view. Bounded player
Weapon/PipBoy subtrees include supported rigid NiTriShape/NiTriStrips geometry,
world/model sphere bounds, ancestor links and visibility flags. Skinned, fixed
or unverified bound policies remain unknown. The published adapter state is
read-only; enabled does not imply every pose was modified.

A stationary drawn/aimed comparison with F8 off/on is required. Sphere-plane
mismatches identify possible culling errors, not visible pixels. The observer
makes no visibility, clipping, bone or bound corrections. Missing Pip-Boy menu
activation in earlier runs does not explain the user's clarified report of
intermittent whole and partial gun disappearance or wrist-device visibility.


## Active procedural pose versus native bounds, PID26636

The user reproduced: first-person native animation appears normally; switching
to third person starts procedural animation; returning to first person loses
whole gun/attachment parts. PID5796 first showed final pre-cull rigid spheres
not matching their geometry world transforms. PID26636 then supplied F8 on/off.
With at least 400 ms away from F8 edges and recent actual player-applied logs,
65 active first-person samples contained 1,625 rigid body attachment spheres,
all displaced more than 1 cm from their transformed model bounds (median 0.451 m,
maximum 1.142 m). Thirty-five stable disabled samples contained 875 spheres,
all matching within 36 micrometres. The active samples include 590 candidate
false rejections against actual culler planes. These are sphere-level culling
candidates, not proof of individual pixels; the native/active disagreement itself
is directly observed. Hidden native-first-person attachment spheres also match.

The enabled flag alone is insufficient: initial and post-toggle calibration
frames use native poses and can have correct bounds while enabled. Correlation
with player-applied telemetry excludes those frames. No claim about an opened
Pip-Boy menu follows from this world-attachment finding.

Native NiTriShape full update refreshes its bound before the enclosing NonAccum
hook returns. The adapter subsequently writes attachment world/local transforms.
Parent NiNode continuation only merges existing child spheres. The proposed
repair invokes verified native bound-only updates after pose publication and
restoration, bottom-up, including bounded ancestor aggregation to actor loaded
root. Native visibility and bound-policy flags remain authoritative.
