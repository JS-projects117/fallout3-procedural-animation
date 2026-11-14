import * as T from 'three';
import {installReachRelease} from './reach-release.js';
import {FALLOUT_NAMES} from './fallout-rig.js';
import {V,solveKnee,torsoPoints,makeRig,pointsFromRig} from './rig.js';
import {createProceduralHuman,defaultConfig} from './vendor/locomotion/index.ts';

export const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const mix=(a,b,t)=>a+(b-a)*t;
const smooth=t=>{t=clamp(t,0,1);return t*t*(3-2*t);};
const wrap=x=>Math.atan2(Math.sin(x),Math.cos(x));
const lerpV=(a,b,t)=>new T.Vector3().fromArray(a).lerp(new T.Vector3().fromArray(b),t);

export function sampleRecording(rec,time) {
  const fs=rec.frames;let lo=0,hi=fs.length-1;
  while(lo+1<hi){let m=(lo+hi)>>1;if(fs[m].t<=time)lo=m;else hi=m;}
  const a=fs[lo],b=fs[hi],u=clamp((time-a.t)/Math.max(1e-6,b.t-a.t),0,1);
  const root=lerpV(a.p,b.p,u);root.y=0; // Explicitly flattened: trace has no terrain geometry.
  const velocity=lerpV(a.velocity,b.velocity,u);velocity.y=0;
  const yaw=a.yaw+wrap(b.yaw-a.yaw)*u;
  const base={p:root,v:velocity,yaw,yawRate:clamp(wrap(b.yaw-a.yaw)/Math.max(.008,b.t-a.t),-12,12),armed:a.armed};
  if(a.poses&&b.poses) {
    const points={},rotations={};
    for(const [name,transform] of Object.entries(a.poses)) {
      const next=b.poses[name]||transform;
      points[name]=lerpV(transform.p,next.p,u).add(root);
      rotations[name]=new T.Quaternion().fromArray(transform.q).slerp(new T.Quaternion().fromArray(next.q),u).toArray();
    }
    for(const name of ['nonAccum','spine1','neck1']){
      const raw=a.bones?.find(bone=>bone.name===FALLOUT_NAMES[name]);
      const next=b.bones?.find(bone=>bone.name===FALLOUT_NAMES[name]);
      if(raw&&next){points[name]=lerpV(raw.world.p,next.world.p,u).add(root);rotations[name]=new T.Quaternion().fromArray(raw.world.q).slerp(new T.Quaternion().fromArray(next.world.q),u).toArray();}
    }
    return {...base,recorded:points,rotations,calculations:a.calculations,bones:a.bones};
  }
  const hips=lerpV(a.hips[0],b.hips[0],u).add(lerpV(a.hips[1],b.hips[1],u)).multiplyScalar(.5).add(root);
  const points=torsoPoints(hips,yaw,0,0,0,a.armed);
  for(const [i,side] of ['left','right'].entries()) {
    points[side+'Thigh']=lerpV(a.hips[i],b.hips[i],u).add(root);
    points[side+'Shin']=lerpV(a.knees[i],b.knees[i],u).add(root);
    points[side+'Foot']=lerpV(a.ankles[i],b.ankles[i],u).add(root);
    points[side+'Toe']=points[side+'Foot'].clone().add(V(Math.sin(yaw)*.16,-.025,-Math.cos(yaw)*.16));
  }
  return {...base,recorded:points};
}
export function makeScenario(name,duration=12) {
  // Integrate a prescribed root independently of either animation candidate.
  const frames=[],dt=1/120;let p=V(),oldYaw=0;
  for(let n=0;n<=duration/dt;n++) {
    const t=n*dt,fade=smooth(t/.7)*(1-smooth((t-duration+1)/.7));
    let speed=(name==='run'?3.5:1.25)*fade,yaw=0,moveYaw=0;
    if(name==='backward')moveYaw=Math.PI;
    if(name==='strafe')moveYaw=Math.PI/2;
    if(name==='turn'){yaw=Math.PI*smooth((t-3)/1.0);moveYaw=yaw;}
    if(name==='start-stop')speed*=1-smooth((t-4)/.5)+smooth((t-6)/.5);
    const v=V(Math.sin(moveYaw)*speed,0,-Math.cos(moveYaw)*speed);
    frames.push({t,p:p.clone(),v,yaw,yawRate:(yaw-oldYaw)/dt,armed:false});
    p.addScaledVector(v,dt);oldYaw=yaw;
  }
  return {duration,sample:t=>frames[Math.min(frames.length-1,Math.max(0,Math.round(t/dt)))]};
}

