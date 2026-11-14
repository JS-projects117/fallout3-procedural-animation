"""Export actual logged poses, without reapplying the procedural solver."""
import json, os, sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
pid = int(sys.argv[1])
source = Path(os.environ['LOCALAPPDATA']) / 'FalloutProceduralAnimation' / f'full-pose-{pid}.jsonl'
frames = [json.loads(line) for line in source.read_text().splitlines() if line.strip()]
clips = []
names = parents = None
for label, start, end in [('Vertical movement and reaction reset', 20.8, 23.2), ('Recorded firing', 29.4, 35.4)]:
    selected = [f for f in frames if start <= f['time'] <= end]
    if not selected:
        continue
    if names is None:
        names = [b['name'] for b in selected[0]['bones']]
        parents = [b['parent'] for b in selected[0]['bones']]
    out = []
    for f in selected:
        if [b['name'] for b in f['bones']] != names:
            continue
        out.append(dict(t=f['time']-start, recordedTime=f['time'],
                        p=[b['world']['p'] for b in f['bones']],
                        q=[b['world']['q'] for b in f['bones']]))
    if out:
        clips.append(dict(id=str(start), label=label, frames=out))
if not clips:
    raise ValueError('No matching recorded poses; no preview generated')
output = root / 'out/reference-comparison' / f'weapon-ar-live-{pid}.json'
output.write_text(json.dumps(dict(names=names, parents=parents, clips=clips, nativeReplay=True,
    weaponSkin=str(root/'out/weapon-research/private-geometry/recorded-rifle-contact-skin.json'),
    bank='Actual installed game capture', limitations=[
        'Actual recorded bone transforms; no candidate reaction added. Capture sampling limits fast recoil review.',
        'Root-relative display does not show world displacement. No environment geometry, muzzle flash or audio.',
        'Clip labels describe review windows; action telemetry must be inspected separately.'])))
print(output)
