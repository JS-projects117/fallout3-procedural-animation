import assert from 'node:assert/strict';import fs from 'node:fs';import {MocapGait} from './mocap-gait.js';import {V} from './rig.js';
const p={upper:.45665,lower:.41517,width:.19944};let maxJump=0,minFacing=1,minSpan=1;const rows=[];
for(const yaw of [0,.8,2.4]){const g=new MocapGait(p,{},{});let prev;
 for(let i=0;i<960;i++){const angle=i/960*Math.PI*4,v=V(Math.sin(angle)*2.5,0,-Math.cos(angle)*2.5).applyAxisAngle(V(0,1,0),-yaw),o=g.update({p:V(),v,yaw},1/60);
 if(prev&&i>120)for(const s of ['left','right'])maxJump=Math.max(maxJump,o.points[s+'Foot'].distanceTo(prev.points[s+'Foot']));
 const local=key=>o.points[key].clone().applyAxisAngle(V(0,1,0),yaw);
 minSpan=Math.min(minSpan,local('rightFoot').x-local('leftFoot').x);
 if(i>120&&Math.cos(angle)<.15)for(const s of ['left','right']){const d=local(s+'Toe').sub(local(s+'Foot'));minFacing=Math.min(minFacing,-d.z/Math.hypot(d.x,d.z));}
 if(prev)assert((o.phase-prev.phase+1)%1<.08,'Phase reversed at a diagonal');prev=o;
 }
}
console.log({maxJump,minSpan,minFacing});
assert(maxJump<.09,'Foot snapped during continuous direction sweep');assert(minSpan>.025,'Feet crossed');assert(minFacing>.8,'Non-forward movement turned feet away from body');
const result={maxFootFrameDisplacement:maxJump,minFootSeparation:minSpan,minFacingCosine:minFacing};fs.writeFileSync('out/directional-sweep-review.json',JSON.stringify(result,null,2));console.log(result);
