from pathlib import Path
import json
import math
import sys
import numpy as np
from PIL import Image, ImageDraw

root=Path(__file__).resolve().parents[2]
preview=root/'out/reference-comparison/candidates'
meshes=json.loads((preview/'body-skin.json').read_text())
mode=sys.argv[1] if len(sys.argv)>1 else 'recorded'
def rotation(q):
    x,y,z,w=q
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                     [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                     [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
C=np.array([[1,0,0],[0,0,1],[0,-1,0]])/70
image=Image.new('RGB',(1440,900),(25,29,35));draw=ImageDraw.Draw(image)
for row,scenario in enumerate(['mixed','turn','diagonal']):
    clip=json.loads((preview/f'hold-controller-{mode}-{scenario}.json').read_text())
    lookup={n:i for i,n in enumerate(clip['names'])}
    for col,t in enumerate([5,5.18,5.36,10,14,21]):
        frame=min(clip['frames'],key=lambda f:abs(f['t']-t))
        positions=np.asarray(frame['p']);rotations=[rotation(q) for q in frame['q']]
        center=positions[clip['rootIndex']].copy();center[1]=0
        angle=.65;camera=np.array([[math.cos(angle),0,math.sin(angle)],[0,1,0],[-math.sin(angle),0,math.cos(angle)]])
        faces=[]
        for mesh in meshes:
            vertices=np.asarray(mesh['vertices']);out=np.zeros_like(vertices)
            for bone in mesh['bones']:
                if not bone['weights']:continue
                j=lookup[bone['name']]
                local=(np.c_[vertices,np.ones(len(vertices))]@np.asarray(bone['bind']))[:,:3]@C.T
                transformed=local@rotations[j].T+positions[j]
                indices=np.asarray([p[0] for p in bone['weights']]);weights=np.asarray([p[1] for p in bone['weights']])
                out[indices]+=transformed[indices]*weights[:,None]
            out=(out-center)@camera.T
            for ids in mesh['triangles']:
                triangle=out[ids];normal=np.cross(triangle[1]-triangle[0],triangle[2]-triangle[0]);normal/=max(np.linalg.norm(normal),1e-10)
                shade=.35+.65*abs(np.dot(normal,[.3,.5,.812]))
                faces.append((triangle[:,2].mean(),[(col*240+120+p[0]*115,row*300+270-p[1]*115) for p in triangle],tuple(int(c*shade) for c in (176,198,215))))
        for _,points,color in sorted(faces,key=lambda f:f[0]):draw.polygon(points,fill=color)
        draw.text((col*240+8,row*300+8),f'{mode} {scenario} t={t:.2f}',fill='white')
path=root/f'out/distributable-trials/hold/{mode}-contact-sheet.png'
image.save(path);print(path)
