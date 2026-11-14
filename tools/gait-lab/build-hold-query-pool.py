from pathlib import Path
import hashlib
import json
import shutil
import numpy as np
root=Path(__file__).resolve().parents[2]
work=root/'out/distributable-trials/hold'
backup=work/'pass1-model'
backup.mkdir(exist_ok=True)
for name in ['decompressor.bin','stepper.bin','projector.bin','projector.checkpoint.pt','model-validation.json']:
    destination=backup/name
    if not destination.exists():shutil.copy2(work/'resources'/name,destination)
paths=sorted(work.glob('queries-*.csv'))
pool=np.concatenate([np.loadtxt(p,delimiter=',',dtype=np.float32) for p in paths])
assert pool.ndim==2 and pool.shape[1]==27 and np.isfinite(pool).all()
output=work/'resources/projector-query-pool.npy'
np.save(output,pool)
manifest={'purpose':'Actual normalized feature queries from the first trained HOLD controller under scripted locomotion; half of projector batches use these queries with small noise. Targets remain nearest HOLD training poses.',
    'shape':list(pool.shape),'pool_sha256':hashlib.sha256(output.read_bytes()).hexdigest(),
    'sources':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in paths},
    'source_model_sha256':{n:hashlib.sha256((backup/n).read_bytes()).hexdigest() for n in ['decompressor.bin','stepper.bin','projector.bin']}}
(work/'resources/projector-augmentation.json').write_text(json.dumps(manifest,indent=2))
print(json.dumps(manifest,indent=2))
