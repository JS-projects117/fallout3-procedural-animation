import fs from 'node:fs';
import {MocapGait} from './mocap-gait.js';
import {FalloutRig} from './fallout-rig.js';
import {makeScenario} from './motion.js';
const r=JSON.parse(fs.readFileSync(new URL('public/recordings.json',import.meta.url))).find(r=>r.id==='full-19908-0');
for(const name of ['walk','turn','start-stop','backward','strafe']){
 const s=makeScenario(name),g=new MocapGait(r.proportions,{},{}),rig=new FalloutRig(r.frames[0]);
 for(let i=0;i<720;i++){
  const input=s.sample(i/60);rig.update(g.update(input,1/60),input);
  if(rig.all.some(b=>b.matrixWorld.elements.some(x=>!Number.isFinite(x))))throw Error(name+' invalid pose');
 }console.log(name+' 720 valid frames');
}
