import fs from 'node:fs';
import crypto from 'node:crypto';
import * as T from 'three';

// Read animation-only GLB content: no meshes, textures, or external dependencies loaded.
const source='out/weapon-research/candidates/quaternius/UAL1_Standard.glb';
const output='out/weapon-research/quaternius-clips.json';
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
const joints=gltf.skins[0].joints,names=joints.map(i=>objects[i].name),indices=new Map(joints.map((n,i)=>[n,i])),byName=Object.fromEntries(names.map((n,i)=>[n,i]));
const parents=joints.map(i=>objects[i].parent?indices.get(objects.indexOf(objects[i].parent))??-1:-1);
function pose(){scene.updateMatrixWorld(true);return {localPositions:joints.map(i=>objects[i].position.toArray()),localRotations:joints.map(i=>objects[i].quaternion.toArray()),localScales:joints.map(i=>objects[i].scale.toArray()),worldPositions:joints.map(i=>objects[i].getWorldPosition(new T.Vector3()).toArray()),worldRotations:joints.map(i=>objects[i].getWorldQuaternion(new T.Quaternion()).normalize().toArray())};}
const rest=pose();
const mapping={root:'root',hips:'pelvis',spine:'spine_01',spine1:'spine_02',chest:'spine_03',neck:'neck_01',head:'Head',leftClavicle:'clavicle_l',leftUpperArm:'upperarm_l',leftForearm:'lowerarm_l',leftHand:'hand_l',rightClavicle:'clavicle_r',rightUpperArm:'upperarm_r',rightForearm:'lowerarm_r',rightHand:'hand_r'};
const canonicalMapping=Object.fromEntries(Object.entries(mapping).map(([key,name])=>[key,{name,index:byName[name]}]));
const fingers={left:{},right:{}};for(const [side,suffix] of [['left','l'],['right','r']])for(const finger of ['thumb','index','middle','ring','pinky'])fingers[side][finger]=names.flatMap((name,index)=>name.startsWith(finger+'_')&&name.endsWith('_'+suffix)?[{name,index}]:[]);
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
const clips=[];
for(const animation of gltf.animations.filter(a=>a.name.startsWith('Pistol_'))){
 const duration=Math.max(...animation.samplers.map(s=>accessor(s.input).at(-1)[0]));
 const times=Array.from({length:Math.floor(duration*60+1e-6)+1},(_,i)=>Math.min(i/60,duration));if(duration-times.at(-1)>1e-7)times.push(duration);
 const frames=times.map(time=>{reset();for(const c of animation.channels)sampleTrack(c,animation.samplers[c.sampler],time);return {time,...pose()};});
 clips.push({name:animation.name,duration,sampleRate:60,frameCount:frames.length,sourceInterpolation:[...new Set(animation.samplers.map(s=>s.interpolation??'LINEAR'))],frames});
}
const neutral=clips.find(c=>c.name==='Pistol_Aim_Neutral').frames[0];
const grip={};for(const side of ['left','right']){const hand=canonicalMapping[side+'Hand'].index,forearm=canonicalMapping[side+'Forearm'].index;grip[side]={handIndex:hand,forearmIndex:forearm,handLocalRotation:neutral.localRotations[hand],handWorldRotation:neutral.worldRotations[hand],handWorldPosition:neutral.worldPositions[hand],forearmLocalRotation:neutral.localRotations[forearm],forearmWorldRotation:neutral.worldRotations[forearm],handWorldBasis:Object.fromEntries([['x',[1,0,0]],['y',[0,1,0]],['z',[0,0,1]]].map(([axis,v])=>[axis,new T.Vector3(...v).applyQuaternion(new T.Quaternion(...neutral.worldRotations[hand])).toArray()]))};}
let finite=true,maxQuaternionNormError=0;
for(const clip of clips)for(const f of clip.frames){for(const field of ['localPositions','localRotations','localScales','worldPositions','worldRotations'])for(const vector of f[field])for(const value of vector)finite&&=Number.isFinite(value);for(const q of f.worldRotations)maxQuaternionNormError=Math.max(maxQuaternionNormError,Math.abs(Math.hypot(...q)-1));}
if(!finite)throw Error('Nonfinite pose');
const result={schemaVersion:1,source,sourceSha256:crypto.createHash('sha256').update(bytes).digest('hex'),license:'CC0 1.0 Universal',licensePath:'out/weapon-research/candidates/quaternius/License.txt',provenancePath:'out/weapon-research/candidates/quaternius/provenance.json',units:'meters',quaternionOrder:'xyzw',coordinateSystem:{worldUp:'+Y',worldForward:'+Z',characterLeft:'+X',handBoneLongitudinalAxis:'local +Y toward fingers; use stored rest transforms, not axis assumptions',note:'Preserved glTF scene coordinates. Source root contains -90 degree X rotation; pelvis local translations must not be treated as world coordinates.'},skeleton:{names,parents,sourceNodeIndices:joints,canonicalMapping,fingers,rest},neutralGrip:grip,clips,validation:{finite,maxQuaternionNormError},limitations:['Hand transforms are anatomical wrist frames, not authored weapon grip sockets.','No weapon, muzzle, magazine, or trigger prop target is included.','Upper-body retargeting must preserve existing HOLD lower-body pose and game attachment transforms.']};
fs.writeFileSync(output,JSON.stringify(result));
console.log(JSON.stringify({output,bones:names.length,clips:clips.map(({name,duration,frameCount})=>({name,duration,frameCount})),neutralGrip:grip,validation:result.validation},null,2));
