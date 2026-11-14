"""Replay the compiled AR upper-body handoff on the accepted capture."""
import json,subprocess,math
from pathlib import Path
root=Path(__file__).resolve().parents[2];folder=root/'out/reference-comparison'
data=json.loads((folder/'weapon-ar-recorded-attachments.json').read_text());clip=next(c for c in data['clips'] if c['id']=='holster');names=data['names'];lookup={n:i for i,n in enumerate(names)}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
row=lambda v:' '.join(map(str,v))
grip=(root/'out/weapon-research/grip-0001FFEC.txt').read_text().splitlines()[1:]
for i in range(3,len(grip)):grip[i]='-1 '+' '.join(grip[i].split()[1:])
requests=[str(len(names)),row(data['parents']),row(lookup[n] for n in canonical),*grip]
transition=37.496887
for i,f in enumerate(clip['frames']):
 requests.append(row([int(i==0),6 if f['recordedTime']<transition else 0,6,0,0,f['recordedTime'],0,0,-1]))
 for p,q in zip(f['p'],f['q']):requests.append(row(p+q+p+q+[1]))
r=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/rifle-motion.bin'),'--upper-release'],input='\n'.join(requests)+'\n',capture_output=True,text=True,cwd=root)
if r.returncode:raise RuntimeError(r.stderr)
out=json.loads(json.dumps(clip));out['id']='smoothed-handoff';out['label']='Candidate upper-body handoff on recorded holster'
rows=r.stdout.splitlines();assert len(rows)==len(out['frames'])
for f,line in zip(out['frames'],rows):
 v=list(map(float,line.split()));f['p']=[v[i*7:i*7+3] for i in range(len(names))];f['q']=[v[i*7+3:i*7+7] for i in range(len(names))]
def jump(c,bone):
 i=lookup[bone];frames=c['frames'];k=next(k for k,f in enumerate(frames) if f['recordedTime']>=transition)
 return math.degrees(2*math.acos(min(1,abs(sum(a*b for a,b in zip(frames[k-1]['q'][i],frames[k]['q'][i]))))))
report={n:{'originalBoundaryDegrees':jump(clip,n),'candidateBoundaryDegrees':jump(out,n)} for n in ['Bip01 Spine','Bip01 Neck','Bip01 R UpperArm']}
out['reviewTimes']=[.70,.80,.88,.96,1.08];data['clips']=[out,clip];data['limitations']=['Recorded accepted body poses replayed through the compiled upper-body handoff. Transition frame inferred from coincident spine/neck/arm discontinuity at 37.496887 seconds, not a captured mode flag.','Only the upper-body return is corrected here. The earlier weapon attachment switch is separate and unchanged. No game deployment.']
(folder/'weapon-ar-handoff-comparison.json').write_text(json.dumps(data));(root/'out/weapon-research/ar-upper-release-review.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
