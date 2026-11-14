import fs from 'node:fs';
import crypto from 'node:crypto';
import vm from 'node:vm';

// Private local review artifact. Never upload the embedded Bethesda geometry.
const input=process.argv[2]??'out/reference-comparison/weapon-native-preview.json';
const output=process.argv[3]??'out/reference-comparison/weapon-native.html';
const data=JSON.parse(fs.readFileSync(input));
if(!data.nativeReplay)throw Error('Expected exact compiled native replay');
const names=new Map(data.names.map((n,i)=>[n,i]));
const files=['out/reference-comparison/candidates/body-skin.json','out/weapon-research/private-geometry/hands-skin.json'];
if(names.has('Weapon'))files.push(data.weaponSkin??'out/weapon-research/private-geometry/10mmpistol-skin.json');
const headFile='out/weapon-research/private-geometry/head-skin.json';
if(fs.existsSync(headFile))files.push(headFile);
const meshes=files.flatMap((file,category)=>JSON.parse(fs.readFileSync(file)).map(mesh=>({
 name:mesh.name,category,count:mesh.vertices.length,triangles:mesh.triangles,
 influences:mesh.bones.filter(b=>b.weights.length).map(b=>{
  if(!names.has(b.name))throw Error('Missing skin joint '+b.name);
  return {joint:names.get(b.name),vertices:b.weights.map(([i,w])=>{
   const p=[...mesh.vertices[i],1],v=[0,1,2].map(k=>p.reduce((s,x,j)=>s+x*b.bind[j][k],0));
   return [i,w,v[0]/70,v[2]/70,-v[1]/70];
  })};
 })
})));
const provenancePath=data.bank?data.bank.replace(/\.bin$/i,'-provenance.json'):'out/weapon-research/weapon-motion-provenance.json';
const provenance=fs.existsSync(provenancePath)?JSON.parse(fs.readFileSync(provenancePath)):{};
const meta={input,bank:data.bank??'legacy weapon-motion.bin',weaponType:data.weaponType,provenancePath,sha256:crypto.createHash('sha256').update(fs.readFileSync(input)).digest('hex'),provenance,privateLocalOnly:true,limitations:data.limitations??[]};
function viewer(data,meshes,meta){
 const $=id=>document.getElementById(id),canvas=$('canvas'),ctx=canvas.getContext('2d');
 for(const c of data.clips){const o=document.createElement('option');o.value=c.id;o.textContent=c.label??c.id;$('mode').append(o)}
 $('mode').value=data.clips.find(c=>c.id==='reload')?.id??data.clips[0].id;
 $('source').textContent='Native compiled overlay replay  -  '+(meta.provenance.attribution??meta.provenance.source??meta.provenance.creator??'See bank provenance')+'  -  '+(meta.provenance.license??'license in provenance')+'  -  bank '+meta.bank+'  -  input SHA256 '+meta.sha256.slice(0,16);
 $('limitations').textContent=['WORK IN PROGRESS  -  not final-ready.',...meta.limitations,'Private Bethesda body/hands/head/weapon meshes are embedded for local inspection only. Do not publish or distribute this HTML.'].join(' ');
 const lookup=Object.fromEntries(data.names.map((n,i)=>[n,i]));let running=true,t=0,last=performance.now(),drag;
 $('play').onclick=()=>{running=!running;$('play').textContent=running?'Pause':'Play'};
 $('time').oninput=()=>{t=+$('time').value;running=false;$('play').textContent='Play'};
 $('mode').onchange=()=>{t=0};
 canvas.onpointerdown=e=>{drag=[e.clientX,e.clientY,+$('orbit').value,+$('elevation').value];canvas.setPointerCapture?.(e.pointerId)};
 canvas.onpointermove=e=>{if(drag){$('orbit').value=drag[2]+(e.clientX-drag[0])*.5;$('elevation').value=Math.max(-60,Math.min(70,drag[3]+(e.clientY-drag[1])*.3))}};
 canvas.onpointerup=()=>{drag=null};
 function rotation(q){const n=Math.hypot(...q),[x,y,z,w]=q.map(v=>v/n);return [1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]}
 function render(now){
  const dt=Math.max(0,Math.min(.1,(now-last)/1000));last=now;
  const clip=data.clips.find(c=>c.id===$('mode').value),duration=clip.frames.at(-1).t+1/60;
  if(running)t=(t+dt*+$('speed').value)%duration;t=Math.min(t,duration-1/60);
  $('time').max=duration-1/60;$('time').value=t;
  let lo=0,hi=clip.frames.length-1;while(lo<hi){const mid=Math.ceil((lo+hi)/2);if(clip.frames[mid].t<=t)lo=mid;else hi=mid-1}
  const fi=lo,f=clip.frames[fi],rot=f.q.map(rotation);
  const ratio=Math.min(devicePixelRatio,1.5),width=Math.round(canvas.clientWidth*ratio),height=Math.round(canvas.clientHeight*ratio);
  if(canvas.width!==width||canvas.height!==height){canvas.width=width;canvas.height=height}
  ctx.fillStyle='#141c27';ctx.fillRect(0,0,width,height);
  const upper=$('upper').checked,center=f.p[lookup['Bip01 Pelvis']].slice();center[1]+=upper?.38:0;
  const a=+$('orbit').value*Math.PI/180,e=+$('elevation').value*Math.PI/180,ca=Math.cos(a),sa=Math.sin(a),ce=Math.cos(e),se=Math.sin(e),scale=height*(upper?.8:.44)*+$('zoom').value;
  function camera(p){const x=p[0]-center[0],y=p[1]-center[1],z=p[2]-center[2],xx=ca*x+sa*z,zz=-sa*x+ca*z;return [width/2+xx*scale,height*.55-(ce*y-se*zz)*scale,se*y+ce*zz]}
  const faces=[];
  for(const mesh of meshes){
   if(mesh.category===2&&!$('weapon').checked)continue;
   if(f.visible&&!mesh.influences.some(b=>f.visible[b.joint]))continue;
   const vertices=Array.from({length:mesh.count},()=>[0,0,0]);
   for(const inf of mesh.influences){const r=rot[inf.joint],p=f.p[inf.joint];for(const [i,w,x,y,z] of inf.vertices){const v=vertices[i];v[0]+=w*(r[0]*x+r[1]*y+r[2]*z+p[0]);v[1]+=w*(r[3]*x+r[4]*y+r[5]*z+p[1]);v[2]+=w*(r[6]*x+r[7]*y+r[8]*z+p[2])}}
   const projected=vertices.map(camera),base=mesh.category===2?[133,147,161]:mesh.category===1?[222,186,150]:[157,190,216];
   for(const ids of mesh.triangles){const p=ids.map(i=>projected[i]),u=vertices[ids[1]].map((v,k)=>v-vertices[ids[0]][k]),v=vertices[ids[2]].map((v,k)=>v-vertices[ids[0]][k]),n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]],len=Math.hypot(...n)||1,shade=.35+.65*Math.abs((n[0]*.3+n[1]*.5+n[2]*.812)/len);faces.push({p,z:(p[0][2]+p[1][2]+p[2][2])/3,color:'rgb('+base.map(c=>Math.round(c*shade)).join(',')+')'})}
  }
  faces.sort((a,b)=>a.z-b.z);for(const face of faces){ctx.beginPath();ctx.moveTo(face.p[0][0],face.p[0][1]);ctx.lineTo(face.p[1][0],face.p[1][1]);ctx.lineTo(face.p[2][0],face.p[2][1]);ctx.closePath();ctx.fillStyle=face.color;ctx.fill()}
  for(const point of f.collisionPoints??[]){const p=camera(point);ctx.fillStyle='#ff364e';ctx.beginPath();ctx.arc(p[0],p[1],2.2*ratio,0,Math.PI*2);ctx.fill()}
  if($('joints').checked)for(const side of ['L','R'])for(const name of ['UpperArm','Forearm','Hand']){const p=camera(f.p[lookup['Bip01 '+side+' '+name]]);ctx.fillStyle=side==='L'?'#7affaf':'#dfb2ff';ctx.beginPath();ctx.arc(p[0],p[1],3*ratio,0,Math.PI*2);ctx.fill()}
  const lp=f.p[lookup['Bip01 L Hand']],rp=f.p[lookup['Bip01 R Hand']],gap=Math.hypot(...lp.map((v,i)=>v-rp[i]));
  $('status').textContent=clip.id+'  -  frame '+fi+'/'+(clip.frames.length-1)+'  -  replay '+f.t.toFixed(2)+'s  -  action '+(f.sourceTime??f.t).toFixed(2)+'s  -  wrist separation '+(100*gap).toFixed(1)+'cm';
  requestAnimationFrame(render);
 }
 requestAnimationFrame(render);
}
const code=`(${viewer.toString()})(${JSON.stringify(data)},${JSON.stringify(meshes)},${JSON.stringify(meta)});`;
const html=`<!doctype html><meta charset="utf-8"><title>Private native weapon review</title><style>body{margin:0;background:#141c27;color:#edf3fa;font:14px system-ui}header,aside{padding:12px 18px}h1{font-size:19px;margin:0 0 6px}button,select,input{margin:5px}canvas{display:block;width:100%;height:69vh;touch-action:none}#source,#limitations{color:#b8c8da;overflow-wrap:anywhere}#status{font-variant-numeric:tabular-nums}aside{max-width:1200px}</style><header><h1>Private native weapon overlay review  -  work in progress</h1><div id="source"></div><select id="mode"></select><button id="play">Pause</button><label>Time<input id="time" type="range" min="0" max="3" step="0.0166667" value="0"></label><label>Speed<select id="speed"><option value="1">1 - </option><option value="0.25"> - </option><option value="0.5"> - </option></select></label><br><label>Orbit<input id="orbit" type="range" min="-360" max="360" value="200"></label><label>Elevation<input id="elevation" type="range" min="-60" max="70" value="8"></label><label>Zoom<input id="zoom" type="range" min="0.5" max="2.5" step="0.05" value="1"></label><label><input id="upper" type="checkbox">Upper body</label><label><input id="weapon" type="checkbox" checked>Weapon</label><label><input id="joints" type="checkbox">Joint markers</label></header><canvas id="canvas"></canvas><aside><div id="status"></div><p>Drag to orbit. Scrub pauses playback. Body, hands, head and weapon use local installed-game geometry. Poses come directly from the compiled native replay; this viewer does not retarget or modify them.</p><p id="limitations"></p></aside><script>${code}</script>`;
fs.writeFileSync(output,html);
// Exercise exact standalone script, all selectors and the CPU skin/render path.
let pending=[],triangles=0;
const ctx=new Proxy({},{get:(_,key)=>key==='fill'?()=>triangles++:()=>{},set:()=>true});
const elements={};
for(const id of ['canvas','mode','source','limitations','play','time','speed','orbit','elevation','zoom','upper','weapon','joints','status'])elements[id]={value:({speed:1,orbit:200,elevation:8,zoom:1}[id]??0),checked:true,clientWidth:1000,clientHeight:700,append(){},getContext:()=>ctx};
const sandbox={document:{getElementById:id=>elements[id],createElement:()=>({})},performance:{now:()=>0},devicePixelRatio:1,requestAnimationFrame:fn=>pending.push(fn)};
vm.runInNewContext(code,sandbox);let time=0;
for(const clip of data.clips){elements.mode.value=clip.id;elements.mode.onchange();pending.shift()(time+=17);elements.time.value=.25;elements.time.oninput();pending.shift()(time+=17);if(!elements.status.textContent.startsWith(clip.id))throw Error('Mode render failed')}
const validation={output,input,clips:data.clips.map(c=>c.id),trianglesDrawn:triangles,framesTested:data.clips.length*2,privateLocalOnly:true,sourceSha256:meta.sha256};
fs.writeFileSync(output.replace(/\.html$/, '-validation.json'),JSON.stringify(validation,null,2));
console.log(JSON.stringify(validation,null,2));
