"""Measure installed HOLD helper response to an idle-to-motion input on a private UDP port.
Does not alter installation, launch Fallout, or touch normal helper ports.
"""
from pathlib import Path
import os,socket,struct,subprocess,time,json,math,hashlib,sys
root=Path(__file__).resolve().parents[2]
work=Path('C:/Program Files (x86)/Steam/steamapps/common/Fallout 3 goty/Data/FOSE/Plugins/mesquida-runtime/hold')
exe=work/'hold-controller.exe'
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as reserve:
 reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
p=subprocess.Popen([str(exe)],cwd=work,env=dict(os.environ,HOLD_LEARNED='1',HOLD_PORT=str(port)),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,creationflags=subprocess.CREATE_NO_WINDOW)
results=[]
try:
 with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as c:
  c.settimeout(.5)
  def request(session,frame,t,z,reset=False,x=0,armed=False):
   c.sendto(struct.pack('<4I8f',0x31415046,session,frame+1,int(reset)|(2 if armed else 0),t,x,0,z,0,.45,.44,.15),('127.0.0.1',port))
   data,addr=c.recvfrom(1024);v=struct.unpack('<4I65f',data)
   assert v[:3]==(0x31415046,session,frame+1) and addr[1]==port
   return [v[6+j*3:9+j*3] for j in range(21)]
  for n in range(40):
   try:request(900,0,0,0,True);break
   except (socket.timeout,ConnectionResetError):time.sleep(.05)
  else:raise RuntimeError('private helper did not become ready')
  session=1000
  extended='--extended' in sys.argv
  if extended:
   cases=[(60,idle,speed,direction,ramp,armed) for idle in [5,15] for speed in [1.4,3.2,5.8] for direction in ['forward','backward','strafe'] for ramp in ['linear10','classic'] for armed in [False,True]]
   cases += [(fps,15,3.2,'forward','linear10',True) for fps in [30,120]]
  else:cases=[(fps,1,speed,'forward','instant',False) for fps in [30,60,120] for speed in [1.4,3.2,5.8]]
  for fps,idle,speed,direction,ramp,armed in cases:
   session+=1;poses=[];distance=0;current=0
   for frame in range(fps*(idle+3)):
    t=frame/fps;dt=1/fps
    if t>idle:
     if ramp=='instant':current=speed
     elif ramp=='linear10':current=min(speed,current+10*dt)
     else:
      substeps=math.ceil(dt*240);step=dt/substeps
      for _ in range(substeps):
       current=max(0,current-max(current,1.3)*6*step);current+=min(speed-current,speed*10*step)
     distance+=current*dt
    x=distance if direction=='strafe' else 0
    z=-distance if direction=='forward' else distance if direction=='backward' else 0
    # Large absolute timestamps exercise the same float-time protocol used in game.
    pose=request(session,frame,t+600,z,frame==0,x,armed)
    assert all(math.isfinite(v) for pt in pose for v in pt)
    poses.append(pose)
   before=poses[fps*idle];latency=None
   for i in range(fps*idle+1,len(poses)):
    # Root-relative foot excursion; avoids treating world root translation as gait.
    excursion=max(math.dist(poses[i][j],before[j]) for j in [7,15])
    if excursion>.05:latency=i/fps-idle;break
   results.append({'fps':fps,'idle_s':idle,'speed_mps':speed,'direction':direction,'ramp':ramp,'armed':armed,'foot_excursion_5cm_latency_s':latency})

 report={'helper_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'metric':'first 5cm root-relative foot excursion after physical motion starts','cases':results,'limitations':'Synthetic steady speed onset; excludes engine eligibility and bridge pose application. Does not prove subjective visual quality.'}
 (root/('out/hold-startup-latency-extended.json' if extended else 'out/hold-startup-latency.json')).write_text(json.dumps(report,indent=2));print(json.dumps({'cases':len(results),'maximum_latency_s':max(x['foot_excursion_5cm_latency_s'] or 999 for x in results),'slowest':sorted(results,key=lambda x:x['foot_excursion_5cm_latency_s'] or 999,reverse=True)[:8]},indent=2))
finally:p.terminate();p.wait(timeout=5)
