import importlib.util,json,os
from pathlib import Path
spec=importlib.util.spec_from_file_location('skin','tools/mesh-review/render-skin.py');s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s);np=s.np
f=json.loads((Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/full-pose-9844.jsonl').open().readline());bones={b['name']:b['world'] for b in f['bones']};hulls={}
for side in ['L','R']:
 points=[]
 for m in s.meshes:
  weight=np.zeros(len(m['vertices']))
  for b in m['bones']:
   if b['name'] in ['Bip01 '+side+' Foot','Bip01 '+side+' Toe0']:
    for i,w in b['weights']:weight[i]+=w
  points.extend(s.skin(m,f['bones'])[weight>.9])
 b=bones['Bip01 '+side+' Foot'];local=(np.array(points)-b['p'])@s.rotation(b['q'])/b['s'];hulls[side]=local.tolist()
text='#pragma once\n#include "fpa/core.hpp"\nnamespace fpa::terrain {\n'
for side,pts in hulls.items():text+='inline constexpr Vec3 sole'+side+'[]={'+','.join('{'+','.join(format(v,'.9f') for v in p)+'}' for p in pts)+'};\n'
text+='}\n';Path('src/plugin/foot_sole_samples.hpp').write_text(text);Path('out/mesh-review/foot-sole-samples.json').write_text(json.dumps(hulls));print({k:len(v) for k,v in hulls.items()})
