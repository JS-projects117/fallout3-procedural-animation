import fs from 'node:fs';import * as T from 'three';import {MocapGait} from './mocap-gait.js';import {FalloutRig} from './fallout-rig.js';
const frame=JSON.parse(fs.readFileSync(process.env.LOCALAPPDATA+'/FalloutProceduralAnimation/full-pose-7952.jsonl','utf8').split('\n')[0]);
const rig=new FalloutRig(frame),gait=new MocapGait({upper:.45665,lower:.41517,width:.19944},{},{});let max=0;
for(let i=0;i<360;i++){const yaw=i/360;const input={p:new T.Vector3(),v:new T.Vector3(0,0,-1.47),yaw,yawRate:1/6};rig.update(gait.update(input,1/60),input);const neutral=new T.Quaternion().setFromAxisAngle(new T.Vector3(0,1,0),-yaw).multiply(rig.headRest);max=Math.max(max,neutral.angleTo(rig.bones.head.getWorldQuaternion(new T.Quaternion()))*180/Math.PI);}
console.log('Maximum head deviation from Fallout neutral:',max.toFixed(3),'degrees');if(max>6)throw Error('Excessive head swing');
