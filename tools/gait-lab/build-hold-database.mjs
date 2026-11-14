import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import * as T from 'three';
import {BVHLoader} from 'three/addons/loaders/BVHLoader.js';

// HOLD original human-scale data only. No third-party motion/model resources.
const args=process.argv.slice(2);
const option=(name,fallback)=>{const i=args.indexOf(name);return i<0?fallback:args[i+1];};
const base=option('--source','out/distributable-trials/recording-candidates/hold');
const out=option('--output','out/distributable-trials/hold/resources');
const noSeed=args.includes('--no-seed'),noMirror=args.includes('--no-mirror');
const canonicalDatabase=option('--canonical-database',null);
fs.mkdirSync(out,{recursive:true});
const names=['Simulation','Hips','LeftUpLeg','LeftLeg','LeftFoot','LeftToe','RightUpLeg','RightLeg','RightFoot','RightToe','Spine','Spine1','Spine2','Neck','Head','LeftShoulder','LeftArm','LeftForeArm','LeftHand','RightShoulder','RightArm','RightForeArm','RightHand'];
const sourceNames=[null,'Hips','LeftUpLeg','LeftLeg','LeftFoot','LeftToeBase','RightUpLeg','RightLeg','RightFoot','RightToeBase','Spine','Spine1','Spine3','Neck','Head','LeftShoulder','LeftArm','LeftForeArm','LeftHand','RightShoulder','RightArm','RightForeArm','RightHand'];
const parents=[-1,0,1,2,3,4,1,6,7,8,1,10,11,12,13,12,15,16,17,12,19,20,21];
const mirror=[0,1,6,7,8,9,2,3,4,5,10,11,12,13,14,19,20,21,22,15,16,17,18];
const conversion=new T.Quaternion().setFromRotationMatrix(new T.Matrix4().set(-1,0,0,0,0,0,1,0,0,1,0,0,0,0,0,1));
const up=new T.Vector3(0,1,0),forwardAxis=new T.Vector3(0,0,1);
const readV=(a,i)=>new T.Vector3().fromArray(a,i*3);
const readQ=(a,i)=>new T.Quaternion().fromArray(a,i*4);
const putV=(a,i,v)=>v.toArray(a,i*3);
const putQ=(a,i,q)=>q.toArray(a,i*4);
const quantile=(a,q)=>a.sort((a,b)=>a-b)[Math.floor((a.length-1)*q)];
const segments=[],reports=[];let canonicalLengths=null,bestIdle=null;
if(canonicalDatabase){
 const fd=fs.openSync(canonicalDatabase,'r'),bytes=Buffer.alloc(8+23*3*4);fs.readSync(fd,bytes,0,bytes.length,0);fs.closeSync(fd);
 if(bytes.readInt32LE(4)!==23)throw Error('Canonical database must have 23 bones');
 canonicalLengths=names.map((_,j)=>j>1?Math.hypot(...[0,1,2].map(k=>bytes.readFloatLE(8+(j*3+k)*4))):0);
 if(path.resolve(canonicalDatabase)===path.resolve(out,'database.bin'))throw Error('Refusing to overwrite canonical database');
}
let maxBoneLengthError=0,maxQuaternionNormError=0,maxAbsValue=0;

