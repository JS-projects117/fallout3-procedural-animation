import fs from 'node:fs';import {MocapGait} from './mocap-gait.js';import {FalloutRig} from './fallout-rig.js';import {V} from './rig.js';
const frame=fs.readFileSync(process.env.LOCALAPPDATA+'/FalloutProceduralAnimation/full-pose-17852.jsonl','utf8').trim().split(/\r?\n/).map(JSON.parse).find(x=>x.bones);
const actual=new FalloutRig(frame),gait=new MocapGait({upper:.45665,lower:.41517,width:.19944},{},{});
const rest=actual.all.map(b=>b.getWorldPosition(V()).distanceTo(b.parent.getWorldPosition(V())));let max=0;
for(let i=0;i<360;i++){const input={p:V(0,0,-i/60*1.47),v:V(0,0,-1.47),yaw:i/360,yawRate:1/6};const pose=gait.update(input,1/60);actual.update(pose,input);for(let j=1;j<actual.all.length;j++){const b=actual.all[j];max=Math.max(max,Math.abs(b.getWorldPosition(V()).distanceTo(b.parent.getWorldPosition(V()))-rest[j]));}}
console.log('Captured Fallout skeleton, maximum bone-length drift:',max);if(max>1e-6)throw Error('Bone length changed');
