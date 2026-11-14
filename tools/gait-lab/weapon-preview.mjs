import fs from 'node:fs';
import crypto from 'node:crypto';
import * as T from 'three';
import {FalloutRig} from './fallout-rig.js';

// Offline review only. The accepted recording is an immutable base pose.
const sourcePath='out/weapon-research/quaternius-clips.json';
const basePath=process.argv[2]??'out/reference-comparison/candidates/hold-controller-learned-walk.json';
const source=JSON.parse(fs.readFileSync(sourcePath)),base=JSON.parse(fs.readFileSync(basePath));
const calibration=JSON.parse(fs.readFileSync('tools/gait-lab/public/latest-skeleton-capture.json'))[0];
const rig=new FalloutRig(calibration),V=a=>new T.Vector3().fromArray(a),Q=a=>new T.Quaternion().fromArray(a);
if(JSON.stringify(base.names)!==JSON.stringify(rig.all.map(b=>b.name)))throw Error('Capture/recording hierarchy mismatch');
const index=Object.fromEntries(base.names.map((n,i)=>[n,i]));
const mapping=source.skeleton.canonicalMapping;
const turn=new T.Quaternion().setFromAxisAngle(new T.Vector3(0,1,0),Math.PI);
const point=(f,key)=>V(f.worldPositions[mapping[key].index]).applyQuaternion(turn);
const sourceQ=(f,key)=>turn.clone().multiply(Q(f.worldRotations[mapping[key].index]));
const neutral=source.clips.find(c=>c.name==='Pistol_Aim_Neutral').frames[0];
const changed=new Set();
for(const side of ['left','right']){
 const root=rig.bones[side+'Arm'];root.traverse(b=>changed.add(rig.all.indexOf(b)));
}
const protectedIndices=base.names.map((_,i)=>i).filter(i=>!changed.has(i));
const modes=[['aim','Aimed pistol','Pistol_Aim_Neutral'],['fire','Pistol fire','Pistol_Shoot'],['reload','Pistol reload','Pistol_Reload'],['relaxed','Relaxed pistol','Pistol_Idle_Loop']];
const clips=[];let maxProtectedPositionError=0,maxProtectedRotationError=0,maxBoneLengthError=0;
for(const [id,label,name] of modes){
 const clip=source.clips.find(c=>c.name===name),frames=[];
 // Four seconds of unchanged HOLD motion; source action loops for inspection.
 for(const original of base.frames.filter(f=>f.t<4)){
  // Reconstruct exact world pose through parent-relative rotations/positions.
  rig.all.forEach((b,i)=>{
   const pi=base.parents[i];b.scale.copy(rig.rest[i].s);
   b.position.copy(V(original.p[i]));b.quaternion.copy(Q(original.q[i]));
   if(pi>=0){b.parent.worldToLocal(b.position);b.quaternion.premultiply(b.parent.getWorldQuaternion(new T.Quaternion()).invert());}
   b.updateMatrixWorld(true);
  });
  const phase=original.t%clip.duration,fi=Math.min(clip.frames.length-1,Math.round(phase*60)),f=clip.frames[fi];
  // Heading follows HOLD pelvis, but no gait joint is written by this layer.
  const across=V(original.p[index['Bip01 R Thigh']]).sub(V(original.p[index['Bip01 L Thigh']]));across.y=0;
  const heading=new T.Quaternion().setFromUnitVectors(new T.Vector3(1,0,0),across.normalize());
  for(const side of id==='relaxed'?[]:['left','right']){
   const first=point(f,side+'Forearm').sub(point(f,side+'UpperArm')).applyQuaternion(heading);
   const second=point(f,side+'Hand').sub(point(f,side+'Forearm')).applyQuaternion(heading);
   const originalHand=rig.bones[side+'Hand'].getWorldQuaternion(new T.Quaternion());
   rig.arm(side+'Arm',side+'Forearm',side+'Hand',first,second);
   // Relative wrist animation only: anatomical source frames are not weapon sockets.
   const delta=sourceQ(f,side+'Hand').multiply(sourceQ(neutral,side+'Hand').invert());
   const target=heading.clone().multiply(delta).multiply(heading.clone().invert()).multiply(originalHand);
   rig.rotate(side+'Hand',target.multiply(rig.bones[side+'Hand'].getWorldQuaternion(new T.Quaternion()).invert()));
  }
  const p=rig.all.map(b=>b.getWorldPosition(new T.Vector3()).toArray()),q=rig.all.map(b=>b.getWorldQuaternion(new T.Quaternion()).toArray());
  for(const i of id==='relaxed'?base.names.map((_,i)=>i):protectedIndices){
   maxProtectedPositionError=Math.max(maxProtectedPositionError,V(p[i]).distanceTo(V(original.p[i])));
   maxProtectedRotationError=Math.max(maxProtectedRotationError,1-Math.abs(Q(q[i]).normalize().dot(Q(original.q[i]).normalize())));
   // Preserve exact serialized accepted data as well as numeric rig invariance.
   p[i]=original.p[i].slice();q[i]=original.q[i].slice();
  }
  base.parents.forEach((parent,i)=>{if(parent>=0)maxBoneLengthError=Math.max(maxBoneLengthError,Math.abs(V(p[i]).distanceTo(V(p[parent]))-V(original.p[i]).distanceTo(V(original.p[parent]))));});
  const hand=p[index['Bip01 R Hand']],forward=id==='relaxed'?V(hand).sub(V(p[index['Bip01 R Forearm']])).normalize():new T.Vector3(0,0,-1).applyQuaternion(sourceQ(f,'rightHand').multiply(sourceQ(neutral,'rightHand').invert())).applyQuaternion(heading);
  frames.push({t:original.t,sourceTime:clip.frames[fi].time,p,q,placeholder:{handle:hand,muzzle:V(hand).addScaledVector(forward,.22).toArray()}});
 }
 clips.push({id,label,sourceClip:id==='relaxed'?'Unchanged accepted HOLD arms':name,sourceDuration:clip.duration,frames});
}
if(maxProtectedPositionError>1e-8||maxProtectedRotationError>1e-8||maxBoneLengthError>1e-8)throw Error('Pose invariant failed '+JSON.stringify({maxProtectedPositionError,maxProtectedRotationError,maxBoneLengthError}));
const result={names:base.names,parents:base.parents,clips,protectedIndices,basePath,sourcePath,
 sourceSha256:crypto.createHash('sha256').update(fs.readFileSync(sourcePath)).digest('hex'),
 validation:{maxProtectedPositionError,maxProtectedRotationError,maxBoneLengthError,exactProtectedOutput:true},
 limitations:['Skeleton-only offline directional retarget, not native integration or final weapon-quality validation.','Orange handle/barrel is an illustrative placeholder: no real grip socket, muzzle calibration, magazine, bolt or weapon mesh.','Wrist twist is relative to captured hand basis; fingers are inherited, not retargeted.','Source actions loop at original speed; native event synchronization and transition blends are not represented.','Shoulders/spine remain accepted HOLD pose; arm directions alone do not enforce two-hand grip contact.'],
 licenses:{upperBody:'Quaternius Universal Animation Library Standard, CC0-1.0',lowerBody:'HOLD CC BY 4.0; https://github.com/rai-opensource/hold',calibration:'Local Fallout skeleton capture; private review'}};
