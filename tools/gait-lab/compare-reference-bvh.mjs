import fs from 'node:fs';import * as T from 'three';import {BVHLoader} from 'three/addons/loaders/BVHLoader.js';
const base='out/reference-comparison',csv=fs.readFileSync(base+'/100style/Frame_Cuts.csv','utf8').trim().split(/\r?\n/),headers=csv[0].split(','),cuts=Object.fromEntries(csv.find(x=>x.startsWith('Neutral,')).split(',').map((x,i)=>[headers[i],x]));let report=[],clips=[];
for(const kind of ['FW','BW','SW','SR','FR','BR','ID','TR1']){
 const raw=fs.readFileSync(base+'/100style/Neutral_'+kind+'.bvh','utf8'),data=new BVHLoader().parse(raw),root=data.skeleton.bones[0],bones=data.skeleton.bones,mixer=new T.AnimationMixer(root);mixer.clipAction(data.clip).play();const start=(+cuts[kind+'_START']+60)/60,end=Math.min(+cuts[kind+'_STOP']/60,start+8),frames=[];
 for(let t=start;t<end;t+=1/60){mixer.setTime(t);root.updateMatrixWorld(true);frames.push({t:t-start,p:bones.map(b=>b.getWorldPosition(new T.Vector3()).multiplyScalar(.01).toArray())});}
 const idx=n=>bones.findIndex(b=>b.name===n),hip=idx('Hips'),left=idx('LeftAnkle'),right=idx('RightAnkle');const speeds=[],spans=[];
 for(let i=6;i<frames.length;i++){const a=frames[i-6].p[hip],b=frames[i].p[hip];speeds.push(Math.hypot(b[0]-a[0],b[2]-a[2])*10);const l=frames[i].p[left],r=frames[i].p[right];spans.push(Math.hypot(l[0]-r[0],l[2]-r[2]));}
 const quant=(a,q)=>a.toSorted((a,b)=>a-b)[Math.floor(q*(a.length-1))];report.push({kind,startSeconds:start,duration:end-start,medianSpeedMps:quant(speeds,.5),speedP10:quant(speeds,.1),speedP90:quant(speeds,.9),medianAnkleSeparation:quant(spans,.5)});
 clips.push({id:'100style-'+kind,label:'100STYLE Neutral '+kind,source:'Human motion capture, original skeleton; centimeters converted to meters',names:bones.map(b=>b.name),parents:bones.map(b=>bones.indexOf(b.parent)),frames});
}
fs.writeFileSync(base+'/100style-clips.json',JSON.stringify(clips));fs.writeFileSync(base+'/100style-metrics.json',JSON.stringify(report,null,2));console.log(report);
