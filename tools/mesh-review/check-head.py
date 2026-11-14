import json,os,math
from pathlib import Path
p=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/full-pose-7952.jsonl'
def rotate(q,v):
 x,y,z,w=q;tx=2*(y*v[2]-z*v[1]);ty=2*(z*v[0]-x*v[2]);tz=2*(x*v[1]-y*v[0]);return [v[0]+w*tx+y*tz-z*ty,v[1]+w*ty+z*tx-x*tz,v[2]+w*tz+x*ty-y*tx]
values=[]
for i,line in enumerate(p.open()):
 f=json.loads(line)
 b={b['name']:b['world'] for b in f['bones']}
 if i%500==0:
  h=b['Bip01 Head'];n=b['Bip01 Neck'];v=[h['p'][j]-n['p'][j] for j in range(3)];yaw=f['yaw'];z=-math.sin(yaw)*v[0]+math.cos(yaw)*v[2]
  print(i,'t',f['time'],'neck-to-head pitch',round(math.degrees(math.atan2(z,v[1])),1),'head axes',[[round(x,3) for x in rotate(h['q'],a)] for a in [[1,0,0],[0,1,0],[0,0,1]]])
 values.append(f['time'])
print('frames',len(values))
