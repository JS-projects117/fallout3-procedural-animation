"""Prepare isolated CUDA training from the MIT upstream learned motion matcher.

Only code is copied: no upstream recordings, latent codes or pretrained weights.
"""
from pathlib import Path
import ast
import re
import shutil

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'out/reference-comparison/motion-matching/Motion-Matching-main/resources'
DEST = ROOT / 'out/distributable-trials/hold/resources'
DEST.mkdir(parents=True, exist_ok=True)
for name in ['bvh.py', 'quat.py', 'tquat.py', 'txform.py', 'train_common.py']:
    shutil.copy2(SOURCE / name, DEST / name)
shutil.copy2(Path(__file__).with_name('hold-cuda-nearest.py'),DEST/'cuda_nearest.py')
for stage in ['decompressor', 'stepper', 'projector']:
    text = (SOURCE / f'train_{stage}.py').read_text()
    text = text.replace('import sys', 'import sys\nimport os\nimport time\nimport json')
    text = text.replace("if __name__ == '__main__':", """if __name__ == '__main__':
    if not torch.cuda.is_available():
        raise RuntimeError('CUDA is required for this training job')
    torch.set_default_device('cuda')
    torch.set_float32_matmul_precision('high')
    started = time.time()
    print('Training on', torch.cuda.get_device_name(0), flush=True)
""")
    text = text.replace('niter = 500000', "niter = int(os.environ.get('HOLD_TRAIN_ITERATIONS', '100000'))")
    if stage == 'projector':
        text = text.replace('from sklearn.neighbors import BallTree','from cuda_nearest import ExactCudaNearest')
        text = text.replace('tree = BallTree(X)','tree = ExactCudaNearest(X)')
        text = text.replace('tree = ExactCudaNearest(X)', '''tree = ExactCudaNearest(X)
    query_pool = np.load('projector-query-pool.npy') if os.path.exists('projector-query-pool.npy') else None
    if query_pool is not None: print('Replay query augmentation', query_pool.shape, flush=True)''')
        text = text.replace('        Xhat = X[samples] + X_noise_std * nsigma * noise', '''        Xhat = X[samples] + X_noise_std * nsigma * noise
        if query_pool is not None:
            count = batchsize // 2
            Xhat[:count] = query_pool[np.random.randint(len(query_pool), size=count)] + np.random.normal(0,.03,(count,nfeatures)).astype(np.float32)''')
    if stage == 'stepper':
        text = text.replace('    X_scale = X.std()', '''    derivative_valid = np.ones(nframes - 1, dtype=bool)
    derivative_valid[range_stops[:-1] - 1] = False
    X_scale = X.std()''')
        text = text.replace('(X[1:] - X[:-1]) / dt', '((X[1:] - X[:-1]) / dt)[derivative_valid]')
        text = text.replace('(Z[1:] - Z[:-1]) / dt', '((Z[1:] - Z[:-1]) / dt)[derivative_valid]')
    # Never train temporal windows across different recordings or mirrors.
    text = text.replace('for i in range(nframes - window):\n        indices.append(np.arange(i, i + window))',
        'for start, stop in zip(range_starts, range_stops):\n        for i in range(int(start), int(stop) - window + 1):\n            indices.append(np.arange(i, i + window))')
    marker = '    # Make networks'
    floors = '\n'.join(f'    {name} = {name}.clamp_min(1e-5)' for name in sorted(set(re.findall(r'(\w+_std_(?:in|out)) =', text))))
    text = text.replace(marker, floors + '\n\n' + marker)
    text = text.replace('if i % 1000 == 0:', 'if (i + 1) % 1000 == 0 or i == niter - 1:')
    # Plot once at the end; retain frequent exported networks and latents.
    text = text.replace('            generate_animation()', '            if i == niter - 1: generate_animation()')
    text = text.replace('            generate_predictions()', '            if i == niter - 1: generate_predictions()')
    text = text.replace('        loss.backward()', "        if not torch.isfinite(loss): raise RuntimeError('Nonfinite training loss')\n        loss.backward()")
    # Persist optimizer/network state so an interrupted long run can resume.
    text = text.replace('    rolling_loss = None', f'''    rolling_loss = None
    first_iteration = 0
    checkpoint_path = '{stage}.checkpoint.pt'
    networks = {{k: v for k, v in list(globals().items()) if k.startswith('network_')}}
    if os.path.exists(checkpoint_path):
        checkpoint = torch.load(checkpoint_path, weights_only=False)
        for name, network in networks.items(): network.load_state_dict(checkpoint['networks'][name])
        optimizer.load_state_dict(checkpoint['optimizer'])
        scheduler.load_state_dict(checkpoint['scheduler'])
        first_iteration = checkpoint['iterations']
        rolling_loss = checkpoint['loss']
        print('Resuming', first_iteration, flush=True)
''')
    text = text.replace('for i in range(niter):', 'for i in range(first_iteration, niter):')
    text = text.replace('            scheduler.step()', f'''            scheduler.step()
            torch.save({{'stage': '{stage}', 'iterations': i + 1, 'loss': rolling_loss,
                'networks': {{k: v.state_dict() for k, v in networks.items()}},
                'optimizer': optimizer.state_dict(), 'scheduler': scheduler.state_dict()}}, checkpoint_path + '.tmp')
            os.replace(checkpoint_path + '.tmp', checkpoint_path)
            with open('{stage}.progress.json', 'w') as f:
                json.dump({{'iteration': i + 1, 'target': niter, 'loss': rolling_loss,
                           'elapsed_seconds': time.time() - started}}, f)
            print('\\nCheckpoint', i + 1, rolling_loss, flush=True)
''')
    text += f'''
    with open('{stage}.complete.json', 'w') as f:
        json.dump({{'stage': '{stage}', 'iterations': niter, 'loss': rolling_loss,
                   'seconds': time.time() - started, 'gpu': torch.cuda.get_device_name(0)}}, f, indent=2)
    print('\\nCompleted {stage}', rolling_loss, flush=True)
'''
    # Scalar logging forces many GPU synchronizations. Sample telemetry without
    # changing the loss, optimizer or number of training updates.
    class SampleTelemetry(ast.NodeTransformer):
        def visit_Expr(self, node):
            call=node.value
            if (isinstance(call, ast.Call) and isinstance(call.func, ast.Attribute)
                and isinstance(call.func.value, ast.Name) and call.func.value.id=='writer'
                and call.func.attr.startswith('add_')):
                return ast.If(test=ast.parse('i % 100 == 0', mode='eval').body, body=[node], orelse=[])
            return node
    tree=ast.fix_missing_locations(SampleTelemetry().visit(ast.parse(text)))
    (DEST / f'train_{stage}.py').write_text(ast.unparse(tree)+'\n')
print(DEST)
