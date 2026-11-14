import fs from 'node:fs';import * as T from 'three';import {MocapGait} from './mocap-gait.js';import {FalloutRig} from './fallout-rig.js';import {V} from './rig.js';
const frames=fs.readFileSync(process.env.LOCALAPPDATA+'/FalloutProceduralAnimation/full-pose-9844.jsonl','utf8').trim().split('\n').map(JSON.parse);const source=JSON.parse(fs.readFileSync('tools/gait-lab/public/recordings.json')).find(r=>r.id==='full-19908-0');const output=[];const stats=[];const reviewSpeed=Number(process.argv[2]||1.25);
for(const [name,angle] of [['forward',0],['diagonal',Math.PI/4],['sideways',Math.PI/2],['backwardDiagonal',Math.PI*3/4],['backward',Math.PI]]){
 const gait=new MocapGait(source.proportions,{},{}),rig=new FalloutRig(frames[0]);let maxFootYaw=0;
 for(let i=0;i<180;i++){
  const v=V(Math.sin(angle)*reviewSpeed,0,-Math.cos(angle)*reviewSpeed),input={p:v.clone().multiplyScalar(i/60),v,yaw:0,yawRate:0};const pose=gait.update(input,1/60);rig.update(pose,input);
  for(const side of ['left','right']){const d=rig.position(side+'Toe').sub(rig.position(side+'Foot'));maxFootYaw=Math.max(maxFootYaw,Math.abs(Math.atan2(d.x,-d.z)*180/Math.PI));}
  output.push({scenario:name,t:i/60,yaw:0,actualBones:rig.all.map(b=>({name:b.name,world:{p:b.getWorldPosition(V()).sub(input.p).toArray(),q:b.getWorldQuaternion(new T.Quaternion()).toArray(),s:b.getWorldScale(V()).x}}))});
 }stats.push({name,maxFootYaw});
}
fs.writeFileSync('out/lateral-review.json',JSON.stringify(output));console.log(stats);
