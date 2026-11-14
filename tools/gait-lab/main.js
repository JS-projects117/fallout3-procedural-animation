import {MocapGait} from './mocap-gait.js';
import {installReachRelease as installBaseline} from './baseline-reach-release.js';
import {setupTuning,resolveTuning} from './tuning.js';
import {matchRecordedArms} from './arm-match.js';
import {FalloutRig} from './fallout-rig.js';
import * as T from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {Mannequin,V} from './rig.js';
import {ReferenceGait,sampleRecording,makeScenario,snapshot,restorePoints,clamp,replaceTunedPose} from './motion.js';

const $=id=>document.getElementById(id),views=[],colors=[0x6edac3,0x82bfff,0xe7bc79,0xd7a2f1];
let cache=[],playing=true,t=0,rate=1,duration=12,last=0,generation=0,recordings=[],proportions,activeRecording=null,baselineSettings;
const dt=1/60;
const getTuning=setupTuning(()=>{if(recordings.length)compile(true).catch(error);},settings=>matchRecordedArms(activeRecording,resolveTuning(settings)));
for(const [i,id] of ['a','b','c','d'].entries()) {
  const container=$('view-'+id),renderer=new T.WebGLRenderer({antialias:true,alpha:false});
  renderer.setPixelRatio(Math.min(devicePixelRatio,2));container.appendChild(renderer.domElement);
  renderer.setClearColor(0x111e2c);renderer.outputColorSpace=T.SRGBColorSpace;
  const scene=new T.Scene(),camera=new T.PerspectiveCamera(35,1,.01,100);
  scene.add(new T.HemisphereLight(0xd7ecff,0x182434,2.5));const light=new T.DirectionalLight(0xffffff,3);light.position.set(3,5,2);scene.add(light);
  const ground=new T.Mesh(new T.PlaneGeometry(100,100),new T.MeshStandardMaterial({color:0x17293b,roughness:1}));ground.rotation.x=-Math.PI/2;ground.position.y=-.04;scene.add(ground);
  const grid=new T.GridHelper(30,60,0x416079,0x263d52);grid.position.y=-.035;scene.add(grid);
  const actor=new Mannequin(scene,colors[i]);
  const controls=new OrbitControls(camera,renderer.domElement);controls.target.set(0,.83,0);controls.enablePan=false;controls.minDistance=1.5;controls.maxDistance=8;
  controls.addEventListener('change',()=>{for(const view of views)if(view.camera!==camera){view.camera.position.copy(camera.position);view.camera.quaternion.copy(camera.quaternion);view.controls.target.copy(controls.target);}});
  views.push({container,renderer,scene,camera,actor,controls,grid});
}
function cameraPreset() {
  const positions={three:[2.4,1.55,3.3],side:[3.8,1.1,0],front:[0,1.1,-3.8],rear:[0,1.1,3.8]};
  for(const v of views){v.camera.position.fromArray(positions[$('camera').value]);v.controls.target.set(0,.83,0);v.camera.lookAt(v.controls.target);v.controls.update();}
}
cameraPreset();$('camera').onchange=cameraPreset;
function setPlaying(value){playing=value;$('play').textContent=playing?'Pause':'Play';}
function kneeBend(points,side) {
  if(!points)return null;
  const h=points[side+'Thigh'],k=points[side+'Shin'],a=points[side+'Foot'];
  if(!h||!k||!a)return null;
  const upper=V().fromArray(h).sub(V().fromArray(k));
  const lower=V().fromArray(a).sub(V().fromArray(k));
  return 180-upper.angleTo(lower)*180/Math.PI;
}
$('play').onclick=()=>setPlaying(!playing);
$('step').onclick=()=>{setPlaying(false);t=Math.min(duration,t+dt);};
$('restart').onclick=()=>{t=0;};
$('scrub').oninput=e=>{setPlaying(false);t=+e.target.value;};
$('rate').onchange=e=>{rate=+e.target.value;};
window.addEventListener('keydown',e=>{if(['INPUT','SELECT'].includes(e.target.tagName))return;if(e.code==='Space'){e.preventDefault();setPlaying(!playing);}if(e.code==='ArrowRight'||e.code==='ArrowLeft'){e.preventDefault();setPlaying(false);t=clamp(t+(e.code==='ArrowRight'?dt:-dt),0,duration);}});
function error(e){$('status').textContent='Preview error: '+e.message;$('status').style.color='#ffb7b7';console.error(e);setPlaying(false);}
window.addEventListener('error',e=>error(e.error||new Error(e.message)));window.addEventListener('unhandledrejection',e=>error(e.reason));

