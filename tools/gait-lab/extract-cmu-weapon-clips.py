"""Animation-only CMU Acclaim importer. Requires numpy/scipy; no HOLD writes."""
import argparse, hashlib, json, re
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R, Slerp

parser=argparse.ArgumentParser()
parser.add_argument('--subject',default='139')
parser.add_argument('--trial',default='05')
parser.add_argument('--fps',type=float,default=120)
parser.add_argument('--name',default='Gun_Draw')
args=parser.parse_args()
base=Path('out/weapon-research/candidates/cmu')
asf=base/f'{args.subject}.asf';amc=base/f'{args.subject}_{args.trial}.amc'
text=asf.read_text()
units=re.search(r':units(.*?)(?=\n:)',text,re.S).group(1)
scale=.0254/float(re.search(r'length\s+(\S+)',units).group(1))
bones={'root':{'direction':np.zeros(3),'length':0.,'axis':[0,0,0],'order':'XYZ','dof':['rx','ry','rz']}}
section=text.split(':bonedata')[1].split(':hierarchy')[0]
for block in re.findall(r'\bbegin\s+(.*?)\bend\b',section,re.S):
 fields={line.strip().split()[0]:line.strip().split()[1:] for line in block.splitlines() if line.strip()}
 name=fields['name'][0];axis=fields['axis']
 bones[name]={'direction':np.array(list(map(float,fields['direction']))),'length':float(fields['length'][0])*scale,'axis':list(map(float,axis[:3])),'order':axis[3],'dof':fields.get('dof',[])}
children={n:[] for n in bones};parentName={'root':None}
for line in text.split(':hierarchy')[1].splitlines():
 row=line.split()
 if row and row[0] in bones:
  children[row[0]]=row[1:]
  for child in row[1:]:parentName[child]=row[0]
names=[]
def visit(n):
 names.append(n)
 for c in children[n]:visit(c)
visit('root');indices={n:i for i,n in enumerate(names)}
parents=[-1 if parentName[n] is None else indices[parentName[n]] for n in names]
offsets=np.zeros((len(names),3))
for i,n in enumerate(names):
 if parents[i]>=0:
  p=bones[parentName[n]];offsets[i]=p['direction']*p['length']
frames=[]
for line in amc.read_text().splitlines():
 row=line.split()
 if not row or row[0].startswith(('#',':')):continue
 if row[0].isdigit():frames.append({});continue
 frames[-1][row[0]]=list(map(float,row[1:]))
duration=(len(frames)-1)/args.fps
sourceTimes=np.arange(len(frames))/args.fps
sampleTimes=np.arange(int(np.floor(duration*60))+1)/60
if duration-sampleTimes[-1]>1e-9:sampleTimes=np.append(sampleTimes,duration)
# VICON documents fixed/global-axis order. scipy lower-case Euler is extrinsic.
# Column-vector equivalent of Acclaim row-vector C^-1 M C is C M C^-1.
sourceQ=np.empty((len(frames),len(names),4));sourceRoot=np.empty((len(frames),3))
for j,n in enumerate(names):
 bone=bones[n];basis=R.from_euler(bone['order'].lower(),bone['axis'],degrees=True)
 for i,frame in enumerate(frames):
  if n=='root':
   sourceRoot[i]=np.array(frame['root'][:3])*scale
   rot=R.from_euler('xyz',frame['root'][3:],degrees=True)
  elif bone['dof']:
   axes=''.join(v[1] for v in bone['dof']);values=frame[n]
   motion=R.from_euler(axes,values if len(values)>1 else values[0],degrees=True)
   rot=basis*motion*basis.inv()
  else:rot=R.identity()
  sourceQ[i,j]=rot.as_quat()
