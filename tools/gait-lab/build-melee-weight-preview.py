"""Replay private native bat swings through the exact compiled melee solver."""
import json, subprocess, math
import numpy as np
from scipy.spatial.transform import Rotation as R
from pathlib import Path
root=Path(__file__).resolve().parents[2];private=root/'out/weapon-research/private-geometry';folder=root/'out/reference-comparison'
data=json.loads((private/'2hmattackright_a-60hz.json').read_text());names=data['names'];parents=data['parents'];lookup={n:i for i,n in enumerate(names)}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
row=lambda v:' '.join(str(int(x)) if isinstance(x,bool) else str(x) for x in v)
header=[str(len(names)),row(parents),row(lookup[n] for n in canonical),row([0]*6+[0,0,0,1]*2),row([0]*3),row([0,0,0,1]*2)]+[row([-1,0,0,0,0,0,0,1])]*8
clips=[]
for label,kind,impact in [('Bat swing with weight',2,False),('Bat swing with simulated hit',2,True),('One-hand solver diagnostic',1,True)]:
 requests=header.copy()
 for i,f in enumerate(data['frames']):
  hit=impact and i==34
  requests.append(row([i==0,3,kind,0,0,f['time'],f['time']/data['duration'],0,-1,float(hit)]))
  for bone in f['bones']:
   p=bone['world']['p'];q=bone['world']['q'];requests.append(row(p+q+p+q+[1]))
 result=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/pistol-motion.bin'),'--melee-review'],cwd=root,input='\n'.join(requests)+'\n',capture_output=True,text=True,check=True)
 frames=[]
 for f,line in zip(data['frames'],result.stdout.splitlines()):
  v=list(map(float,line.split()));frames.append(dict(t=f['time'],p=[v[i*7:i*7+3] for i in range(len(names))],q=[v[i*7+3:i*7+7] for i in range(len(names))]))
 assert len(frames)==len(data['frames'])
 if kind==2:clips.append(dict(id='hit' if impact else 'swing',label=label,frames=frames,reviewTimes=[.35,.55,.65,.85,1.2]))
clips.append(dict(id='native',label='Native bat swing comparison',frames=[dict(t=f['time'],p=[b['world']['p'] for b in f['bones']],q=[b['world']['q'] for b in f['bones']]) for f in data['frames']]))
# Accepted HOLD legs beneath the native bat carry. Only the secondary weapon
# layer is recomputed; turning/root travel are explicit preview inputs.
carry=json.loads((private/'2hmaim-60hz.json').read_text())
assert carry['names']==names and carry['parents']==parents
walk=json.loads((folder/'candidates/hold-controller-learned-walk.json').read_text());walkLookup={n:i for i,n in enumerate(walk['names'])}
requests=header.copy();sourceFrames=[];roots=[];position=np.zeros(3)
for i in range(240):
 t=i/60;f=carry['frames'][i%len(carry['frames'])];g=walk['frames'][200+i]
 yaw=max(0,t-1.5)*.6;rotation=R.from_rotvec([0,-yaw,0]);position+=rotation.apply([0,0,-1.4])/60
 hp=np.array(g['p'][walkLookup['Bip01 Pelvis']]);nativeHip=np.array(f['bones'][lookup['Bip01 Pelvis']]['world']['p']);shift=hp-nativeHip
 poses=[]
 for name,bone in zip(names,f['bones']):
  p=np.array(bone['world']['p'])+shift;q=R.from_quat(bone['world']['q'])
  if name=='Bip01 Pelvis' or any(name.startswith('Bip01 '+side+' '+limb) for side in ('L','R') for limb in ('Thigh','Calf','Foot','Toe')):
   p=np.array(g['p'][walkLookup[name]]);q=R.from_quat(g['q'][walkLookup[name]])
  poses.append((rotation.apply(p)+position,(rotation*q).as_quat()))
 requests.append(row([i==0,1,2,0,yaw,t,0,0,-1,0]))
 for p,q in poses:requests.append(row(p.tolist()+q.tolist()+p.tolist()+q.tolist()+[1]))
 roots.append(position.copy());sourceFrames.append(dict(t=t,p=[(p-position).tolist() for p,q in poses],q=[q.tolist() for p,q in poses]))
result=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/pistol-motion.bin'),'--melee-review'],cwd=root,input='\n'.join(requests)+'\n',capture_output=True,text=True,check=True)
frames=[]
for i,line in enumerate(result.stdout.splitlines()):
 v=np.array(list(map(float,line.split()))[:len(names)*7]).reshape(-1,7);frames.append(dict(t=i/60,p=(v[:,:3]-roots[i]).tolist(),q=v[:,3:].tolist()))
assert len(frames)==240
clips.insert(0,dict(id='carry',label='HOLD walking and turn - heavier procedural bat',frames=frames,reviewTimes=[.5,1.2,2,2.8,3.6]))
clips.append(dict(id='carry-native',label='Same HOLD walking and turn - before secondary weight',frames=sourceFrames))
output=folder/'weapon-melee-weight-review.json'
output.write_text(json.dumps(dict(names=names,parents=parents,clips=clips,nativeReplay=True,weaponSkin=str(private/'baseballbat-skin.json'),bank='Private native swing plus compiled procedural inertia',limitations=['Actual Fallout bat/skeleton. Synthetic hit injected at native strike timing for comparison; live impulses use delivered hits, not the phase clock.','One-hand solver also checked for protected-body and arm-length invariants; displayed bat is two-handed. This does not validate live hit-hook delivery.'])))
subprocess.run(['node','tools/gait-lab/build-native-weapon-viewer.mjs',str(output),str(output.with_suffix('.html'))],cwd=root,check=True)
