"""Adapt CC-BY minigun recording to a left loading hand; no game data input."""
from pathlib import Path
import hashlib,json,struct
import numpy as np
from scipy.spatial.transform import Rotation as R

root=Path(__file__).resolve().parents[2]
folder=root/'out/weapon-research'
source=folder/'heavy-motion.bin'
target=folder/'heavy-leftload-motion.bin'
reflection=np.diag([-1.,1.,1.])
# Anatomical palms retain +X little-to-index and +Y wrist-to-middle.
# Mirroring reverses their cross product, so flip local Z to stay right-handed.
palm_local=np.diag([1.,1.,-1.])
swap=[0,1,2,3,4,9,10,11,12,5,6,7,8,13,14,15,16]
with source.open('rb') as src,target.open('wb') as dst:
 header=src.read(20);magic,version,joints,clips,mask=struct.unpack('<5I',header)
 assert (magic,version,joints)==(0x314D5746,3,17)
 dst.write(header)
 for _ in range(clips):
  block=src.read(8);count,duration=struct.unpack('<If',block);dst.write(block)
  values=np.frombuffer(src.read(count*joints*28),dtype='<f4').reshape(count,joints,7).copy()
  values=values[:,swap,:]
  values[:,:,:3]=values[:,:,:3]@reflection
  for joint in range(joints):
   if joint<5 or (joint>=13 and not mask&(1<<(joint-13))):
    continue
   local=palm_local if joint in (8,12) else reflection
   matrices=R.from_quat(values[:,joint,3:]).as_matrix()
   values[:,joint,3:]=R.from_matrix(reflection@matrices@local).as_quat()
  dst.write(values.astype('<f4').tobytes())
 assert not src.read(1)
manifest=json.loads((folder/'heavy-motion-provenance.json').read_text())
manifest['bankSha256']=hashlib.sha256(target.read_bytes()).hexdigest()
manifest['adaptation']={'operation':'Sagittal reflection of all clips, arm side swap, anatomical palm frame correction',
 'purpose':'Right supporting hand and left loading hand for Fallout minigun mechanism',
 'sourceBankSha256':hashlib.sha256(source.read_bytes()).hexdigest(),
 'nativeGeometryOrCurvesUsed':False,'nativeContactValidated':False}
manifest['attribution']+=' Mirrored and arm sides exchanged for left-hand loading.'
(folder/'heavy-leftload-motion-provenance.json').write_text(json.dumps(manifest,indent=2))
(folder/'heavy-leftload-motion-ATTRIBUTION.txt').write_text(manifest['attribution']+'\n'+manifest['sourceUrl']+'\n'+manifest['licenseUrl']+'\n')
print(target)