fs.mkdirSync('out/reference-comparison',{recursive:true});
fs.writeFileSync('out/reference-comparison/weapon-preview.json',JSON.stringify(result));
fs.writeFileSync('out/reference-comparison/weapon-validation.json',JSON.stringify({...result,clips:clips.map(({frames,...c})=>({...c,frames:frames.length})),names:undefined,parents:undefined},null,2));
const html=`<!doctype html><meta charset="utf-8"><title>Weapon overlay review</title><style>body{margin:0;background:#101722;color:#eef;font:15px system-ui}header{padding:15px}canvas{display:block;width:100%;height:65vh}button,select,input{margin:6px}p{max-width:1000px}aside{padding:0 15px;color:#c5d0df}</style><header><b>HOLD locomotion + Quaternius pistol overlay</b><br><select id="mode"></select><button id="play">Pause</button><label>Time <input id="time" type="range" min="0" max="3.98" step="0.0166667" value="0"></label><label>Orbit <input id="orbit" type="range" min="-180" max="180" value="35"></label><label>Elevation <input id="elevation" type="range" min="-30" max="65" value="12"></label><label><input type="checkbox" id="ghost" checked>Original HOLD arms</label><span id="status"></span></header><canvas id="view"></canvas><aside><p>Blue: unchanged HOLD body. Green: retargeted arms. Gray: original arms. Orange: placeholder handle and barrel, NOT calibrated weapon geometry. Change time/orbit to inspect front and side views.</p><p id="limits"></p></aside><script>
const data=${JSON.stringify(result)};
const $=id=>document.getElementById(id),canvas=$('view'),ctx=canvas.getContext('2d');
const base=${JSON.stringify(base.frames.filter(f=>f.t<4).map(f=>f.p))};
for(const c of data.clips){const o=document.createElement('option');o.value=c.id;o.textContent=c.label;$('mode').append(o)}
$('limits').textContent=data.limitations.join(' ');let running=true,last=performance.now(),t=0;
$('play').onclick=()=>{running=!running;$('play').textContent=running?'Pause':'Play'};$('time').oninput=()=>{t=+$('time').value;running=false;$('play').textContent='Play'};
function draw(now){const dt=Math.min(.1,(now-last)/1000);last=now;if(running)t=(t+dt)%4;$('time').value=t;const c=data.clips.find(c=>c.id===$('mode').value),i=Math.min(c.frames.length-1,Math.floor(t*60)),f=c.frames[i];
canvas.width=canvas.clientWidth*devicePixelRatio;canvas.height=canvas.clientHeight*devicePixelRatio;ctx.clearRect(0,0,canvas.width,canvas.height);const center=f.p[data.names.indexOf('Bip01 Pelvis')],a=+$('orbit').value*Math.PI/180,e=+$('elevation').value*Math.PI/180,s=canvas.height/2.3;
function project(p){const x=p[0]-center[0],y=p[1]-center[1],z=p[2]-center[2],xx=x*Math.cos(a)-z*Math.sin(a),zz=x*Math.sin(a)+z*Math.cos(a);return [canvas.width/2+xx*s,canvas.height*.52-(y*Math.cos(e)-zz*Math.sin(e))*s]}
function line(a,b,color,width){const p=project(a),q=project(b);ctx.beginPath();ctx.moveTo(...p);ctx.lineTo(...q);ctx.strokeStyle=color;ctx.lineWidth=width*devicePixelRatio;ctx.stroke()}
for(let j=0;j<data.names.length;j++){const parent=data.parents[j];if(parent<0)continue;const changed=!data.protectedIndices.includes(j);if(changed&&$('ghost').checked)line(base[i][parent],base[i][j],'#667080',1);line(f.p[parent],f.p[j],changed?'#72e6a4':'#75b9ff',2)}
line(f.placeholder.handle,f.placeholder.muzzle,'#ffaf47',7);$('status').textContent=c.sourceClip+' · source '+f.sourceTime.toFixed(2)+'s';requestAnimationFrame(draw)}requestAnimationFrame(draw);
</script>`;
fs.writeFileSync('out/reference-comparison/weapon-preview.html',html);
console.log(JSON.stringify({output:'out/reference-comparison/weapon-preview.html',...result.validation,clips:clips.map(c=>c.id)},null,2));
