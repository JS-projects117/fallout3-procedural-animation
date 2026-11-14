"""Exercise the real learned helper protocol on an isolated loopback port."""
from pathlib import Path
import json,os,socket,struct,subprocess,time
import numpy as np
root=Path(__file__).resolve().parents[2];work=root/'out/distributable-trials/hold'
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as reserve:
    reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
env=dict(os.environ,HOLD_LEARNED='1',HOLD_PORT=str(port))
process=subprocess.Popen([str(work/'build/Release/hold-controller.exe')],cwd=work,env=env,
    stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
results=[]
try:
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
        client.settimeout(.5)
        deadline=time.time()+10
        while True:
            if process.poll() is not None:raise RuntimeError(process.stderr.read().decode())
            client.sendto(struct.pack('<4I8f',0x31415046,900,1,1,0,0,0,0,0,.45,.44,.15),('127.0.0.1',port))
            try: client.recvfrom(1024);break
            except (socket.timeout,ConnectionResetError):
                if time.time()>deadline:raise
                time.sleep(.05)
        for session,leg in [(901,.8),(902,1.0)]:
            poses=[];previous=None
            for frame in range(360):
                t=frame/60;z=-max(0,t-1)*1.4
                client.sendto(struct.pack('<4I8f',0x31415046,session,frame+1,int(frame==0),t,0,0,z,0,leg*.51,leg*.49,.15),('127.0.0.1',port))
                response,address=client.recvfrom(1024)
                if len(response)!=276 or address[1]!=port:raise RuntimeError('Wrong response shape or sender')
                values=struct.unpack('<4I65f',response)
                if values[:3]!=(0x31415046,session,frame+1):raise RuntimeError('Wrong response identity')
                pose=np.asarray(values[6:]).reshape(21,3)
                if not np.isfinite(pose).all():raise RuntimeError('Nonfinite game pose')
                poses.append(pose)
            p=np.asarray(poses)
            chest_step=float(np.abs(np.diff(p[:,2,1])).max())
            if chest_step>.035:raise RuntimeError(f'Abrupt chest step {chest_step}')
            results.append(dict(session=session,leg_length=leg,frames=len(p),max_chest_vertical_step=chest_step))
    report=dict(passed=True,mode='trained HOLD',isolated_port=port,actors=results)
    (work/'resources/udp-validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
finally:
    process.terminate();process.wait(timeout=5)
