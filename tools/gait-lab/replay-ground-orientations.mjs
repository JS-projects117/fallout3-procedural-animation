import fs from 'node:fs';import * as T from 'three';import {FalloutRig} from './fallout-rig.js';import {BONE_NAMES} from './game-bridge.mjs';import {V} from './rig.js';
const pid=process.env.FPA_REVIEW_PID||'9844',dir=process.env.LOCALAPPDATA+'/FalloutProceduralAnimation/';
const gs=fs.readFileSync(dir+'ground-feet-'+pid+'.jsonl','utf8').trim().split('\n').map(JSON.parse);const first=JSON.parse(fs.readFileSync(dir+'full-pose-'+pid+'.jsonl','utf8').split('\n')[0]);const rig=new FalloutRig(first);
const result=gs.map(g=>{const points=Object.fromEntries(BONE_NAMES.map((n,i)=>[n,V().fromArray(g.joints[i].requested)]));rig.update({points,fitFallout:true},{p:V().fromArray(g.root),yaw:g.yaw});return ['leftFoot','rightFoot'].map(n=>rig.bones[n].getWorldQuaternion(new T.Quaternion()).toArray());});
fs.writeFileSync('out/mesh-review/candidate-foot-rotations.json',JSON.stringify(result));
