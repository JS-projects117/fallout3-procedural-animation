"""Measure private installed-game cartridge geometry, never animation curves."""
from pathlib import Path
import json
import numpy as np
from scipy.optimize import linear_sum_assignment,minimize_scalar

root=Path(__file__).resolve().parents[2]
folder=root/'out/weapon-research/private-geometry'
geometry=json.loads((folder/'revolver-socket-geometry.json').read_text())

def components(mesh):
 p=np.asarray(mesh['vertices']);parent=list(range(len(p)))
 def find(i):
  while parent[i]!=i:parent[i]=parent[parent[i]];i=parent[i]
  return i
 def join(a,b):parent[find(a)]=find(b)
 seen={}
 for i,v in enumerate(p):
  key=tuple(np.round(v,5))
  if key in seen:join(i,seen[key])
  else:seen[key]=i
 for a,b,c in mesh['triangles']:join(a,b);join(b,c)
 groups={}
 for i in range(len(p)):groups.setdefault(find(i),[]).append(i)
 return [p[ids] for ids in groups.values()]

results={}
for model,parts in geometry.items():
 loader=[p for mesh in parts['##SpeedLoader'] for p in components(mesh)
         if np.ptp(p[:,0])>.02 and max(np.ptp(p[:,1:],axis=0))<.02]
 casings=[p for mesh in parts['casingsInCylinder'] for p in components(mesh)
          if np.ptp(p[:,0])>.02 and max(np.ptp(p[:,1:],axis=0))<.02]
 assert len(loader)==len(casings) and len(loader) in (5,6),(model,len(loader),len(casings))
 centers=lambda blocks:np.array([(p.min(0)+p.max(0))*.5 for p in blocks])
 a,b=centers(loader)[:,1:],centers(casings)[:,1:]
 ac,bc=a.mean(0),b.mean(0)
 def fit(angle,details=False):
  c,s=np.cos(angle),np.sin(angle);rotation=np.array([[c,-s],[s,c]])
  rotated=(a-ac)@rotation.T+bc
  distances=np.linalg.norm(rotated[:,None,:]-b[None,:,:],axis=2)
  rows,cols=linear_sum_assignment(distances)
  return (rotation,bc-ac@rotation.T,distances[rows,cols]) if details else float(np.sum(distances[rows,cols]**2))
 # Cartridge symmetry permits equivalent rolls; choose the smallest roll.
 period=2*np.pi/len(loader);grid=np.linspace(-period/2,period/2,721)
 best=grid[int(np.argmin([fit(x) for x in grid]))]
 answer=minimize_scalar(fit,bounds=(best-period/720,best+period/720),method='bounded')
 rotation,offset,errors=fit(answer.x,True)
 axial=float(np.mean([p[:,0].min() for p in casings])-np.mean([p[:,0].min() for p in loader]))
 results[model]={'roundCount':len(loader),'loaderSeatInCylinderMeters':[axial,*offset.tolist()],
  'loaderRollAboutPositiveXDegrees':float(np.rad2deg(answer.x)),
  'maxCartridgeAxisMismatchMeters':float(errors.max()),'rmsMismatchMeters':float(np.sqrt(np.mean(errors**2))),
  'loaderBulletBaseX':float(np.mean([p[:,0].min() for p in loader])),
  'casingBaseX':float(np.mean([p[:,0].min() for p in casings])),
  'method':'Welded connected cartridge components; radial axis registration with unique assignment; axial case-base alignment.'}
result={'privateReviewEvidenceOnly':True,'redistributionAllowed':False,
 'input':'private installed-game geometry; no native keyframe samples read','models':results}
path=folder/'revolver-geometry-sockets.json';path.write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