async function compile(tuningOnly=false) {
  const oldCache=tuningOnly?cache:[];
  const token=++generation;if(!tuningOnly){cache=[];t=0;}$('status').textContent='Preparing synchronized motion…';
  for(const id of ['play','step','restart','export'])$(id).disabled=true;
  const name=$('scenario').value;activeRecording=recordings.find(r=>r.id===name)||null;
  proportions=activeRecording?.proportions||recordings[0].proportions;
  const synthetic=activeRecording?null:makeScenario(name);
  duration=activeRecording?.duration||synthetic.duration;$('scrub').max=duration;
  const sample=time=>activeRecording?sampleRecording(activeRecording,time):synthetic.sample(time);
  const tuning=getTuning();
  const reachRelease=$('reach-release').checked&&(!activeRecording||activeRecording.fullPose);
  const first=sample(0),a=$('motion-source').value==='cmu'?new MocapGait(proportions,first,Object.fromEntries(['tempo','stride','arms','weight'].map(k=>[k,+$('cmu-'+k).value]))):new ReferenceGait(proportions,first,1,tuning.config,reachRelease),b=new ReferenceGait(proportions,first),d=new ReferenceGait(proportions,first,1,resolveTuning(baselineSettings),true,installBaseline);
  const calibration=(activeRecording?.fullPose?activeRecording:!activeRecording?recordings.find(r=>r.fullPose):null)?.frames[0];
  const displayA=calibration?new FalloutRig(calibration):null,displayB=calibration?new FalloutRig(calibration):null,displayD=calibration?new FalloutRig(calibration):null;
  const frames=[];let finiteCount=0,clamped=0,rootMax=0;
  $('proportions').textContent=`Measured from session ${activeRecording?.pid||recordings[0].pid}: thigh ${(proportions.upper*100).toFixed(1)} cm, shin ${(proportions.lower*100).toFixed(1)} cm, hip width ${(proportions.width*100).toFixed(1)} cm. Mannequins are not the game mesh.`;
  $('recorded-kind').textContent=activeRecording?.fullPose?'Actual bone positions / rotations / actor heading':'Logged legs / hips · schematic upper body';
  $('proportions').textContent+=calibration?' All views use the captured Fallout skeleton dimensions and hierarchy; A/B motion is retargeted onto it.':' Legacy capture: upper-body dimensions are unavailable; this is only a schematic comparison.';
  $('recorded-empty').style.display=activeRecording?'none':'grid';
  for(let n=0;n<=duration/dt;n++) {
    const time=n*dt,input=sample(time),sourceA=a.update(input,dt),sourceB=b.update(input,dt),sourceD=d.update(input,dt);
    const aa=displayA?displayA.update(sourceA,input):sourceA,bb=displayB?displayB.update(sourceB,input):sourceB,dd=displayD?displayD.update(sourceD,input):sourceD;
    const finite=[aa.points,bb.points,dd.points,input.recorded||{}].every(points=>Object.values(points).every(v=>v.toArray().every(Number.isFinite)));
    if(!finite)throw new Error(`Non-finite pose at ${time.toFixed(3)} s`);
    finiteCount++;if(aa.clamps)clamped++;
    rootMax=Math.max(rootMax,b.rig.root.position.distanceTo(input.p));
    const tuned={...aa,points:snapshot(aa.points)};
    frames.push(oldCache[n]?replaceTunedPose(oldCache[n],aa):{time,root:input.p.toArray(),yaw:input.yaw,speed:input.v.length(),a:tuned,d:{...dd,points:snapshot(dd.points)},b:{...bb,points:snapshot(bb.points)},c:input.recorded?snapshot(input.recorded):null,rotations:input.rotations,calculations:input.calculations});
    if(n%180===0){await new Promise(resolve=>setTimeout(resolve,0));if(token!==generation)return;}
  }
  if(token!==generation)return;cache=frames;
  $('status').textContent=$('motion-source').value==='cmu'?'Ready - CMU captured walk in A':reachRelease?'Ready - early foot release active in A':'Ready - original foot release (legacy captures use original behavior)';
  $('validation').textContent=`${finiteCount} finite pose frames · reference root error ${rootMax.toFixed(6)} m · A reach correction on ${clamped} frames · rig warnings ${b.warnings.length}. Checks are diagnostics, not a visual-quality score.`;
  for(const id of ['play','step','restart','export'])$(id).disabled=false;
  window.gaitLabResult={frames:finiteCount,rootMax,clamped,warnings:b.warnings,scenario:name,tuning:tuning.settings,referenceConfig:tuning.config,reachRelease,displaySkeleton:calibration?{kind:"captured-fallout",yaw:calibration.yaw,bones:calibration.bones}:{kind:"schematic"}};
}
$('motion-source').onchange=()=>{const cmu=$('motion-source').value==='cmu';$('tuning').hidden=cmu;$('cmu-controls').hidden=!cmu;compile(true).catch(error);};
for(const k of ['tempo','stride','arms','weight'])$('cmu-'+k).onchange=()=>compile(true).catch(error);
$('cmu-reset').onclick=()=>{for(const k of ['tempo','stride','arms','weight'])$('cmu-'+k).value=1;compile(true).catch(error);};
$('reach-release').onchange=()=>compile(true).catch(error);
$('scenario').onchange=()=>compile().catch(error);
$('export').onclick=()=> {
  const data={motionSource:$('motion-source').value,mocapSettings:Object.fromEntries(['tempo','stride','arms','weight'].map(k=>[k,+$('cmu-'+k).value])),displaySkeleton:window.gaitLabResult.displaySkeleton,reachRelease:window.gaitLabResult.reachRelease,scenario:$('scenario').value,tuning:window.gaitLabResult.tuning,referenceConfig:window.gaitLabResult.referenceConfig,proportions,sourceCommit:'49fad392c44708addbbc664cfe2a5e57b2c0e324',flatProjection:true,frames:cache,capturedFrames:activeRecording?.fullPose?activeRecording.frames:undefined};
  const link=document.createElement('a');link.href=URL.createObjectURL(new Blob([JSON.stringify(data)],{type:'application/json'}));link.download='gait-comparison-'+$('scenario').value+'.json';link.click();setTimeout(()=>URL.revokeObjectURL(link.href),1000);
};
function animate(now) {
  requestAnimationFrame(animate);
  const elapsed=last?Math.min(.05,(now-last)/1000):0;last=now;
  if(!cache.length)return;
  if(playing)t=(t+elapsed*rate)%duration;
  const frame=cache[Math.min(cache.length-1,Math.floor(t/dt))],root=V().fromArray(frame.root);
  $('time').textContent=`${t.toFixed(2)} / ${duration.toFixed(2)} s`;$('speed').textContent=frame.speed.toFixed(2)+' m/s';$('scrub').value=t;
  for(let i=0;i<views.length;i++) {
    const v=views[i],pose=i===0?frame.a.points:i===1?frame.b.points:i===2?frame.c:frame.d.points;
    v.actor.group.visible=!!pose;if(pose)v.actor.show(restorePoints(pose),root,frame.yaw);
    if(i===2&&pose)v.actor.showBoneAxes(restorePoints(pose),frame.rotations,$('bone').value,root);
    if(i<2&&pose)v.actor.showBoneAxes(restorePoints(pose),(i===0?frame.a:frame.b).rotations,$('bone').value,root);
    v.grid.position.x=-((root.x%1)+1)%1;v.grid.position.z=-((root.z%1)+1)%1;
    const width=v.container.clientWidth,height=v.container.clientHeight;
    if(v.renderer.domElement.width!==Math.round(width*v.renderer.getPixelRatio())||v.renderer.domElement.height!==Math.round(height*v.renderer.getPixelRatio())){v.renderer.setSize(width,height,false);v.camera.aspect=width/height;v.camera.updateProjectionMatrix();}
    v.renderer.render(v.scene,v.camera);
  }
  for(const id of ['a','b','d']) {
    const f=frame[id],state=f.stance[0]&&f.stance[1]?'Double support':!f.stance[0]&&!f.stance[1]?'Flight':f.stance[0]?'Left support':'Right support';
    $('metrics-'+id).textContent=`${state} · L knee ${kneeBend(f.points,'left').toFixed(1)}°${id==='a'&&f.clamps?' · reach corrected':''}`;
  }
  $('metrics-c').textContent=activeRecording?`Session ${activeRecording.pid} · L knee ${kneeBend(frame.c,'left').toFixed(1)}° · ${activeRecording.fullPose?'full capture':'legs only'}`:'No game recording for synthetic movement';
  const q=frame.rotations?.[$('bone').value];
  $('bone-readout').textContent=q?`${$('bone').selectedOptions[0].text}: quaternion [x,y,z,w] = ${q.map(x=>x.toFixed(4)).join(', ')}`:'Exact bone rotations require a new full-pose recording; old CSV sessions cannot recover twist.';
  const calc=frame.calculations;
  $('calc-readout').textContent=calc?`Logged IK: weights ${Number(calc.l_weight).toFixed(2)} / ${Number(calc.r_weight).toFixed(2)} · endpoint errors ${(Number(calc.l_endpoint_error)*100).toFixed(2)} / ${(Number(calc.r_endpoint_error)*100).toFixed(2)} cm · ${calc.reset_reason}. Targets and all captured local/world transforms are included in Save comparison.`:'No time-matched internal IK sample. Capture still preserves the final pose; solver internals are not reconstructed from rotations.';
}
requestAnimationFrame(animate);
try {
  baselineSettings=await (await fetch('/accepted-baseline.json')).json();
  const response=await fetch('/recordings.json');if(!response.ok)throw new Error('Run export-traces.py first');
  recordings=await response.json();
  for(const r of recordings){const o=document.createElement('option');o.value=r.id;o.textContent=r.label;$('scenario').appendChild(o);}
  const newestFull=recordings.find(r=>r.fullPose);
  if(newestFull&&$('motion-source').value!=='cmu')$('scenario').value=newestFull.id;
  if($('motion-source').value==='cmu'){$('scenario').value='walk';$('camera').value='side';cameraPreset();}
  // Start this new arm-editing workflow from the original reference once;
  // subsequent reloads preserve the user's edited arm controls.
  try{if(!localStorage.getItem('fallout-gait-arm-start-v1')){if(!getTuning().settings.armReference)getTuning.matchArms('reference',false);localStorage.setItem('fallout-gait-arm-start-v1','1');}}catch{}
  if(new URLSearchParams(location.search).has('current'))getTuning.load(await (await fetch('/current-game-settings.json')).json());
  $('tuning').hidden=$('motion-source').value==='cmu';
  await compile();
}catch(e){error(e);}
