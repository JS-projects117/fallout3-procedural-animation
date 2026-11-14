import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {makeProcessor,MAGIC,BONE_NAMES} from './game-bridge.mjs';
const settings=JSON.parse(fs.readFileSync(new URL('./preferred-settings.json',import.meta.url)));
function packet(n,{session=1,time=n/60,x=0,z=-n/60,flags=0}={}){
 const b=Buffer.alloc(48);[MAGIC,session,n,flags].forEach((v,i)=>b.writeUInt32LE(v,i*4));
 [time,x,0,z,0,.45665,.41517,.19944].forEach((v,i)=>b.writeFloatLE(v,16+i*4));return b;
}
test('bridge streams finite poses and resets across loads, ignores stale and invalid packets',()=>{
 const process=makeProcessor(settings);let last;
 for(let n=1;n<=360;n++){
  const result=process(packet(n));assert.ok(result);last=result.response;
  assert.equal(last.length,276);assert.equal(last.readUInt32LE(8),n);
  for(let i=24;i<last.length;i+=4)assert.ok(Number.isFinite(last.readFloatLE(i)));
 }
 assert.ok(last.readFloatLE(28)>.3,'pelvis stays above the ground');
 assert.equal(process(packet(350)),null);
 assert.equal(process(Buffer.alloc(4)),null);
 const invalid=packet(361);invalid.writeFloatLE(NaN,16);assert.equal(process(invalid),null);
 assert.ok(process(packet(1,{session:2,time:0,x:100})).reset);
 assert.ok(process(packet(2,{session:2,time:1/60,x:200})).reset);
 assert.equal(BONE_NAMES.length,21);
});
test('game packet sequence is deterministic',()=>{
 const a=makeProcessor(settings),b=makeProcessor(settings);
 for(let i=1;i<120;i++)assert.deepEqual(a(packet(i)).response,b(packet(i)).response);
});