function sample(filename){
 const text=fs.readFileSync(path.join(base,filename),'utf8');
 const parsed=new BVHLoader().parse(text),root=parsed.skeleton.bones[0];
 const lookup=Object.fromEntries(parsed.skeleton.bones.map(b=>[b.name,b]));
 for(const n of sourceNames.filter(Boolean))if(!lookup[n])throw Error(`${filename}: missing ${n}`);
 const soleNames=['LeftSoleHeel_Estimated','LeftSoleToe_Estimated','RightSoleHeel_Estimated','RightSoleToe_Estimated'];
 for(const n of soleNames)if(!lookup[n])throw Error(`${filename}: missing sole ${n}`);
 const mixer=new T.AnimationMixer(root),action=mixer.clipAction(parsed.clip);action.setLoop(T.LoopOnce,1);action.clampWhenFinished=true;action.play();
 // Avoid looping the last sample back to the initial pose. Preserve original speed.
 const count=Math.floor(parsed.clip.duration*60)+1;
 const wp=new Float32Array(count*23*3),wq=new Float32Array(count*23*4),soles=new Float32Array(count*4*3);
 for(let i=0;i<count;i++){
  mixer.setTime(i/60);root.updateMatrixWorld(true);
  for(let j=1;j<23;j++){
   putV(wp,i*23+j,lookup[sourceNames[j]].getWorldPosition(new T.Vector3()).applyQuaternion(conversion));
   putQ(wq,i*23+j,conversion.clone().multiply(lookup[sourceNames[j]].getWorldQuaternion(new T.Quaternion())).normalize());
  }
  for(let j=0;j<4;j++)putV(soles,i*4+j,lookup[soleNames[j]].getWorldPosition(new T.Vector3()).applyQuaternion(conversion));
 }
 // A single per-take floor correction, never framewise vertical snapping.
 const floor=quantile(Array.from({length:count*4},(_,k)=>soles[k*3+1]),.02);
 for(let i=0;i<count;i++){for(let j=1;j<23;j++)wp[(i*23+j)*3+1]-=floor;for(let j=0;j<4;j++)soles[(i*4+j)*3+1]-=floor;}
 if(!canonicalLengths){canonicalLengths=sourceNames.map((_,j)=>j>1?readV(wp,j).distanceTo(readV(wp,parents[j])):0);}
 const roots=[],headings=[];
 for(let i=0;i<count;i++){
  const p=readV(wp,i*23+1);p.y=0;roots.push(p);
  // HOLD hips local +Y is anatomical forward. Never derive facing from velocity:
  // doing so would turn backward walking and strafing into forward movement.
  const f=new T.Vector3(0,1,0).applyQuaternion(readQ(wq,i*23+1));f.y=0;
  if(f.lengthSq()<1e-8)throw Error(`${filename}: invalid hip facing at ${i}`);
  headings.push(f.normalize());
 }
 for(let i=0;i<count;i++){
  const p=new T.Vector3(),d=new T.Vector3();let pn=0;
  for(let k=Math.max(0,i-15);k<=Math.min(count-1,i+15);k++){p.add(roots[k]);pn++;}
  for(let k=Math.max(0,i-30);k<=Math.min(count-1,i+30);k++)d.add(headings[k]);
  if(d.lengthSq()<1e-6)d.copy(headings[i]);
  putV(wp,i*23,p.divideScalar(pn));putQ(wq,i*23,new T.Quaternion().setFromUnitVectors(forwardAxis,d.normalize()));
 }
 const p=new Float32Array(count*23*3),q=new Float32Array(count*23*4),v=new Float32Array(count*23*3),a=new Float32Array(count*23*3),contacts=new Uint8Array(count*2);
 for(let i=0;i<count;i++)for(let j=0;j<23;j++){
  const n=i*23+j,pa=parents[j],pv=readV(wp,n),qv=readQ(wq,n);
  if(pa>=0){const inv=readQ(wq,i*23+pa).invert();pv.sub(readV(wp,i*23+pa)).applyQuaternion(inv);qv.premultiply(inv);}
  if(j>1){if(pv.length()<1e-6)throw Error(`${filename}: collapsed bone ${names[j]}`);pv.normalize().multiplyScalar(canonicalLengths[j]);maxBoneLengthError=Math.max(maxBoneLengthError,Math.abs(pv.length()-canonicalLengths[j]));}
  qv.normalize();if(i>0&&qv.dot(readQ(q,(i-1)*23+j))<0)qv.set(-qv.x,-qv.y,-qv.z,-qv.w);
  putV(p,n,pv);putQ(q,n,qv);
 }
 for(let i=0;i<count;i++){
  const prev=Math.max(0,i-1),next=Math.min(count-1,i+1),rate=60/(next-prev);
  for(let j=0;j<23;j++){
   putV(v,i*23+j,readV(p,next*23+j).sub(readV(p,prev*23+j)).multiplyScalar(rate));
   const delta=readQ(q,next*23+j).multiply(readQ(q,prev*23+j).invert());if(delta.w<0)delta.set(-delta.x,-delta.y,-delta.z,-delta.w);
   const s=Math.hypot(delta.x,delta.y,delta.z),av=new T.Vector3(delta.x,delta.y,delta.z);
   if(s>1e-8)av.multiplyScalar(2*Math.atan2(s,delta.w)*rate/s);else av.set(0,0,0);putV(a,i*23+j,av);
  }
  // Controller's contact bone is the toe. Use the source's calibrated sole-toe
  // for contact timing; require both low world velocity and ground proximity.
  for(let side=0;side<2;side++){
   const j=side*2+1,speed=readV(soles,next*4+j).distanceTo(readV(soles,prev*4+j))*rate;
   contacts[i*2+side]=Number(speed<.2&&soles[(i*4+j)*3+1]<.075);
  }
 }
 const raw=contacts.slice();for(let i=0;i<count;i++)for(let side=0;side<2;side++){let votes=0;for(let k=-2;k<=2;k++)votes+=raw[Math.max(0,Math.min(count-1,i+k))*2+side];contacts[i*2+side]=Number(votes>=3);}
 const duration=(count-1)/60;
 let candidate=null,run=0;
 for(let i=0;i<count;i++){
  const speed=readV(v,i*23).length(),spin=readV(a,i*23).length();
  const low=contacts[i*2]&&contacts[i*2+1]&&speed<.07&&spin<.15;
  run=low?run+1:0;if(run>=90&&(!candidate||run>candidate.frames))candidate={start:i-run+1,frames:run};
 }
 const segment={filename,count,p,q,v,a,contacts,mirrored:false};
 if(candidate&&(!bestIdle||candidate.frames>bestIdle.frames))bestIdle={...candidate,segment};
 const minmax=(array,stride,component)=>{let lo=Infinity,hi=-Infinity;for(let i=component;i<array.length;i+=stride){lo=Math.min(lo,array[i]);hi=Math.max(hi,array[i]);}return [lo,hi];};
 const report={file:filename,sha256:crypto.createHash('sha256').update(text).digest('hex'),sourceFrames:Number(text.match(/Frames:\s*(\d+)/)[1]),sourceFrameTime:Number(text.match(/Frame Time:\s*([\d.]+)/)[1]),frames60Hz:count,durationSeconds:duration,floorOffsetMeters:-floor,contactFractions:[0,1].map(s=>Array.from({length:count},(_,i)=>contacts[i*2+s]).reduce((a,b)=>a+b,0)/count),rootXRange:minmax(wp,69,0),rootZRange:minmax(wp,69,2),idleCandidate:candidate};
 reports.push(report);console.log(JSON.stringify(report));return segment;
}

