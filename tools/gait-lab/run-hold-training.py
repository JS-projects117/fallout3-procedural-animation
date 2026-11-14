"""Persistent training supervisor; failures stop before dependent stages run."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import time

root = Path(__file__).resolve().parents[2]
work = root / 'out/distributable-trials/hold/resources'
status = work / 'training-status.json'
def write_status(**fields):
    fields.update(time=time.time(), pid=os.getpid())
    temp = status.with_suffix('.tmp')
    temp.write_text(json.dumps(fields, indent=2))
    temp.replace(status)

try:
    hashes = {name: hashlib.sha256((work / name).read_bytes()).hexdigest()
              for name in ['database.bin', 'features.bin', 'provenance.json']}
    manifest_path = work / 'training-inputs.json'
    if manifest_path.exists() and json.loads(manifest_path.read_text()) != hashes:
        raise RuntimeError('Training input changed: use a fresh output folder, not old checkpoints')
    manifest_path.write_text(json.dumps(hashes, indent=2))
    env = dict(os.environ, MPLBACKEND='Agg', PYTHONUNBUFFERED='1')
    # First end-to-end pass; extend individual stages only after replay evidence.
    targets = {'decompressor': 20000, 'stepper': 30000, 'projector': 60000}
    for stage in ['decompressor', 'stepper', 'projector']:
        completed=work / f'{stage}.complete.json'
        if completed.exists() and json.loads(completed.read_text())['iterations'] >= targets[stage]:
            continue
        write_status(state='training', stage=stage, inputs=hashes)
        env['HOLD_TRAIN_ITERATIONS'] = str(targets[stage])
        with (work / f'{stage}.log').open('a') as output:
            result = subprocess.run([sys.executable, '-u', f'train_{stage}.py'], cwd=work,
                                    env=env, stdout=output, stderr=subprocess.STDOUT)
        if result.returncode:
            raise RuntimeError(f'{stage} failed ({result.returncode}); see {stage}.log')
    write_status(state='trained-awaiting-validation', inputs=hashes)
except Exception as error:
    write_status(state='failed', error=str(error))
    raise
