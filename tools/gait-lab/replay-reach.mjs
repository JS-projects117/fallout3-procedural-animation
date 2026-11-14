import fs from 'node:fs';
import {ReferenceGait} from './motion.js';
import {V} from './rig.js';
import {resolveTuning} from './tuning.js';
const lines=fs.readFileSync(process.argv[2],'utf8').trim().split(/\r?\n/),keys=lines.shift().split(',');
const rows=lines.map(l=>Object.fromEntries(l.split(',').map((x,i)=>[keys[i],+x])));
const settings=JSON.parse(fs.readFileSync(process.argv[3]));let gait,last,recoveries=0,peaks=[],maxJump=0,oldPose,frames=0,armRates=[],elbows=[];
for(const row of rows){const dt=last?row.time-last.time:0;if(!last||dt<=0||dt>.15){gait=null;oldPose=null;}
 const count=gait?Math.max(1,Math.ceil(dt*(Number(process.argv[4])||60))):1;
 for(let j=1;j<=count;j++){const t=j/count,step=gait?dt/count:1/60;const yaw=last?last.yaw+Math.atan2(Math.sin(row.yaw-last.yaw),Math.cos(row.yaw-last.yaw))*t:row.yaw;
 const p=V(last?last.root_x+(row.root_x-last.root_x)*t:row.root_x,0,last?last.root_z+(row.root_z-last.root_z)*t:row.root_z);
 const input={p,v:gait?V((row.root_x-last.root_x)/dt,0,(row.root_z-last.root_z)/dt):V(),yaw,yawRate:gait?Math.atan2(Math.sin(row.yaw-last.yaw),Math.cos(row.yaw-last.yaw))/dt:0};
 if(!gait)gait=new ReferenceGait({upper:.45665,lower:.41517,width:.19944},input,1,resolveTuning(settings),true);
 let pose=gait.update(input,step);const c=gait.human.locomotion;
 const reach=Math.max(...['left','right'].map(s=>{const f=c.feet[s].position;return Math.hypot(f.x-p.x,f.z-p.z)}));
 for(const side of ['left','right']){
  const upper=pose.points[side+'Forearm'].clone().sub(pose.points[side+'Arm']);
  const lower=pose.points[side+'Hand'].clone().sub(pose.points[side+'Forearm']);
  elbows.push(upper.angleTo(lower)*180/Math.PI);
  if(oldPose){const oldUpper=oldPose.points[side+'Forearm'].clone().sub(oldPose.points[side+'Arm']);armRates.push(upper.angleTo(oldUpper)*180/Math.PI/step);}
 }
 if(oldPose)maxJump=Math.max(maxJump,Math.abs(pose.points.hips.y-oldPose.points.hips.y));
 peaks.push({reach,time:row.time,speed:input.v.length(),yaw:input.yawRate,hip:pose.points.hips.y,f:c.gait.frequency,target:c.gait.cycleFrequency(input.v.length(),Math.abs(input.yawRate)),duties:{...c.gait.duty},phases:['left','right'].map(s=>c.feet[s].phase)});
 frames++;if(pose.points.hips.y<.25||!Number.isFinite(pose.points.hips.y)){recoveries++;gait=null;oldPose=null;break;}oldPose=pose;
 }last=row;
}
armRates.sort((a,b)=>a-b);elbows.sort((a,b)=>a-b);
peaks.sort((a,b)=>a.reach-b.reach);console.log(JSON.stringify({frames,recoveries,maxJump,p95:peaks[Math.floor(peaks.length*.95)].reach,peak:peaks.at(-1).reach,armRateP95:armRates[Math.floor(armRates.length*.95)],elbowP05:elbows[Math.floor(elbows.length*.05)],elbowP95:elbows[Math.floor(elbows.length*.95)]},null,2));

if(process.argv.includes("--check")&&(recoveries||peaks.at(-1).reach>.65||maxJump>.065))throw new Error("Recorded reach regression");