function mirrored(s){
 const result={filename:s.filename,count:s.count,mirrored:true,p:new Float32Array(s.p.length),q:new Float32Array(s.q.length),v:new Float32Array(s.v.length),a:new Float32Array(s.a.length),contacts:new Uint8Array(s.contacts.length)};
 for(let i=0;i<s.count;i++){
  for(let j=0;j<23;j++){
   const src=i*23+mirror[j],dst=i*23+j;
   for(const field of ['p','v']){const v=readV(s[field],src);v.x=-v.x;putV(result[field],dst,v);}
   const a=readV(s.a,src);a.y=-a.y;a.z=-a.z;putV(result.a,dst,a);
   const q=readQ(s.q,src);q.y=-q.y;q.z=-q.z;putQ(result.q,dst,q);
  }
  result.contacts[i*2]=s.contacts[i*2+1];result.contacts[i*2+1]=s.contacts[i*2];
 }
 return result;
}

// Normal walking provides the common human-scale anatomical lengths.
const files=(option('--files',null)?.split(',')??fs.readdirSync(base).filter(f=>f.endsWith('.bvh')&&!f.includes('mirrored'))).sort((a,b)=>a==='u4_normal_walk.bvh'?-1:b==='u4_normal_walk.bvh'?1:a.localeCompare(b));
for(const file of files){const s=sample(file);segments.push(s);if(!noMirror)segments.push(mirrored(s));}
if(!noSeed&&bestIdle){
 const {segment:s,start}=bestIdle,count=Math.min(bestIdle.frames,240),idle={filename:s.filename+'#standing-seed',count,mirrored:false};
 for(const [field,width] of [['p',69],['q',92],['v',69],['a',69],['contacts',2]])idle[field]=s[field].slice(start*width,(start+count)*width);
 segments.unshift(...(noMirror?[idle]:[idle,mirrored(idle)]));
}else if(!noSeed)throw Error('No reliable stationary segment found; refusing a moving initialization pose.');

