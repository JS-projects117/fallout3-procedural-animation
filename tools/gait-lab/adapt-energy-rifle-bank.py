"""CC BY rifle reload adaptation for a removable energy cell, without bolt racking."""
from pathlib import Path
import hashlib,json,struct
import numpy as np
from scipy.spatial.transform import Rotation as R,Slerp
root=Path(__file__).resolve().parents[2];folder=root/'out/weapon-research'
source=folder/'rifle-motion.bin';target=folder/'energy-rifle-motion.bin'
clips=[]
with source.open('rb') as f:
 header=f.read(20);magic,version,joints,count,mask=struct.unpack('<5I',header)
 assert (magic,version,joints)==(0x314D5746,3,17)
 for _ in range(count):
  n,duration=struct.unpack('<If',f.read(8));clips.append((duration,np.frombuffer(f.read(n*joints*28),dtype='<f4').reshape(n,joints,7).copy()))
a=clips[4][1];relative=R.from_quat(a[:,13,3:]).inv().apply(a[:,14,:3]-a[:,13,:3]);moving=np.flatnonzero(np.linalg.norm(relative-relative[0],axis=1)>.01);cut=int(moving[-1])+1
assert np.linalg.norm(relative[cut]-relative[0])<.001
end=clips[1][1][0];seat=relative[cut];seatq=R.from_quat(a[cut,13,3:]).inv()*R.from_quat(a[cut,14,3:])
frames=[]
for phase in np.linspace(0,1,151):
 if phase<=.75:
  t=phase/.75*cut;i=int(t);j=min(i+1,cut);u=t-i;left,right=a[i],a[j]
 else:
  u=(phase-.75)/.25;u=u*u*(3-2*u);left,right=a[cut],end
 pose=left*(1-u)+right*u
 for bone in range(joints):pose[bone,3:]=Slerp([0,1],R.from_quat([left[bone,3:],right[bone,3:]]))([u]).as_quat()[0]
 if phase>.75:
  gun=R.from_quat(pose[13,3:]);pose[14,:3]=pose[13,:3]+gun.apply(seat);pose[14,3:]=(gun*seatq).as_quat()
 frames.append(pose)
clips[4]=(2.5,np.array(frames));
with target.open('wb') as f:
 # No ballistic bolt channel is used for this energy mechanism.
 f.write(struct.pack('<5I',magic,version,joints,count,mask&~4))
 for duration,a in clips:f.write(struct.pack('<If',len(a),duration));f.write(a.astype('<f4').tobytes())
m=json.loads((folder/'rifle-motion-provenance.json').read_text());m['bankSha256']=hashlib.sha256(target.read_bytes()).hexdigest();m['propMask']=mask&~4
m['adaptation']={'sourceBankSha256':hashlib.sha256(source.read_bytes()).hexdigest(),'sourceReloadCutFrame':cut,'operation':'Retimed magazine exchange to first75percent, smooth return to aim, seated cell remains rigid in weapon frame; removed ballistic bolt channel.','nativeGeometryOrCurvesUsed':False}
m['attribution']+=' Adapted to energy-cell exchange with authored return and no bolt-racking gesture.'
(folder/'energy-rifle-motion-provenance.json').write_text(json.dumps(m,indent=2));(folder/'energy-rifle-motion-ATTRIBUTION.txt').write_text(m['attribution']+'\n'+m['sourceUrl']+'\n'+m['licenseUrl']+'\n');print(target)
