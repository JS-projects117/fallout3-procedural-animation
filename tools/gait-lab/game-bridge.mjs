import dgram from 'node:dgram';
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {ReferenceGait} from './motion.js';
import {MocapGait} from './mocap-gait.js';
import {LafanGait} from './lafan-gait.js';
import {V} from './rig.js';
import {resolveTuning} from './tuning.js';

export const BONE_NAMES=['hips','spine','chest','neck','head',...['left','right'].flatMap(s=>['Thigh','Shin','Foot','Toe','Shoulder','Arm','Forearm','Hand'].map(n=>s+n))];
export const MAGIC=0x31415046;
export function makeProcessor(settings) {
  const config=resolveTuning(settings);
  if(settings.motionModel&&!['lafan','cmu','procedural'].includes(settings.motionModel))throw new Error('Unknown motion model');
  const createGait=(p,input)=>settings.motionModel==='lafan'?new LafanGait(p):settings.motionModel==='cmu'?new MocapGait(p,input,settings.mocap):new ReferenceGait(p,input,1,config,true);
  let session,sequence,gait,lastTime,lastRoot,lastYaw,frames=0;
  return packet=>{
    if(packet.length!==48||packet.readUInt32LE(0)!==MAGIC)return null;
    const id=packet.readUInt32LE(4),seq=packet.readUInt32LE(8),flags=packet.readUInt32LE(12);
    const a=Array.from({length:8},(_,i)=>packet.readFloatLE(16+i*4));
    if(!a.every(Number.isFinite))return null;
    const [time,x,y,z,yaw,upper,lower,width]=a;
    if(upper<.15||upper>1||lower<.15||lower>1||width<.05||width>.6)return null;
    if(id===session&&seq<=sequence)return null;
    const root=V(x,0,z),elapsed=time-lastTime;
    const reset=!gait||id!==session||(flags&1)||elapsed<=0||elapsed>.15||root.distanceTo(lastRoot)>1.5;
    const dt=reset?1/60:elapsed;
    const velocity=reset?V():root.clone().sub(lastRoot).divideScalar(dt);
    if(velocity.length()>15)return null;
    const input={p:root,v:velocity,yaw,yawRate:reset?0:Math.atan2(Math.sin(yaw-lastYaw),Math.cos(yaw-lastYaw))/dt};
    if(reset)gait=createGait({upper,lower,width},input);
    let pose=gait.update(input,dt),recovered=false;
    // An impossible support solution must not strand the game on its last pose.
    // Replant the procedural controller at the current actor transform. This is
    // a visible recovery step, not a native-animation fallback or pelvis clamp.
    if(pose.points.hips.y<.25||pose.points.hips.y>1.8||!Number.isFinite(pose.points.hips.y)){
      const restart={...input,v:V(),yawRate:0};
      gait=createGait({upper,lower,width},restart);
      pose=gait.update(restart,dt);recovered=true;
    }
    const response=Buffer.alloc(24+BONE_NAMES.length*12);
    response.writeUInt32LE(MAGIC,0);response.writeUInt32LE(id,4);response.writeUInt32LE(seq,8);response.writeUInt32LE(flags|(settings.motionModel==='lafan'?96:settings.motionModel==='cmu'?32:0)|(recovered?4:0)|(pose.stance[0]?8:0)|(pose.stance[1]?16:0)|(Math.round((pose.contactWeight||0)*255)<<8)|(Math.min(255,Math.max(0,Math.round((pose.flightLift||0)*1000)))<<16),12);
    response.writeFloatLE(time,16);response.writeFloatLE(yaw,20);
    for(const [i,name] of BONE_NAMES.entries()){
      const p=pose.points[name].clone().sub(root);
      if(!p.toArray().every(Number.isFinite)||p.length()>3)return null;
      p.toArray().forEach((v,j)=>response.writeFloatLE(v,24+i*12+j*4));
    }
    session=id;sequence=seq;lastTime=time;lastRoot=root;lastYaw=yaw;frames++;
    return {response,frames,reset,recovered,hip:pose.points.hips.y,assisted:gait.releaseDiagnostics.assistedFrames,turnReplans:gait.releaseDiagnostics.turnReplans};
  };
}
if(process.argv[1]&&path.resolve(process.argv[1])===fileURLToPath(import.meta.url)){
  const settings=JSON.parse(fs.readFileSync(process.argv[2]||new URL('./preferred-settings.json',import.meta.url)));
  const directory=path.join(process.env.LOCALAPPDATA,'FalloutProceduralAnimation');fs.mkdirSync(directory,{recursive:true});
  const log=fs.createWriteStream(path.join(directory,'mesquida-helper.log'),{flags:'a'});
  const processPose=makeProcessor(settings),socket=dgram.createSocket('udp4');let lastLog=0,lastPacket=Date.now();
  socket.on('error',e=>{log.end(String(e)+'\n');socket.close();process.exitCode=1;});
  socket.on('message',(packet,remote)=>{
    if(remote.address!=='127.0.0.1')return;
    try{const result=processPose(packet);if(!result)return;lastPacket=Date.now();socket.send(result.response,remote.port,remote.address);
      if(result.reset||result.recovered||lastPacket-lastLog>1000){log.write(JSON.stringify({time:new Date().toISOString(),frames:result.frames,reset:result.reset,recovered:result.recovered,hip:result.hip,assisted:result.assisted,turnReplans:result.turnReplans})+'\n');lastLog=lastPacket;}
    }catch(e){log.write(String(e)+'\n');}
  });
  socket.bind(5182,'127.0.0.1',()=>{log.write('Ready: '+(settings.motionModel==='lafan'?'LAFAN full-body trial':settings.motionModel==='cmu'?'CMU 07_01 captured walk':'Mesquida procedural gait')+', loopback port 5182\n');console.log('Mesquida bridge ready on 127.0.0.1:5182');});
  // Keep serving across long pauses, menus, and overnight game sessions. The
  // launcher reuses this loopback listener; inactivity is not a shutdown signal.
}
