"""Apply candidate carry reactions to the accepted recorded game motion."""
import json,os,subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2];folder=root/'out/reference-comparison'
raw=[json.loads(l) for l in (Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/full-pose-5336.jsonl').open()]
raw=[f for f in raw if 5<=f['time']<=36 and any(b['name']=='##G3Clip' for b in f['bones'])]
first=raw[0];names=[b['name'] for b in first['bones']];parents=[b['parent'] for b in first['bones']];raw=[f for f in raw if [b['name'] for b in f['bones']]==names and [b['parent'] for b in f['bones']]==parents]
lookup={n:i for i,n in enumerate(names)}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
row=lambda v:' '.join(map(str,v))
grip=(root/'out/weapon-research/grip-0001FFEC.txt').read_text().splitlines()[1:]
for i in range(3,len(grip)):grip[i]='-1 '+' '.join(grip[i].split()[1:])
requests=[str(len(names)),row(parents),row(lookup[n] for n in canonical),*grip];pending=[];clips=[]
for title,start,end in [('Walking and uneven ground',5,14),('Turns, stops and movement reactions',18,31)]:
 fs=[f for f in raw if start<=f['time']<=end];clip={'id':str(start),'label':title+' ? candidate carry response','frames':[]};clips.append(clip)
 for k,f in enumerate(fs):
  movement=[f['root'][j]-fs[0]['root'][j] for j in range(3)]
  requests.append(row([int(k==0),1,6,0,f['yaw'],f['time'],0,0,-1]))
  for b in f['bones']:
   p=[b['world']['p'][j]+movement[j] for j in range(3)];q=b['world']['q'];requests.append(row(p+q+p+q+[1]))
  pending.append((clip,f,movement,fs[0]['time']))
r=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/rifle-motion.bin'),'--native-rifle'],input='\n'.join(requests)+'\n',capture_output=True,text=True,cwd=root)
if r.returncode:raise RuntimeError(r.stderr)
rows=r.stdout.splitlines();assert len(rows)==len(pending)
baseline=[]
for clip in clips:
 baseline.append(dict(clip,frames=[]))
for line,(clip,f,movement,start) in zip(rows,pending):
 v=list(map(float,line.split()));clip['frames'].append({'t':f['time']-start,'p':[[v[i*7+j]-movement[j] for j in range(3)] for i in range(len(names))],'q':[v[i*7+3:i*7+7] for i in range(len(names))]})
 baseline[clips.index(clip)]['frames'].append({'t':f['time']-start,'p':[b['world']['p'] for b in f['bones']],'q':[b['world']['q'] for b in f['bones']]})
path=folder/'weapon-ar-recorded-reactions.json';path.write_text(json.dumps({'names':names,'parents':parents,'clips':clips,'nativeReplay':True,'weaponSkin':str(root/'out/weapon-research/private-geometry/recorded-rifle-contact-skin.json'),'bank':'Accepted game capture + compiled procedural carry response','limitations':['Actual recorded movement, yaw, ground and body poses. Carry-mode secondary response is applied throughout because the old recording has no weapon-mode trace. This is not a reconstruction of its firing/aim state.','Sparse capture limits fast-motion analysis. Accepted installed game build remains unchanged.']}));print(path,len(pending))
# Save identical source poses for matched contact review, without the candidate
# reactions. This is the accepted recorded build, not an unanimated bind pose.
data=json.loads(path.read_text());data['clips']=baseline;data['bank']='Accepted recorded game poses before candidate reactions'
(folder/'weapon-ar-recorded-reactions-baseline.json').write_text(json.dumps(data))
