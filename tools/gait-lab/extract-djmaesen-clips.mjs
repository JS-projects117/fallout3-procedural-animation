import fs from 'node:fs';
import crypto from 'node:crypto';
import * as T from 'three';

// Read animation-only GLB content: no meshes, textures, or external dependencies loaded.
const uid=process.argv[2]??'55e18a2851ba4a23a207015decdbe260';
const source=`out/weapon-research/candidates/djmaesen-objaverse/${uid}.glb`;
const output=`out/weapon-research/djmaesen-${uid}-clips.json`;
const bytes=fs.readFileSync(source);
if(bytes.readUInt32LE(0)!==0x46546c67)throw Error('Expected GLB');
let gltf,bin;
for(let o=12;o<bytes.length;){const n=bytes.readUInt32LE(o),type=bytes.readUInt32LE(o+4),chunk=bytes.subarray(o+8,o+8+n);if(type===0x4e4f534a)gltf=JSON.parse(chunk.toString());if(type===0x004e4942)bin=chunk;o+=8+n;}
const width={SCALAR:1,VEC2:2,VEC3:3,VEC4:4,MAT4:16};
const accessorCache=new Map();
function accessor(index){
 if(accessorCache.has(index))return accessorCache.get(index);
 const a=gltf.accessors[index],b=gltf.bufferViews[a.bufferView],w=width[a.type];
 if(a.componentType!==5126||a.sparse)throw Error('Animation accessor must be nonsparse float32');
 const result=Array.from({length:a.count},(_,i)=>Array.from({length:w},(_,k)=>bin.readFloatLE((b.byteOffset??0)+(a.byteOffset??0)+i*(b.byteStride??w*4)+k*4)));
 accessorCache.set(index,result);return result;
}
const objects=gltf.nodes.map(n=>{const o=new T.Object3D();o.name=n.name??'';if(n.matrix){o.matrix.fromArray(n.matrix);o.matrix.decompose(o.position,o.quaternion,o.scale);}else{o.position.fromArray(n.translation??[0,0,0]);o.quaternion.fromArray(n.rotation??[0,0,0,1]).normalize();o.scale.fromArray(n.scale??[1,1,1]);}return o;});
gltf.nodes.forEach((n,i)=>(n.children??[]).forEach(c=>objects[i].add(objects[c])));
const scene=new T.Object3D();for(const i of gltf.scenes[gltf.scene??0].nodes)scene.add(objects[i]);
const original=objects.map(o=>({p:o.position.clone(),q:o.quaternion.clone(),s:o.scale.clone()}));

const joints=objects.map((_,i)=>i),names=objects.map(o=>o.name),parents=objects.map(o=>objects.indexOf(o.parent));
function pose(){scene.updateMatrixWorld(true);return {localPositions:objects.map(o=>o.position.toArray()),localRotations:objects.map(o=>o.quaternion.toArray()),localScales:objects.map(o=>o.scale.toArray()),worldPositions:objects.map(o=>o.getWorldPosition(new T.Vector3()).toArray()),worldRotations:objects.map(o=>o.getWorldQuaternion(new T.Quaternion()).normalize().toArray()),worldScales:objects.map(o=>o.getWorldScale(new T.Vector3()).toArray())};}
const rest=pose();
function reset(){objects.forEach((o,i)=>{o.position.copy(original[i].p);o.quaternion.copy(original[i].q);o.scale.copy(original[i].s);});}
function sampleTrack(channel,sampler,time){
 const times=accessor(sampler.input).map(v=>v[0]),values=accessor(sampler.output);let lo=0,hi=times.length-1;
 while(lo<hi){const mid=Math.ceil((lo+hi)/2);if(times[mid]<=time)lo=mid;else hi=mid-1;}
 const next=Math.min(lo+1,times.length-1),mix=next===lo?0:T.MathUtils.clamp((time-times[lo])/(times[next]-times[lo]),0,1),o=objects[channel.target.node],key=channel.target.path;
 if(!['LINEAR','STEP'].includes(sampler.interpolation??'LINEAR'))throw Error('Unsupported interpolation');
 const t=sampler.interpolation==='STEP'?0:mix;
 if(key==='rotation')o.quaternion.fromArray(values[lo]).normalize().slerp(new T.Quaternion().fromArray(values[next]).normalize(),t);
 else if(key==='translation'||key==='scale')(key==='translation'?o.position:o.scale).fromArray(values[lo]).lerp(new T.Vector3().fromArray(values[next]),t);
 else throw Error('Unsupported animation property '+key);
}