let count=0;const starts=[],stops=[];for(const s of segments){starts.push(count);count+=s.count;stops.push(count);for(const field of ['p','q','v','a'])for(const value of s[field]){if(!Number.isFinite(value))throw Error(`${s.filename}: nonfinite ${field}`);maxAbsValue=Math.max(maxAbsValue,Math.abs(value));}for(let i=0;i<s.q.length;i+=4)maxQuaternionNormError=Math.max(maxQuaternionNormError,Math.abs(Math.hypot(...s.q.subarray(i,i+4))-1));}
const fd=fs.openSync(path.join(out,'database.bin'),'w');
function header(shape){const b=Buffer.alloc(shape.length*4);shape.forEach((n,i)=>b.writeInt32LE(n,i*4));fs.writeSync(fd,b);}
for(const field of ['p','v','q','a']){
 header([count,23]);
 for(const s of segments){
  if(field==='q'){const ordered=new Float32Array(s.q.length);for(let i=0;i<s.q.length;i+=4){ordered[i]=s.q[i+3];ordered[i+1]=s.q[i];ordered[i+2]=s.q[i+1];ordered[i+3]=s.q[i+2];}fs.writeSync(fd,Buffer.from(ordered.buffer));}
  else fs.writeSync(fd,Buffer.from(s[field].buffer,s[field].byteOffset,s[field].byteLength));
 }
}
for(const array of [parents,starts,stops]){header([array.length]);const data=new Int32Array(array);fs.writeSync(fd,Buffer.from(data.buffer));}
header([count,2]);for(const s of segments)fs.writeSync(fd,Buffer.from(s.contacts));fs.closeSync(fd);
fs.copyFileSync(path.join(base,'LICENSE'),path.join(out,'HOLD-LICENSE.txt'));
const provenance={source:'HOLD original 100%-scale human BVHs',sourceUrl:'https://github.com/rai-opensource/hold',license:'CC BY 4.0',credit:'RAI Institute and Boston Dynamics (2026), HOLD; performer Jonathan Foster',sampleRate:60,bones:names,parents,frames:count,ranges:segments.map((s,i)=>({file:s.filename,mirrored:s.mirrored,start:starts[i],stop:stops[i]})),sourceClips:reports,changes:['Resampled original timestamps to60Hz without speed change','Converted source Z-up meters to Y-up via (-x,z,y)','Mapped source to23-joint author topology; folded Spine2 and Neck1','Normalized anatomical segment lengths to normal-walk capture while preserving joint directions','Extracted31-frame smoothed pelvis trajectory and61-frame smoothed hip-forward heading','Derived calibrated sole-toe velocity/height contacts with5-frame majority filter','Added geometric left/right mirrors and stationary initialization range'],validation:{finite:true,maxBoneLengthErrorMeters:maxBoneLengthError,maxQuaternionNormError,maxAbsoluteArrayValue:maxAbsValue},databaseSha256:crypto.createHash('sha256').update(fs.readFileSync(path.join(out,'database.bin'))).digest('hex')};
provenance.canonicalDatabase=canonicalDatabase;
provenance.canonicalSegmentLengthsMeters=canonicalLengths;
provenance.includeMirrors=!noMirror;provenance.includeStandingSeed=!noSeed;
if(noMirror||noSeed)provenance.changes[provenance.changes.length-1]=`Mirrors ${!noMirror}; stationary initialization range ${!noSeed}`;
fs.writeFileSync(path.join(out,'provenance.json'),JSON.stringify(provenance,null,2));
console.log(JSON.stringify({output:path.join(out,'database.bin'),frames:count,ranges:segments.length,idle:bestIdle&&{file:bestIdle.segment.filename,frames:bestIdle.frames},validation:provenance.validation}));
