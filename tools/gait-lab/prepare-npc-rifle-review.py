"""Extract private installed melee fixtures for local skeleton review only."""
import json, struct, subprocess, sys, time, zlib
from pathlib import Path
import numpy as np
import setuptools
time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat
root=Path(__file__).resolve().parents[2];out=root/'out/weapon-research/private-geometry'
archive=Path(r'C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty\Data\Fallout - Meshes.bsa')
wanted={'meshes\\weapons\\2handautomatic\\assaultrifle.nif':'assaultrifle.nif'}
with archive.open('rb') as f:
 _,version,offset,flags,nfolders,nfiles,_,nfilenames,_=struct.unpack('<4s8I',f.read(36));assert version==104
 f.seek(offset);folders=[struct.unpack('<QII',f.read(16)) for _ in range(nfolders)];records=[]
 for _,count,_ in folders:
  folder=f.read(f.read(1)[0]).rstrip(b'\0').decode('cp1252')
  for _ in range(count):
   _,size,pos=struct.unpack('<QII',f.read(16));records.append((folder,size,pos))
 names=f.read(nfilenames).split(b'\0')
 for (folder,size,pos),name in zip(records,names):
  full=(folder+'\\'+name.decode('cp1252')).lower()
  if full not in wanted:continue
  f.seek(pos);raw=f.read(size&0x3fffffff)
  if flags&0x100:raw=raw[raw[0]+1:]
  if bool(flags&4)^bool(size&0x40000000):raw=zlib.decompress(raw[4:])
  (out/wanted[full]).write_bytes(raw)
for filename in wanted.values():
 data=NifFormat.Data()
 with (out/filename).open('rb') as f:data.read(f)
 meshes=[]
 for b in data.blocks:
  if not isinstance(b,NifFormat.NiGeometry) or not b.data:continue
  vertices=[[v.x,v.y,v.z] for v in b.data.vertices]
  meshes.append(dict(name=b.name.decode(),vertices=vertices,triangles=list(b.data.get_triangles()),bones=[dict(name=b.name.decode(),bind=np.eye(4).tolist(),weights=[[i,1.] for i in range(len(vertices))])]))
 (out/filename.replace('.nif','-skin.json')).write_text(json.dumps(meshes))
subprocess.run([sys.executable,str(out/'sample-native-reloads.py'),'2hareloade:assaultrifle.nif'],cwd=root,check=True)
