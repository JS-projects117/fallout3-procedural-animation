import fs from 'node:fs';
import * as T from 'three';
import {FalloutRig} from './fallout-rig.js';
const base='out/reference-comparison';
const clips=JSON.parse(fs.readFileSync(base+'/comparison-clips.json','utf8')).filter(c=>!c.id.startsWith('fallout-lafan-'));
const calibration=JSON.parse(fs.readFileSync('tools/gait-lab/public/latest-skeleton-capture.json','utf8'))[0];
const mapping={hips:'Hips',spine:'Spine',spine1:'Spine1',chest:'Spine2',neck:'Neck',head:'Head'};
for(const side of ['left','right'])for(const [key,suffix] of Object.entries({Thigh:'UpLeg',Shin:'Leg',Foot:'Foot',Toe:'Toe',Shoulder:'Shoulder',Arm:'Arm',Forearm:'ForeArm',Hand:'Hand'}))mapping[side+key]=side[0].toUpperCase()+side.slice(1)+suffix;
const V=a=>new T.Vector3().fromArray(a),report=[];
for(const clip of clips.filter(c=>c.id.startsWith('mm-'))){
 const rig=new FalloutRig(calibration),names=rig.all.map(b=>b.name),parents=rig.all.map(b=>rig.all.indexOf(b.parent));
 const lengths=rig.all.map(b=>b.position.length()),index=Object.fromEntries(Object.entries(mapping).map(([k,n])=>[k,clip.names.indexOf(n)]));
 const first=clip.frames[0].p,sourceLeg=V(first[index.leftThigh]).distanceTo(V(first[index.leftShin]))+V(first[index.leftShin]).distanceTo(V(first[index.leftFoot]));
 const targetLeg=rig.position('leftThigh').distanceTo(rig.position('leftShin'))+rig.position('leftShin').distanceTo(rig.position('leftFoot')),scale=targetLeg/sourceLeg;
 const frames=[];let maxLengthError=0;
 for(const f of clip.frames){
  rig.all.forEach((b,i)=>{b.position.copy(rig.rest[i].p);b.quaternion.copy(rig.rest[i].q);b.scale.copy(rig.rest[i].s)});rig.root.updateMatrixWorld(true);
  // Only the common root is translated. Every anatomical offset stays captured.
  const p=Object.fromEntries(Object.entries(index).map(([k,i])=>[k,V(f.p[i])]));
  const hipTarget=p.hips.clone().multiplyScalar(scale),common=rig.bones.nonAccum;
  const translation=hipTarget.sub(rig.position('hips'));
  common.position.add(common.parent.worldToLocal(common.getWorldPosition(new T.Vector3()).add(translation)).sub(common.position));common.updateMatrixWorld(true);
  const basis=(right,up)=>{right.normalize();const forward=right.clone().cross(up).normalize();up=forward.clone().cross(right).normalize();return new T.Quaternion().setFromRotationMatrix(new T.Matrix4().makeBasis(right,up,forward));};
  const from=basis(rig.position('rightThigh').sub(rig.position('leftThigh')),rig.position('chest').sub(rig.position('hips')));
  const to=basis(p.rightThigh.clone().sub(p.leftThigh),p.chest.clone().sub(p.hips));
  rig.rotate('nonAccum',to.multiply(from.invert()));
  // Rotating the shared pelvis/spine ancestor must pivot at the pelvis, not its origin.
  const correction=p.hips.clone().multiplyScalar(scale).sub(rig.position('hips'));
  common.position.copy(common.parent.worldToLocal(common.getWorldPosition(new T.Vector3()).add(correction)));common.updateMatrixWorld(true);
  for(const [a,b] of [['spine','spine1'],['spine1','chest'],['chest','neck'],['neck','head']])rig.aim(a,b,p[b].clone().sub(p[a]));
  for(const side of ['left','right']){
   for(const [a,b] of [['Thigh','Shin'],['Shin','Foot'],['Foot','Toe'],['Shoulder','Arm']])rig.aim(side+a,side+b,p[side+b].clone().sub(p[side+a]));
   rig.arm(side+'Arm',side+'Forearm',side+'Hand',p[side+'Forearm'].clone().sub(p[side+'Arm']),p[side+'Hand'].clone().sub(p[side+'Forearm']));
  }
  rig.all.forEach((b,i)=>{if(b!==common)maxLengthError=Math.max(maxLengthError,Math.abs(b.position.length()-lengths[i]))});
  frames.push({t:f.t,p:rig.all.map(b=>b.getWorldPosition(new T.Vector3()).toArray())});
 }
 // One floor alignment for the entire clip; no frame-by-frame vertical snapping.
 const feet=['leftFoot','rightFoot','leftToe','rightToe'].map(k=>rig.all.indexOf(rig.bones[k]));
 let low=Infinity;for(const f of frames)for(const i of feet)low=Math.min(low,f.p[i][1]);
 for(const f of frames)for(const p of f.p)p[1]+=.025-low;
 clips.push({id:'fallout-lafan-'+clip.id,label:'Fallout proportions / '+clip.label,source:'LAFAN direction retarget onto captured Fallout bones; fixed bone lengths; original timing; no terrain IK or live controller yet',names,parents,rootIndex:rig.all.indexOf(rig.bones.nonAccum),frames});
 report.push({clip:clip.id,frames:frames.length,legScale:scale,maxBoneLengthErrorMeters:maxLengthError,floorOffsetMeters:.025-low});
}
fs.writeFileSync(base+'/comparison-clips.json',JSON.stringify(clips));fs.writeFileSync(base+'/lafan-retarget-report.json',JSON.stringify(report,null,2));
console.log(JSON.stringify(report));
