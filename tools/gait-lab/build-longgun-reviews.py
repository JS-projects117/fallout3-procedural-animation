"""Private installed-asset review of every distinct vanilla long-gun mesh.
No Bethesda geometry or sampled animation in this output is distributable.
"""
import json,os,struct,zlib,subprocess,sys,time
from pathlib import Path
import numpy as np
import setuptools
time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat
root=Path(__file__).resolve().parents[2];private=root/'out/weapon-research/private-geometry';folder=root/'out/reference-comparison'
coverage=json.loads((root/'out/weapon-research/vanilla-firearm-coverage.json').read_text())['weapons']
groups={g['id']:g['name'].lower() for g in json.loads((root/'out/weapon-research/fallout3-native-animation-groups.json').read_text())['groups']}
weapons={}
for w in coverage:
 if (5<=w['type']<=9 or (w['type']==3 and w['reloadAnim'] in (3,6))) and w['mesh']:
  key=w['mesh'].lower()
  if key not in weapons or w['editorID'].startswith('Weap'):weapons[key]=w
wanted={'meshes\\'+mesh:('meshes\\'+mesh).replace('\\','__') for mesh in weapons}
with Path(r'C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty\Data\Fallout - Meshes.bsa').open('rb') as f:
 _,v,o,flags,nfolders,nfiles,_,nfn,_=struct.unpack('<4s8I',f.read(36));assert v==104;f.seek(o);folders=[struct.unpack('<QII',f.read(16)) for _ in range(nfolders)];records=[]
 for _,count,_ in folders:
  name=f.read(f.read(1)[0]).rstrip(b'\0').decode('cp1252')
  for _ in range(count):
   _,size,pos=struct.unpack('<QII',f.read(16));records.append((name,size,pos))
 names=f.read(nfn).split(b'\0')
 for (name,size,pos),filename in zip(records,names):
  path=(name+'\\'+filename.decode('cp1252')).lower()
  if path not in wanted:continue
  destination=private/wanted[path]
  if destination.exists():continue
  f.seek(pos);raw=f.read(size&0x3fffffff)
  if flags&0x100:raw=raw[raw[0]+1:]
  if bool(flags&4)^bool(size&0x40000000):raw=zlib.decompress(raw[4:])
  destination.write_bytes(raw)
results=json.loads((folder/'longgun-review-results.json').read_text()) if '--resume' in sys.argv and (folder/'longgun-review-results.json').exists() else []
for mesh,w in weapons.items():
 if any(r['editorID']==w['editorID'] for r in results):continue
 name='longgun-'+Path(mesh.replace('\\','/')).stem;filename=wanted['meshes\\'+mesh];skin=name+'-animated-skin.json'
 if not (private/skin).exists():
  nif=NifFormat.Data()
  with (private/filename).open('rb') as f:nif.read(f)
  geometry=[]
  for b in nif.blocks:
   if not isinstance(b,NifFormat.NiGeometry) or not b.data:continue
   vertices=[[v.x,v.y,v.z] for v in b.data.vertices]
   geometry.append(dict(name=b.name.decode(),vertices=vertices,triangles=list(b.data.get_triangles()),bones=[dict(name=b.name.decode(),bind=np.eye(4).tolist(),weights=[[i,1.] for i in range(len(vertices))])]))
  (private/skin).write_text(json.dumps(geometry))
 prefix=w['nativePrefix'];fire=prefix+groups[w['attackAnim']];carry=prefix+'aim';reload=w['nativeReloadKF'].split('\\')[-1][:-3]
 reload_available=w['nativeReloadKFExists']
 if not reload_available:reload=carry
 env=dict(os.environ,FPA_SAMPLE_PREFIX=name+'-')
 expected=[private/(name+'-'+stem+'-60hz.json') for stem in [fire,carry,reload]]
 if not all(p.exists() for p in expected):
  subprocess.run([sys.executable,'tools/gait-lab/sample-native-weapon-review.py']+[stem+':'+filename for stem in dict.fromkeys([fire,carry,reload])],cwd=root,env=env,check=True,stdout=subprocess.DEVNULL)
 case=dict(reloadAvailable=reload_available,name=name,skin=name,reloadStem=reload,fire=str(expected[0]),carry=str(expected[1]),reload=str(expected[2]))
 casefile=private/(name+'-case.json');casefile.write_text(json.dumps(case))
 frame=json.loads(expected[1].read_text())['frames'][0];frame['privateFixture']=True
 fixture=private/(name+'-neutral.json');fixture.write_text(json.dumps(frame))
 command=[sys.executable,'tools/gait-lab/replay-weapon-overlay.py',str(fixture),'out/weapon-research/rifle-motion.bin',str(w['type']),str(w['reloadAnim']),'--native-rifle','--weight-review','--npc-publish','--native-case',str(casefile)]
 subprocess.run(command,cwd=root,check=True)
 output=folder/('weapon-native-'+name+'-preview-weight-review.json')
 subprocess.run(['node','tools/gait-lab/build-native-weapon-viewer.mjs',str(output),str(output.with_suffix('.html'))],cwd=root,check=True,stdout=subprocess.DEVNULL)
 results.append(dict(name=w['name'],editorID=w['editorID'],type=w['type'],reload=w['reloadAnim'],preview=output.with_suffix('.html').name))
 (folder/'longgun-review-results.json').write_text(json.dumps(results,indent=2))
 print('REVIEW OK '+name,flush=True)
links=''.join('<li><a href="'+r['preview']+'">'+r['name']+'</a></li>' for r in results)
(folder/'longgun-review.html').write_text('<!doctype html><meta charset="utf-8"><title>Long-gun motion review</title><style>body{background:#161c23;color:#eee;font:18px system-ui;max-width:850px;margin:45px auto}a{color:#8ed0ff}li{margin:14px}</style><h1>Long-gun motion review</h1><p>Native weapon handling + procedural weight, recoil, step response and HOLD walking. Choose walking, firing or reload in each viewer. Private installed-game assets, local review only.</p><ul>'+links+'</ul>')

