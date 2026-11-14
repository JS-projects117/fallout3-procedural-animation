import * as T from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {MocapGait} from './mocap-gait.js';
import {FalloutRig} from './fallout-rig.js';
import {makeScenario,sampleRecording} from './motion.js';
const $=id=>document.getElementById(id),V=()=>new T.Vector3();
let playing=true,time=0,duration=12,cache=[],last=0,pinnedY=0,loopStart=0,loopEnd=null;
const renderer=new T.WebGLRenderer({antialias:true});renderer.setPixelRatio(Math.min(devicePixelRatio,2));renderer.setClearColor(0x121b25);$('view').append(renderer.domElement);
const scene=new T.Scene(),camera=new T.PerspectiveCamera(35,1,.01,100),controls=new OrbitControls(camera,renderer.domElement);controls.target.set(0,.85,0);controls.minDistance=1.7;controls.maxDistance=7;controls.enablePan=false;
scene.add(new T.HemisphereLight(0xcfe9ff,0x384454,2.7));const sun=new T.DirectionalLight(0xffffff,3);sun.position.set(-3,5,-4);scene.add(sun);const grid=new T.GridHelper(12,48,0x587488,0x293b4b);scene.add(grid);
const actor=new T.Group();scene.add(actor);
const terrainGroup=new T.Group();scene.add(terrainGroup);
const steps=Array.from({length:11},()=>{const mesh=new T.Mesh(new T.BoxGeometry(1.4,.08,1),new T.MeshStandardMaterial({color:0x796545,roughness:1}));terrainGroup.add(mesh);return mesh;});
const line=new T.LineSegments(new T.BufferGeometry(),new T.LineBasicMaterial({color:0x64ffd6,depthTest:false}));line.renderOrder=2;actor.add(line);
function cameraPreset(){camera.position.fromArray({three:[2.8,1.8,-3.4],side:[4,1.15,0],front:[0,1.15,-4],rear:[0,1.15,4]}[$('camera').value]);controls.update();}cameraPreset();$('camera').onchange=cameraPreset;
const [meshes,recs]=await Promise.all(['body-skin.json','recordings.json'].map(async p=>{const r=await fetch(p);if(!r.ok)throw Error(p+': '+r.status);return r.json();}));
const latest=await (await fetch('latest-skeleton-capture.json')).json();
const terrain=await (await fetch('terrain-simulation.json')).json();
const reviewMeta=await (await fetch('review-manifest.json')).json();
const requested=new URLSearchParams(location.search).get('scenario');$('scenario').value=['contactReview','latest','down','up','fastDown','recordedGround','latestPath'].includes(requested)?requested:'walk';
const rec=recs.find(r=>r.id==='full-19908-0');if(!rec)throw Error('Missing full skeleton recording');
const names=new Set(rec.frames[0].bones.map(b=>b.name));
const surfaces=meshes.map(m=>{
 const influences=m.bones.map(b=>{if(b.weights.length&&!names.has(b.name))throw Error('Missing bone: '+b.name);const bind=new T.Matrix4().fromArray(b.bind.flat());return {name:b.name,weights:b.weights,local:m.vertices.map(p=>{const v=V().fromArray(p).applyMatrix4(bind);return new T.Vector3(v.x,v.z,-v.y).multiplyScalar(1/70);})};});
 const geometry=new T.BufferGeometry();geometry.setAttribute('position',new T.BufferAttribute(new Float32Array(m.vertices.length*3),3));geometry.setIndex(m.triangles.flat());const material=new T.MeshStandardMaterial({color:0x9fb8c9,roughness:.8,side:T.DoubleSide});const mesh=new T.Mesh(geometry,material);mesh.frustumCulled=false;actor.add(mesh);return {geometry,material,influences};
});
$('fixed-height').onchange=()=>{pinnedY=cache[Math.min(cache.length-1,Math.round(time*60))]?.rootY||0;};
function sampleLatest(t){
 let lo=0,hi=latest.length-1;while(lo+1<hi){const m=(lo+hi)>>1;if(latest[m].t<=t)lo=m;else hi=m;}
 const a=latest[lo],b=latest[hi],dt=Math.max(.001,b.t-a.t),u=T.MathUtils.clamp((t-a.t)/dt,0,1);
 const p=V().fromArray(a.root).lerp(V().fromArray(b.root),u);p.y=0;
 const v=V().fromArray(b.root).sub(V().fromArray(a.root)).divideScalar(dt);v.y=0;
 const delta=Math.atan2(Math.sin(b.yaw-a.yaw),Math.cos(b.yaw-a.yaw));
 return {p,v,yaw:a.yaw+delta*u,yawRate:delta/dt};
}
function compile(){
 loopStart=0;loopEnd=null;$('moment').value='';
 $('fixed-height').checked=false;
 const recorded=terrain[$('scenario').value]||($('scenario').value==='latest'?latest:null);
 terrainGroup.visible=!!terrain[$('scenario').value];grid.visible=!terrainGroup.visible;
 if(recorded){
  duration=recorded.at(-1).t;cache=[];
  let index=0;for(let i=0;i<=Math.ceil(duration*60);i++){
   while(index<recorded.length-1&&recorded[index+1].t<=i/60)index++;
   const f=recorded[index],bones={},byId=new Map(f.bones.map(b=>[b.id,b])),segments=[];
   for(const b of f.bones)bones[b.name]={p:V().fromArray(b.world.p),q:new T.Quaternion().fromArray(b.world.q),s:b.world.s};
   for(const b of f.bones){const parent=byId.get(b.parent);if(parent&&b.name.startsWith('Bip01'))segments.push(...b.world.p,...parent.world.p);}
   // Head local X is up and local -Z is face-forward in this captured skeleton.
   const head=bones['Bip01 Head'];for(const axis of [new T.Vector3(.19,0,0),new T.Vector3(.12,0,-.12)])segments.push(...head.p.toArray(),...axis.applyQuaternion(head.q).add(head.p).toArray());
   cache.push({bones,segments,yaw:f.yaw,treads:f.treads,rootY:f.root?.[1]});
  }
  time=0;$('scrub').max=duration;$('bones').checked=true;$('status').textContent=terrainGroup.visible?($('scenario').value==='contactReview'?'Native contact lock on recorded targets; IK preview, not live verification':$('scenario').value==='recordedGround'?'Recorded ground samples - candidate replay, not live capture':'Native terrain solver - synthetic stairs - candidate'):'Actual game capture - '+reviewMeta.pid+' - no resimulation';return;
 }

 const useLatest=$('scenario').value==='latestPath';
 const synthetic=useLatest||$('scenario').value==='recording'?null:makeScenario($('scenario').value);duration=useLatest?latest.at(-1).t:synthetic?.duration||rec.duration;cache=[];
 const rig=new FalloutRig(useLatest?latest[0]:rec.frames[0]),gait=new MocapGait(rec.proportions,{},{});
 for(let i=0;i<=Math.ceil(duration*60);i++){
  const input=useLatest?sampleLatest(i/60):synthetic?synthetic.sample(i/60):sampleRecording(rec,i/60);rig.update(gait.update(input,1/60),input);
  const bones={};for(const b of rig.all)bones[b.name]={p:b.getWorldPosition(V()).sub(input.p),q:b.getWorldQuaternion(new T.Quaternion()),s:b.getWorldScale(V()).x};
  const segments=[];for(const b of rig.all)if(b.parent?.isBone&&b.name.startsWith('Bip01'))segments.push(...bones[b.name].p.toArray(),...bones[b.parent.name].p.toArray());
  cache.push({bones,segments,yaw:input.yaw});
 }time=0;$('scrub').max=duration;$('status').textContent=(useLatest?'Latest recorded path, current gait - flat terrain. ':'')+'Ready Ã‚Â· current corrected gait';
}
function draw(){const f=cache[Math.min(cache.length-1,Math.round(time*60))];if(!f)return;actor.rotation.y=f.yaw;
 const height=$('fixed-height').checked&&Number.isFinite(f.rootY)?f.rootY-pinnedY:0;actor.position.y=height;terrainGroup.position.y=height;
 if(f.treads)for(let i=0;i<steps.length;i++){const tread=f.treads[i];steps[i].visible=!!tread;if(tread){steps[i].position.set(tread.x||0,tread.y-.04,tread.z);steps[i].scale.set((tread.width||1.4)/1.4,1,tread.depth);}}
 for(const surface of surfaces){const out=surface.geometry.attributes.position.array;out.fill(0);for(const b of surface.influences){const pose=f.bones[b.name];for(const [index,weight] of b.weights){const v=b.local[index].clone().applyQuaternion(pose.q).multiplyScalar(pose.s).add(pose.p);out[index*3]+=v.x*weight;out[index*3+1]+=v.y*weight;out[index*3+2]+=v.z*weight;}}surface.geometry.attributes.position.needsUpdate=true;surface.geometry.computeVertexNormals();surface.material.wireframe=$('wire').checked;}
 line.visible=$('bones').checked;if(line.visible)line.geometry.setAttribute('position',new T.Float32BufferAttribute(f.segments,3));
 $('scrub').value=time;$('time').textContent=time.toFixed(2)+' / '+duration.toFixed(2)+' s';
}
function play(value){playing=value;$('play').textContent=value?'Pause':'Play';}
$('play').onclick=()=>play(!playing);$('scrub').oninput=e=>{play(false);time=+e.target.value;};$('restart').onclick=()=>time=loopStart;
$('compare').onclick=()=>{
 const saved={time,pinnedY,pin:$('fixed-height').checked,start:loopStart,end:loopEnd,moment:$('moment').value};
 $('scenario').value=$('scenario').value==='latest'?'contactReview':'latest';compile();
 time=Math.min(saved.time,duration);pinnedY=saved.pinnedY;$('fixed-height').checked=saved.pin;loopStart=saved.start;loopEnd=saved.end;$('moment').value=saved.moment;
};
$('moment').onchange=()=>{
 const selection=$('moment').value;if(!selection){loopStart=0;loopEnd=null;return;}
 const [start,end]=selection.split(',').map(Number);
 if(!['latest','recordedGround'].includes($('scenario').value)){$('scenario').value='recordedGround';compile();$('moment').value=selection;}
 loopStart=start;loopEnd=Math.min(end,duration);time=start;
 const reference=latest.reduce((best,f)=>Math.abs(f.t-start)<Math.abs(best.t-start)?f:best,latest[0]);
 pinnedY=reference.root?.[1]||0;$('fixed-height').checked=true;play(true);
};
function step(d){play(false);time=T.MathUtils.clamp(time+d/60,0,duration);} $('back').onclick=()=>step(-1);$('step').onclick=()=>step(1);$('scenario').onchange=compile;
window.addEventListener('keydown',e=>{if(['INPUT','SELECT'].includes(e.target.tagName))return;if(e.code==='Space'){e.preventDefault();play(!playing);}if(e.code==='ArrowLeft'||e.code==='ArrowRight'){e.preventDefault();step(e.code==='ArrowLeft'?-1:1);}});
new ResizeObserver(()=>{const w=$('view').clientWidth,h=$('view').clientHeight;renderer.setSize(w,h,false);camera.aspect=w/h;camera.updateProjectionMatrix();}).observe($('view'));
compile();renderer.setAnimationLoop(now=>{const dt=Math.min(.1,(now-last)/1000);last=now;if(playing){const end=loopEnd??duration;time+=dt*+$('rate').value;if(time>end)time=loopStart+(time-end)%Math.max(.001,end-loopStart);}draw();controls.update();renderer.render(scene,camera);});
