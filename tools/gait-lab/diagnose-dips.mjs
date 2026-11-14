import fs from 'node:fs';
import {ReferenceGait,makeScenario,sampleRecording} from './motion.js';
import {resolveTuning} from './tuning.js';

// Usage: node diagnose-dips.mjs settings.json output.json [--reach-release]
const settings=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
const recordings=JSON.parse(fs.readFileSync(new URL('./public/recordings.json',import.meta.url)));
const results=[];
for(const name of ['walk','start-stop','turn','backward','strafe','run',...recordings.map(r=>r.id)]){
  const recording=recordings.find(r=>r.id===name);
  const motion=recording?{duration:recording.duration,sample:t=>sampleRecording(recording,t)}:makeScenario(name);
  for(const preset of ['original','saved']){
    const gait=new ReferenceGait(recording?.proportions||recordings[0].proportions,motion.sample(0),1,preset==='saved'?resolveTuning(settings):{},process.argv.includes('--reach-release')&&(!recording||recording.fullPose));
    const pelvis=gait.human.locomotion.pelvis,update=pelvis.update.bind(pelvis);
    let reach,previous,first,worst={dropMetres:0};
    pelvis.update=(ankles,shift,m)=>{
      reach={ankles:Object.fromEntries(Object.entries(ankles).map(([k,v])=>[k,v.toArray()])),weights:{...m.reachWeights},maxReach:m.maxReach};
      update(ankles,shift,m);
    };
    for(let n=0;n<motion.duration*60;n++){
      const input=motion.sample(n/60),pose=gait.update(input,1/60),height=pose.points.hips.y;
      first??=height;
      if(previous!==undefined&&previous-height>worst.dropMetres)worst={dropMetres:previous-height,time:n/60,height,speed:input.v.length(),root:input.p.toArray(),reach};
      previous=height;
    }
    results.push({scenario:name,preset,worst,loopHeightJump:first-previous});
  }
}
fs.writeFileSync(process.argv[3],JSON.stringify({settings,rateHz:60,results},null,2));
console.log('Wrote',results.length,'comparisons to',process.argv[3]);
