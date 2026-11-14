import fs from 'node:fs';
import assert from 'node:assert/strict';
import {LafanGait} from './lafan-gait.js';
import {makeProcessor,MAGIC} from './game-bridge.mjs';
import {V} from './rig.js';
const clips=JSON.parse(fs.readFileSync('out/reference-comparison/comparison-clips.json')).filter(c=>!c.id.startsWith('live-lafan-'));
const reports=[];
for(const [name,v] of [['forward',V(0,0,-1.4)],['side',V(3.2,0,0)],['back',V(0,0,2.7)],['diagonal',V(-2,0,2)]]){
 const gait=new LafanGait({upper:.44,lower:.43,width:.19}),frames=[];let last,maxChestStep=0,maxHipStep=0;
 const process=makeProcessor({version:1,motionModel:'lafan',basic:{},overrides:{}});
 for(let i=0;i<720;i++){
  const p=v.clone().multiplyScalar(i/60),pose=gait.update({p,v,yaw:0},1/60);
  for(const point of Object.values(pose.points))assert(point.toArray().every(Number.isFinite));
  if(last){maxChestStep=Math.max(maxChestStep,Math.abs(pose.points.chest.y-last.chest.y));maxHipStep=Math.max(maxHipStep,Math.abs(pose.points.hips.y-last.hips.y))}last=pose.points;
  const packet=Buffer.alloc(48);packet.writeUInt32LE(MAGIC);packet.writeUInt32LE(1,4);packet.writeUInt32LE(i+1,8);[i/60,p.x,0,p.z,0,.44,.43,.19].forEach((x,j)=>packet.writeFloatLE(x,16+j*4));const result=process(packet);assert(result);assert(!result.recovered);assert.equal(result.response.length,276);assert(result.response.readUInt32LE(12)&64);
  const keys=Object.keys(pose.points);frames.push({t:i/60,p:keys.map(k=>pose.points[k].toArray())});
 }
 assert(maxChestStep<.04,`${name}: chest discontinuity ${maxChestStep}`);
 assert(maxChestStep>.00001,`${name}: animation stopped`);
 const names=Object.keys(last),parent={hips:null,spine:'hips',chest:'spine',neck:'chest',head:'neck'};
 for(const s of ['left','right'])Object.assign(parent,{[s+'Thigh']:'hips',[s+'Shin']:s+'Thigh',[s+'Foot']:s+'Shin',[s+'Toe']:s+'Foot',[s+'Shoulder']:'chest',[s+'Arm']:s+'Shoulder',[s+'Forearm']:s+'Arm',[s+'Hand']:s+'Forearm'});
 clips.push({id:'live-lafan-'+name,label:'Game helper LAFAN: '+name,source:'Exact LAFAN helper output before native Fallout retarget and ground correction',names,parents:names.map(k=>names.indexOf(parent[k])),frames});reports.push({name,maxChestStep,maxHipStep,packets:720});
}
fs.writeFileSync('out/reference-comparison/comparison-clips.json',JSON.stringify(clips));fs.writeFileSync('out/reference-comparison/lafan-runtime-check.json',JSON.stringify(reports,null,2));console.log(reports);
