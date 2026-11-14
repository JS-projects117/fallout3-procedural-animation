"""Render original prop geometry and arm trajectories; no retargeted poses."""
import json,struct,sys,math
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R
from PIL import Image,ImageDraw

out=Path('out/weapon-research')
families={'revolver':'a34b6d0ddc774744bc3567d6afc0878f','shotgun':'226237e0f49c4f69a9fc5a78df6a236c','launcher':'f05bbd6934c84c1eac6053e0513e3b16'}
kind=sys.argv[1];uid=families[kind]
data_path=Path(sys.argv[3]) if len(sys.argv)>3 else out/f'djmaesen-{uid}-clips.json'
data=json.loads(data_path.read_text());frames=data['animations'][0]['frames']
b=(out/f'candidates/djmaesen-objaverse/{uid}.glb').read_bytes();n=struct.unpack_from('<I',b,12)[0];g=json.loads(b[20:20+n]);blob=b[28+n:]
def access(i):
 a=g['accessors'][i];v=g['bufferViews'][a['bufferView']];dtype={5126:'<f4',5123:'<u2',5125:'<u4',5121:'u1'}[a['componentType']];width={'VEC3':3,'SCALAR':1}[a['type']]
 return np.ndarray((a['count'],width),dtype=dtype,buffer=blob,offset=v.get('byteOffset',0)+a.get('byteOffset',0),strides=(v.get('byteStride',np.dtype(dtype).itemsize*width),np.dtype(dtype).itemsize))
geom=[]
for i,node in enumerate(g['nodes']):
 if 'mesh' not in node or 'skin' in node:continue
 ancestor=i;excluded=False
 while ancestor>=0:
  if data['skeleton']['names'][ancestor] in data.get('excludedPropNames',[]):excluded=True;break
  ancestor=data['skeleton']['parents'][ancestor]
 if excluded:continue
 for primitive in g['meshes'][node['mesh']]['primitives']:
  if 'indices' in primitive:geom.append((i,access(primitive['attributes']['POSITION']),access(primitive['indices']).reshape(-1,3)))
total=int(round(data['animations'][0]['duration']*30));ids=list(map(int,sys.argv[2].split(','))) if len(sys.argv)>2 else list(range(0,total+1,10))+[total]
rotation=R.from_euler('y',.8)
span=np.mean([sum(v) for v in data['coordinateSystem']['limbLengthsInSourceSceneUnits'].values()])
prop=data['skeleton']['props'][{'revolver':'revolver','shotgun':'shotgun','launcher':'Glauncher'}[kind]]['index']
center=np.array(frames[0]['worldPositions'][prop]);center=rotation.apply(center)
scale=(190 if len(sys.argv)>2 else 110)/span
im=Image.new('RGB',(1650,math.ceil(len(ids)/5)*280),(24,28,34));draw=ImageDraw.Draw(im)
for k,t in enumerate(ids):
 f=frames[min(t*2,len(frames)-1)];origin=np.array([k%5*330+165,k//5*280+140]);faces=[]
 def screen(a):return [(origin[0]+q[0]*scale,origin[1]-q[1]*scale) for q in a-center]
 for i,vertices,triangles in geom:
  v=R.from_quat(f['worldRotations'][i]).apply(vertices*np.array(f['worldScales'][i]))+f['worldPositions'][i];v=rotation.apply(v)
  for tri in triangles:
   a=v[tri];faces.append((a[:,2].mean(),screen(a),i))
 panel=Image.new('RGB',(330,260),(24,28,34));pd=ImageDraw.Draw(panel)
 for _,points,i in sorted(faces,key=lambda x:x[0]):pd.polygon([(x-k%5*330,y-k//5*280-20) for x,y in points],fill=(118+i%7*7,132+i%5*6,150),outline=(70,80,90))
 im.paste(panel,(k%5*330,k//5*280+20))
 for side,color in [('left',(238,180,116)),('right',(100,206,238))]:
  idx=[data['skeleton']['canonicalMapping'][side+s]['index'] for s in ['UpperArm','Forearm','Hand']];a=rotation.apply(np.array(f['worldPositions'])[idx]);draw.line(screen(a),fill=color,width=4)
  x,y=screen(a)[-1];draw.ellipse((x-4,y-4,x+4,y+4),fill=color)
 draw.text((k%5*330+8,k//5*280+8),f'{kind} '+('AUTHORED ' if 'adaptation' in data else '')+f'frame {t} ({t/30:.3f}s)',fill='white')
suffix='detail' if len(sys.argv)>2 else 'timeline'
file=out/f'{data_path.stem if "adaptation" in data else kind+"-source"}-{suffix}.png';im.save(file);print(file)
