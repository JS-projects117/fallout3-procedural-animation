"""Replay directional impacts and look targets through the compiled game adapter."""
import json,subprocess,math
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[2];folder=root/'out/reference-comparison';private=root/'out/weapon-research/private-geometry'
walk=json.loads((folder/'candidates/hold-controller-learned-walk.json').read_text());names=walk['names'];parents=walk['parents'];lookup={n:i for i,n in enumerate(names)}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
row=lambda v:' '.join(map(str,v));header=[str(len(names)),row(parents),row(lookup[n] for n in canonical),row([0]*6+[0,0,0,1]*2),row([0]*3),row([0,0,0,1]*2)]+[row([-1,0,0,0,0,0,0,1])]*8
scenarios=[('chest-front',0,[0,0,1],False),('chest-right',0,[-1,0,0],False),('chest-back',0,[0,0,-1],False),('head-hit',1,[0,0,1],False),('left-arm-hit',2,[1,0,0],False),('right-leg-hit',5,[1,0,.3],False),('armed-arm-hit',3,[1,0,.3],False),('energy-burst',0,[.7,0,1],True),('walking-hit',0,[-1,0,.3],False),('look-up-down',0,[0,0,0],False),('look-left-right',0,[0,0,0],False)]
scenarios += [(name,r,[.6,0,1],False) for r,name in enumerate(['pelvis-hit','left-forearm-hit','right-forearm-hit','left-hand-hit','right-hand-hit','left-calf-hit','right-calf-hit','left-foot-hit','right-foot-hit','neck-hit','face-hit'],6)]
clips=[]
for name,region,direction,energy in scenarios:
 requests=header.copy();looking=name.startswith('look-')
 for i in range(240):
  t=i/60;source=walk['frames'][200+i] if name=='walking-hit' else walk['frames'][200]
  strength=.244 if i in ([45,53,61] if energy else [45]) and not looking else 0
  pitch=.65*math.sin(t*2) if name=='look-up-down' else 0;yaw=.8*math.sin(t*2) if name=='look-left-right' else 0
  requests.append(row([int(i==0),2,3,0,yaw,t,0,pitch,-1,region,*direction,strength,int(energy)]))
  for p,q in zip(source['p'],source['q']):requests.append(row(p+q+p+q+[1]))
 cmd=[str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/pistol-motion.bin'),'--impact-review','--npc-publish']+(['--head-look'] if looking else [])+(['--impact-armed'] if name=='armed-arm-hit' else [])
 result=subprocess.run(cmd,cwd=root,input='\n'.join(requests)+'\n',text=True,capture_output=True)
 if result.returncode:raise RuntimeError(name+' '+str(result.returncode)+' '+result.stderr)
 frames=[]
 for i,line in enumerate(result.stdout.splitlines()):
  v=np.fromstring(line,sep=' ')[:len(names)*7].reshape(-1,7);frames.append(dict(t=i/60,p=v[:,:3].tolist(),q=v[:,3:].tolist()))
 assert len(frames)==240
 clips.append(dict(id=name,label=name,frames=frames,reviewTimes=[.7,.8,.88,1.02,1.4] if not looking else [.3,.7,1.1,1.6,2.3]))
empty=private/'no-weapon-skin.json';empty.write_text('[]')
output=folder/'weapon-impact-head-review.json';output.write_text(json.dumps(dict(names=names,parents=parents,nativeReplay=True,weaponSkin=str(empty),bank='Procedural impact and head response',clips=clips,reviewCamera=dict(centerHeight=.15,scale=240),limitations=['Synthetic hit events replayed through the compiled adapter on the accepted Fallout walking skeleton. This verifies pose response, not live hit delivery.','Leg contacts and bone lengths are checked. Physics knockdowns/death remain native.'])))
subprocess.run(['node','tools/gait-lab/build-native-weapon-viewer.mjs',str(output),str(output.with_suffix('.html'))],cwd=root,check=True)
print(str(len(clips)*240)+' compiled impact/look frames passed')
