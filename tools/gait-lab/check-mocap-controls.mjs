import {MocapGait} from './mocap-gait.js';import {V} from './rig.js';
const p={upper:.45665,lower:.41517,width:.19944};function run(settings){const g=new MocapGait(p,{},settings);let pose;for(let i=0;i<180;i++)pose=g.update({p:V(),v:V(0,0,-1.47),yaw:0,yawRate:0},1/60);return pose.points;}
const base=run({});for(const [k,v] of Object.entries({tempo:1.2,stride:.8,arms:1.5,weight:0})){const changed=run({[k]:v});const difference=Math.max(...Object.keys(base).map(n=>base[n].distanceTo(changed[n])));if(difference<1e-5)throw Error(k+' has no effect');console.log(k,difference.toFixed(4));}
