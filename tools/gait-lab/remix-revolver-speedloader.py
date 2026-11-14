"""Proposed CC BY adaptation; does not alter original recordings or banks."""
import copy,json,hashlib
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R, Slerp

out=Path('out/weapon-research');uid='a34b6d0ddc774744bc3567d6afc0878f'
path=out/f'djmaesen-{uid}-clips.json';source=json.loads(path.read_text());original=source['animations'][0]['frames'];parents=source['skeleton']['parents'];count=len(parents)
def blend(a,b,u):
    p=(1-u)*np.array(a['localPositions'])+u*np.array(b['localPositions'])
    scale=(1-u)*np.array(a['localScales'])+u*np.array(b['localScales'])
    qa=R.from_quat(a['localRotations']);qb=R.from_quat(b['localRotations'])
    q=qa*R.from_rotvec((qa.inv()*qb).as_rotvec()*u)
    wp=[];wq=[];ws=[]
    for i,parent in enumerate(parents):
        if parent<0:wp.append(p[i]);wq.append(q[i]);ws.append(scale[i])
        else:wp.append(wp[parent]+wq[parent].apply(ws[parent]*p[i]));wq.append(wq[parent]*q[i]);ws.append(ws[parent]*scale[i])
    return {'localPositions':p.tolist(),'localRotations':q.as_quat().tolist(),'localScales':scale.tolist(),'worldPositions':np.array(wp).tolist(),'worldRotations':np.array([x.as_quat() for x in wq]).tolist(),'worldScales':np.array(ws).tolist()}
def at(frame):
    index=frame*2;lo=min(int(index),len(original)-1);hi=min(lo+1,len(original)-1)
    return blend(original[lo],original[hi],index-lo)
frames=[]
for i in range(121):
    time=i/60;u=14+93*time/2
    if u<70:f=at(u);mapping={'sourceFrame':u}
    elif u<=73:
        w=(u-70)/3;w=w*w*(3-2*w);f=blend(at(u),at(u+115),w);mapping={'firstSourceFrame':u,'lastSourceFrame':u+115,'blendWeight':w}
    else:f=at(u+115);mapping={'sourceFrame':u+115}
    f.update(time=time,remixMapping=mapping);frames.append(f)
span=np.mean([sum(v) for v in source['coordinateSystem']['limbLengthsInSourceSceneUnits'].values()]);native_scale=.5070325/span
armids=[source['skeleton']['canonicalMapping'][x]['index'] for x in ['leftHand','rightHand','leftForearm','rightForearm']]
pre=at(73);post=at(188);seam=np.linalg.norm(np.array(pre['worldPositions'])[armids]-np.array(post['worldPositions'])[armids],axis=1)*native_scale
props={}
for name in ['release','cylinder','ejector','hammer','trigger']:
    j=source['skeleton']['props'][name]['index'];props[name]={'localPositionDifference':float(np.linalg.norm(np.array(pre['localPositions'][j])-post['localPositions'][j])),'localRotationDifferenceDegrees':float((R.from_quat(pre['localRotations'][j]).inv()*R.from_quat(post['localRotations'][j])).magnitude()*180/np.pi)}
positions=np.array([f['worldPositions'] for f in frames])[:,armids]*native_scale
steps=np.linalg.norm(np.diff(positions,axis=0),axis=2);blend_indices=[i for i,f in enumerate(frames) if 'blendWeight' in f['remixMapping']]
fk_error=max(float(np.max(np.linalg.norm(np.array(at(i)['worldPositions'])-np.array(original[i*2]['worldPositions']),axis=1))) for i in [14,51,63,70,73,188,204,222])
metadata={'status':'PROPOSED authored CC BY adaptation, not original recorded speedloader motion','creator':'DJMaesen','license':'CC BY 4.0','sourceUrl':f'https://sketchfab.com/3d-models/{uid}','attribution':'Original revolver animation by DJMaesen, CC BY 4.0. Adapted by removing five individual cartridge insertion loops, blending matched poses and retiming to2seconds.','originalJsonSha256':hashlib.sha256(path.read_bytes()).hexdigest(),'sourceFrameRate':30,'outputSampleRate':60,'outputDurationSeconds':2,'retimingFactor':1.55,'keptSourceSegments':[[14,73],[189,222]],'blend':{'firstSourceFrames':[70,73],'lastSourceFrames':[185,188],'weight':'smoothstep','durationSeconds':3/46.5},'excludedSourcePropNames':[f'bullet{i}' for i in range(1,7)],'nativeSpeedloaderNotImplemented':True,'limitations':['One remaining single-cartridge insertion gesture is a plausible starting point, NOT a recorded speedloader action.','Original individual bullets are excluded from rendering; do not use their discontinuous tracks.','Native speedloader requires separate grip offset, cylinder alignment, release and withdrawal contact targets.','Native speedloader contact could require additional authored wrist/hand corrections; not approved for installation.','Uniform1.55x retiming has not been accepted in-game.','Only the seam is smooth-blended; source authored keys elsewhere retain their original interpolation.'],'validation':{'matchedArmSeamDistanceMeters':seam.tolist(),'mechanismSeam':props,'maxPerFrameWristOrElbowStepMeters':float(steps.max()),'maxBlendRegionStepMeters':float(steps[max(0,min(blend_indices)-1):max(blend_indices)+1].max()),'sourceFKReconstructionMaxErrorUnits':fk_error,'exactContinuousPositionAndRotationAtBlendEndpoints':True}}
result={k:copy.deepcopy(source[k]) for k in ['uid','source','sourceSha256','creator','license','licenseUrl','coordinateSystem','skeleton']}
metadata['actionMilestonesSeconds']={'openingReleaseBegins':(26-14)/46.5,'ejectorActive':[(31-14)/46.5,(44-14)/46.5],'oneRetainedInsertionGesture':[(51-14)/46.5,(63-14)/46.5],'matchedPoseBlend':[(70-14)/46.5,(73-14)/46.5],'closingReleaseLastNonNeutral':(204-115-14)/46.5,'releaseClosed':(205-115-14)/46.5,'neutral':2}
metadata['nativeContactProposal']='Attach native SpeedLoader to calibrated left-hand socket during approach. Align loader axis to opened native cylinder during retained insertion gesture; release loaded rounds once seated. Withdraw/discard loader with the remaining outward hand motion, then close cylinder. This is authored contact choreography still to implement, not inferred original prop semantics.'
result.update(adaptation=metadata,animations=[{'name':'AuthoredSpeedloaderProposal','duration':2,'sampleRate':60,'frames':frames}],clips=[],excludedPropNames=metadata['excludedSourcePropNames'])
(out/'revolver-speedloader-adaptation.json').write_text(json.dumps(result))
(out/'revolver-speedloader-adaptation-review.json').write_text(json.dumps(metadata,indent=2))
print(json.dumps(metadata['validation'],indent=2))
