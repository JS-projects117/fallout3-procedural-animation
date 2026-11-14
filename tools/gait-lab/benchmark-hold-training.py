"""Compare a short CPU run without changing production checkpoints or weights."""
from pathlib import Path
import os
import sys
root=Path(__file__).resolve().parents[2]
work=root/'out/distributable-trials/hold/resources'
sys.path.insert(0,str(work))
os.chdir(work)
os.environ['MPLBACKEND']='Agg'
source=(work/'train_decompressor.py').read_text()
source=source.split("    with open('decompressor.complete.json'")[0]
source=source.replace("torch.set_default_device('cuda')", "torch.set_default_device('cpu')")
source=source.replace("niter = int(os.environ.get('HOLD_TRAIN_ITERATIONS', '100000'))", 'niter = 500')
source=source.replace('if os.path.exists(checkpoint_path):','if False:')
source=source.replace('if (i + 1) % 1000 == 0 or i == niter - 1:', 'if False:')
source=source.replace('    for i in range(first_iteration, niter):', '    benchmark_start = time.time()\n    for i in range(first_iteration, niter):')
source+='\n    print("\\nCPU_BENCHMARK_SECONDS", time.time()-benchmark_start, flush=True)\n'
exec(compile(source,'cpu-benchmark','exec'),{'__name__':'__main__'})
