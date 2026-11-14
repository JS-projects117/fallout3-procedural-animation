import struct,zlib,json
from pathlib import Path
archive=Path(r'C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty\Data\Fallout - Meshes.bsa')
out=Path('out/mesh-review');out.mkdir(parents=True,exist_ok=True)
with archive.open('rb') as f:
 magic,version,offset,flags,nfolders,nfiles,nfoldernames,nfilenames,types=struct.unpack('<4s8I',f.read(36));assert magic==b'BSA\0' and version==104
 f.seek(offset);folders=[struct.unpack('<QII',f.read(16)) for _ in range(nfolders)];records=[]
 for _,count,_ in folders:
  folder=f.read(f.read(1)[0]).rstrip(b'\0').decode('cp1252')
  for _ in range(count):
   _,size,pos=struct.unpack('<QII',f.read(16));records.append((folder,size,pos))
 names=f.read(nfilenames).split(b'\0');entries=[]
 for (folder,size,pos),name in zip(records,names):
  full=folder+'\\'+name.decode('cp1252')
  if full.lower().endswith('.nif') and any(x in full.lower() for x in ['malebody','upperbody','vault101','skeleton.nif']):entries.append((full,size,pos))
 print('\n'.join(x[0] for x in entries)[:5000])
 for full,size,pos in entries:
  if full.lower() not in ['meshes\\characters\\_male\\skeleton.nif','meshes\\characters\\_male\\upperbody.nif'] and 'vault101' not in full.lower():continue
  f.seek(pos);data=f.read(size&0x3fffffff)
  if flags&0x100:data=data[data[0]+1:]
  if bool(flags&4)^bool(size&0x40000000):expected=struct.unpack('<I',data[:4])[0];data=zlib.decompress(data[4:]);assert len(data)==expected
  filename=full.replace('\\','__');(out/filename).write_bytes(data);print('extracted',filename,len(data))
