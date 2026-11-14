import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {PoseGait,ReferenceGait,makeScenario,sampleRecording,replaceTunedPose,snapshot} from './motion.js';
import {resolveTuning,controls} from './tuning.js';
import {defaultConfig} from './vendor/locomotion/index.ts';
import {FalloutRig,FALLOUT_NAMES} from './fallout-rig.js';
import {originalArmSettings,armReferenceKeys} from './arm-tuning.js';
import {measureArms,matchRecordedArms} from './arm-match.js';
const recordings=JSON.parse(fs.readFileSync(new URL('./public/recordings.json',import.meta.url)));
const proportions=recordings[0].proportions;
const sides=['left','right'];
test('original arm match restores upper arms and forearms without altering the walking preset',()=>{
  const before=resolveTuning({basic:{stride:.7,armSwing:2,looseness:2}});
  const after=resolveTuning({basic:{stride:.7,armSwing:2,looseness:2},overrides:originalArmSettings()});
  for(const key of armReferenceKeys)assert.equal(after[key],defaultConfig[key],key);
  assert.equal(after.stepFrequency,before.stepFrequency);assert.equal(after.stepLength,before.stepLength);
  const edited=resolveTuning({overrides:{...originalArmSettings(),armSwing:35}});
  assert.equal(edited.elbowBend,defaultConfig.elbowBend);assert.equal(edited.forearmFrequency,defaultConfig.forearmFrequency);
});
test('clip match measures upper-arm angles and elbow bend, excludes armed clips, and preserves recording',()=>{
  const p=(x,y,z)=>({p:[x,y,z]});
  const frame={yaw:0,poses:{leftArm:p(0,0,0),leftForearm:p(0,-1,0),leftHand:p(0,-1,-1)}};
  const m=measureArms(frame)[0];assert.ok(Math.abs(m.pitch)<1e-8);assert.ok(Math.abs(m.bend-90)<1e-8);
  const rec=recordings.find(r=>r.fullPose),before=JSON.stringify(rec);
  const match=matchRecordedArms(rec,defaultConfig);resolveTuning({overrides:match.values});
  assert.ok(Object.keys(match.summary).length);assert.equal(JSON.stringify(rec),before);
  assert.throws(()=>matchRecordedArms({...rec,frames:rec.frames.map(f=>({...f,armed:true}))},defaultConfig));
});
test('comparison uses the captured Fallout hierarchy and preserves every bone length',()=>{
  const recording=recordings.find(r=>r.fullPose),frame=recording.frames[0],rig=new FalloutRig(frame);
  assert.equal(rig.bones.spine.parent,rig.bones.nonAccum);
  assert.equal(rig.bones.hips.parent,rig.bones.nonAccum);
  assert.equal(rig.bones.leftShoulder.parent,rig.bones.neck);
  assert.equal(rig.bones.head.parent,rig.bones.neck1);
  rig.root.position.fromArray(frame.p);rig.root.rotation.y=-frame.yaw;rig.root.updateMatrixWorld(true);
  for(const [key,name] of Object.entries(FALLOUT_NAMES)){
    const raw=frame.bones.find(b=>b.name===name);
    const expected=raw.world.p.map((v,i)=>v+frame.p[i]);
    assert.ok(rig.position(key).toArray().every((v,i)=>Math.abs(v-expected[i])<1e-6),key+' reconstructs capture');
  }
  const lengths=rig.all.map(b=>b.getWorldPosition(rig.root.position.clone()).distanceTo(b.parent.getWorldPosition(rig.root.position.clone())));
  const saved=JSON.stringify(frame),motion=makeScenario('turn',5),gait=new ReferenceGait(recording.proportions,motion.sample(0));
  for(let n=0;n<300;n++){
    const input=motion.sample(n/60),source=gait.update(input,1/60),before=JSON.stringify(snapshot(source.points));
    const out=rig.update(source,input);
    assert.equal(JSON.stringify(snapshot(source.points)),before,'display retarget cannot alter source motion');
    for(let i=1;i<rig.all.length;i++){
      const bone=rig.all[i],length=bone.getWorldPosition(rig.root.position.clone()).distanceTo(bone.parent.getWorldPosition(rig.root.position.clone()));
      assert.ok(Math.abs(length-lengths[i])<1e-5,bone.name+' preserves measured length');
    }
    assert.ok(Object.values(out.points).every(p=>p.toArray().every(Number.isFinite)));
  }
  assert.equal(JSON.stringify(frame),saved,'recorded clip remains untouched');
});
test('walk step speed increases cadence without changing root speed or running settings',()=>{
  const slow=resolveTuning({basic:{walkStepSpeed:.8}}),fast=resolveTuning({basic:{walkStepSpeed:1.4}});
  assert.equal(slow.runStepFrequency,fast.runStepFrequency);assert.equal(slow.walkSpeed,fast.walkSpeed);
  const motion=makeScenario('walk',12);
  const count=config=>{const gait=new ReferenceGait(proportions,motion.sample(0),1,config,true);let previous=true,steps=0;
    for(let n=0;n<720;n++){const input=motion.sample(n/60),out=gait.update(input,1/60);if(n>120&&out.stance[0]&&!previous)steps++;previous=out.stance[0];assert.ok(gait.rig.root.position.distanceTo(input.p)<1e-7);}return steps;};
  assert.ok(count(fast)>count(slow),'faster setting produces more actual footfalls');
});
test('early foot release reduces saved-preset drops without moving the root or planted contacts',()=>{
  const settings=JSON.parse(fs.readFileSync(new URL('./preferred-settings.json',import.meta.url)));
  const rec=recordings.find(r=>r.fullPose);
  const motions=['walk','start-stop','turn','backward','strafe','run'].map(name=>({name,...makeScenario(name)}));
  motions.push({name:'capture',duration:rec.duration,sample:t=>sampleRecording(rec,t)});
  for(const motion of motions){
    const p=rec.proportions,gait=new ReferenceGait(p,motion.sample(0),1,resolveTuning(settings),true);
    let lastHeight,maxDrop=0;
    for(let n=0;n<motion.duration*60;n++){
      const input=motion.sample(n/60),controller=gait.human.locomotion;
      const contacts=Object.fromEntries(sides.map(s=>[s,controller.feet[s].planted.clone()]));
      const steps=Object.fromEntries(sides.map(s=>[s,controller.feet[s].steps]));
      const out=gait.update(input,1/60);validate(out,p);
      assert.ok(gait.rig.root.position.distanceTo(input.p)<1e-7);
      for(const side of sides)if(controller.feet[side].steps===steps[side]&&controller.gait.mode==='walk'){
        assert.ok(controller.feet[side].planted.distanceTo(contacts[side])<1e-7,'no sliding of planted anchors');
      }
      if(lastHeight!==undefined)maxDrop=Math.max(maxDrop,lastHeight-out.points.hips.y);
      lastHeight=out.points.hips.y;
    }
    assert.ok(maxDrop<(motion.name==='capture'?.065:.04),motion.name+' drop '+maxDrop);
    assert.ok(gait.releaseDiagnostics.assistedFrames>0);
  }
});
test('every simple control changes generated motion while reference and recording remain untouched',()=>{
  const motion=makeScenario('walk',4),record=recordings.find(r=>r.fullPose);
  const originalRecord=JSON.stringify(record);
  for(const control of controls){
    const reference=new ReferenceGait(proportions,motion.sample(0));
    const tuned=new ReferenceGait(proportions,motion.sample(0),1,resolveTuning({basic:{[control.name]:control.min}}));
    let maxDelta=0;
    for(let n=0;n<240;n++){
      const input=motion.sample(n/60),original=reference.update(input,1/60),changed=tuned.update(input,1/60);
      const captured=sampleRecording(record,Math.min(n/60,record.duration));
      const frame={a:original,b:{points:snapshot(original.points)},c:snapshot(captured.recorded),rotations:captured.rotations,time:n/60};
      const before=JSON.stringify(frame),after=replaceTunedPose(frame,changed);
      assert.equal(after.b,frame.b);assert.equal(after.c,frame.c);assert.equal(after.rotations,frame.rotations);
      assert.equal(JSON.stringify(frame),before);
      for(const key of Object.keys(original.points))maxDelta=Math.max(maxDelta,original.points[key].distanceTo(changed.points[key]));
    }
    assert.ok(maxDelta>.001,control.name+' must visibly move bones');
  }
  assert.equal(JSON.stringify(record),originalRecord);
});
test('reset restores defaults and advanced overrides are validated',()=>{
  assert.deepEqual(resolveTuning(),defaultConfig);
  const settings={basic:{stride:.85,armSwing:.5},overrides:{stepWidth:.15}};
  assert.deepEqual(resolveTuning(JSON.parse(JSON.stringify(settings))),resolveTuning(settings));
  assert.equal(resolveTuning(settings).stepWidth,.15);
  assert.throws(()=>resolveTuning({overrides:{stepFrequency:0}}));
  assert.throws(()=>resolveTuning({overrides:{unknown:1}}));
  assert.throws(()=>resolveTuning({basic:{stride:0}}));
});
test('simple tuning endpoints preserve finite geometry and recorded root',()=>{
  const motion=makeScenario('turn',5);
  for(const c of controls)for(const value of [c.min,c.max]){
    const config=resolveTuning({basic:{[c.name]:value}});
    const gait=new ReferenceGait(proportions,motion.sample(0),1,config);
    for(let n=0;n<300;n++){
      const input=motion.sample(n/60);validate(gait.update(input,1/60),proportions);
      assert.ok(gait.rig.root.position.distanceTo(input.p)<1e-7);
    }
  }
});
test('shorter reference strides produce shorter steps at the same travel speed',()=> {
  const motion=makeScenario('walk',12);
  const measure=scale=>{
    const gait=new ReferenceGait(proportions,motion.sample(0),scale);
    let previous=true,lastFoot=null;const distances=[];
    for(let n=0;n<720;n++){
      const input=motion.sample(n/60),out=gait.update(input,1/60);
      validate(out,proportions);
      assert.ok(gait.rig.root.position.distanceTo(input.p)<1e-7);
      if(n>120&&out.stance[0]&&!previous){
        const foot=out.points.leftFoot.clone();
        if(lastFoot)distances.push(foot.distanceTo(lastFoot));
        lastFoot=foot;
      }
      previous=out.stance[0];
    }
    assert.ok(distances.length>3);
    return {count:distances.length,mean:distances.reduce((a,b)=>a+b,0)/distances.length};
  };
  const original=measure(1),shorter=measure(.85);
  assert.ok(shorter.count>original.count,'shorter strides increase cadence');
  assert.ok(shorter.mean<original.mean*.95,'measured touchdown spacing decreases');
});
function validate(out,p) {
  for(const value of Object.values(out.points))assert.ok(value.toArray().every(Number.isFinite));
  for(const side of sides) {
    const h=out.points[side+'Thigh'],k=out.points[side+'Shin'],a=out.points[side+'Foot'];
    assert.ok(Math.abs(h.distanceTo(k)-p.upper)<.002,'thigh length preserved');
    assert.ok(Math.abs(k.distanceTo(a)-p.lower)<.002,'shin length preserved');
  }
}
for(const scenario of ['walk','start-stop','turn','backward','strafe','run'])test(scenario+' preserves geometry and prescribed root',()=> {
  const motion=makeScenario(scenario,8),a=new PoseGait(proportions,motion.sample(0)),b=new ReferenceGait(proportions,motion.sample(0));
  assert.deepEqual(b.warnings,[]);
  let flight=false,doubleSupport=false;
  for(let n=0;n<8*60;n++) {
    const input=motion.sample(n/60),oa=a.update(input,1/60),ob=b.update(input,1/60);
    validate(oa,proportions);validate(ob,proportions);
    assert.ok(b.rig.root.position.distanceTo(input.p)<1e-7,'reference cannot silently alter the input path');
    if(n>120){flight||=!ob.stance[0]&&!ob.stance[1];doubleSupport||=ob.stance[0]&&ob.stance[1];}
  }
  if(scenario==='walk')assert.ok(doubleSupport,'walking has double support');
  if(scenario==='run')assert.ok(flight,'running has flight');
});
test('actual recorded trajectory replay stays finite and identical at the root',()=> {
  for(const rec of recordings){
    const p=rec.proportions,a=new PoseGait(p,sampleRecording(rec,0)),b=new ReferenceGait(p,sampleRecording(rec,0));
    for(let n=0;n<rec.duration*60;n++) {
      const input=sampleRecording(rec,n/60);validate(a.update(input,1/60),p);validate(b.update(input,1/60),p);
      assert.ok(b.rig.root.position.distanceTo(input.p)<1e-7);
    }
  }
});
test('replaying twice is deterministic',()=> {
  const motion=makeScenario('turn',5);
  const run=()=>{const a=new PoseGait(proportions,motion.sample(0)),b=new ReferenceGait(proportions,motion.sample(0));let out;
    for(let n=0;n<300;n++){const i=motion.sample(n/60);out=[a.update(i,1/60).points.leftFoot.toArray(),b.update(i,1/60).points.leftFoot.toArray()];}return out;};
  assert.deepEqual(run(),run());
});
