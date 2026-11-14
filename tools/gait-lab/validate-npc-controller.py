"""Exercise independent NPC sockets and more actors than the old 32-session cap."""
import os,socket,struct,subprocess,time,json,math
from pathlib import Path
root=Path(__file__).resolve().parents[2]
exe=root/'out/distributable-trials/hold-npc/build/Release/hold-npc-controller.exe'
cwd=root/'out/distributable-trials/hold';procs=[];streams=[];sockets=[]
try:
 for port in (5185,5186):
  env=dict(os.environ,HOLD_PORT=str(port),HOLD_LEARNED='0')
  stream=open(root/f'out/weapon-research/npc-helper-{port}-test.log','w');streams.append(stream)
  procs.append(subprocess.Popen([str(exe)],cwd=cwd,env=env,stdout=stream,stderr=stream,creationflags=subprocess.CREATE_NO_WINDOW))
 for _ in range(41):
  s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(('127.0.0.1',0));s.settimeout(30);sockets.append(s)
 # Allow the shared motion database to load before sending.
 time.sleep(3)
 peak=0.;durations=[]
 for frame in range(90):
  begin=time.perf_counter()
  for i,s in enumerate(sockets):
   actor=0 if i==40 else i
   session=100+actor+(1000 if actor==17 and frame>=45 else 0)
   t=frame/60;speed=.8+actor*.025;yaw=actor*.09
   request=struct.pack('<4I8f',0x31415046,session,frame+1,int(frame==0 or (actor==17 and frame==45)),t,actor*3+math.sin(yaw)*speed*t,0,math.cos(yaw)*speed*t,yaw,.46,.42,.2)
   s.sendto(request,('127.0.0.1',5186 if i==40 else 5185))
  responses=[]
  for i,s in enumerate(sockets):
   raw,addr=s.recvfrom(1024);values=struct.unpack('<4I65f',raw)
   assert len(raw)==276 and values[0]==0x31415046 and values[2]==frame+1
   assert all(math.isfinite(v) for v in values[4:]);responses.append(values)
  peak=max(peak,max(abs(a-b) for a,b in zip(responses[0][6:],responses[40][6:])))
  durations.append(time.perf_counter()-begin)
 assert peak<1e-7,peak
 report=dict(actors=40,framesPerActor=90,comparison='Actor 0 in crowd vs isolated controller, including another actor session reset',maximumPoseDifference=peak,meanBatchMs=sum(durations[1:])/89*1000,maxBatchMs=max(durations[1:])*1000)
 (root/'out/weapon-research/npc-helper-validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
finally:
 for s in sockets:s.close()
 for p in procs:
  p.terminate();p.wait(timeout=10)
 for f in streams:f.close()
