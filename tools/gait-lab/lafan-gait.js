import * as T from 'three';
import data from './reference/lafan-cycles.json' with {type:'json'};
import {makeRig,pointsFromRig,solveKnee,V} from './rig.js';
const clamp=T.MathUtils.clamp;
export class LafanGait {
 constructor(p){
  this.proportions=p;this.phase=0;this.last=null;this.releaseDiagnostics={assistedFrames:0,turnReplans:0};
  this.cycles=data.cycles.map(c=>{
   const rig=makeRig(p),{root,bones}=rig,baseY=bones.hips.position.y;
   const means={};for(const [a,b] of [['spine','chest'],['chest','neck'],['neck','head'],['leftShoulder','leftArm'],['rightShoulder','rightArm']]){
    const mean=V();for(const s of c.samples)mean.add(V().fromArray(s[b]).sub(V().fromArray(s[a])).normalize());means[a]=mean.normalize();
   }
   const first=c.samples[0],leg=V().fromArray(first.leftThigh).distanceTo(V().fromArray(first.leftShin))+V().fromArray(first.leftShin).distanceTo(V().fromArray(first.leftFoot));
   const meanHip=c.samples.reduce((a,s)=>a+s.hips[1],0)/c.samples.length,scale=(p.upper+p.lower)/leg;
   const aim=(a,b,d)=>{root.updateMatrixWorld(true);const q=new T.Quaternion().setFromUnitVectors(bones[b].getWorldPosition(V()).sub(bones[a].getWorldPosition(V())).normalize(),d.normalize());const world=q.multiply(bones[a].getWorldQuaternion(new T.Quaternion()));bones[a].quaternion.copy(bones[a].parent.getWorldQuaternion(new T.Quaternion()).invert().multiply(world));root.updateMatrixWorld(true)};
   const frames=c.samples.map(s=>{
    for(const b of Object.values(bones))b.quaternion.identity();bones.hips.position.set(0,baseY+(s.hips[1]-meanHip)*scale,0);root.updateMatrixWorld(true);
    const dir=(a,b)=>V().fromArray(s[b]).sub(V().fromArray(s[a]));
    bones.hips.quaternion.setFromUnitVectors(V(1,0,0),dir('leftThigh','rightThigh').normalize());root.updateMatrixWorld(true);
    for(const [a,b] of [['spine','chest'],['chest','neck'],['neck','head']])aim(a,b,V(0,1,0).applyQuaternion(new T.Quaternion().setFromUnitVectors(means[a],dir(a,b).normalize())));
    for(const side of ['left','right']){
     for(const [a,b] of [['Thigh','Shin'],['Shin','Foot'],['Foot','Toe']])aim(side+a,side+b,dir(side+a,side+b));
     aim(side+'Shoulder',side+'Arm',V(side==='left'?-1:1,0,0).applyQuaternion(new T.Quaternion().setFromUnitVectors(means[side+'Shoulder'],dir(side+'Shoulder',side+'Arm').normalize())));
     aim(side+'Arm',side+'Forearm',dir(side+'Arm',side+'Forearm'));aim(side+'Forearm',side+'Hand',dir(side+'Forearm',side+'Hand'));
    }
    return pointsFromRig(rig);
   });
   let low=Infinity;for(const s of frames)for(const side of ['left','right'])low=Math.min(low,s[side+'Foot'].y-.045,s[side+'Toe'].y-.02);
   for(const s of frames)for(const point of Object.values(s))point.y-=low;
   return {...c,frames};
  });
 }
 update(input,dt){
  const speed=input.v.length(),local=input.v.clone().applyAxisAngle(V(0,1,0),input.yaw),angle=Math.atan2(Math.abs(local.x),-local.z);
  const dir=angle<Math.PI/8?0:angle<3*Math.PI/8?4:angle<5*Math.PI/8?1:angle<7*Math.PI/8?3:2;
  const fast=speed>(dir===1?1:2),cycle=this.cycles[dir+(fast?5:0)];
  const rate=speed>.06?clamp(speed/Math.max(.2,cycle.speed),.2,3.5):0;
  this.phase=(this.phase+dt*rate/cycle.duration)%1;const at=this.phase*cycle.frames.length,i=Math.floor(at),u=at-i;
  const a=cycle.frames[i],b=cycle.frames[(i+1)%cycle.frames.length],points={},mirror=local.x<-.05;
  for(const key of Object.keys(a)){
   const source=mirror?(key.startsWith('left')?key.replace('left','right'):key.startsWith('right')?key.replace('right','left'):key):key;
   points[key]=a[source].clone().lerp(b[source],u);if(mirror)points[key].x*=-1;
  }
  const idle=1-T.MathUtils.smoothstep(speed,.03,.25);
  if(idle>0){
   const p=this.proportions,dy=((p.upper+p.lower)*.98+.045-points.hips.y)*idle;
   for(const point of Object.values(points))point.y+=dy;
   for(const [side,sign] of [['left',-1],['right',1]]){
    const ankle=V(sign*p.width/2,.045,0),toe=V(sign*p.width/2,.02,-.16),hip=points[side+'Thigh'];
    const knee=solveKnee(hip,ankle,hip.clone().add(V(0,0,-1)),p.upper,p.lower);
    points[side+'Shin'].lerp(knee,idle);points[side+'Foot'].lerp(ankle,idle);points[side+'Toe'].lerp(toe,idle);
   }
  }
  // Smooth changes of speed/direction in actor-local space, never world space.
  // Thus a turn cannot drag a stale pose behind the moving actor.
  const alpha=1-Math.exp(-dt*24);if(this.last)for(const k of Object.keys(points))points[k]=this.last[k].clone().lerp(points[k],alpha);
  this.last=Object.fromEntries(Object.entries(points).map(([k,v])=>[k,v.clone()]));
  const stance=['left','right'].map(side=>Math.min(points[side+'Foot'].y-.045,points[side+'Toe'].y-.02)<.035);
  for(const v of Object.values(points))v.applyAxisAngle(V(0,1,0),-input.yaw).add(input.p);
  return {points,stance,contactWeight:0,flightLift:0,fitFallout:true,phase:this.phase,clamps:0};
 }
}
