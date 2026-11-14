import json,os,subprocess,math,statistics
from pathlib import Path
frames=[json.loads(l) for l in (Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/ground-feet-7672.jsonl').read_text().splitlines()]
lines=[];weights=[]
for i,f in enumerate(frames):
 prev=frames[max(0,i-1)];dt=f['time']-prev['time'];reset=i==0 or dt<=0 or dt>.15 or f['session']!=prev['session'];dt=1/60 if reset else dt
 p=[j['terrainTarget'] for j in f['joints']]
 reach=[sum(math.dist(f['joints'][a]['actual'],f['joints'][b]['actual']) for a,b in [(t,t+1),(t+1,t+2)]) for t in [5,13]]
 dx=f['root'][0]-prev['root'][0];dz=f['root'][2]-prev['root'][2];distance=math.hypot(dx,dz)
 lateral=abs(math.cos(f['yaw'])*dx+math.sin(f['yaw'])*dz)/distance if distance>.0001 else 0
 blend=max(0,min(1,(lateral-.12)/(.65-.12)));weight=blend*blend*(3-2*blend)
 weights.append(weight)
 lines.append(' '.join(map(str,[dt,int(reset),*[int(x['stance']) for x in f['feet']],*reach,weight,*[v for x in p for v in x]])))
r=subprocess.run(['build/win32/Release/fpa_mesquida_tests.exe','--contact-replay'],input='\n'.join(lines),capture_output=True,text=True,check=True)
output=[];speeds=[];released=0
for f,line,weight in zip(frames,r.stdout.splitlines(),weights):
 v=list(map(float,line.split()));g=dict(f,contactWeight=weight,contactStance=[bool(v[0]),bool(v[1])],contactTargets=[v[k:k+3] for k in range(2,65,3)]);output.append(g)
 released+=sum(a['stance'] and not b for a,b in zip(f['feet'],g['contactStance'])) if weight>.999 else 0
for a,b in zip(output,output[1:]):
 dt=b['time']-a['time']
 if dt<=0 or dt>.1 or a['session']!=b['session']:continue
 for side,idx in enumerate([7,15]):
  if a['contactWeight']>.999 and b['contactWeight']>.999 and a['contactStance'][side] and b['contactStance'][side]:speeds.append(math.hypot(*[(b['contactTargets'][idx][k]-a['contactTargets'][idx][k])/dt for k in [0,2]]))
Path('out/world-contact-replay.json').write_text(json.dumps(output))
report={'frames':len(output),'supportPairs':len(speeds),'maxLockedHorizontalSpeed':max(speeds),'reachReleases':released,'scope':'Actual native contact-lock routine on recorded terrain targets and resolved stance flags; does not rerun terrain queries or establish final live sole slip.'}
Path('out/world-contact-report.json').write_text(json.dumps(report,indent=2));print(report)
