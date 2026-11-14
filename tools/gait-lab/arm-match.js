import * as T from 'three';
import {armReferenceKeys,armControls} from './arm-tuning.js';
const quantile=(a,q)=>{const s=[...a].sort((a,b)=>a-b),p=(s.length-1)*q,i=Math.floor(p);return s[i]+(s[Math.min(i+1,s.length-1)]-s[i])*(p-i);};
export function measureArms(frame){
  const results=[],heading=new T.Quaternion().setFromAxisAngle(new T.Vector3(0,1,0),frame.yaw);
  for(const side of ['left','right']){
    const poses=frame.poses,upper=poses?.[side+'Arm']?.p,elbow=poses?.[side+'Forearm']?.p,hand=poses?.[side+'Hand']?.p;
    if(!upper||!elbow||!hand)continue;
    const u=new T.Vector3().fromArray(elbow).sub(new T.Vector3().fromArray(upper));
    const f=new T.Vector3().fromArray(hand).sub(new T.Vector3().fromArray(elbow));
    if(u.length()<.05||f.length()<.05)continue;
    const bend=u.angleTo(f)*180/Math.PI;u.applyQuaternion(heading).normalize();
    results.push({pitch:Math.atan2(-u.z,-u.y)*180/Math.PI,spread:Math.atan2(Math.abs(u.x),Math.hypot(u.y,u.z))*180/Math.PI,bend});
  }
  return results;
}
export function matchRecordedArms(recording,currentConfig){
  if(!recording?.fullPose)throw new Error('Select a full-pose game recording to match its arms.');
  const groups={idle:[],walk:[],run:[]};
  for(const frame of recording.frames){
    if(frame.armed||frame.grounded===false)continue;
    const speed=Math.hypot(frame.velocity[0],frame.velocity[2]);
    const mode=speed<.15?'idle':speed<1.7?'walk':speed>2.3?'run':null;
    if(mode)groups[mode].push(...measureArms(frame));
  }
  const values=Object.fromEntries(armReferenceKeys.map(k=>[k,currentConfig[k]])),matched=[];
  const summary={};
  for(const [mode,measurements] of Object.entries(groups)){
    if(measurements.length<12)continue;
    const pitches=measurements.map(m=>m.pitch),spreads=measurements.map(m=>m.spread),bends=measurements.map(m=>m.bend);
    const pitch=quantile(pitches,.5),swing=(quantile(pitches,.9)-quantile(pitches,.1))/2;
    const spread=quantile(spreads,.5),bend=quantile(bends,.1),extra=quantile(bends,.9)-bend;
    if(mode==='idle'){values.idleArmForward=pitch;values.idleArmAbduction=spread;values.idleElbowBend=bend;}
    if(mode==='walk'){values.armForward=pitch;values.armSwing=swing;values.armAbduction=spread;values.elbowBend=bend;values.elbowSwingBend=extra;}
    if(mode==='run'){values.runArmSwing=swing;values.runArmAbduction=spread;values.runElbowBend=bend;values.runElbowSwingBend=extra;}
    summary[mode]={samples:measurements.length,pitch,swing,spread,bend,extra};matched.push(mode);
  }
  if(!matched.length)throw new Error('Not enough unarmed, grounded arm samples in this clip.');
  for(const [key,,min,max] of armControls)values[key]=T.MathUtils.clamp(values[key],min,max);
  values.idleArmForward=T.MathUtils.clamp(values.idleArmForward,-40,50);values.idleArmAbduction=T.MathUtils.clamp(values.idleArmAbduction,0,45);values.idleElbowBend=T.MathUtils.clamp(values.idleElbowBend,0,120);
  return {values,label:`Approximate clip C match: ${recording.id} (${matched.join(', ')}). Pose and swing range; not frame-exact timing.`,summary};
}
