import fs from 'node:fs';import * as T from 'three';import {MocapGait} from './mocap-gait.js';import {FalloutRig} from './fallout-rig.js';import {V} from './rig.js';
const raw=fs.readFileSync(process.env.LOCALAPPDATA+'/FalloutProceduralAnimation/full-pose-13924.jsonl','utf8').trim().split('\n').map(JSON.parse);const rig=new FalloutRig(raw[0]),gait=new MocapGait({upper:.45665,lower:.41517,width:.19944},{},{});const frames=[];let headMax=0,widthMax=0;
for(let i=0;i<raw.length;i++){
 const f=raw[i],prev=raw[Math.max(0,i-1)],dt=i?Math.max(.001,Math.min(.1,f.time-prev.time)):1/60,p=V().fromArray(f.root);p.y=0;
 const v=V().fromArray(f.root).sub(V().fromArray(prev.root)).divideScalar(dt);v.y=0;
 const input={p,v,yaw:f.yaw,yawRate:Math.atan2(Math.sin(f.yaw-prev.yaw),Math.cos(f.yaw-prev.yaw))/dt};rig.update(gait.update(input,dt),input);
 const up=V(1,0,0).applyQuaternion(rig.bones.head.getWorldQuaternion(new T.Quaternion()));headMax=Math.max(headMax,up.angleTo(V(0,1,0))*180/Math.PI);
 const feet=rig.position('rightFoot').sub(rig.position('leftFoot')).applyAxisAngle(V(0,1,0),f.yaw);widthMax=Math.max(widthMax,feet.x);
 frames.push({t:f.time,yaw:f.yaw,actualBones:f.bones,fitBones:rig.all.map(b=>({name:b.name,world:{p:b.getWorldPosition(V()).sub(p).toArray(),q:b.getWorldQuaternion(new T.Quaternion()).toArray(),s:b.getWorldScale(V()).x}}))});
}
fs.writeFileSync('out/visual-motion-review.json',JSON.stringify(frames));console.log({headMax,widthMax,frames:frames.length,scope:'Flat replay of actual root path; native terrain verified separately'});if(headMax>4||widthMax>.37)throw Error('Pose limits failed');
