import fs from 'node:fs';
import {spawnSync} from 'node:child_process';
import {solveKnee} from './rig.js';
import * as T from 'three';
import {FalloutRig} from './fallout-rig.js';
const base='out/reference-comparison',trial='out/distributable-trials/100style';
for(const scenario of ['forward','turn','diagonal']){const run=spawnSync('build/Release/style-review.exe',['--review',scenario],{cwd:trial,encoding:'utf8',maxBuffer:20e6});if(run.status!==0)throw Error(run.stderr);fs.writeFileSync(`${trial}/${scenario}.json`,run.stdout);}
const styleNames=['Entity','Hips','LeftHip','LeftKnee','LeftAnkle','LeftToe','RightHip','RightKnee','RightAnkle','RightToe','Chest','Chest2','Chest4','Neck','Head','LeftCollar','LeftShoulder','LeftElbow','LeftWrist','RightCollar','RightShoulder','RightElbow','RightWrist'];
const sources=['forward','turn','diagonal','stairs-up','stairs-down'].map(id=>({id,names:styleNames,frames:JSON.parse(fs.readFileSync(`${trial}/${id.startsWith('stairs')?'forward':id}.json`)).slice(0,id.startsWith('stairs')?600:1800)}));
const boneKeys=['hips','spine','chest','neck','head',...['left','right'].flatMap(s=>['Thigh','Shin','Foot','Toe','Shoulder','Arm','Forearm','Hand'].map(n=>s+n))];

