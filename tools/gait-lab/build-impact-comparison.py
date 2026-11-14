"""Refresh the synchronized impact comparison from compiled replay output."""
import json,math,re,subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2]
f=root/'out/reference-comparison'
d=json.loads((f/'weapon-impact-head-review.json').read_text())
clips=[c for c in d['clips'] if not c['id'].startswith('look-') and c['id']!='walking-hit']
base=clips[0]['frames'][0]
d['clips']=[dict(id='baseline',label='No impact',frames=[dict(base,t=0),dict(base,t=2.2)])]+[dict(c,frames=[x for x in c['frames'] if x['t']<=2.2]) for c in clips]
(f/'impact-comparison-frames.json').write_text(json.dumps(d))
head=d['names'].index('Bip01 Head');spine=d['names'].index('Bip01 Spine');metrics={}
for c in clips:
 metrics[c['id']]=[dict(angle=math.degrees(2*math.acos(min(1,abs(sum(a*b for a,b in zip(fr['q'][spine],base['q'][spine])))))),shift=100*math.dist(fr['p'][head],base['p'][head])) for fr in c['frames']]
(f/'impact-comparison-metrics.json').write_text(json.dumps(metrics))
p=f/'impact-comparison.html';s=p.read_text()
options=''.join('<option value="'+c['id']+'">'+c['label'].replace('-',' ').title()+'</option>' for c in clips)
s=re.sub(r'(<select id="mode">).*?(</select>)',lambda m:m[1]+options+m[2],s)
s=s.replace('The motion is not exaggerated.','Strong stylized impacts: localized kick, varied rotation, and delayed weight-driven recovery.')
s=s.replace('<option value="1">1× real time</option>','<option value="1" selected>1× real time</option>').replace('<option value="0.25" selected>','<option value="0.25">')
p.write_text(s)
subprocess.run(['node','tools/gait-lab/build-native-weapon-viewer.mjs',str(f/'impact-comparison-frames.json'),str(f/'impact-comparison-frames.html')],cwd=root,check=True)