sampleQ=np.stack([Slerp(sourceTimes,R.from_quat(sourceQ[:,j]))(sampleTimes).as_quat() for j in range(len(names))],axis=1)
sampleRoot=np.stack([np.interp(sampleTimes,sourceTimes,sourceRoot[:,j]) for j in range(3)],axis=1)
def pose(localP,localQ):
 wp=localP.copy();wq=[]
 for j,pa in enumerate(parents):
  rot=R.from_quat(localQ[j])
  if pa>=0:wp[j]=wp[pa]+wq[pa].apply(localP[j]);rot=wq[pa]*rot
  wq.append(rot)
 return {'localPositions':localP.tolist(),'localRotations':localQ.tolist(),'worldPositions':wp.tolist(),'worldRotations':np.stack([q.as_quat() for q in wq]).tolist()}
rest=pose(offsets,np.tile([0.,0.,0.,1.],(len(names),1)))
sampled=[]
for i,t in enumerate(sampleTimes):
 lp=offsets.copy();lp[0]=sampleRoot[i];sampled.append({'time':float(t),**pose(lp,sampleQ[i])})
mapping={'hips':'root','spine':'lowerback','spine1':'upperback','chest':'thorax','neck':'lowerneck','head':'head','leftClavicle':'lclavicle','leftUpperArm':'lhumerus','leftForearm':'lradius','leftHand':'lhand','rightClavicle':'rclavicle','rightUpperArm':'rhumerus','rightForearm':'rradius','rightHand':'rhand'}
allP=np.array([f['worldPositions'] for f in sampled]);allQ=np.array([f['worldRotations'] for f in sampled]);assert np.isfinite(allP).all() and np.isfinite(allQ).all()
lengthError=max(float(np.max(np.abs(np.linalg.norm(allP[:,j]-allP[:,pa],axis=-1)-np.linalg.norm(offsets[j])))) for j,pa in enumerate(parents) if pa>=0)
result={'schemaVersion':1,'source':str(amc),'sourceSkeleton':str(asf),'sourceSha256':hashlib.sha256(amc.read_bytes()).hexdigest(),'sourceSkeletonSha256':hashlib.sha256(asf.read_bytes()).hexdigest(),'license':'CMU custom terms: commercial product inclusion allowed; direct resale of data prohibited','licensePath':str(base/'license-home.html'),'provenancePath':str(base/'provenance.json'),'units':'meters','sourceUnitScaleMeters':scale,'quaternionOrder':'xyzw','coordinateSystem':{'worldUp':'+Y','restForward':'+Z','restCharacterLeft':'+X','note':'Motion retains captured world heading. ASF axes are per-bone DOF bases, converted to parent-relative global-rest basis. No floor/root stabilization applied.'},'skeleton':{'names':names,'parents':parents,'canonicalMapping':{k:{'name':n,'index':indices[n]} for k,n in mapping.items()},'rest':rest,'boneSemantics':'Nodes are proximal joint origins; ASF direction/length extends from each node to its children. Terminal endpoints are not extra joints.','fingerMotionReliable':False},'clips':[{'name':args.name,'duration':duration,'sampleRate':60,'sourceSampleRate':args.fps,'sourceFrameCount':len(frames),'frameCount':len(sampled),'frames':sampled}],'validation':{'finite':True,'maxBoneLengthErrorMeters':lengthError,'maxQuaternionNormError':float(np.max(np.abs(np.linalg.norm(allQ,axis=-1)-1)))},'limitations':['CMU finger/thumb channels are synthetic conveniences, not captured finger motion.','No weapon/prop sockets or magazine events are recorded.','Gun draw is whole-body pantomime, not a weapon-specific authored equip clip.','Preserve HOLD lower-body motion when retargeting upper body.','Numerically validated importer; source-video visual comparison still needed.'],'formatReferences':['https://graphics.cs.cmu.edu/nsp/course/cs229/info/ACCLAIMdef.html','https://research.cs.wisc.edu/graphics/Courses/cs-838-1999/Jeff/ASF-AMC.html']}
out=Path(f'out/weapon-research/cmu-{args.subject}-{args.trial}-clips.json');out.write_text(json.dumps(result,separators=(',',':')))
print(json.dumps({'output':str(out),'bones':len(names),'frames':len(sampled),'duration':duration,'validation':result['validation'],'headYRange':[float(allP[:,indices['head'],1].min()),float(allP[:,indices['head'],1].max())]},indent=2))