const clips=JSON.parse(fs.readFileSync(base+'/comparison-clips.json','utf8')).filter(c=>!c.id.startsWith('fallout-100style-'));
const calibration=JSON.parse(fs.readFileSync('tools/gait-lab/public/latest-skeleton-capture.json','utf8'))[0];
const mapping={hips:'Hips',spine:'Chest',spine1:'Chest2',chest:'Chest4',neck:'Neck',head:'Head'};
for(const side of ['left','right'])for(const [key,suffix] of Object.entries({Thigh:'Hip',Shin:'Knee',Foot:'Ankle',Toe:'Toe',Shoulder:'Collar',Arm:'Shoulder',Forearm:'Elbow',Hand:'Wrist'}))mapping[side+key]=side[0].toUpperCase()+side.slice(1)+suffix;
const V=a=>new T.Vector3().fromArray(a),report=[];
for(const clip of sources){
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
  frames.push({t:f.t,p:rig.all.map(b=>b.getWorldPosition(new T.Vector3()).toArray()),contacts:f.contacts,bones:rig.all.map(b=>({name:b.name,world:{p:b.getWorldPosition(new T.Vector3()).toArray(),q:b.getWorldQuaternion(new T.Quaternion()).toArray(),s:b.getWorldScale(new T.Vector3()).x}}))});
 }
 // One floor alignment for the entire clip; no frame-by-frame vertical snapping.
 const feet=['leftFoot','rightFoot','leftToe','rightToe'].map(k=>rig.all.indexOf(rig.bones[k]));
 let low=Infinity;for(const f of frames)for(const i of feet)low=Math.min(low,f.p[i][1]);
 for(const f of frames){for(const p of f.p)p[1]+=.025-low;for(const b of f.bones)b.world.p[1]+=.025-low;}
 let maxAnkleError=0;
 const ground=z=>clip.id.startsWith('stairs')?Math.max(0,Math.min(16,Math.floor((z-2)/.32)))*(clip.id==='stairs-up'?.16:-.16):0;
 if(clip.id.startsWith('stairs')){
  const lines=frames.map((f,i)=>{
   const root=clip.frames[i].p[0].map(x=>x*scale);root[1]=ground(root[2]);
   for(const p of f.p)p[1]+=root[1];for(const b of f.bones)b.world.p[1]+=root[1];
   const pts=boneKeys.map(k=>f.p[rig.all.indexOf(rig.bones[k])]);
   const h=['left','right'].map(side=>Math.max(ground(pts[boneKeys.indexOf(side+'Foot')][2]),ground(pts[boneKeys.indexOf(side+'Toe')][2])));
   f.groundRoot=root;
   return [1/60,...root,...f.contacts,...h,targetLeg,targetLeg,.08,.08,...pts.flat()].join(' ');
  });
  fs.writeFileSync(`${trial}/terrain-input.txt`,lines.join('\n'));
  const run=spawnSync('build/win32/Release/fpa_terrain_replay.exe',[`${trial}/terrain-input.txt`,`${trial}/terrain-output.txt`],{encoding:'utf8'});if(run.status!==0)throw Error(run.stderr);
  const outputs=fs.readFileSync(`${trial}/terrain-output.txt`,'utf8').trim().split('\n').map(l=>l.split(' ').map(Number));
  for(let i=0;i<frames.length;i++){
   const f=frames[i],o=outputs[i];
   // Restore the already retargeted pose using exact captured local offsets.
   for(let j=0;j<rig.all.length;j++){
    const b=rig.all[j],w=f.bones[j].world;
    const world=new T.Matrix4().compose(V(w.p),new T.Quaternion().fromArray(w.q),new T.Vector3(w.s,w.s,w.s));
    b.parent.updateMatrixWorld(true);b.parent.matrixWorld.clone().invert().multiply(world).decompose(b.position,b.quaternion,b.scale);b.updateMatrixWorld(true);
   }
   const targetHip=V(o.slice(3,6)),shift=targetHip.sub(rig.position('hips')),common=rig.bones.nonAccum;
   common.position.copy(common.parent.worldToLocal(common.getWorldPosition(new T.Vector3()).add(shift)));common.updateMatrixWorld(true);
   for(const side of ['left','right']){
    const h=rig.position(side+'Thigh'),k=rig.position(side+'Shin'),a=rig.position(side+'Foot'),toeDir=rig.position(side+'Toe').sub(a),n=boneKeys.indexOf(side+'Foot');
    const ankle=V(o.slice(3+n*3,6+n*3)),knee=solveKnee(h,ankle,k,h.distanceTo(k),k.distanceTo(a));
    rig.aim(side+'Thigh',side+'Shin',knee.sub(h));rig.aim(side+'Shin',side+'Foot',ankle.clone().sub(rig.position(side+'Shin')));rig.aim(side+'Foot',side+'Toe',toeDir);
    maxAnkleError=Math.max(maxAnkleError,ankle.distanceTo(rig.position(side+'Foot')));
   }
   f.p=rig.all.map(b=>b.getWorldPosition(new T.Vector3()).toArray());f.bones=rig.all.map(b=>({name:b.name,world:{p:b.getWorldPosition(new T.Vector3()).toArray(),q:b.getWorldQuaternion(new T.Quaternion()).toArray(),s:b.getWorldScale(new T.Vector3()).x}}));
   f.treads=Array.from({length:22},(_,j)=>({z:(j-2+.5)*.32+2,y:Math.max(0,Math.min(16,j-2))*(clip.id==='stairs-up'?.16:-.16),depth:.32}));
  }
 }
 // Recheck actual world segment lengths after terrain correction.
 let maxWorldLengthError=0,maxHipStep=0;
 for(let i=0;i<frames.length;i++)for(let j=0;j<parents.length;j++)if(parents[j]>=0){const len=V(frames[i].p[j]).distanceTo(V(frames[i].p[parents[j]]));const ref=V(frames[0].p[j]).distanceTo(V(frames[0].p[parents[j]]));if(rig.all[j]!==rig.bones.nonAccum)maxWorldLengthError=Math.max(maxWorldLengthError,Math.abs(len-ref));}
 for(let i=1;i<frames.length;i++)maxHipStep=Math.max(maxHipStep,Math.abs(frames[i].p[names.indexOf('Bip01 Pelvis')][1]-frames[i-1].p[names.indexOf('Bip01 Pelvis')][1]));
 fs.writeFileSync(`${trial}/${clip.id}-fallout.json`,JSON.stringify(frames));

 clips.push({id:'fallout-100style-'+clip.id,label:'Fallout 100STYLE / '+clip.id,source:'100STYLE continuous motion matching on captured Fallout skeleton; fixed bone lengths; synthetic stairs use the native terrain adapter. Offline trial, not installed.',names,parents,rootIndex:rig.all.indexOf(rig.bones.nonAccum),frames});
 report.push({clip:clip.id,frames:frames.length,legScale:scale,maxBoneLengthErrorMeters:maxLengthError,maxWorldLengthError,maxAnkleError,maxHipStep,floorOffsetMeters:.025-low});
}
fs.writeFileSync(base+'/comparison-clips.json',JSON.stringify(clips));fs.writeFileSync(trial+'/fallout-retarget-report.json',JSON.stringify(report,null,2));
console.log(JSON.stringify(report));
