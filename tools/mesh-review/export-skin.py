import sys,time,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/'deps'));import setuptools;time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat
source=Path('out/mesh-review/meshes__characters___male__upperbody.nif');d=NifFormat.Data()
with source.open('rb') as f:d.read(f)
meshes=[]
for b in d.blocks:
 if isinstance(b,NifFormat.NiGeometry) and b.name.startswith(b'Arms'):
  meshes.append(dict(name=b.name.decode(),vertices=[[v.x,v.y,v.z] for v in b.data.vertices],triangles=list(b.data.get_triangles()),bones=[dict(name=bone.name.decode(),bind=info.get_transform().as_list(),weights=[[w.index,w.weight] for w in info.vertex_weights]) for bone,info in zip(b.skin_instance.bones,b.skin_instance.data.bone_list)]))
Path('out/mesh-review/body-skin.json').write_text(json.dumps(meshes));print('Exported',sum(len(m['vertices']) for m in meshes),'vertices with original skin weights')
