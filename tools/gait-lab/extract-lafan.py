"""Local evaluation assets from the downloaded LAFAN-derived database. Not a distributable package."""
import sys,json,struct,pathlib
sys.path.insert(0,str(pathlib.Path('tools/mesh-review/deps').resolve()))
import numpy as np
B=pathlib.Path('out/reference-comparison')
f=open(B/'motion-matching/Motion-Matching-main/resources/database.bin','rb')
def arr(dim,dtype,width=1):
 shape=struct.unpack('<'+'i'*dim,f.read(4*dim));count=int(np.prod(shape))*width
 a=np.frombuffer(f.read(count*np.dtype(dtype).itemsize),dtype=dtype).copy()
 return a.reshape((*shape,width) if width>1 else shape)
pos=arr(2,'<f4',3);vel=arr(2,'<f4',3);rot=arr(2,'<f4',4);av=arr(2,'<f4',3);parents=arr(1,'<i4');starts=arr(1,'<i4');stops=arr(1,'<i4')
def mul(a,b):return np.r_[a[0]*b[0]-a[1:]@b[1:],a[0]*b[1:]+b[0]*a[1:]+np.cross(a[1:],b[1:])]
def turn(q,v):
 t=2*np.cross(q[1:],v);return v+q[0]*t+np.cross(q[1:],t)
def local(i):
 p=pos[i].copy();q=rot[i].copy()
 for j,par in enumerate(parents):
  if par>=0:p[j]=p[par]+turn(q[par],p[j]);q[j]=mul(q[par],q[j])
 inverse=q[0]*[1,-1,-1,-1]
 return np.array([turn(inverse,v-p[0])*[-1,1,-1] for v in p])
mapping={'hips':1,'spine':10,'chest':12,'neck':13,'head':14,'leftThigh':2,'leftShin':3,'leftFoot':4,'leftToe':5,'rightThigh':6,'rightShin':7,'rightFoot':8,'rightToe':9,'leftShoulder':15,'leftArm':16,'leftForearm':17,'leftHand':18,'rightShoulder':19,'rightArm':20,'rightForearm':21,'rightHand':22}
queries=json.loads((B/'match-results.json').read_text(encoding='utf-8-sig'))['queries'];cycles=[]
for qi,r in enumerate(queries):
 first=r['frame'];end=min(first+240,next(int(b) for a,b in zip(starts,stops) if a<=first<b));samples=np.array([local(i) for i in range(first,end)])
 # Find repeated full-body poses instead of looping an arbitrary four-second cut.
 weights=np.ones((23,1));weights[[0]]=0;weights[[4,5,8,9]]=3;weights[15:]=.3
 best=(float('inf'),0,60)
 for a in range(0,len(samples)-91):
  for length in range(40 if r['speed']<2 else 28,91):
   b=a+length
   delta=(samples[b]-samples[a])*weights
   tangent=((samples[b+1]-samples[b])-(samples[a+1]-samples[a]))*weights
   cost=float(np.sum(delta**2)+20*np.sum(tangent**2))
   if cost<best[0]:best=(cost,a,b)
 score,a,b=best;count=b-a;segment=samples[a:b].copy()
 # Distribute endpoint position/velocity mismatch over the full cycle with a
 # smooth Hermite correction. No discontinuous wrap or end-of-clip crossfade.
 delta=samples[b]-samples[a];dv=(samples[b+1]-samples[b])-(samples[a+1]-samples[a])
 for k in range(count):
  u=k/count;segment[k]-=(3*u*u-2*u*u*u)*delta+(u*u*u-u*u)*count*dv
 speeds=np.linalg.norm(vel[first+a:first+b,0][:,[0,2]],axis=1)
 cycles.append({'direction':r['direction'],'speedClass':r['speed'],'speed':float(np.median(speeds)),'duration':count/60,'startFrame':first+a,'endFrame':first+b,'seamScore':score,'samples':[{key:p[index].tolist() for key,index in mapping.items()} for p in segment]})
 print(qi,r['direction'],count,'speed',round(float(np.median(speeds)),2),'seam',round(score,3))
out=pathlib.Path('tools/gait-lab/reference/lafan-cycles.json');out.write_text(json.dumps({'source':'LAFAN1 via orangeduck Motion-Matching database; CC BY-NC-ND 4.0; local evaluation only','cycles':cycles},separators=(',',':')))
