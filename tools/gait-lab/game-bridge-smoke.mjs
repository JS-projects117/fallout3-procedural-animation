import {spawn} from 'node:child_process';
import dgram from 'node:dgram';
import {once} from 'node:events';
import {fileURLToPath} from 'node:url';
import assert from 'node:assert/strict';
const helper=fileURLToPath(new URL('../../out/mesquida-package/game-bridge.mjs',import.meta.url));
const child=spawn(process.execPath,[helper],{windowsHide:true,stdio:['ignore','pipe','pipe']});
const socket=dgram.createSocket('udp4');
const timeout=setTimeout(()=>{console.error('Bridge smoke test timed out');child.kill();socket.close();process.exitCode=1;},10000);
try{
 await Promise.race([once(child.stdout,'data'),once(child,'exit').then(()=>{throw new Error('Helper exited before ready');})]);
 for(let n=1;n<=90;n++){
  const packet=Buffer.alloc(48);[0x31415046,987654,n,n===1?1:0].forEach((v,i)=>packet.writeUInt32LE(v,i*4));
  [n/60,0,0,-n/60,0,.45665,.41517,.19944].forEach((v,i)=>packet.writeFloatLE(v,16+i*4));
  const reply=once(socket,'message');socket.send(packet,5182,'127.0.0.1');
  const [response]=await reply;assert.equal(response.length,276);assert.equal(response.readUInt32LE(8),n);
 }
 console.log('Packaged helper passed 90 real loopback request/pose exchanges');
}finally{clearTimeout(timeout);socket.close();child.kill();}
