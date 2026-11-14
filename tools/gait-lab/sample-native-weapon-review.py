"""Private KF playback fixture, using installed Bethesda assets only; never distribute."""
import sys,time,json,hashlib,struct,zlib,os
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R,Slerp
from scipy.interpolate import BSpline
sys.path.append(str(Path('tools/mesh-review/deps').resolve()));import setuptools;time.clock=time.perf_counter
from pyffi.formats.nif import NifFormat
out=Path('out/weapon-research/private-geometry');C=np.array([[1.,0,0],[0,0,1],[0,-1,0]])
def read(p):
 d=NifFormat.Data()
 with open(p,'rb') as f:d.read(f)
 return d
skeleton=read('out/mesh-review/meshes__characters___male__skeleton.nif')
def value(v):return np.array([v.x,v.y,v.z]) if hasattr(v,'z') else np.array(float(v))
def qvalue(v):return np.array([v.x,v.y,v.z,v.w])
def valid(v):return np.isfinite(v).all() and np.max(abs(v))<1e20

def group(g,t):
 keys=list(g.keys)
 if not keys:return None
 if len(keys)==1 or t<=keys[0].time:return value(keys[0].value)
 if t>=keys[-1].time:return value(keys[-1].value)
 i=np.searchsorted([k.time for k in keys],t,side='right')-1;a,b=keys[i:i+2];u=(t-a.time)/(b.time-a.time);av,bv=value(a.value),value(b.value)
 if int(g.interpolation)==1:return (1-u)*av+u*bv
 if int(g.interpolation)==2:return (2*u**3-3*u*u+1)*av+(u**3-2*u*u+u)*value(a.forward)+(-2*u**3+3*u*u)*bv+(u**3-u*u)*value(b.backward)
 if int(g.interpolation)==5:return av
 raise ValueError('Unsupported key interpolation '+str(g.interpolation))
def spline(i,method,t):
 controls=np.array(list(getattr(i,method)()))
 if not len(controls):return None
 n=len(controls);degree=3
 assert n>=4
 knots=np.r_[np.zeros(4),np.arange(1,n-3)/(n-3),np.ones(4)]
 u=np.clip((t-i.start_time)/(i.stop_time-i.start_time),0,1)
 return BSpline(knots,controls,degree)(u)

def sample(i,rest,t):
 m=rest.copy();s=np.linalg.norm(m[:3,0]);p=m[:3,3].copy();q=R.from_matrix(m[:3,:3]/s).as_quat()
 if valid(value(i.translation)):p=value(i.translation)
 if valid(qvalue(i.rotation)):q=qvalue(i.rotation)
 if valid(np.array(i.scale)) and i.scale>0:s=float(i.scale)
 if isinstance(i,NifFormat.NiBSplineTransformInterpolator):
  v=spline(i,'get_translations',t)
  if v is not None:p=v
  v=spline(i,'get_rotations',t)
  if v is not None:q=v[[1,2,3,0]]
  v=spline(i,'get_scales',t)
  if v is not None:s=float(v)
 elif i.data:
  d=i.data
  if d.num_rotation_keys:
   if int(d.rotation_type)==4:q=R.from_euler('XYZ',[float(group(g,t)) for g in d.xyz_rotations]).as_quat()
   else:
    assert int(d.rotation_type) in (1,3,5) # TCB prop rotation: key-exact SLERP preview approximation
    keys=list(d.quaternion_keys);times=np.array([k.time for k in keys]);qs=np.array([qvalue(k.value) for k in keys])
    if int(d.rotation_type)==5:q=qs[max(0,np.searchsorted(times,t+1e-7,side='right')-1)]
    else:q=qs[0] if len(keys)==1 else Slerp(times,R.from_quat(qs))(np.clip(t,times[0],times[-1])).as_quat()
  v=group(d.translations,t)
  if v is not None:p=v
  v=group(d.scales,t)
  if v is not None:s=float(v)
 m[:3,:3]=R.from_quat(q).as_matrix()*s;m[:3,3]=p;return m

def transform(m):
 s=np.linalg.norm(m[:3,0]);return {'p':(C@m[:3,3]/70).tolist(),'q':R.from_matrix(C@(m[:3,:3]/s)@C.T).as_quat().tolist(),'s':float(s)}
