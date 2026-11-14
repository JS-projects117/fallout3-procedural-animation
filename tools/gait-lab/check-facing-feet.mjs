import assert from 'node:assert/strict';import {MocapGait} from './mocap-gait.js';import {V} from './rig.js';
const p={upper:.45665,lower:.41517,width:.19944};let max=0;
for(const yaw of [0,.8,2.4])for(const angle of [-Math.PI/2,-Math.PI/4,Math.PI/4,Math.PI/2]){
 const forward=new MocapGait(p,{},{}),other=new MocapGait(p,{},{});
 for(let i=0;i<180;i++){
  const input=a=>({p:V(),v:V(Math.sin(a)*1.25,0,-Math.cos(a)*1.25).applyAxisAngle(V(0,1,0),-yaw),yaw,yawRate:0});
  const a=forward.update(input(-angle),1/60),b=other.update(input(angle),1/60);
  for(const side of ['left','right']){const da=a.points[side+'Toe'].clone().sub(a.points[side+'Foot']).normalize(),db=b.points[side+'Toe'].clone().sub(b.points[side+'Foot']).normalize();const error=da.distanceTo(db);max=Math.max(max,error);assert(error<1e-8,'Travel direction rotated the foot');}
 }
}
console.log('Foot orientation symmetric for left/right travel at three body headings. Max vector error:',max);
