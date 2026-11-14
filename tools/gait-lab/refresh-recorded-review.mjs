import fs from 'node:fs';import path from 'node:path';import {spawnSync} from 'node:child_process';import {build} from './node_modules/esbuild/lib/main.js';
const directory=path.join(process.env.LOCALAPPDATA,'FalloutProceduralAnimation');
const captures=fs.readdirSync(directory).filter(n=>/^ground-feet-\d+\.jsonl$/.test(n)).sort((a,b)=>fs.statSync(path.join(directory,b)).mtimeMs-fs.statSync(path.join(directory,a)).mtimeMs);
const pid=process.argv[2]||captures[0]?.match(/\d+/)[0];if(!pid)throw Error('No recorded ground capture available');
const env={...process.env,FPA_REVIEW_PID:pid};
function run(command,args){const r=spawnSync(command,args,{encoding:'utf8',env});if(r.status!==0)throw Error(r.stderr||r.stdout||'Replay failed');return r.stdout;}
run('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe',['--build','build/win32','--config','Release','--target','fpa_terrain_replay']);
run('python',['tools/mesh-review/replay-recorded-ground.py']);run(process.execPath,['tools/gait-lab/replay-ground-mesh.mjs']);run('python',['tools/mesh-review/check-contact-clearance.py']);run('python',['tools/mesh-review/check-contact-clearance.py','out/mesh-review/ground-candidate.jsonl']);
const jsonl=p=>fs.readFileSync(p,'utf8').trim().split('\n').map(JSON.parse);
const original=jsonl(path.join(directory,`full-pose-${pid}.jsonl`)),ground=jsonl(path.join(directory,`ground-feet-${pid}.jsonl`)),candidate=jsonl('out/mesh-review/ground-candidate.jsonl');
for(let i=0;i<candidate.length;i++){const f=candidate[i],g=ground[i];f.t=f.time;f.treads=g.feet.flatMap(foot=>foot.rays.filter(r=>r.accepted).map(r=>({x:r.point[0]-f.root[0],y:r.point[1]-f.root[1],z:r.point[2]-f.root[2],width:.09,depth:.09})));}
const publicPath='tools/gait-lab/public/';const terrain=JSON.parse(fs.readFileSync(publicPath+'terrain-simulation.json'));terrain.recordedGround=candidate;fs.writeFileSync(publicPath+'terrain-simulation.json',JSON.stringify(terrain));
fs.writeFileSync(publicPath+'latest-skeleton-capture.json',JSON.stringify(original.map(f=>({t:f.time,yaw:f.yaw,root:f.root,bones:f.bones}))));
const before=JSON.parse(fs.readFileSync('out/mesh-review/contact-clearance-report.json')),after=JSON.parse(fs.readFileSync('out/mesh-review/candidate-contact-clearance-report.json'));
const manifest={pid,frames:ground.length,beforeMaxSampledPenetration:Math.max(...before.map(f=>f.penetration)),candidateMaxSampledPenetration:Math.max(...after.map(f=>f.penetration)),scope:'Recorded game bones versus candidate retarget with the same recorded requested points and ground hits. Current native terrain code; candidate rotations used for clearance estimates; sampled terrain only. This mode evaluates terrain/body fitting, not changes to the upstream gait generator.',gameLaunched:false};
fs.writeFileSync(publicPath+'review-manifest.json',JSON.stringify(manifest,null,2));
await build({entryPoints:['tools/gait-lab/mesh-view.js'],outfile:publicPath+'mesh-view.js',bundle:true,platform:'browser',format:'esm'});
for(const name of ['mesh-view.html','mesh-view.js','terrain-simulation.json','latest-skeleton-capture.json','review-manifest.json'])fs.copyFileSync(publicPath+name,'tools/gait-lab/dist/'+name);
console.log(JSON.stringify(manifest,null,2));
