"""Compile licensed DJMaesen FPS arms into version3 native weapon banks.

No Fallout animation curves, geometry, or HOLD data are read by this compiler.
"""
import hashlib,json,math,struct
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation as R

root=Path(__file__).resolve().parents[2]
out=root/'out/weapon-research'
keys=['hips','spine','chest','neck','head','leftClavicle','leftUpperArm','leftForearm','leftHand','rightClavicle','rightUpperArm','rightForearm','rightHand']
keys+=['weapon','magazine','bolt','aux']
roles={'pistol':['BPpistol','clip','slide',None],'rifle':['rifle','clip','bolt',None],'heavy':['MINIGUN','mag',None,'lid'],'sniper':['sniper','mag','bolt',None],'revolver':['revolver','cylinder',None,'ejector'],'shotgun':['shotgun',None,'pump','lid'],'launcher':['Glauncher','casing',None,'front']}
review=json.loads((out/'family-action-segmentation-reviewed.json').read_text())
reviewed={f['family']:f for f in review['families']}
palm_audit_path=out/'source-palm-basis-audit.json'
palm_audit=json.loads(palm_audit_path.read_text())
palms={s['family']:s['hands'] for s in palm_audit['sources']}
native_arm_span=.5070325  # measured target shoulder-elbow-wrist lengths in meters
jobs=[('pistol','a8cdd6c2e936484aaf67e1786c8320d9','Wield'),('rifle','55e18a2851ba4a23a207015decdbe260','Ready'),('heavy','e5dbbb2d2e594ebfac33d82d65a97380','Ready'),('sniper','eae1ba5b43ae4bc89b0647fb5d8a2d27','Ready')]
jobs += [(kind,f['uid'],'Ready') for kind,f in reviewed.items()]
jobs.append(('revolver-speedloader','a34b6d0ddc774744bc3567d6afc0878f','Ready'))
for kind,uid,equip in jobs:
 output_kind=kind
 is_remix=kind=='revolver-speedloader'
 if is_remix:kind='revolver'
 source=out/f'djmaesen-{uid}-clips.json';data=json.loads(source.read_text());mapping=data['skeleton']['canonicalMapping'];neutral=data['animations'][0]['frames'][0]
 source_span=np.mean([sum(data['coordinateSystem']['limbLengthsInSourceSceneUnits'][side]) for side in ['left','right']]);scale=native_arm_span/source_span
 anchor=np.array(neutral['worldPositions'][mapping['rightUpperArm']['index']])
 clips={c['name']:c for c in data['clips']}
 if kind in reviewed:
  assert reviewed[kind]['sourceGlbSha256']==data['sourceSha256']
  for c in reviewed[kind]['clips']:
   clips[c['name']]={**c,'frames':data['animations'][0]['frames'][c['startSample']:c['endSample']+1]}
 prop_mapping={}
 for role,name in zip(keys[13:],roles[kind]):
  if name is not None:
   assert name in data['skeleton']['props'],(kind,name)
   prop_mapping[role]=data['skeleton']['props'][name]
 mapping={**mapping,**prop_mapping}
 prop_mask=sum(1<<i for i,role in enumerate(keys[13:]) if role in prop_mapping)
 def constant(name,angle=0):return {'name':name,'duration':1/60,'frames':[neutral,neutral],'aimAngle':angle,'source':'first Fire pose'}
 selected=[constant('AimDown',-math.pi/3),constant('AimNeutral'),constant('AimUp',math.pi/3),constant('Idle')]
 for target,original in [('Reload','Reload'),('Shoot','FireB' if kind=='pistol' else 'Fire'),('Equip',equip),('Holster','Hide')]:selected.append({**clips[original],'name':target,'source':original,'aimAngle':0})
 if kind=='pistol':
  selected += [{**clips['Fire'],'name':'ShootLast','source':'FireA last-shot slide-lock','aimAngle':0},{**clips['ReloadB'],'name':'ReloadClosed','source':'ReloadB closed-start manual rack','aimAngle':0}]
 if is_remix:
  remix_path=out/'revolver-speedloader-adaptation.json';remix=json.loads(remix_path.read_text());adapted=remix['animations'][0]
  selected[4]={**adapted,'name':'Reload','source':'Authored speedloader proposal remix (not captured speedloader)','aimAngle':0}
 output=out/f'{output_kind}-motion.bin';summaries=[]
 with output.open('wb') as f:
  f.write(struct.pack('<5I',0x314D5746,3,17,len(selected),prop_mask))
  for clip in selected:
   f.write(struct.pack('<If',len(clip['frames']),clip['duration']));tilt=R.from_rotvec([clip['aimAngle'],0,0]);maxmag=0
   for frame in clip['frames']:
    for key in keys:
     sourcekey={'leftClavicle':'leftUpperArm','rightClavicle':'rightUpperArm'}.get(key,key)
     if sourcekey not in mapping:p=np.zeros(3);q=np.array([0.,0.,0.,1.])
     else:
      i=mapping[sourcekey]['index'];p=(np.array(frame['worldPositions'][i])-anchor)*scale*np.array([-1,1,-1]);source_q=np.array(frame['worldRotations'][i])
      if key in ['leftHand','rightHand']:
       side='left' if key=='leftHand' else 'right'
       offset=palms[kind][side]['restLocalPalmQuat']
       source_q=(R.from_quat(source_q)*R.from_quat(offset)).as_quat()
      qx,qy,qz,qw=source_q;q=np.array([qz,qw,-qx,-qy]);p=tilt.apply(p);q=(tilt*R.from_quat(q)).as_quat()
     assert np.isfinite(p).all() and np.isfinite(q).all();maxmag=max(maxmag,float(np.linalg.norm(p)));f.write(struct.pack('<7f',*p,*q))
   summaries.append({'index':len(summaries),'name':clip['name'],'sourceAction':clip['source'],'duration':clip['duration'],'frames':len(clip['frames']),'syntheticAimRadians':clip['aimAngle'],'maxPositionMeters':maxmag})
 manifest={'creator':'DJMaesen','sourceUrl':f'https://sketchfab.com/3d-models/{uid}','license':'CC BY 4.0','licenseUrl':'https://creativecommons.org/licenses/by/4.0/','attribution':'Animations by DJMaesen, CC BY 4.0. Resampled, segmented, scaled and retargeted; aim offsets synthesized.','sourceJson':str(source.relative_to(root)),'sourceJsonSha256':hashlib.sha256(source.read_bytes()).hexdigest(),'sourceGlbSha256':data['sourceSha256'],'bankSha256':hashlib.sha256(output.read_bytes()).hexdigest(),'magic':'0x314D5746','version':3,'jointCount':17,'propMask':prop_mask,'propRoleMappings':prop_mapping,'clipCount':len(selected),'jointNames':keys,'clips':summaries,'sourceArmSpanUnits':source_span,'targetArmSpanMeters':native_arm_span,'positionScaleMetersPerSourceWorldUnit':scale,'neutralRightShoulderAnchorSourceWorld':anchor.tolist(),'coordinateConversion':'Positions (-x,y,-z)*scale after subtracting fixed neutral right shoulder. XYZW quaternion left multiplied by Y180 => (qz,qw,-qx,-qy). Synthesized aim rotates resulting arm pose about anchored origin by X -/+pi/3.','missingJoints':'hips/spine/chest/neck/head are zero position, identity quaternion placeholders; clavicle slots duplicate corresponding upperarm source root.','changes':['60Hz source poses preserved','Action cuts from creator; rifle Ready111 typo corrected against actual lower/raise trajectory','First reload variant selected','Idle/AimNeutral use first Fire frame','AimDown/AimUp are synthetic rigid arm offsets, not source recorded aimed clips'],'limitations':['17-joint bank includes four prop-role slots; fingers and additional props remain in full JSON.','Neutral source hand offsets need target grip calibration; scalar normalization does not ensure matching weapon sockets.','No Bethesda curves, geometry, or HOLD walking included.']}
 manifest['weaponProfile']={'pistol':'Semiautomatic pistol, detachable magazine','rifle':'Fictional automatic rifle, detachable magazine','heavy':'Minigun, side magazine and top cover; not a universal heavy-weapon reload','sniper':'Bolt-action sniper with detachable magazine; not internal-magazine Hunting Rifle reload','revolver':'Six individually inserted cartridges into swing-out cylinder; not speedloader','shotgun':'Pump shotgun with shell insertion; Shoot includes recoil plus pump','launcher':'Six-shot revolving grenade launcher; not rocket/Fat Man'}[kind]
 manifest['profileValidity']={'actionsCreatorAnnotated':kind not in reviewed,'actionSegmentation':'analyst-reviewed geometry and mechanical tracks' if kind in reviewed else 'creator annotated','familyGeneralizationValidated':False,'aimIsSynthesized':True,'idleIsStaticNeutral':True,'weaponBasisGeometryAudit':'out/weapon-research/family-geometry-basis-audit.json' if kind in ['heavy','sniper'] else 'source JSON coordinateSystem'}
 manifest['handQuaternionSemantics']={'indices':[8,12],'frame':'anatomical palm','definition':palm_audit['definition'],'composition':'worldPalm = worldWrist * frozen REST wrist-local palm offset; then existing Y180 basis conversion and synthesized aim tilt','restOffsets':{side:palms[kind][side]['restLocalPalmQuat'] for side in ['left','right']},'auditPath':str(palm_audit_path.relative_to(root)),'auditSha256':hashlib.sha256(palm_audit_path.read_bytes()).hexdigest(),'headerContract':'Version3 unchanged. Nonzero propMask denotes these DJMaesen palm-frame banks; CC0 fallback propMask0 retains its raw hand-frame convention. No additional flag bit.'}
 manifest['nativePartCompatibility']={'pistol':{'weapon':'Weapon','magazine':'##Clip','bolt':'##Slide'},'rifle':{'weapon':'Weapon','magazine':'##G3Clip','bolt':'##G3Lever'}}.get(kind,{'weapon':'Weapon','otherRoles':'source-specific only; require verified native part mapping'})
 if kind in reviewed:
  manifest['segmentationReview']='out/weapon-research/family-action-segmentation-reviewed.json'
  manifest['changes'][1]='Analyst-reviewed source geometry/prop-track action cuts, not creator labels'
 manifest['missingJoints']+=' Missing prop slots are zero position/identity quaternion and absent from propMask.'
 if kind=='pistol':manifest['pistolVariants']={'5':'FireB normal closed-cycle shot','8':'FireA last-shot locks slide open','4':'ReloadA empty/open-slide start','9':'ReloadB closed-start with manual rack; not labeled traditional tactical reload'}
 if is_remix:
  manifest['authoredAdaptation']=remix['adaptation'];manifest['adaptationSourceJson']=str(remix_path.relative_to(root));manifest['adaptationSourceSha256']=hashlib.sha256(remix_path.read_bytes()).hexdigest();manifest['nativeSpeedloaderContactValidated']=False;manifest['weaponProfile']='Authored revolver speedloader proposal, retains one insertion gesture; native loader contact NOT validated';manifest['attribution']=remix['adaptation']['attribution'];manifest['profileValidity']['actionSegmentation']='Authored splice/retime of licensed source; not original speedloader capture'
 (out/f'{output_kind}-motion-provenance.json').write_text(json.dumps(manifest,indent=2));(out/f'{output_kind}-motion-ATTRIBUTION.txt').write_text(manifest['attribution']+'\n'+manifest['sourceUrl']+'\n'+manifest['licenseUrl']+'\n')
 print(json.dumps({'output':str(output),'bytes':output.stat().st_size,'scale':scale,'clips':summaries}))