// Original pose curves. Four authored phase landmarks per leg; no animation assets.
// contact / loading / passing / pre-contact. Pelvis + upper body share the phase.
const POSES=[
  {phase:0,bob:0,lean:0,roll:-.26},
  {phase:.16,bob:-.018,lean:.018,roll:0},
  {phase:.5,bob:.014,lean:-.012,roll:.10},
  {phase:.80,bob:-.008,lean:0,roll:.08},
  {phase:1,bob:0,lean:0,roll:-.26},
];
function poseAt(p) {
  let i=0;while(i<POSES.length-2&&p>POSES[i+1].phase)i++;
  const a=POSES[i],b=POSES[i+1],t=smooth((p-a.phase)/(b.phase-a.phase));
  return {bob:mix(a.bob,b.bob,t),lean:mix(a.lean,b.lean,t),roll:mix(a.roll,b.roll,t)};
}
export class PoseGait {
  constructor(proportions,first) {
    this.p=proportions;this.phase=.06;this.frequency=0;this.intensity=0;
    this.feet=[-1,1].map(sign=>({anchor:first.p.clone().add(V(Math.cos(first.yaw)*sign*proportions.width*.42,.045,Math.sin(first.yaw)*sign*proportions.width*.42)),swing:false,yaw:first.yaw,duty:.62}));
    this.clamps=0;
  }
  update(input,dt) {

    const speed=input.v.length(),run=smooth((speed-1.7)/1.1),desiredDuty=mix(.62,.40,run);
    const targetF=mix(1.65*Math.sqrt(speed/1.25),2.9,run)/2;
    this.frequency+=clamp(targetF-this.frequency,-1.5*dt,1.5*dt);
    this.intensity+= (Math.min(1,speed/.4)-this.intensity)*(1-Math.exp(-10*dt));
    const inSwing=this.feet.some(f=>f.swing);
    if(speed>.025||inSwing)this.phase=(this.phase+Math.max(inSwing?.45:0,this.frequency)*dt)%1;
    const curve=poseAt(this.phase),bob=curve.bob*this.intensity+Math.max(0,-Math.cos(this.phase*4*Math.PI))*.065*run;
    const forward=V(Math.sin(input.yaw),0,-Math.cos(input.yaw)),right=V(Math.cos(input.yaw),0,Math.sin(input.yaw));
    const targets=[],pitches=[];
    for(let k=0;k<2;k++) {
      const f=this.feet[k],phase=(this.phase+k*.5)%1,sign=k===0?-1:1;
      const swinging=phase>=f.duty;
      if(swinging&&!f.swing) {
        f.start=f.anchor.clone();f.fromYaw=f.yaw;
        const seconds=(1-f.duty)/Math.max(.5,this.frequency);
        const lead=f.duty/(2*Math.max(.5,this.frequency));
        f.landing=input.p.clone().addScaledVector(input.v,seconds+lead*.85).addScaledVector(right,sign*this.p.width*.42);f.landing.y=.045;
        f.endYaw=input.yaw+clamp(input.yawRate*seconds,-.5,.5);
      }
      if(!swinging&&f.swing){f.anchor.copy(f.landing);f.yaw=f.endYaw;f.duty=desiredDuty;}
      let pos,pitch=0;
      if(swinging) {
        const u=clamp((phase-f.duty)/(1-f.duty),0,1),q=u*u*u*(10+u*(-15+6*u));
        pos=f.start.clone().lerp(f.landing,q);
        pos.y+=Math.sin(Math.PI*u)**2*mix(.055,.19,run);
        pitch=mix(.45,-.26,smooth(u));f.yaw=f.fromYaw+wrap(f.endYaw-f.fromYaw)*smooth(u);
      } else {
        pos=f.anchor.clone();
        const q=phase/f.duty;
        pitch=q<.18?mix(-.26,0,smooth(q/.18)):mix(0,.65,smooth((q-.58)/.42));
        pitch*=this.intensity;
      }
      // Roll about heel/toe contact, not about a fixed ankle.
      const facing=V(Math.sin(f.yaw),0,-Math.cos(f.yaw));
      if(pitch>0){pos.y+=.16*Math.sin(pitch);pos.addScaledVector(facing,.16*(1-Math.cos(pitch)));}
      else pos.y+=.035*Math.sin(-pitch);
      f.swing=swinging;targets.push(pos);pitches.push(pitch);
    }
    let hipY=this.p.upper+this.p.lower+.045-.02+bob;
    const centers=[-1,1].map(sign=>input.p.clone().addScaledVector(right,sign*this.p.width/2));
    for(let k=0;k<2;k++)if(!this.feet[k].swing) {
      const dx=targets[k].x-centers[k].x,dz=targets[k].z-centers[k].z,L=(this.p.upper+this.p.lower)*.998;
      hipY=Math.min(hipY,targets[k].y+Math.sqrt(Math.max(.45*L*L,L*L-dx*dx-dz*dz)));
    }
    const hips=input.p.clone().add(V(0,hipY,0));
    hips.addScaledVector(right,Math.sin(this.phase*2*Math.PI)*.018*this.intensity);
    const points=torsoPoints(hips,input.yaw,this.phase,this.intensity,run,input.armed);
    this.clamps=0;
    for(let k=0;k<2;k++) {
      const side=k===0?'left':'right',sign=k===0?-1:1;
      const hip=hips.clone().addScaledVector(right,sign*this.p.width/2),ankle=targets[k];
      const delta=ankle.clone().sub(hip),reach=this.p.upper+this.p.lower;
      if(delta.length()>reach*.999){this.clamps++;ankle.copy(hip).addScaledVector(delta.normalize(),reach*.999);}
      points[side+'Thigh']=hip;points[side+'Foot']=ankle;
      points[side+'Shin']=solveKnee(hip,ankle,hip.clone().addScaledVector(forward,.5),this.p.upper,this.p.lower);
      const f=this.feet[k],toe=V(Math.sin(f.yaw)*.16*Math.cos(pitches[k]),-.025-.16*Math.sin(pitches[k]),-Math.cos(f.yaw)*.16*Math.cos(pitches[k]));
      points[side+'Toe']=ankle.clone().add(toe);
    }
    return {points,phase:this.phase,stance:this.feet.map(f=>!f.swing),clamps:this.clamps};
  }
}

