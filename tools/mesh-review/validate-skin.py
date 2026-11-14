import sys,time,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/'deps'));import setuptools;time.clock=time.perf_counter
import numpy as np
from pyffi.formats.nif import NifFormat
D=NifFormat.Data()
with Path('out/mesh-review/meshes__characters___male__upperbody.nif').open('rb') as f:D.read(f)
worst=0
for mesh in D.blocks:
 if not isinstance(mesh,NifFormat.NiGeometry) or not mesh.name.startswith(b'Arms'):continue
 vertices=np.array([[v.x,v.y,v.z,1] for v in mesh.data.vertices]);result=np.zeros((len(vertices),3))
 for bone,info in zip(mesh.skin_instance.bones,mesh.skin_instance.data.bone_list):
  transform=np.array(info.get_transform().as_list())@np.array(bone.get_transform(mesh.skin_instance.skeleton_root).as_list())
  points=(vertices@transform)[:,:3]
  for w in info.vertex_weights:result[w.index]+=points[w.index]*w.weight
 reference,_=mesh.get_skin_deformation();reference=np.array([[v.x,v.y,v.z,1] for v in reference])@np.linalg.inv(np.array(mesh.skin_instance.data.get_transform().as_list()))
 error=float(np.max(abs(result-reference[:,:3])));worst=max(worst,error)
 print(mesh.name.decode(),'max error versus PyFFI in game units:',error)
assert worst<.001
Path('out/mesh-review/validation.json').write_text(json.dumps({'maxSkinningErrorGameUnits':worst,'reference':'PyFFI NiGeometry.get_skin_deformation','unitsPerMeter':70},indent=2))
