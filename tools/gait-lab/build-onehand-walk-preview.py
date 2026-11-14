"""Private HOLD walking with native one-hand grip and compiled melee weight."""
import json,subprocess
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R
root=Path(__file__).resolve().parents[2];folder=root/'out/reference-comparison';private=root/'out/weapon-research/private-geometry'
native=json.loads((private/'1hmaim-60hz.json').read_text());walk=json.loads((folder/'candidates/hold-controller-learned-walk.json').read_text())
names=native['names'];parents=native['parents'];lookup={n:i for i,n in enumerate(names)};wl={n:i for i,n in enumerate(walk['names'])}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
row=lambda v:' '.join(map(str,v))
header=[str(len(names)),row(parents),row(lookup[n] for n in canonical),row([0]*6+[0,0,0,1]*2),row([0]*3),row([0,0,0,1]*2)]+[row([-1,0,0,0,0,0,0,1])]*8
requests=header.copy();sources=[];hand=lookup['Bip01 R Hand'];grip=native['frames'][30]['bones'];nh=grip[hand]['world'];nq=R.from_quat(nh['q'])
def under(i,parent):
 while i>=0:
  if i==parent:return True
  i=parents[i]
 return False
for i in range(240):
 f=walk['frames'][200+i];p=[];q=[];wh=np.array(f['p'][wl['Bip01 R Hand']]);wq=R.from_quat(f['q'][wl['Bip01 R Hand']])
 for j,name in enumerate(names):
  if under(j,hand):
   b=grip[j]['world'];p.append(wh+wq.apply(nq.inv().apply(np.array(b['p'])-nh['p'])));q.append((wq*nq.inv()*R.from_quat(b['q'])).as_quat())
  elif name in wl:p.append(np.array(f['p'][wl[name]]));q.append(np.array(f['q'][wl[name]]))
  else:
   b=grip[j]['local'];parent=parents[j];pq=R.from_quat(q[parent]);p.append(p[parent]+pq.apply(b['p']));q.append((pq*R.from_quat(b['q'])).as_quat())
 movement=np.array([0,0,-i/60*1.4]);requests.append(row([int(i==0),1,1,0,0,i/60,0,0,-1,0]))
 for point,rotation in zip(p,q):world=(point+movement).tolist()+rotation.tolist();requests.append(row(world+world+[1]))
 sources.append(dict(t=i/60,p=[v.tolist() for v in p],q=[v.tolist() for v in q]))
r=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/pistol-motion.bin'),'--melee-review','--walking-melee'],input='\n'.join(requests)+'\n',capture_output=True,text=True,cwd=root,check=True)
frames=[]
for i,line in enumerate(r.stdout.splitlines()):
 v=np.array(list(map(float,line.split()))[:len(names)*7]).reshape(-1,7);v[:,2]+=i/60*1.4;frames.append(dict(t=i/60,p=v[:,:3].tolist(),q=v[:,3:].tolist()))
assert len(frames)==240
output=folder/'weapon-onehand-walk-review.json';output.write_text(json.dumps(dict(names=names,parents=parents,nativeReplay=True,weaponSkin=str(private/'combatknife-skin.json'),bank='Accepted HOLD walk + native closed grip',clips=[dict(id='walking',label='One-handed melee - unchanged walking arms',frames=frames),dict(id='baseline',label='Accepted walking reference',frames=sources)],limitations=['Private native knife/finger grip; walking body is accepted HOLD. Preview tests relaxed carry only; attacks, blocks and transitions retain native action poses.'])))
subprocess.run(['node','tools/gait-lab/build-native-weapon-viewer.mjs',str(output),str(output.with_suffix('.html'))],cwd=root,check=True)