export class ReferenceGait {
  constructor(p,first,strideScale=1,overrides={},reachRelease=false,installAdapter=installReachRelease) {
    if(!Number.isFinite(strideScale)||strideScale<.65||strideScale>1.15)throw new RangeError('Stride must be between 65% and 115%');
    const config={};
    for(const key of ['stepLength','runStepLength'])config[key]=defaultConfig[key]*strideScale;
    for(const key of ['stepFrequency','minStepFrequency','runStepFrequency'])config[key]=defaultConfig[key]/strideScale;
    this.rig=makeRig(p);this.input=first;
    // Seed planted contacts at the actual actor pose, not world origin. This
    // must precede construction: the controller caches contact positions there.
    this.rig.root.position.copy(first.p);this.rig.root.rotation.set(0,-first.yaw,0);this.rig.root.updateMatrixWorld(true);
    const ground={castDown(origin,max,out){const d=origin.y;if(d<0||d>max)return false;out.point.set(origin.x,0,origin.z);out.normal.set(0,1,0);out.distance=d;return true;}};
    this.human=createProceduralHuman({model:this.rig.root,mapping:this.rig.mapping,ground,forward:V(Math.sin(first.yaw),0,-Math.cos(first.yaw)),speedScale:'off',seed:7,config:{...config,...overrides}});
    this.warnings=this.human.warnings;
    this.releaseDiagnostics=reachRelease?installAdapter(this.human,this.rig,p):null;
    const body=this.human.locomotion.body;
    // Experiment-specific adapter: the library may NOT replace the prescribed root.
    // Only BodyController.update/predict are replaced; gait/foot roll/IK remain upstream.
    body.update=dt=> {
      const i=this.input,s=body.state,previous=s.speed;
      this.rig.root.position.copy(i.p);this.rig.root.rotation.set(0,-i.yaw,0);this.rig.root.updateMatrixWorld(true);
      s.position.copy(i.p);s.velocity.copy(i.v);s.speed=i.v.length();s.acceleration+=(clamp((s.speed-previous)/Math.max(dt,.001),-15,15)-s.acceleration)*(1-Math.exp(-8*dt));
      s.heading=-i.yaw;s.angularVelocity=-i.yawRate;s.forward.set(Math.sin(i.yaw),0,-Math.cos(i.yaw));
      s.grounded=true;s.groundHeight=0;s.airborne=false;s.verticalVelocity=0;s.landingSpeed=0;s.timeSinceLanding=0;
      body.ledge.set(0,0,0);body.drift.set(0,0,0);
    };
    body.predict=(duration,displacement,velocity)=> {
      displacement.copy(this.input.v).multiplyScalar(duration);velocity.copy(this.input.v);
      if(this.releaseDiagnostics&&duration>1e-5&&Math.abs(this.travelTurnRate||0)>.01){
        const angle=clamp(-this.travelTurnRate*duration,-.65,.65),rate=angle/duration;
        const tangent=V(this.input.v.z,0,-this.input.v.x);
        displacement.copy(this.input.v).multiplyScalar(Math.sin(angle)/rate).addScaledVector(tangent,(1-Math.cos(angle))/rate);
        velocity.applyAxisAngle(V(0,1,0),angle);
      }
      body.predictedAngularVelocity=-this.input.yawRate;
      return clamp(-this.input.yawRate*duration,-.65,.65);
    };
  }
  update(input,dt) {
    if(this.releaseDiagnostics){
      const moving=input.v.length()>.2,heading=Math.atan2(input.v.x,-input.v.z);
      const delta=this.previousTravelHeading===undefined?0:wrap(heading-this.previousTravelHeading);
      const target=moving&&Math.abs(delta)<.7?clamp(delta/Math.max(dt,.001),-6,6):0;
      this.travelTurnRate=(this.travelTurnRate||0)+(target-(this.travelTurnRate||0))*(1-Math.exp(-15*dt));
      this.previousTravelHeading=moving?heading:undefined;
    }
    this.input=input;this.human.targetSpeed=input.v.length();this.human.targetHeading=-input.yaw;
    this.human.update(dt);
    const c=this.human.locomotion;
    const points=pointsFromRig(this.rig);
    const rotations=Object.fromEntries(Object.entries(this.rig.bones).map(([name,bone])=>[name,bone.getWorldQuaternion(new T.Quaternion()).toArray()]));
    return {points,rotations,phase:c.gait.phase,stance:['left','right'].map(s=>c.gait.isStance(s)),clamps:0};
  }
}

export function snapshot(points){return Object.fromEntries(Object.entries(points).map(([k,v])=>[k,v.toArray()]));}
// A is editable; B and C retain their exact cached poses and rotations.
export function replaceTunedPose(frame,pose){return {...frame,a:{...pose,points:snapshot(pose.points)}};}
export function restorePoints(points){return Object.fromEntries(Object.entries(points).map(([k,v])=>[k,V().fromArray(v)]));}
