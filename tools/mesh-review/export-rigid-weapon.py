"""Export installed-game rigid gun geometry for private replay review only."""
import sys,time,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/'deps'))
import setuptools
time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat

source=Path(sys.argv[1]);output=Path(sys.argv[2]);fixture=json.loads(Path(sys.argv[3]).read_text())
names=set(fixture['names']);scales={b['name']:b['world'].get('s',1) for b in fixture['frames'][0]['bones']};data=NifFormat.Data()
with source.open('rb') as stream:data.read(stream)
meshes=[]
for node in data.blocks:
 if not isinstance(node,NifFormat.NiGeometry):continue
 assert not node.skin_instance,'Use a skin exporter for weighted geometry'
 name=node.name.decode();assert name in names,name
 scale=scales[name]
 assert all(abs(f['bones'][fixture['names'].index(name)]['world'].get('s',1)-scale)<1e-5 for f in fixture['frames']), 'Animated geometry scale requires per-frame scale playback: '+name
 vertices=[[v.x*scale,v.y*scale,v.z*scale] for v in node.data.vertices]
 # The replay contains this exact geometry node's animated world transform.
 meshes.append({'name':name,'vertices':vertices,'triangles':list(node.data.get_triangles()),
  'bones':[{'name':name,'bind':[[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]],'weights':[[i,1] for i in range(len(vertices))]}]})
assert meshes
output.write_text(json.dumps(meshes));print(json.dumps({'output':str(output),'meshes':len(meshes),'privateOnly':True}))
