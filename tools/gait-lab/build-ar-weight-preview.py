"""Rebuild the private AR review with the exact compiled runtime solver."""
import json, subprocess, sys
from pathlib import Path
root=Path(__file__).resolve().parents[2]
def run(*args):subprocess.run(list(map(str,args)),cwd=root,check=True)
run(sys.executable,root/'tools/gait-lab/replay-weapon-overlay.py',root/'out/weapon-research/private-geometry/native-family-fixtures-v2/native-2haaimis-nonaccum.json',root/'out/weapon-research/rifle-motion.bin',6,0,'--native-rifle','--weight-review')
folder=root/'out/reference-comparison'
data=json.loads((folder/'weapon-native-rifle-preview-weight-review.json').read_text())
data['limitations']=['Locally sampled native carry/fire/reload poses with compiled procedural weight and recoil. HOLD supplies walking. Preview only; installed game unchanged.','Fire previews use animation-phase events; live runtime uses consumed rounds when available. Three different procedural bursts: 0.4-2.4, 4.4-6.4 and 8.4-10.4 seconds, with recovery between. No muzzle flash, audio or projectiles.','Reload retains exact native hand/magazine choreography; added weight is disabled during reload.']
outputs={'walking-rifle':'walking','standing-firing':'firing','walking-firing':'walking-firing','reload':'walking-reload','standing-reload':'reload'}
for clip in data['clips']:
 if 'firing' in clip['id']:clip['reviewTimes']=[.45,.62,4.45,8.45,10.8]
 output=folder/('weapon-ar-'+outputs[clip['id']])
 output.with_suffix('.json').write_text(json.dumps(dict(data,clips=[clip])))
 run('node',root/'tools/gait-lab/build-native-weapon-viewer.mjs',output.with_suffix('.json'),output.with_suffix('.html'))
