# Modding research and Windows handoff

Reviewed 2026-11-08. Findings below come from upstream documentation and source inspection, not a running Fallout installation. No SDK or external plugin source has been imported.

## Useful starting points

- [Official FOSE](https://fose.silverlock.org/): documents supported executables, Steam 1.7.0.4 compatibility patching, and SDK downloads. Check the actual executable before choosing build constants or patching it.
- [Ez0n3 FOSE plugin example](https://github.com/Ez0n3/FOSE-Plugins/blob/e0611440b2e846ac20ace9da9e72ff430b858364/fose_plugins/fose_plugin_example/main.cpp): shows `FOSEPlugin_Query` and `FOSEPlugin_Load`, plugin metadata, and checks against the runtime and FOSE versions. Use this to understand bootstrap requirements. We do not need its example script command to prove loading.
- [FOSE messaging interface](https://github.com/Ez0n3/FOSE-Plugins/blob/e0611440b2e846ac20ace9da9e72ff430b858364/fose/fose/PluginAPI.h): exposes lifecycle notifications including loading and starting games. These are useful reset points. The inspected message list does not provide a ready-made post-animation callback; lifecycle messaging alone will not drive IK.
- [Fallout 3 Enhanced Camera](https://www.nexusmods.com/fallout3/mods/20183): an existing native FOSE mod that exposes the player body in first person. This is evidence that body/camera integration has precedent, not proof that our desired skeleton hook exists. Only its published description was reviewed; its implementation was not inspected.
- [kNVSE hooks](https://github.com/korri123/kNVSE/blob/2ce72254aecdd20e4b80d83ab15a21c1b0b810c1/nvse_plugin_example/hooks.cpp): New Vegas source contains animation-controller interception and version-specific addresses. It is a useful map of concepts, not a Fallout 3 implementation. In particular, a callback invoked before the original controller update does not prove a final-pose write will survive.
- [kNVSE additive animation implementation](https://github.com/korri123/kNVSE/blob/2ce72254aecdd20e4b80d83ab15a21c1b0b810c1/nvse_plugin_example/additive_anims.cpp): shows integration with transform interpolators and blending. Study this as an alternative to direct bone writes if later engine stages overwrite corrections. Its code and addresses have not been ported.

The FOSE example README formats its target version differently from the official FOSE page. Resolve compatibility using SDK constants and the actual executable rather than copying a version label from a README. GitHub did not identify a license for kNVSE during this review; no source from it was copied.

## Proposed Windows investigation

1. Clone this repository. Build and run the portable tests using the commands in README.
2. Record game storefront, executable version/hash, FOSE version, and current animation/skeleton mods. Choose one supported runtime for the first experiment.
3. Obtain the matching FOSE SDK and inspect its license/build requirements. Create a separate Windows-only plugin target; keep the portable library independent.
4. Export Query/Load entry points, reject unsupported runtimes and the editor, and log successful loading. Do not register script commands or install animation hooks yet.
5. Locate the loaded third-person player skeleton. Log names and transforms without editing them. Determine model/world/local conversions and units experimentally.
6. Trace controller evaluation and transform propagation. Find a hook after base-pose evaluation whose changes survive skinning. Verify the calling convention, original instructions, execution thread, and expected executable bytes before installing a hook. Do not reuse New Vegas addresses.
7. Apply a small reversible rotation to one bone with a runtime toggle. Always start from the new base pose; avoid accumulating corrections frame over frame.
8. Identify collision queries and confirm a drawn/debugged contact agrees with visible ground. Implement static-terrain contact acquisition and validation at the existing anchor.
9. Connect the portable solver for standing feet. Determine bind axes, joint twist, and quaternion blending before expanding to walking.
10. Validate lifecycle resets, VATS/pause timing, equipment and skeleton changes, unloaded actors, ragdolls, and interaction with animation mods.

## Decisions still requiring engine evidence

- The final pose hook and compatible execution thread.
- Terrain-query API, collision filtering, unit conversion, and timing source.
- Humanoid stance signals (animation phase/text keys, foot velocity, or a combination).
- Bone naming and bind-axis differences across humanoids and creatures.
- Whether constrained pelvis adjustment can be layered without upsetting animation or collision.

No new compiler, SDK, mod manager, game installation, or environment was set up on the Linux machine. The existing system C++ compiler was used only for the portable numerical tests.
