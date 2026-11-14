import fs from 'node:fs';import {MocapGait} from './mocap-gait.js';import {V} from './rig.js';
const p={upper:.45665,lower:.41517,width:.19944};const results=[];
for(const speed of [.6,1.25,2.5,3.7,5.3]){
 const g=new MocapGait(p,{},{});let width=0,maxWidth=0,cycles=0,previous=0,count=0;
 for(let i=0;i<360;i++){const pose=g.update({p:V(speed*i/60,0,0),v:V(speed,0,0),yaw:0,yawRate:0},1/60);if(i>120){const w=pose.points.rightFoot.x-pose.points.leftFoot.x;width+=w;maxWidth=Math.max(w,maxWidth);cycles+=(pose.phase-previous+1)%1;count++;}previous=pose.phase;}
 results.push({speed,meanWidth:width/count,maxWidth,stepsPerSecond:cycles/(count/60)*2});
}
for(let i=1;i<results.length;i++){if(results[i].stepsPerSecond<=results[i-1].stepsPerSecond)throw Error('Cadence did not grow with speed');}
if(results[3].meanWidth<.27)throw Error('Fast strafe remains too narrow');
fs.writeFileSync('out/lateral-speed-review.json',JSON.stringify(results,null,2));console.log(results);
