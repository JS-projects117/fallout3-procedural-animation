import * as T from 'three';
import cycle from './reference/cmu-walk-cycle.json' with {type:'json'};
import {makeRig,pointsFromRig,solveKnee,V} from './rig.js';
const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
function damp(state,key,target,omega,dt){
 const velocityKey=key+'Velocity',velocity=state[velocityKey]||0;
 const error=state[key]-target,term=velocity+omega*error,decay=Math.exp(-omega*dt);
 state[key]=target+(error+term*dt)*decay;
 state[velocityKey]=(velocity-omega*term*dt)*decay;
 return state[key];
}
const shoulderMean=Object.fromEntries(['left','right'].map(side=>{
 const mean=V();for(const sample of cycle.samples)mean.add(V().fromArray(sample[side+'Arm']).sub(V().fromArray(sample[side+'Shoulder'])).normalize());
 return [side,mean.normalize()];
}));
const neckMean=V();for(const sample of cycle.samples)neckMean.add(V().fromArray(sample.head).sub(V().fromArray(sample.neck)).normalize());neckMean.normalize();
const segmentMean={};for(const [a,b] of [['spine','chest'],['chest','neck'],['leftFoot','leftToe'],['rightFoot','rightToe']]){
 const mean=V();for(const sample of cycle.samples)mean.add(V().fromArray(sample[b]).sub(V().fromArray(sample[a])).normalize());segmentMean[a]=mean.normalize();
}
export const mocapDefaults={tempo:1,stride:1,arms:1,weight:1};
// Retarget measured segment directions onto the preview rig. The source cycle
// supplies lift and articulation; velocity steers ankle targets and step cadence.
export class MocapGait {
 constructor(p,first,settings={}){this.rig=makeRig(p);this.proportions=p;this.phase=0;this.blend=0;this.direction=0;this.signedPace=0;this.strideScale=1;this.backward=false;this.settings={...mocapDefaults,...settings};for(const [k,v] of Object.entries(this.settings))if(!(k in mocapDefaults)||!Number.isFinite(v))throw new Error("Invalid captured-walk setting: "+k);this.releaseDiagnostics={assistedFrames:0,turnReplans:0};}
 update(input,dt){
  const c=this.settings,speed=input.v.length(),turning=clamp(Math.abs(input.yawRate||0)/2,0,1);
  const moving=Math.max(clamp(speed/.25,0,1),turning*.65);
  const localVelocity=input.v.clone().applyAxisAngle(V(0,1,0),input.yaw);
  // Smooth velocity components instead of switching a forward/backward mode.
  // Mapping the ankle path through this vector covers every diagonal continuously.
  const desired=speed>.1?localVelocity.clone().divideScalar(speed):V(0,0,-1);
  if(this.travelX===undefined){this.travelX=0;this.travelZ=-1;}
  damp(this,'travelX',desired.x,20,dt);damp(this,'travelZ',desired.z,20,dt);
  const travelVector=V(this.travelX,0,this.travelZ);
  const sideways=Math.abs(this.travelX);
  this.direction=Math.atan2(this.travelX,-this.travelZ);
  damp(this,'blend',moving,22,dt);
  // Share additional distance between stride size and cadence. The old
  // 1.3x pace ceiling could not follow normal in-game movement speeds.
  damp(this,'strideScale',clamp(Math.sqrt(Math.max(.1,speed)/cycle.speed),.75,1.45),18,dt);
  const directionalWeight=T.MathUtils.smoothstep(sideways,.12,.65);
  const ordinaryPace=clamp(speed/(cycle.speed*this.strideScale),.55,2.8)*clamp(c.tempo,.6,1.5);
  const directionalPeriod=clamp(.84/Math.sqrt(Math.max(.2,speed)),.42,1.1)/clamp(c.tempo,.6,1.5);
  const pace=T.MathUtils.lerp(ordinaryPace,cycle.duration/directionalPeriod,directionalWeight);
  // Preserve lift timing through direction changes; only ankle placement changes.
  const phaseRate=damp(this,'signedPace',(speed>.05||turning>.05)?pace:0,20,dt);
  this.phase=(this.phase+dt*phaseRate/cycle.duration+1)%1;
  const at=this.phase*cycle.samples.length,i=Math.floor(at),u=at-i;
  const src=Object.fromEntries(Object.keys(cycle.samples[0]).map(k=>[k,V().fromArray(cycle.samples[i][k]).lerp(V().fromArray(cycle.samples[(i+1)%cycle.samples.length][k]),u)]));
  const {root,bones}=this.rig;root.position.copy(input.p);root.rotation.set(0,-input.yaw,0);
  for(const bone of Object.values(bones))bone.quaternion.identity();bones.hips.position.set(0,0,0);root.updateMatrixWorld(true);
  const heading=root.quaternion;
  const aim=(name,end,direction)=>{root.updateMatrixWorld(true);const b=bones[name],e=bones[end];const current=e.getWorldPosition(V()).sub(b.getWorldPosition(V())).normalize();const delta=new T.Quaternion().setFromUnitVectors(current,direction.clone().normalize().applyQuaternion(heading));const world=b.getWorldQuaternion(new T.Quaternion()).premultiply(delta);b.quaternion.copy(b.parent.getWorldQuaternion(new T.Quaternion()).invert().multiply(world));root.updateMatrixWorld(true);};
  const direction=(a,b)=>src[b].clone().sub(src[a]);
  // Pelvic side tilt/twist follows the measured hip axis, scaled only on request.
  const hipAxis=direction('leftThigh','rightThigh');hipAxis.y*=c.weight*this.blend;hipAxis.z*=c.weight*this.blend*(1-.65*sideways);
  bones.hips.quaternion.setFromUnitVectors(V(1,0,0),hipAxis.normalize());root.updateMatrixWorld(true);
  for(const [a,b] of [['spine','chest'],['chest','neck']]){const delta=new T.Quaternion().setFromUnitVectors(segmentMean[a],direction(a,b).normalize());aim(a,b,V(0,1,0).applyQuaternion(delta));}
  // Send neck motion relative to the source rest slope, not its anatomy.
  const neckDelta=new T.Quaternion().setFromUnitVectors(neckMean,direction('neck','head').normalize());
  aim('neck','head',V(0,1,0).applyQuaternion(neckDelta));
  // Travel steers ankle placement. Feet retain the captured facing-relative
  // orientation, including heel/toe roll; strafing must not turn them sideways.
  for(const side of ['left','right']){
   for(const [a,b] of [['Thigh','Shin'],['Shin','Foot'],['Foot','Toe']]){const d=direction(side+a,side+b);if(a!=='Foot'){d.z*=clamp(c.stride,.7,1.2)*this.strideScale*(.3+.7*this.blend);d.lerp(V(0,-1,a==='Thigh'?-.04:.04).normalize().multiplyScalar(d.length()),1-this.blend);}else{d.lerp(segmentMean[side+'Foot'].clone().multiplyScalar(d.length()),1-this.blend*(.25+.75*Math.max(0,-this.travelZ)));}aim(side+a,side+b,d);}
   for(const [a,b] of [['Shoulder','Arm'],['Arm','Forearm'],['Forearm','Hand']]){const d=direction(side+a,side+b);if(a==='Shoulder'){const delta=new T.Quaternion().setFromUnitVectors(shoulderMean[side],d.clone().normalize());d.set(side==='left'?-1:1,0,0).applyQuaternion(delta);}if(a!=='Shoulder'){d.z*=clamp(c.arms,.25,1.8);d.lerp(V((side==='left'?-1:1)*.04,-d.length(),-.025),1-this.blend);}aim(side+a,side+b,d);}
  }
  // Directional adaptation must not carry the swing foot across the other leg.
  // Fit the target to a same-side corridor, then solve both segments at their
  // original lengths. The soft bounds avoid a sharp change at the corridor edge.
  if(this.supportSpeed===undefined)this.supportSpeed=0;
  damp(this,'supportSpeed',speed,20,dt);
  const directionalStance=[];let contactDuty=1,stepPeriod=0;
  const before=pointsFromRig(this.rig),inverseHeading=heading.clone().invert();
  const softMax=(x,b)=>.5*(x+b+Math.sqrt((x-b)**2+.006**2));
  const softMin=(x,b)=>-.5*(-x-b+Math.sqrt((x-b)**2+.006**2));
  for(const side of ['left','right']){
    const sign=side==='left'?-1:1,foot=side+'Foot',shin=side+'Shin',thigh=side+'Thigh';
    const target=before[foot].clone().sub(input.p).applyQuaternion(inverseHeading);
    const localHip=before[thigh].clone().sub(input.p).applyQuaternion(inverseHeading);
    const forwardOffset=target.z-localHip.z;
    // Keep the captured lift and flexion, but place the ankle along actual travel.
    // An outward lane shift makes room for the full lateral excursion instead
    // of pinning the inward half of every step against the centre corridor.
    const legLength=this.proportions.upper+this.proportions.lower;
    const lateralOffset=forwardOffset*.36;
    const laneShift=sideways*legLength*.12*this.strideScale*this.blend;
    target.x=localHip.x+(target.x-localHip.x)*(1-.6*sideways)
      -lateralOffset*travelVector.x+sign*laneShift;
    target.z=localHip.z-forwardOffset*travelVector.z;
    target.y=localHip.y-legLength*.96+(target.y-localHip.y+legLength*.96)*(1-.5*sideways);
    const minimum=this.proportions.width*.12;
    const maximum=this.proportions.width*.5+legLength*.38;
    target.x=sign*softMin(softMax(sign*target.x,minimum),maximum);
    // Constant-speed support stroke: root motion cancels the foot's local
    // motion. Shorten contact time at speed instead of dragging a planted foot.
    const period=cycle.duration/Math.max(.01,phaseRate);
    const reach=legLength*(.24+.07*(1-sideways))*clamp(c.stride,.7,1.2);
    const duty=clamp(2*reach/Math.max(.001,this.supportSpeed*period),.12,.58);
    contactDuty=duty;stepPeriod=period;
    const q=(this.phase+(side==='left'?0:.5))%1;
    const inSupport=q<duty;
    directionalStance.push(inSupport);
    let stroke,lift=0,compression=0,contactPitch=0;
    const supportDistance=this.supportSpeed*period*duty;
    if(inSupport){
      stroke=supportDistance*.5-this.supportSpeed*period*q;
      const load=q/duty;
      // Load the knee after landing, then extend it before toe-off.
      // Zero slope at contact boundaries keeps this from becoming a body pop.
      const loading=T.MathUtils.smoothstep(load,0,.24);
      const unloading=T.MathUtils.smoothstep(load,.24,.88);
      compression=legLength*.035*loading*(1-unloading);
      contactPitch=T.MathUtils.lerp(.08,-.15,T.MathUtils.smoothstep(load,0,.22))
        -.25*T.MathUtils.smoothstep(load,.58,1);
    }
    else{
      const t=(q-duty)/(1-duty),h=t*t*(3-2*t);
      // Hermite recovery matches support velocity at lift-off and landing.
      const tangent=-this.supportSpeed*period*(1-duty);
      stroke=-supportDistance*.5+supportDistance*h+tangent*(2*t*t*t-3*t*t+t)*Math.exp(-t*(1-t)/.025);
      lift=legLength*.11*Math.sin(Math.PI*t)**2;
      contactPitch=T.MathUtils.lerp(-.40,.08,T.MathUtils.smoothstep(t,0,.8));
    }
    const procedural=V(sign*(this.proportions.width*.5+sideways*(reach+.05-this.proportions.width*.5))
      +travelVector.x*stroke,localHip.y-legLength*.88+lift+compression,travelVector.z*stroke);
    target.lerp(procedural,directionalWeight*this.blend);
    target.applyQuaternion(heading).add(input.p);
    const hip=before[thigh];
    // Knee flexion follows anatomical forward, not the movement vector.
    const pole=V(sign*.12,0,-1).applyQuaternion(heading).add(hip);
    const knee=solveKnee(hip,target,pole,this.proportions.upper,this.proportions.lower);
    aim(thigh,shin,knee.clone().sub(hip).applyQuaternion(inverseHeading));
    aim(shin,foot,target.clone().sub(bones[shin].getWorldPosition(V())).applyQuaternion(inverseHeading));
    const originalToe=before[side+'Toe'].clone().sub(before[foot]).applyQuaternion(inverseHeading);
    const contactToe=segmentMean[foot].clone();contactToe.y=0;contactToe.normalize().multiplyScalar(Math.cos(contactPitch));contactToe.y=Math.sin(contactPitch);
    originalToe.normalize().lerp(contactToe,directionalWeight*this.blend).normalize();
    aim(foot,side+'Toe',originalToe);
  }
  let points=pointsFromRig(this.rig);
  // Place the lowest ankle/toe on the common plane without stretching segments.
  const low=Math.min(points.leftFoot.y-input.p.y-.045,points.rightFoot.y-input.p.y-.045,points.leftToe.y-input.p.y-.02,points.rightToe.y-input.p.y-.02);
  // The old floor normalization erased airborne clearance between short
  // directional contacts, making recovery feet scrape along the floor.
  const halfPhase=this.phase%.5,flightDuration=Math.max(0,.5-contactDuty)*stepPeriod;
  const flightT=halfPhase>contactDuty?(halfPhase-contactDuty)*stepPeriod:0;
  const flightLift=directionalWeight*this.blend*Math.min(.04,4.905*flightT*Math.max(0,flightDuration-flightT));
  bones.hips.position.y=-low+flightLift;root.updateMatrixWorld(true);points=pointsFromRig(this.rig);
  const rotations=Object.fromEntries(Object.entries(bones).map(([n,b])=>[n,b.getWorldQuaternion(new T.Quaternion()).toArray()]));
  return {points,rotations,flightLift,contactWeight:directionalWeight*this.blend,fitFallout:true,phase:this.phase,stance:['left','right'].map((s,index)=>directionalWeight>.95&&this.blend>.95?directionalStance[index]:Math.min(points[s+'Foot'].y-input.p.y-.045,points[s+'Toe'].y-input.p.y-.02)<.035),clamps:0};
 }
}