coverage=json.load(open('out/weapon-research/vanilla-firearm-coverage.json'))['weapons']
wanted=['WeapSniperRifle','Weap32CaliberPistol','Weap44MagnumScoped','WeapMinigun','WeapShotgunCombat','WeapMissileLauncher','WeapFatman']
jobs=[('1hpreloada','10mmpistol.nif'),('2hareloada','meshes__weapons__2handautomatic__g3assaultrifle.nif')]
for eid in wanted:
 w=next(w for w in coverage if w['editorID']==eid)
 jobs.append((w['nativeReloadKF'].split('\\')[-1][:-3],('meshes\\'+w['mesh']).lower().replace('\\','__')))
jobs.append(('2haaimis','meshes__weapons__2handrifle__sniperrifle.nif'))
jobs.append(('2hraimis','meshes__weapons__2handrifle__combatshotgun.nif'))
if len(sys.argv)>1:
 explicit=[tuple(arg.split(':',1)) for arg in sys.argv[1:] if ':' in arg]
 jobs=explicit or [job for job in jobs if job[0] in sys.argv[1:]]
missing={'meshes\\characters\\_male\\'+stem+'.kf' for stem,_ in jobs if not (out/('meshes__characters___male__'+stem+'.kf')).exists()}
if missing:
 archive=Path(r'C:\Program Files (x86)\Steam\steamapps\common\Fallout 3 goty\Data\Fallout - Meshes.bsa')
 with archive.open('rb') as f:
  magic,version,offset,flags,nfolders,nfiles,nfoldernames,nfilenames,types=struct.unpack('<4s8I',f.read(36));assert version==104
  f.seek(offset);folders=[struct.unpack('<QII',f.read(16)) for _ in range(nfolders)];records=[]
  for _,count,_ in folders:
   folder=f.read(f.read(1)[0]).rstrip(b'\0').decode('cp1252')
   for _ in range(count):
    _,size,pos=struct.unpack('<QII',f.read(16));records.append((folder,size,pos))
  names=f.read(nfilenames).split(b'\0')
  for (folder,size,pos),name in zip(records,names):
   full=(folder+'\\'+name.decode('cp1252')).lower()
   if full not in missing:continue
   f.seek(pos);raw=f.read(size&0x3fffffff)
   if flags&0x100:raw=raw[raw[0]+1:]
   if bool(flags&4)^bool(size&0x40000000):expected=struct.unpack('<I',raw[:4])[0];raw=zlib.decompress(raw[4:]);assert len(raw)==expected
   (out/full.replace('\\','__')).write_bytes(raw)
def boolsample(i,t):
 if i.data and i.data.data.num_keys:
  keys=list(i.data.data.keys);idx=max(0,np.searchsorted([k.time for k in keys],t+1e-7,side='right')-1)
  return bool(keys[idx].value)
 return bool(i.bool_value)
