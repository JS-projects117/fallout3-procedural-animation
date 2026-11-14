import assert from 'node:assert/strict';import fs from 'node:fs';import {MocapGait} from './mocap-gait.js';import {MocapGait as Previous} from '../../out/previous-controller.mjs';import {V} from './rig.js';
const rows=[];
for(const fps of [30,60,120])for(const speed of [1.25,2.5,3.7,5.3])for(const angle of [Math.PI/4,Math.PI/2,Math.PI*3/4,-Math.PI*3/4]){
 const result={fps,speed,angle};
 for(const [label,Controller] of [['previous',Previous],['candidate',MocapGait]]){const g=new Controller({upper:.45665,lower:.41517,width:.19944},{},{}),v=V(Math.sin(angle)*speed,0,-Math.cos(angle)*speed);let prev,sum=0,count=0,max=0;
 for(let i=0;i<fps*5;i++){const o=g.update({p:v.clone().multiplyScalar(i/fps),v,yaw:0},1/fps);if(prev&&i>fps*2)for(let k=0;k<2;k++)if(o.stance[k]&&prev.stance[k]){const s=['left','right'][k],delta=o.points[s+'Foot'].clone().sub(prev.points[s+'Foot']);const slip=Math.hypot(delta.x,delta.z)*fps;sum+=slip;count++;max=Math.max(max,slip);}prev=o;}
 assert(count>0,'No support samples');result[label]={meanSlip:sum/count,maxSlip:max,samples:count};
 }assert(result.candidate.maxSlip<.005,JSON.stringify(result));rows.push(result);
}
fs.writeFileSync('out/support-speed-review.json',JSON.stringify(rows,null,2));console.log({cases:rows.length,previousMeanSlip:rows.reduce((s,r)=>s+r.previous.meanSlip,0)/rows.length,candidateWorstSlip:Math.max(...rows.map(r=>r.candidate.maxSlip))});
