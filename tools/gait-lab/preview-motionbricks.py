"""Local evaluation only: NVIDIA example uses evaluation-only BONES pose constraints."""
import sys, json, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
REPO = ROOT / 'out/distributable-trials/motionbricks-main'
sys.path[:0] = [str(REPO), str(REPO / 'docs/examples')]
import numpy as np
from scipy.spatial.transform import Rotation
import _rig
from motionbricks.model.soma.contract import SOMA_N1_FP16_ONNX_PATH
_rig.SOMA_N1_FP32_ONNX_PATH = SOMA_N1_FP16_ONNX_PATH
import generate_once

started = time.perf_counter()
loop = '--loop' in sys.argv
if loop:
    import locomotion_loop
    locomotion_loop.JOG = _rig.WALK
    locomotion_loop.DESIRED_SPEED['soma'] = 1.4
    motions = [np.asarray(locomotion_loop.run('soma'))]
else:
    motions = generate_once.generate('soma')
elapsed = time.perf_counter() - started
rig = _rig.load_rig('soma')
parents = [rig.skeleton.joint_parent(i) for i in range(rig.skeleton.num_joints)]
poses = np.concatenate(motions)
assert np.isfinite(poses).all()
np.save(ROOT / 'out/distributable-trials/motionbricks-poses.npy', poses)
world = []
for pose in poses:
    positions = np.zeros((len(parents), 3))
    rotations = []
    for j, parent in enumerate(parents):
        q = Rotation.from_quat(pose[j, 3:7])
        if parent < 0:
            positions[j] = pose[j, :3]
            rotations.append(q)
        else:
            positions[j] = positions[parent] + rotations[parent].apply(pose[j, :3])
            rotations.append(rotations[parent] * q)
    # Runtime is Z-up; browser is Y-up.
    world.append(positions[:, [0, 2, 1]] * [1, 1, -1])
world = np.asarray(world)
frames = []
factor = 1 if loop else 2
for i in range((len(world) - 1) * factor + 1):
    a = i // factor
    p = world[a] if i % factor == 0 else (world[a] + world[a + 1]) * .5
    frames.append({'t': i / 60, 'p': p.tolist()})
path = ROOT / 'out/reference-comparison/comparison-clips.json'
clip_id = 'motionbricks-turn-evaluation' if loop else 'motionbricks-evaluation'
clips = [c for c in json.loads(path.read_text()) if c['id'] != clip_id]
clips.append({'id': clip_id, 'label': 'MotionBricks FP16 — ' + ('continuous turn' if loop else 'short walk') + ' (internal evaluation)',
 'source': 'Generated pretrained SOMA motion. BONES example constraints are evaluation-only; this clip is not cleared for mod redistribution. Original skeleton, displayed at 60 Hz.',
 'names': rig.skeleton.joint_names, 'parents': parents, 'frames': frames})
path.write_text(json.dumps(clips))
print(json.dumps({'generatedFrames': len(poses), 'elapsedIncludingEngineBuildSeconds': elapsed, 'finite': True}), flush=True)
