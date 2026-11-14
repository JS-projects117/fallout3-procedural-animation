# Independent static terrain ray

Implemented in `src/plugin/world_ground_query.cpp` for Fallout 3 1.7.0.3, Win32 image base `0x400000`. Addresses below were verified against the installed executable by disassembly; they are not portable addresses for other Bethesda games or executable versions. `configure()` checks key function signatures and the native closest-collector entry, in addition to the plugin's executable guard. No hooks are installed by this module.

## Why this query exists

The former camera query at `0x568BE0` invokes a shape-phantom linear cast and moves that phantom. In the reproduced failure, `0x99EC12` read through a null phantom world (`phantom+8`) after a view/console transition. Its preflight guard prevents that fault, but a detached camera cannot supply NPC terrain in first person. The independent query reads the actor's cell world and performs a ray cast without touching a camera or phantom. It also avoids the moving camera query changing successive foot probes.

## Verified ABI and units

| Item | Verified native contract |
| --- | --- |
| Interior world | Cell flag byte `+0x24 & 1`; `0x410F00` is a no-argument thiscall on cell's extra list `+0x28`, retrieving ExtraHavok type 1 and its `+0x0C` world wrapper. |
| Exterior world | World wrapper at global `0x1071564`. Both wrappers expose native `hkpWorld*` at `+8`. |
| Ray | `0x902510`: thiscall `(hkpWorld*, input*, collector*)`, `ret 8`; forwards world broadphase `+0x54` and filter `+0x70` to `0x942BE0`. |
| Input | 16-byte aligned, size `0x30`; start/end float4 at `0/+0x10`, collection-filter flag at `+0x20`, filterInfo at `+0x24`. |
| Units | Input API takes game XYZ. Native double `0xDBE7C0 = 0.1428767293691635` converts game units to Havok units. This is distinct from the animation solver's metres conversion. |
| Collector | 16-byte aligned, size `0x70`; vtable at 0, early-out fraction `+4`, normal float4 `+0x10`, closest fraction `+0x20`, shape keys `+0x30`, root collidable `+0x60`. |
| Collector virtuals | Native closest collector vtable `0xDE73AC`: slot 0 is `addRayHit` at `0x924050`, slot 1 destructor. `addRayHit` is thiscall with body/output arguments, `ret 8`. |

The adapter walks at most 64 `hkCdBody::parent` links (`+0x0C`) to inspect root collidable filterInfo (`+0x1C & 127`). It accepts only static 1, terrain 13, and ground 17. Rejected actors and dynamic bodies never lower the collector's early-out fraction. Accepted hits forward the **original leaf body** to the native closest collector, retaining the native shape-key and root-selection logic.

Native ray filter `0x8F64C0` delegates to `0x8F62D0`. Input filterInfo 0 accepts ordinary collision groups but still rejects collision-disabled bit 14; collection filtering is enabled. No world masks or object flags are altered.

## Normal basis

The world ray caster at `0x942950` converts endpoints into collidable local space, then invokes the shape's collector cast (virtual `+0x10`). The box and triangle shape vtables (`0xE36504` and `0xE35FF4`) both select `0x917050` for that method. At `0x917097`, this method loads the body's transform (`body+8`); `0x9170AD..0x917105` multiplies the local normal by its rotation before invoking collector slot 0 at `0x91710F`. Therefore these native shape paths supply **world-space normals**, not local normals. `0x924050` copies that normal without another rotation. The adapter validates and normalizes it, and computes the hit point from the original game-space segment and native hit fraction. Nested collection implementations remain native; no custom mesh traversal is added.

## Synchronization and lifetime

The actual world critical section is at `hkpWorld+0xAC`. Native `0x9037A0` forwards it to `0x908A00`, which calls Win32 TryEnter/EnterCriticalSection; native `0x902580` releases it. A paired native caller is `0x954431` / `0x95451F`. The critical-section object's first `0x18` bytes are the Win32 structure; native diagnostic fields follow it.

The adapter uses `TryEnterCriticalSection` on that same object and skips a busy world instead of waiting inside a scene update. It does not alter native diagnostic fields. A `__finally` always releases exactly its own successful acquisition, including exceptional exits. Result pointers are inspected and converted into value output while the lock is held. `supportId` is an opaque numeric identity; it is not retained as a dereferenceable object.

Pointer preflight catches inaccessible world resolution before acquiring any physics lock. Native ray exceptions are **not swallowed**; they propagate to the existing adapter diagnostics after releasing the lock. This does not prove arbitrary engine corruption recoverable. World resolution still relies on the normal loaded-actor scene-update lifetime; it does not create a persistent reference to a cell/world and should not be called from an arbitrary worker thread.

## Verification and limits

`tests/world_ground_query_tests.cpp` exercises actual adapter helpers with synthetic bodies: all 128 layer values, high filter bits, nested leaf forwarding, cyclic-parent rejection, rejected hits preserving early-out distance, hit interpolation, normal validation, and unchanged output on invalid results. These tests never call fixed native addresses. Standalone MSVC Win32 `/W4` build and tests passed.

Parent integration reported live PID 11068 successfully returning player terrain layer 13 and armed-NPC static layer 1, with no observed exceptions or pose overwrites in that observation. Idle procedural steps settled instead of repeatedly restarting as with the camera query. These observations do not replace first-person switching, movement, slopes, exterior/interior transitions, and save-load testing; those checks were still in progress when this note was written.

This is a zero-radius ray, not a foot-volume sweep. Dynamic platforms are intentionally excluded. Busy/unavailable worlds return no hit, so callers must retain their conservative no-contact fallback. Geometry exactly at the segment's terminal fraction 1 is treated as no hit. No claim is made of compatibility with another mod replacing the verified native functions or world filter implementation.
