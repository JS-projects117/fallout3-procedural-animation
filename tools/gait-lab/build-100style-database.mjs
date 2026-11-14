import fs from 'node:fs';import * as T from 'three';import {BVHLoader} from 'three/addons/loaders/BVHLoader.js';
const out='out/distributable-trials/100style/resources';fs.mkdirSync(out,{recursive:true});
const base='out/reference-comparison/100style',lines=fs.readFileSync(base+'/Frame_Cuts.csv','utf8').trim().split(/\r?\n/),headers=lines[0].split(','),cuts=Object.fromEntries(lines.find(x=>x.startsWith('Neutral,')).split(',').map((x,i)=>[headers[i],+x]));
const names=['Entity','Hips','LeftHip','LeftKnee','LeftAnkle','LeftToe','RightHip','RightKnee','RightAnkle','RightToe','Chest','Chest2','Chest4','Neck','Head','LeftCollar','LeftShoulder','LeftElbow','LeftWrist','RightCollar','RightShoulder','RightElbow','RightWrist'];
const parents=[-1,0,1,2,3,4,1,6,7,8,1,10,11,12,13,12,15,16,17,12,19,20,21];
const allP=[],allQ=[],allV=[],allA=[],allC=[],starts=[],stops=[],report=[];const vec=()=>new T.Vector3();
for(const kind of ['ID','FW','BW','SW','FR','BR','SR','TR1']){
 const parsed=new BVHLoader().parse(fs.readFileSync(`${base}/Neutral_${kind}.bvh`,'utf8')),root=parsed.skeleton.bones[0],lookup=Object.fromEntries(parsed.skeleton.bones.map(b=>[b.name,b])),mix=new T.AnimationMixer(root);mix.clipAction(parsed.clip).play();
 const world=[],rotations=[];for(let i=cuts[kind+'_START']+60;i<cuts[kind+'_STOP']-60;i++){
  mix.setTime(i/60);root.updateMatrixWorld(true);world.push(names.map((n,j)=>j?lookup[n].getWorldPosition(vec()).multiplyScalar(.01):vec()));rotations.push(names.map((n,j)=>j?lookup[n].getWorldQuaternion(new T.Quaternion()):new T.Quaternion()));
 }
 const facing=world[0][5].clone().sub(world[0][4]).add(world[0][9].clone().sub(world[0][8]));facing.y=0;facing.normalize().applyQuaternion(rotations[0][1].clone().invert());
 const count=world.length,P=[],Q=[],V=[],A=[],C=[];
 for(let i=0;i<count;i++){
  const p=world[i],q=rotations[i],forward=facing.clone().applyQuaternion(q[1]);forward.y=0;forward.normalize();p[0].copy(p[12]);p[0].y=0;q[0].setFromUnitVectors(new T.Vector3(0,0,1),forward);
 }
 // Smooth the extracted root only; keep the captured whole-body movement.
 const roots=world.map(p=>p[0].clone()),forwards=rotations.map(q=>new T.Vector3(0,0,1).applyQuaternion(q[0]));
 for(let i=0;i<count;i++){
  const avg=vec(),dir=vec();let n=0;for(let j=Math.max(0,i-15);j<=Math.min(count-1,i+15);j++){avg.add(roots[j]);dir.add(forwards[j]);n++}world[i][0].copy(avg.divideScalar(n));rotations[i][0].setFromUnitVectors(new T.Vector3(0,0,1),dir.normalize());
  P.push(world[i].map((p,j)=>j?p.clone().sub(world[i][parents[j]]).applyQuaternion(rotations[i][parents[j]].clone().invert()):p.clone()));
  Q.push(rotations[i].map((q,j)=>j?rotations[i][parents[j]].clone().invert().multiply(q):q.clone()));
 }
 const log=q=>{if(q.w<0)q.set(-q.x,-q.y,-q.z,-q.w);const s=Math.hypot(q.x,q.y,q.z);return s<1e-8?vec():new T.Vector3(q.x,q.y,q.z).multiplyScalar(2*Math.atan2(s,q.w)/s)};
 for(let i=0;i<count;i++){
  const a=Math.max(0,i-1),b=Math.min(count-1,i+1),rate=60/(b-a);V.push(P[i].map((p,j)=>P[b][j].clone().sub(P[a][j]).multiplyScalar(rate)));A.push(Q[i].map((q,j)=>log(Q[b][j].clone().multiply(Q[a][j].clone().invert())).multiplyScalar(rate)));
  C.push([5,9].map(j=>world[b][j].distanceTo(world[a][j])*rate<.15));
 }
 starts.push(allP.length);allP.push(...P);allQ.push(...Q);allV.push(...V);allA.push(...A);allC.push(...C);stops.push(allP.length);report.push({kind,frames:count});
}
const chunks=[];function array(values,shape,type='float'){const h=Buffer.alloc(shape.length*4);shape.forEach((n,i)=>h.writeInt32LE(n,i*4));chunks.push(h);const b=Buffer.alloc(values.length*(type==='bool'?1:4));values.forEach((v,i)=>type==='float'?b.writeFloatLE(v,i*4):type==='int'?b.writeInt32LE(v,i*4):b.writeUInt8(v?1:0,i));chunks.push(b)}
const flatten=x=>x.flatMap(row=>row.flatMap(v=>v.toArray()));array(flatten(allP),[allP.length,23]);array(flatten(allV),[allP.length,23]);array(allQ.flatMap(row=>row.flatMap(q=>[q.w,q.x,q.y,q.z])),[allP.length,23]);array(flatten(allA),[allP.length,23]);array(parents,[23],'int');array(starts,[starts.length],'int');array(stops,[stops.length],'int');array(allC.flat(),[allP.length,2],'bool');fs.writeFileSync(out+'/database.bin',Buffer.concat(chunks));fs.writeFileSync(out+'/provenance.json',JSON.stringify({source:'100STYLE Neutral original BVH',license:'CC BY 4.0',credit:'The 100STYLE Dataset - Ian Mason',changes:'Trimmed T-poses; converted cm to m; mapped 23-joint hierarchy; added smoothed trajectory root, velocities and foot-contact labels',clips:report},null,2));console.log(report);
