"""Compare a sparse, matched set of recorded poses before/after AR reactions.

Contact candidates include intentional arm/hand contact; counts alone do not
prove chest clipping. Both sources must come from replay-ar-recorded-reactions.
"""
import json, shutil, subprocess, sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
folder = root / 'out/reference-comparison'
reports = root / 'out/weapon-research'
results = {}
for variant, suffix in [('baseline', '-baseline'), ('candidate', '')]:
    data = json.loads((folder / f'weapon-ar-recorded-reactions{suffix}.json').read_text())
    frames = []
    for clip in data['clips']:
        last = -1e9
        for frame in clip['frames']:
            if frame['t'] - last < .8:
                continue
            last = frame['t']
            frames.append(dict(frame, t=float(clip['id']) + frame['t']))
    data['clips'] = [dict(id='matched', label=f'Matched {variant}', frames=frames)]
    sample = folder / f'weapon-ar-matched-{variant}.json'
    sample.write_text(json.dumps(data))
    subprocess.run([sys.executable, str(root / 'tools/mesh-review/weapon-body-contact.py'),
                    '5336', str(sample)], cwd=root, check=True)
    generated = folder / 'weapon-recorded-rifle-contacts-candidate.json'
    target = folder / f'weapon-ar-matched-{variant}-contacts.json'
    shutil.copyfile(generated, target)
    report = json.loads((folder / 'weapon-body-contact-5336-candidate-rifle.json').read_text())
    report['rifle']['artifact'] = str(target)
    results[variant] = report['rifle']
    results[variant]['samples'] = [dict(time=f['recordedTime'], count=len(f['collisionPoints']))
                                  for f in json.loads(target.read_text())['clips'][0]['frames']]
assert [s['time'] for s in results['baseline']['samples']] == [s['time'] for s in results['candidate']['samples']]
results['limitations'] = 'Sparse 0.8-second matched samples; all body intersections include intentional gripping contacts. Carry response assumed throughout; no recorded weapon mode.'
(reports / 'ar-roll-matched-contact-review.json').write_text(json.dumps(results, indent=2))
print(json.dumps(results, indent=2))