const find=(pattern)=>names.findIndex(n=>pattern.test(n));
const canonicalMapping={};for(const [side,cap] of [['left','L'],['right','R']])for(const [part,stem] of [['UpperArm','arm'],['Forearm','elbow'],['Hand','wrist']]){const index=find(new RegExp('^'+cap+'_'+stem+'_'));canonicalMapping[side+part]={index,name:names[index]};}
const props={};for(const key of ['rifle','smg45','BPpistol','base','bolt','clip','trigger','carrier','bullet','bullet_1','lid','slide','slidecatch','muzzlebreak']){const index=names.indexOf(key);if(index>=0)props[key]={index,name:key};}
for(const [index,node] of gltf.nodes.entries()){const name=node.name??'';if(!('mesh' in node)&&!/^([LR]_|Joint|Object|Sketchfab|RootNode|_root)/.test(name)&&!name.endsWith('.fbx'))props[name]={index,name};}
const fingers={left:[],right:[]};names.forEach((name,index)=>{if(/^[LR]_(thumb|point|middle|ring|pink|palm)/.test(name))fingers[name[0]==='L'?'left':'right'].push({name,index});});
const animations=[];
for(const animation of gltf.animations){
 const duration=Math.max(...animation.samplers.map(s=>accessor(s.input).at(-1)[0]));
 const times=Array.from({length:Math.floor(duration*60+1e-5)+1},(_,i)=>Math.min(i/60,duration));if(duration-times.at(-1)>1e-7)times.push(duration);
 const frames=times.map(time=>{reset();for(const c of animation.channels)sampleTrack(c,animation.samplers[c.sampler],time);return {time,...pose()};});
 animations.push({name:animation.name,duration,sampleRate:60,frameCount:frames.length,frames});
}
const api=JSON.parse(fs.readFileSync(`out/weapon-research/candidates/djmaesen-objaverse/${uid}-creator-api.json`));
const authorRanges=uid==='55e18a2851ba4a23a207015decdbe260'?[['Fire',0,9],['Reload',9,100],['Hide',101,111],['Ready',111,149],['Melee',150,165]]:uid==='a8cdd6c2e936484aaf67e1786c8320d9'?[['Fire',0,9],['Reload',9,64],['ReloadB',65,130],['Hide',131,142],['Wield',142,177],['Ambient',179,204],['Melee',205,224],['FireB',225,234]]:uid==='e5dbbb2d2e594ebfac33d82d65a97380'?[['Fire',0,6],['Ambient',7,60],['Reload',61,128],['Hide',129,140],['Ready',140,159],['Melee',160,180]]:uid==='eae1ba5b43ae4bc89b0647fb5d8a2d27'?[['Fire',0,11],['BoltAction',12,60],['Reload',61,115],['Hide',116,127],['Ready',127,142],['Ambient',143,165],['Melee',166,195]]:[];
const clips=authorRanges.map(([name,start,end])=>({name,sourceAnimation:animations[0].name,sourceStartFrame:start,sourceEndFrame:end,sourceFrameRate:30,startTime:start/30,endTime:end/30,duration:(end-start)/30,startSample:start*2,endSample:end*2,boundaryStatus:name==='Ready'&&uid==='55e18a2851ba4a23a207015decdbe260'?'corrected creator typo11 to111; checked hide/raise continuity and source geometry contact sheet':'creator annotated'}));
let maxQuaternionNormError=0;for(const a of animations)for(const frame of a.frames)for(const field of ['localPositions','localRotations','localScales','worldPositions','worldRotations','worldScales'])for(const v of frame[field]){if(v.some(x=>!Number.isFinite(x)))throw Error('Nonfinite pose');if(field.endsWith('Rotations'))maxQuaternionNormError=Math.max(maxQuaternionNormError,Math.abs(Math.hypot(...v)-1));}
const wrists=['left','right'].map(s=>canonicalMapping[s+'Hand'].index),rifle=props.rifle?.index??props.smg45?.index??props.BPpistol?.index??props.MINIGUN?.index??props.sniper?.index??props.revolver?.index??props.shotgun?.index??props.Glauncher?.index;
const boundaryReport=[];const f=animations[0].frames;
for(let i=2;i<f.length;i+=2){const previous=f[i-2],current=f[i];boundaryReport.push({sourceFrame:i/2,time:current.time,leftWristStep:new T.Vector3(...current.worldPositions[wrists[0]]).distanceTo(new T.Vector3(...previous.worldPositions[wrists[0]])),rightWristStep:new T.Vector3(...current.worldPositions[wrists[1]]).distanceTo(new T.Vector3(...previous.worldPositions[wrists[1]])),weaponStep:rifle===undefined?null:new T.Vector3(...current.worldPositions[rifle]).distanceTo(new T.Vector3(...previous.worldPositions[rifle]))});}
for(const clip of clips)clip.frames=f.slice(clip.startSample,clip.endSample+1).map(frame=>({...frame,sourceTime:frame.time,time:frame.time-clip.startTime}));
const neutral=f[0];const limbLengths={};for(const side of ['left','right']){const ids=['UpperArm','Forearm','Hand'].map(p=>canonicalMapping[side+p].index);limbLengths[side]=[0,1].map(k=>new T.Vector3(...neutral.worldPositions[ids[k]]).distanceTo(new T.Vector3(...neutral.worldPositions[ids[k+1]])));}
const result={schemaVersion:1,uid,source,sourceSha256:crypto.createHash('sha256').update(bytes).digest('hex'),creator:'DJMaesen',license:'CC BY 4.0',licenseUrl:api.license.url,provenancePath:`out/weapon-research/candidates/djmaesen-objaverse/${uid}-inspection.json`,sourceDescription:api.description,quaternionOrder:'xyzw',coordinateSystem:{note:'Original glTF scene basis and authored units preserved, including every wrapper matrix. No normalized/scaled/retargeted poses. Rig-specific forward must be inferred from weapon geometry, not a humanoid pelvis absent in this FPS rig.',gltfConvention:'right-handed Y-up; check source wrappers',limbLengthsInSourceSceneUnits:limbLengths},skeleton:{names,parents,sourceNodeIndices:joints,canonicalMapping,fingers,props,rest},animations,clips,boundaryReport,validation:{finite:true,maxQuaternionNormError},limitations:['FPS arms only: no spine/head/hips; preserve target body from HOLD.','Full timelines preserved; second rifle and SMG have no creator-published action boundary list.','First rifle Ready boundary111 corrects creator11 typo based on lowering through111 and raising111-149, validated with prop geometry snapshots.','Prop tracks retain source weapon-specific reload choreography; do not assume Fallout magazine sockets match.']};
if(uid==='55e18a2851ba4a23a207015decdbe260'){result.coordinateSystem.verifiedWeaponForward=[0,0,1];result.coordinateSystem.verifiedWeaponUp=[0,1,0];result.coordinateSystem.basisEvidence='Neutral rifle quaternion identity. Barrel/muzzle extends +Z to2.0277, stock to-.8171. Bullet tip+Z beyondshell. Bolt above+Y;trigger/magazinebelow. Source geometry contact sheet djmaesen-rifle-boundaries.png.';result.coordinateSystem.nativeArmSpanDeltaScaleMetersPerSourceWorldUnit=.2640434;result.coordinateSystem.scaleCaveat='Measured retarget scale, not a claim source authoring units are meters. Native armspan .5070325m/sourcearmspan1.9202619.';}
if(uid==='a8cdd6c2e936484aaf67e1786c8320d9'){Object.assign(result.coordinateSystem,{verifiedWeaponForward:[0,0,1],verifiedWeaponUp:[0,1,0],nativeArmSpanDeltaScaleMetersPerSourceWorldUnit:.007929798025866077,basisEvidence:'Neutral BPpistol world quaternion identity/scale1. Muzzlebreak extends+Z20.359..28.670 beyondslide+Z20.257. Slide lies+Y4.534..9.375;magazineextendsdownY-11.825. Basis confirmed from prop geometry in sourceworld.',scaleCaveat:'Original geometry units preserved. Retarget factor is targetarmspan.5070325m/sourcearmspan63.9401531units, not assumed meters.'});}
if(['a34b6d0ddc774744bc3567d6afc0878f','226237e0f49c4f69a9fc5a78df6a236c','e5dbbb2d2e594ebfac33d82d65a97380','f05bbd6934c84c1eac6053e0513e3b16','eae1ba5b43ae4bc89b0647fb5d8a2d27','b48999a250b2433da59f705c371a49b2'].includes(uid)){Object.assign(result.coordinateSystem,{verifiedWeaponForward:[0,0,1],verifiedWeaponUp:[0,1,0],basisEvidence:'family-geometry-basis-audit.json: weapon neutral quaternion identity; barrels/muzzle geometry extends+Z, upper receiver/sights/scope +Y. Actual prop meshes inspected, all originalunits retained.'});result.actionCutValidity=clips.length?'creator annotated':'unsegmented: action cuts unverified; do not publish a family bank';}
fs.writeFileSync(output,JSON.stringify(result));console.log(JSON.stringify({output,nodes:names.length,props,limbLengths,durations:animations.map(a=>a.duration),validation:result.validation}));
