"""Package only CC0 upper-body motion; locomotion assets are never inputs."""
from pathlib import Path
import hashlib,json,struct
root=Path(__file__).resolve().parents[2]
source=root/'out/weapon-research/quaternius-clips.json'
data=json.loads(source.read_text())
keys=['hips','spine','chest','neck','head','leftClavicle','leftUpperArm','leftForearm','leftHand','rightClavicle','rightUpperArm','rightForearm','rightHand']
indices=[data['skeleton']['canonicalMapping'][k]['index'] for k in keys]
neutral=data['clips'][1]['frames'][0]
for name in ['ProceduralEquipReference','ProceduralHolsterReference']:
    data['clips'].append({'name':name,'duration':.7,'frames':[neutral,neutral]})
output=root/'out/weapon-research/weapon-motion.bin'
with output.open('wb') as f:
    f.write(struct.pack('<5I',0x314D5746,3,17,len(data['clips']),0))
    for clip in data['clips']:
        f.write(struct.pack('<If',len(clip['frames']),clip['duration']))
        for frame in clip['frames']:
            for i in indices:
                x,y,z=frame['worldPositions'][i]
                qx,qy,qz,qw=frame['worldRotations'][i]
                # Rotate world by180deg aboutY: source+Zforward -> Fallout-Z.
                f.write(struct.pack('<7f',-x,y,-z,qz,qw,-qx,-qy))
            for _ in range(4):f.write(struct.pack('<7f',0,0,0,0,0,0,1))
manifest={'source':'Quaternius Universal Animation Library Standard','url':'https://quaternius.com/packs/universalanimationlibrary.html',
          'license':'CC0-1.0','source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
          'bank_sha256':hashlib.sha256(output.read_bytes()).hexdigest(),'bones':keys,
          'clips':[{'index':i,'name':c['name'],'duration':c['duration'],'frames':len(c['frames'])} for i,c in enumerate(data['clips'])],
          'changes':'Upper-body joints only,60Hz,resampled from original GLB, world basis converted to Y-up/-Z-forward. Walking/running excluded.'}
(output.parent/'weapon-motion-provenance.json').write_text(json.dumps(manifest,indent=2))
print(output,output.stat().st_size)
