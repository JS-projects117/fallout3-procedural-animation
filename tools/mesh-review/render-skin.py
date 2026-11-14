import sys,json,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/'deps'))
import numpy as np
from PIL import Image,ImageDraw
root=Path('out/mesh-review');meshes=json.loads((root/'body-skin.json').read_text());frames=json.loads(Path('out/visual-motion-review.json').read_text())
C=np.array([[1,0,0],[0,0,1],[0,-1,0]])/70

def rotation(q):
 x,y,z,w=q
 return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])

def skin(mesh,bones):
 lookup={b['name']:b['world'] for b in bones};v=np.array(mesh['vertices']);out=np.zeros_like(v);tot=np.zeros(len(v))
 for b in mesh['bones']:
  if not b['weights']:continue
  if b['name'] not in lookup:raise ValueError('Missing bone '+b['name'])
  w=lookup[b['name']];bind=np.array(b['bind']);local=(np.c_[v,np.ones(len(v))]@bind)[:,:3]@C.T
  pos=local@rotation(w['q']).T*w['s']+w['p']
  idx=np.array([p[0] for p in b['weights']]);weights=np.array([p[1] for p in b['weights']]);out[idx]+=pos[idx]*weights[:,None];tot[idx]+=weights
 if np.max(abs(tot-1))>.001:raise ValueError('Invalid skin weight sum')
 return out

def render(start,step=1/6):
 im=Image.new('RGB',(1500,1100),(25,29,35));d=ImageDraw.Draw(im)
 for row,(kind,angle) in enumerate([('actualBones',.35),('fitBones',.35),('actualBones',1.57),('fitBones',1.57)]):
  for col in range(6):
   f=min(frames,key=lambda f:abs(f['t']-(start+col*step)));a=globals().get('fixedYaw',f['yaw'])+angle;r=np.array([[math.cos(a),0,math.sin(a)],[0,1,0],[-math.sin(a),0,math.cos(a)]])
   faces=[]
   for mesh in meshes:
    v=skin(mesh,f[kind])
    if 'worldOrigin' in globals():v=v+np.array(f['root'])-np.array(worldOrigin)
    v=v@r.T
    for ids in mesh['triangles']:
     tri=v[ids];n=np.cross(tri[1]-tri[0],tri[2]-tri[0]);n/=max(np.linalg.norm(n),1e-10);shade=.35+.65*abs(np.dot(n,np.array([.3,.5,.812])))
     faces.append((tri[:,2].mean(),[(col*250+125+p[0]*130,row*275+250-p[1]*130) for p in tri],tuple(int(c*shade) for c in (176,198,215))))
   for _,pts,color in sorted(faces,key=lambda f:f[0]):d.polygon(pts,fill=color)
   d.text((col*250+8,row*275+8),f'{kind[:-5]} t={f["t"]:.2f}',fill='white')
 path=root/f'skinned-review-{start:g}.png';im.save(path);print(path)
if __name__=='__main__':
 for start in [2,6,12]:render(start)