for stem,weapon in jobs:
 nodes=[];parents=[];rest=[];rest_visible=[];nifbool=[]
 def visit(n,parent=-1):
  if not isinstance(n,NifFormat.NiAVObject):return
  idx=len(nodes);nodes.append(n.name.decode());parents.append(parent);rest.append(np.array(n.get_transform().as_list()).T);rest_visible.append(not bool(int(n.flags)&1))
  ctrl=n.controller
  while ctrl:
   if isinstance(ctrl,NifFormat.NiVisController) and isinstance(ctrl.interpolator,NifFormat.NiBoolInterpolator):nifbool.append((idx,ctrl.interpolator))
   ctrl=ctrl.next_controller
  for ch in getattr(n,'children',[]):
   if ch:visit(ch,idx)
 nonaccum=next(b for b in skeleton.blocks if isinstance(b,NifFormat.NiNode) and b.name==b'Bip01 NonAccum');visit(nonaccum)
 wd=read(out/weapon)
 for root in wd.roots:visit(root,nodes.index('Weapon'))
 src=out/('meshes__characters___male__'+stem+'.kf');d=read(src);seq=d.roots[0];tracks=[];ignored=[];booltracks=list(nifbool)
 for b in seq.controlled_blocks:
  name=b.get_node_name().decode();i=b.interpolator
  if name in nodes and isinstance(i,(NifFormat.NiTransformInterpolator,NifFormat.NiBSplineTransformInterpolator)):tracks.append((nodes.index(name),i))
  elif name in nodes and isinstance(i,NifFormat.NiBoolInterpolator):booltracks.append((nodes.index(name),i))
  else:ignored.append({'name':name,'type':type(i).__name__})
 approximate=[]
 for idx,interp in tracks:
  if isinstance(interp,NifFormat.NiTransformInterpolator) and interp.data and interp.data.num_rotation_keys and int(interp.data.rotation_type)==3:
   assert not nodes[idx].startswith('Bip01'), 'Do not approximate actor skeleton keys'
   approximate.append(nodes[idx])
 events=[{'time':float(k.time),'text':k.value.decode()} for k in seq.text_keys.text_keys]
 attachment=None
 if stem in ('2haequip','2haunequip'):
  action='Attach' if stem=='2haequip' else 'Detach'
  event=next(e['time'] for e in events if e['text']==action)
  attachment=(nodes.index('Weapon'),nodes.index('Bip01 R Hand'),nodes.index('Bip01 Spine2'),event)
 times=np.arange(int(round((seq.stop_time-seq.start_time)*60))+1)/60+seq.start_time;times[-1]=seq.stop_time;frames=[]
 for t in times:
  local=[m.copy() for m in rest]
  for idx,i in tracks:local[idx]=sample(i,local[idx],t)
  visible=rest_visible.copy()
  for idx,i in booltracks:visible[idx]=boolsample(i,t)
  worlds=[];bones=[];world_visible=[]
  for idx,n in enumerate(nodes):
   pa=parents[idx]
   if attachment and idx==attachment[0]:
    on_hand=(t+1e-7>=attachment[3]) if stem=='2haequip' else (t+1e-7<attachment[3])
    pa=attachment[1] if on_hand else attachment[2]
   w=local[idx] if pa<0 else worlds[pa]@local[idx];worlds.append(w);wv=visible[idx] and (pa<0 or world_visible[pa]);world_visible.append(wv);bones.append({'id':idx,'parent':pa,'name':n,'local':transform(local[idx]),'world':transform(w),'localVisible':bool(visible[idx]),'worldVisible':bool(wv)})
  frames.append({'schema':1,'pid':0,'frame':len(frames),'time':float(t),'root':[0,0,0],'yaw':0,'bones':bones})
 allp=np.array([[b['world']['p'] for b in f['bones']] for f in frames]);assert np.isfinite(allp).all()
 events=[{'time':float(k.time),'text':k.value.decode()} for k in seq.text_keys.text_keys]
 result={'approximateTCBPropRotation':approximate,'privateOnly':True,'redistributionAllowed':False,'sourceModel':weapon,'sourceModelSha256':hashlib.sha256((out/weapon).read_bytes()).hexdigest(),'visibilityTracks':[{'node':nodes[idx],'keys':[{'time':float(k.time),'visible':bool(k.value)} for k in i.data.data.keys] if i.data else []} for idx,i in booltracks],'visibilityInterpretation':'NiAVObject hidden flag establishes local default; exact step bool track overrides local visibility; worldVisible ANDs ancestors. No visibility inferred from offscreen teleports. KF tracks override same-node NIF tracks.','sourceKF':str(src),'sourceSha256':hashlib.sha256(src.read_bytes()).hexdigest(),'sampleRate':60,'duration':float(seq.stop_time-seq.start_time),'names':nodes,'parents':parents,'frames':frames,'events':events,'ignoredNonTransformTracks':ignored,'interpretation':'KF absolute local transforms over skeleton rest; root is NonAccum itself (exterior NIF Bip01 discarded to avoid doubled root yaw/height). Clamped uniform cubic BSpline controls evaluated by SciPy; quaternion components normalized. LINEAR quaternion SLERP; scalar/vector LINEAR or quadratic Hermite; XYZ rotation keys composed X*Y*Z. Native to preview basis(x,z,-y)/70. Named weapon part transforms are played on actualweapon hierarchy.','validation':{'finite':True,'frameCount':len(frames),'nodeCount':len(nodes),'maxWorldStepMeters':float(np.max(np.linalg.norm(np.diff(allp,axis=0),axis=-1)))}}
 (out/(os.environ.get('FPA_SAMPLE_PREFIX','')+stem+'-60hz.json')).write_text(json.dumps(result,separators=(',',':')));print(stem,result['validation'],events)
