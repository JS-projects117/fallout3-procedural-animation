import fs from 'node:fs';
import path from 'node:path';
import * as T from 'three';
import {BVHLoader} from 'three/addons/loaders/BVHLoader.js';
import {FalloutRig} from './fallout-rig.js';
const directory='out/distributable-trials/recording-candidates',output='out/reference-comparison/candidates';
fs.mkdirSync(output,{recursive:true});
const calibration=JSON.parse(fs.readFileSync('tools/gait-lab/public/latest-skeleton-capture.json'))[0];
const V=a=>new T.Vector3().fromArray(a),metadata=[];
const baseMap={hips:'Hips',spine:'Spine',spine1:'Spine1',chest:'Spine2',neck:'Neck',head:'Head'};
for(const side of ['left','right'])for(const [a,b] of Object.entries({Thigh:'UpLeg',Shin:'Leg',Foot:'Foot',Toe:'ToeBase',Shoulder:'Shoulder',Arm:'Arm',Forearm:'ForeArm',Hand:'Hand'}))baseMap[side+a]=side[0].toUpperCase()+side.slice(1)+b;
function retarget(source,info){
 const rig=new FalloutRig(calibration),names=rig.all.map(b=>b.name),parents=rig.all.map(b=>rig.all.indexOf(b.parent));
 const first=source[0].points;
 const sourceLeg=first.leftThigh.distanceTo(first.leftShin)+first.leftShin.distanceTo(first.leftFoot);
 const scale=(rig.position('leftThigh').distanceTo(rig.position('leftShin'))+rig.position('leftShin').distanceTo(rig.position('leftFoot')))/sourceLeg;
 const origin=first.hips.clone();origin.y=0;
 // Canonicalize initial facing once; preserve subsequent turns and root motion.
 const across=first.rightThigh.clone().sub(first.leftThigh);across.y=0;
 const alignment=new T.Quaternion().setFromUnitVectors(across.normalize(),new T.Vector3(1,0,0));
 const basis=(right,up)=>{right.normalize();const forward=right.clone().cross(up).normalize();return new T.Quaternion().setFromRotationMatrix(new T.Matrix4().makeBasis(right,forward.clone().cross(right).normalize(),forward));};
 const frames=[];let maxError=0;
 for(const f of source){
  rig.all.forEach((b,i)=>{b.position.copy(rig.rest[i].p);b.quaternion.copy(rig.rest[i].q);b.scale.copy(rig.rest[i].s)});rig.root.updateMatrixWorld(true);
  const p=Object.fromEntries(Object.entries(f.points).map(([k,p])=>[k,p.clone().sub(origin).applyQuaternion(alignment).multiplyScalar(scale)]));
  const common=rig.bones.nonAccum;
  const from=basis(rig.position('rightThigh').sub(rig.position('leftThigh')),rig.position('chest').sub(rig.position('hips')));
  const to=basis(p.rightThigh.clone().sub(p.leftThigh),p.chest.clone().sub(p.hips));rig.rotate('nonAccum',to.multiply(from.invert()));
  common.position.copy(common.parent.worldToLocal(common.getWorldPosition(new T.Vector3()).add(p.hips.clone().sub(rig.position('hips')))));common.updateMatrixWorld(true);
  for(const [a,b] of [['spine','spine1'],['spine1','chest'],['chest','neck'],['neck','head']])rig.aim(a,b,p[b].clone().sub(p[a]));
  for(const side of ['left','right']){
   for(const [a,b] of [['Thigh','Shin'],['Shin','Foot'],['Foot','Toe'],['Shoulder','Arm']])rig.aim(side+a,side+b,p[side+b].clone().sub(p[side+a]));
   rig.arm(side+'Arm',side+'Forearm',side+'Hand',p[side+'Forearm'].clone().sub(p[side+'Arm']),p[side+'Hand'].clone().sub(p[side+'Forearm']));
  }
  rig.all.forEach((b,i)=>{if(b!==common)maxError=Math.max(maxError,b.position.distanceTo(rig.rest[i].p))});
  frames.push({t:f.t,p:rig.all.map(b=>b.getWorldPosition(new T.Vector3()).toArray()),q:rig.all.map(b=>b.getWorldQuaternion(new T.Quaternion()).toArray())});
 }
 const feet=['leftFoot','rightFoot','leftToe','rightToe'].map(k=>rig.all.indexOf(rig.bones[k]));
 let low=Infinity;for(const f of frames)for(const j of feet)low=Math.min(low,f.p[j][1]);
 for(const f of frames)for(const p of f.p)p[1]+=.025-low;
 if(!frames.every(f=>f.p.flat().every(Number.isFinite)))throw Error('Invalid retarget '+info.id);
 const result={...info,names,parents,rootIndex:rig.all.indexOf(rig.bones.hips),frames,scale,maxBoneOffsetError:maxError};
 fs.writeFileSync(`${output}/${info.id}.json`,JSON.stringify(result));
 metadata.push({...info,frames:frames.length,duration:frames.at(-1).t,maxBoneOffsetError:maxError,file:`candidates/${info.id}.json`});
 console.log(info.id,frames.length,'fixed-bone error',maxError);
}
function bvh(file,info,custom={}){
 let raw=fs.readFileSync(file,'utf8');
 if(info.absoluteTranslation)raw=raw.replace(/OFFSET\s+[-+\d.eE]+\s+[-+\d.eE]+\s+[-+\d.eE]+(\s+CHANNELS 6\s)/g,'OFFSET 0 0 0$1');
 const parsed=new BVHLoader().parse(raw),root=parsed.skeleton.bones[0],bones=Object.fromEntries(parsed.skeleton.bones.map(b=>[b.name,b]));
 const mapping={...baseMap,...custom},mixer=new T.AnimationMixer(root);mixer.clipAction(parsed.clip).play();
 for(const [key,name] of Object.entries(mapping))if(!bones[name])throw Error(`${file}: missing ${key}=${name}; available ${Object.keys(bones)}`);
 let start=info.start??0;
 if(info.start===undefined&&parsed.clip.duration>15){
  // Long HOLD takes include stationary setup. Locate an active 12-second
  // excerpt from actual hip/foot motion instead of previewing that setup.
  const energy=[];let last;
  for(let t=0;t<parsed.clip.duration-.25;t+=.25){mixer.setTime(t);root.updateMatrixWorld(true);const pts=['hips','leftFoot','rightFoot'].map(k=>bones[mapping[k]].getWorldPosition(new T.Vector3()));energy.push(last?Math.min(3,Math.max(...pts.map((p,i)=>p.distanceTo(last[i])*4))):0);last=pts;}
  let best=-1;for(let i=0;i+48<energy.length;i++){const score=energy.slice(i,i+48).reduce((a,b)=>a+b,0);if(score>best){best=score;start=i*.25;}}
 }
 const duration=Math.min(info.duration??12,parsed.clip.duration-start-1/60),source=[];
 const axis=info.zUp?new T.Quaternion().setFromAxisAngle(new T.Vector3(1,0,0),-Math.PI/2):new T.Quaternion();
 for(let i=0;i<=Math.floor(duration*60);i++){mixer.setTime(start+i/60);root.updateMatrixWorld(true);const points=Object.fromEntries(Object.entries(mapping).map(([k,n])=>[k,bones[n].getWorldPosition(new T.Vector3()).applyQuaternion(axis)]));if(info.interpolateSpine)points.spine1.copy(points.spine).lerp(points.chest,.5);source.push({t:i/60,points});}
 retarget(source,{...info,sourceFile:file,sourceStart:start,sourceDuration:parsed.clip.duration});
}
const holdLabels={'u4_normal_walk':'Normal walking','u4_fast_walk':'Fast walking','slow_sidestep':'Slow sidestep','Backward_Walk_Align_Take_001':'Backward walk / align','Backward_Walk_Strafe_Take_001':'Backward walk / strafe','shuffle_turn_in_place':'Turn in place','u4_mixed_smooth_000':'Mixed locomotion'};
for(const [name,label] of Object.entries(holdLabels))bvh(`${directory}/hold/${name}.bvh`,{id:'hold-'+name,label:'HOLD — '+label,group:'HOLD',license:'CC BY 4.0',url:'https://github.com/rai-opensource/hold',zUp:true},{chest:'Spine3'});
bvh('tools/gait-lab/reference/cmu-07-01.bvh',{id:'cmu-07-01',label:'CMU — natural walk 07/01',group:'CMU',license:'CMU: product use allowed; no resale of motion data',url:'https://mocap.cs.cmu.edu/',start:1/120},{spine:'LowerBack',spine1:'Spine',chest:'Spine1',neck:'Neck1'});
// Other downloaded sources are described explicitly; no guessed skeleton names.
const manifest=`${directory}/bvh-manifest.json`;
if(fs.existsSync(manifest))for(const entry of JSON.parse(fs.readFileSync(manifest)))bvh(entry.file,entry.info,entry.mapping||{});
// Match current alternatives on exactly the same captured Fallout hierarchy.
const existing=JSON.parse(fs.readFileSync('out/reference-comparison/comparison-clips.json'));
for(const id of ['100style-matching','full-learned']){
 const c=existing.find(c=>c.id===id);if(!c)continue;
 const map={...baseMap,leftToe:'LeftToe',rightToe:'RightToe'};
 const index=Object.fromEntries(Object.entries(map).map(([k,n])=>[k,c.names.indexOf(n)]));if(Object.values(index).some(i=>i<0))throw Error('Missing baseline bone');
 retarget(c.frames.map(f=>({t:f.t,points:Object.fromEntries(Object.entries(index).map(([k,i])=>[k,V(f.p[i])]))})),{id:'reference-'+id,label:id==='full-learned'?'Private reference — pretrained LAFAN controller':'100STYLE — continuous motion matching',group:'References',license:id==='full-learned'?'PRIVATE REFERENCE ONLY — redistribution not cleared':'CC BY 4.0',url:id==='full-learned'?'https://github.com/orangeduck/Motion-Matching':'https://www.ianxmason.com/100style/'});
}
// Controller replays are separate from source recordings: they include runtime
// selection, blending and contact IK under commanded movement trajectories.
const holdNames=JSON.parse(fs.readFileSync('out/distributable-trials/hold/resources/provenance.json')).bones;
const holdMap={...baseMap,leftToe:'LeftToe',rightToe:'RightToe'};
const holdIndex=Object.fromEntries(Object.entries(holdMap).map(([k,n])=>[k,holdNames.indexOf(n)]));
for(const mode of ['recorded','learned'])for(const scenario of ['walk','run','stopstart','spin','mixed','turn','diagonal','zigzag','pace']){
 const file=`out/distributable-trials/hold/review-${mode}-${scenario}.json`;
 if(!fs.existsSync(file))continue;
 const frames=JSON.parse(fs.readFileSync(file,'utf8').replace(/^\uFEFF/,''));
 if(Object.values(holdIndex).some(i=>i<0))throw Error('Missing HOLD controller bone');
 retarget(frames.map(f=>({t:f.t,points:Object.fromEntries(Object.entries(holdIndex).map(([k,i])=>[k,V(f.p[i])]))})),
 {id:`hold-controller-${mode}-${scenario}`,label:`HOLD ${mode==='learned'?'trained ML':'motion matching'} — ${scenario}`,group:'HOLD controllers',license:'CC BY 4.0 motion; MIT controller',url:'https://github.com/rai-opensource/hold'});
}
fs.writeFileSync(`${output}/index.json`,JSON.stringify(metadata,null,2));
