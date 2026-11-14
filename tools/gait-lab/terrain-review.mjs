import fs from 'node:fs';import {spawnSync} from 'node:child_process';import * as T from 'three';import {MocapGait} from './mocap-gait.js';import {FalloutRig} from './fallout-rig.js';import {BONE_NAMES} from './game-bridge.mjs';import {V} from './rig.js';
const rec=JSON.parse(fs.readFileSync('tools/gait-lab/public/recordings.json')).find(r=>r.id==='full-19908-0');
const scenarios={down:{speed:1.25,rise:-.16,tread:.32},up:{speed:1.25,rise:.16,tread:.32},fastDown:{speed:3.6,rise:-.18,tread:.25}};const result={};
for(const [name,c] of Object.entries(scenarios)){
 const ground=z=>Math.floor(-z/c.tread)*c.rise,frames=[],lines=[],gait=new MocapGait(rec.proportions,{},{});
 for(let i=0;i<360;i++){
  const z=-i/60*c.speed,y=ground(z),input={p:V(0,0,z),v:V(0,0,-c.speed),yaw:0,yawRate:0};const pose=gait.update(input,1/60);
  const world=Object.fromEntries(Object.entries(pose.points).map(([k,p])=>[k,p.clone().add(V(0,y,0))]));const heights=['left','right'].map(side=>Math.max(ground(world[side+'Foot'].z),ground(world[side+'Toe'].z)));
  frames.push({t:i/60,input:{...input,p:V(0,y,z)},world,pose,heights});
  lines.push([1/60,0,y,z,...pose.stance.map(Number),...heights,rec.proportions.upper+rec.proportions.lower,rec.proportions.upper+rec.proportions.lower,.08,.08,...BONE_NAMES.flatMap(k=>world[k].toArray())].join(' '));
 }
 fs.writeFileSync('out/terrain-replay-input.txt',lines.join('\n'));const run=spawnSync('build/win32/Release/fpa_terrain_replay.exe',['out/terrain-replay-input.txt','out/terrain-replay-output.txt'],{encoding:'utf8'});if(run.status!==0)throw Error(run.stderr||run.stdout);console.log(name,run.stdout.trim());
 const output=fs.readFileSync('out/terrain-replay-output.txt','utf8').trim().split('\n').map(l=>l.split(' ').map(Number));const rig=new FalloutRig(rec.frames[0]);let maxBend=0,maxError=0,worst;
 result[name]=frames.map((f,i)=>{
  const values=output[i],points=Object.fromEntries(BONE_NAMES.map((k,j)=>[k,V().fromArray(values.slice(3+j*3,6+j*3))]));rig.update({...f.pose,points},f.input);
  for(const side of ['left','right']){const h=rig.position(side+'Thigh'),k=rig.position(side+'Shin'),a=rig.position(side+'Foot');const bend=180-h.sub(k).angleTo(a.clone().sub(k))*180/Math.PI;maxBend=Math.max(maxBend,bend);const error=a.distanceTo(points[side+'Foot']);if(error>maxError){maxError=error;worst={t:f.t,side,offsets:values.slice(0,3),hip:rig.position(side+'Thigh').clone().sub(f.input.p).toArray(),target:points[side+'Foot'].clone().sub(f.input.p).toArray(),stance:f.pose.stance};}}
  const origin=f.input.p,bones=rig.all.map(b=>({id:rig.all.indexOf(b),parent:rig.all.indexOf(b.parent),name:b.name,world:{p:b.getWorldPosition(V()).sub(origin).toArray(),q:b.getWorldQuaternion(new T.Quaternion()).toArray(),s:b.getWorldScale(V()).x}}));
  const treads=[];for(let step=Math.floor(-origin.z/c.tread)-5;step<Math.floor(-origin.z/c.tread)+6;step++)treads.push({y:step*c.rise-origin.y,z:-(step+.5)*c.tread-origin.z,depth:c.tread});
  return {t:f.t,yaw:0,bones,treads,offsets:values.slice(0,3),targets:['left','right'].map(s=>points[s+'Foot'].clone().sub(origin).toArray())};
 });console.log(name,{maxBend,maxError,worst});
}
fs.writeFileSync('tools/gait-lab/public/terrain-simulation.json',JSON.stringify(result));
