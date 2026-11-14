"""Replay identical locomotion commands through recorded and learned controllers."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import numpy as np

root = Path(__file__).resolve().parents[2]
work = root / 'out/distributable-trials/hold'
exe = work / 'build/Release/hold-controller.exe'
reports = []
recorded_only='--recorded-only' in sys.argv
for learned in ([False] if recorded_only else [False, True]):
    for scenario in ['walk', 'run', 'stopstart', 'spin', 'mixed', 'turn', 'diagonal', 'zigzag', 'pace']:
        mode = 'learned' if learned else 'recorded'
        output = work / f'review-{mode}-{scenario}.json'
        env = dict(os.environ, HOLD_LEARNED='1' if learned else '0')
        if learned:env['HOLD_QUERY_DUMP']=str(work/f'queries-{scenario}.csv')
        with output.open('w') as stream:
            result = subprocess.run([str(exe), '--review'] + ([] if scenario == 'mixed' else [scenario]),
                                    cwd=work, env=env, stdout=stream, stderr=subprocess.PIPE, text=True)
        if result.returncode:
            raise RuntimeError(f'{mode}/{scenario}: {result.returncode}: {result.stderr}')
        frames = json.loads(output.read_text())
        p = np.asarray([f['p'] for f in frames])
        local = p - p[:, :1]
        finite = bool(np.isfinite(p).all())
        across=p[:,6]-p[:,2];across[:,1]=0
        across/=np.maximum(np.linalg.norm(across,axis=-1,keepdims=True),1e-8)
        torso=p[:,13]-p[:,1]
        side_lean=np.degrees(np.arctan2(np.sum(torso*across,axis=-1),torso[:,1]))
        height = local[:, 14, 1]
        step = np.abs(np.diff(local[:, 12, 1]))
        limbs = [(2,3),(3,4),(6,7),(7,8),(16,17),(17,18),(20,21),(21,22)]
        lengths = np.stack([np.linalg.norm(p[:,a]-p[:,b],axis=-1) for a,b in limbs],axis=-1)
        contacts=np.asarray([f['contacts'] for f in frames],dtype=bool)
        foot_speed=np.linalg.norm(np.diff(p[:,[5,9]],axis=0),axis=-1)*60
        planted=contacts[1:] & contacts[:-1]
        # Discard initialization and contact acquisition/release frames.
        planted[:180]=False
        plant_speeds=foot_speed[planted]
        locks=np.asarray([f.get('locks',f['contacts']) for f in frames],dtype=bool)
        settled=locks.copy()
        for age in range(1,11):settled[age:] &= locks[:-age]
        settled[:180]=False
        locked_speeds=foot_speed[settled[1:]]
        targets=np.asarray([f['targets'] for f in frames])
        target_error=np.linalg.norm(p[:,[5,9]]-targets,axis=-1)
        reach=np.asarray([f['reach'] for f in frames])
        spans=[]
        feet_relative=p[:,[4,8]]-p[:,1:2]
        for start in range(180,len(frames)-30,15):
            time=start/60
            if scenario=='mixed' and time+0.5>27:continue
            if scenario=='stopstart' and not (time%6>=2 and time%6+0.5<6):continue
            spans.append(float(np.max(np.ptp(feet_relative[start:start+31],axis=0))))
        report = dict(mode=mode, scenario=scenario, finite=finite,
                      head_height=[float(height.min()),float(height.max())],
                      torso_side_lean_mean_deg=float(side_lean.mean()),
                      torso_side_lean_p95_abs_deg=float(np.quantile(np.abs(side_lean),.95)),
                      max_chest_vertical_step=float(step.max()),
                      limb_length_range=[float(lengths.min()),float(lengths.max())],
                      limb_length_relative_std=(lengths.std(axis=0)/lengths.mean(axis=0)).tolist(),
                      planted_toe_speed_mean=float(plant_speeds.mean()) if len(plant_speeds) else None,
                      planted_toe_speed_p95=float(np.quantile(plant_speeds,.95)) if len(plant_speeds) else None,
                      settled_locked_toe_speed_p95=float(np.quantile(locked_speeds,.95)) if len(locked_speeds) else None,
                      settled_lock_samples=int(settled.sum()),
                      locked_target_error_p95=float(np.quantile(target_error[settled],.95)) if settled.any() else None,
                      locked_overreach_fraction=float((reach[settled]>.99).mean()) if settled.any() else None,
                      low_leg_motion_active_fraction=float(np.mean(np.asarray(spans)<.045)),
                      min_active_halfsecond_foot_span_m=min(spans),
                      runtime=result.stderr.strip())
        reports.append(report)
numeric = all(r['finite'] and r['max_chest_vertical_step'] < .035 and
              r['low_leg_motion_active_fraction'] < .02 and
              r['torso_side_lean_p95_abs_deg'] < 12 and
              r['head_height'][0] > 1 and r['head_height'][1] < 2.3 and
              r['limb_length_range'][0] > .1 and r['limb_length_range'][1] < .8 and
              max(r['limb_length_relative_std']) < .04 for r in reports)
report = dict(passed=False, numeric_passed=numeric, visual_review_required=True,
              note='Numerical screening does not establish visual gait quality.', scenarios=reports,
              hashes={name:hashlib.sha256((work/'resources'/name).read_bytes()).hexdigest()
                      for name in (['database.bin'] if recorded_only else ['database.bin','decompressor.bin','stepper.bin','projector.bin'])})
(work/'resources'/('recorded-validation.json' if recorded_only else 'model-validation.json')).write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
