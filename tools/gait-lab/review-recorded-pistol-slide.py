"""Replay recorded native slide locals through the exact compiled repair."""
import os,json,subprocess
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R
import time,setuptools
time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat
root=Path(__file__).resolve().parents[2]
raw=[json.loads(x) for x in (Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/full-pose-19608.jsonl').open()]
raw=[f for f in raw if 39.7<=f['time']<=40.8]
first=min(raw,key=lambda f:abs(f['time']-40.16272));names=[b['name'] for b in first['bones']];parents=[b['parent'] for b in first['bones']]
raw=[f for f in raw if [b['name'] for b in f['bones']]==names and [b['parent'] for b in f['bones']]==parents]
gun=names.index('Weapon');slide=names.index('##Slide');row=lambda v:' '.join(map(str,v))
private=root/'out/weapon-research/private-geometry';data=NifFormat.Data()
with (private/'10mmpistol.nif').open('rb') as stream:data.read(stream)
meshes=[]
for b in data.blocks:
 if not isinstance(b,NifFormat.NiGeometry) or not b.data:continue
 name=b.name.decode();assert name in names,name
 scale=first['bones'][names.index(name)]['world']['s'];vertices=[[v.x*scale,v.y*scale,v.z*scale] for v in b.data.vertices]
 meshes.append(dict(name=name,vertices=vertices,triangles=list(b.data.get_triangles()),bones=[dict(name=name,bind=np.eye(4).tolist(),weights=[[i,1.] for i in range(len(vertices))])]))
(private/'recorded-pistol-slide-skin.json').write_text(json.dumps(meshes))
request=[row([len(names),gun,slide]),row(parents)]
for f in raw:
 request.append(str(f['time']))
 for b in f['bones']:
  for k in ('world','local'):request.append(row(b[k]['p']+b[k]['q']+[b[k]['s']]))
r=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--slide-local-review'],input='\n'.join(request)+'\n',capture_output=True,text=True,cwd=root);assert r.returncode==0,r.stderr
rows=r.stdout.splitlines();assert len(rows)==len(raw)
clips=[dict(id='corrected',label='Recorded aiming - native-local slide repair',frames=[]),dict(id='before',label='Recorded aiming - floating slide before repair',frames=[])]
peak=0
for f,line in zip(raw,rows):
 v=np.array(list(map(float,line.split()))).reshape(-1,7);t=f['time']-raw[0]['time']
 clips[0]['frames'].append(dict(t=t,p=v[:,:3].tolist(),q=v[:,3:].tolist()))
 clips[1]['frames'].append(dict(t=t,p=[b['world']['p'] for b in f['bones']],q=[b['world']['q'] for b in f['bones']]))
 p=np.zeros(3);c=slide
 while c!=gun:
  l=f['bones'][c]['local'];p=np.array(l['p'])+R.from_quat(l['q']).apply(p*l['s']);c=parents[c]
 expected=v[gun,:3]+R.from_quat(v[gun,3:]).apply(p*f['bones'][gun]['world']['s']);peak=max(peak,float(np.linalg.norm(v[slide,:3]-expected)))
assert peak<1e-6,peak
for clip in clips:clip['reviewTimes']=[0,.2,.4,.6,.8]
output=root/'out/reference-comparison/weapon-pistol-recorded-slide.json';output.write_text(json.dumps(dict(nativeReplay=True,names=names,parents=parents,clips=clips,weaponSkin=str(root/'out/weapon-research/private-geometry/recorded-pistol-slide-skin.json'),bank='Recorded game aiming + compiled native-local slide repair',limitations=['Uses actual captured gun/body poses; only the slide hierarchy is repaired. Live-game confirmation remains pending.'])))
print(json.dumps(dict(output=str(output),frames=len(raw),maximumSlideLocalError=peak)))
