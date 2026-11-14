import json,os,subprocess,math,importlib.util
spec=importlib.util.spec_from_file_location("skin","tools/mesh-review/render-skin.py");skin=importlib.util.module_from_spec(spec);spec.loader.exec_module(skin)
sole=json.load(open("out/mesh-review/foot-sole-samples.json"))
subprocess.run(['node','tools/gait-lab/replay-ground-orientations.mjs'],check=True)
rotations=json.load(open('out/mesh-review/candidate-foot-rotations.json'))
from pathlib import Path
root=Path('out');frames=[json.loads(l) for l in (Path(os.environ['LOCALAPPDATA'])/('FalloutProceduralAnimation/ground-feet-'+os.environ.get('FPA_REVIEW_PID','9844')+'.jsonl')).open()];lines=[];used=[];prev=None
for f in frames:
 dt=(f['time']-prev['time']) if prev else 1/60
 if prev and (not 0<dt<.15 or f['session']!=prev['session']):dt=-1/60
 heights=[]
 for foot in f['feet']:
  hits=[r['point'][1] for r in foot['rays'] if r['accepted']];heights.append(max(hits) if hits else f['root'][1])
 clearances=[]
 for side,index in [('L',7),('R',15)]:
  rotated=skin.np.array(sole[side])@skin.rotation(rotations[len(used)][0 if side=='L' else 1]).T
  clearance=float(-rotated[:,1].min()+.005)
  ankle=skin.np.array(f['joints'][index]['requested']);points=rotated+ankle
  for foot in f['feet']:
   for ray in foot['rays']:
    if not ray['accepted']:continue
    delta=points-skin.np.array(ray['point']);near=skin.np.linalg.norm(delta[:,[0,2]],axis=1)<.045;n=ray['normal']
    if near.any():
     surface=ray['point'][1]-(n[0]*delta[near,0]+n[2]*delta[near,2])/n[1]
     clearance=max(clearance,float((surface-rotated[near,1]+.005).max())-heights[0 if side=='L' else 1])
  clearances.append(clearance)
 line=[dt,*f['root'],*[int(x['stance']) for x in f['feet']],*heights,.87182,.87182,*clearances,*[v for j in f['joints'] for v in j['requested']]]
 lines.append(' '.join(map(str,line)));used.append(f);prev=f
(root/'recorded-terrain-input.txt').write_text('\n'.join(lines));subprocess.run(['build/win32/Release/fpa_terrain_replay.exe',str(root/'recorded-terrain-input.txt'),str(root/'recorded-terrain-output.txt')],check=True)
outputs=[[float(v) for v in l.split()] for l in (root/'recorded-terrain-output.txt').read_text().splitlines()];metrics=[]
for i in range(1,len(used)):
 a,b=used[i-1:i+1];dt=b['time']-a['time']
 if not .001<dt<.1 or a['session']!=b['session']:continue
 old=b['joints'][0]['actual'][1]-a['joints'][0]['actual'][1];new=outputs[i][4]-outputs[i-1][4]
 metrics.append({'t':b['time'],'oldDelta':old,'newDelta':new,'oldSpeed':abs(old/dt),'newSpeed':abs(new/dt)})
print('Worst old/new hip speeds',max(x['oldSpeed'] for x in metrics),max(x['newSpeed'] for x in metrics));print('Worst original events',sorted(metrics,key=lambda x:x['oldSpeed'],reverse=True)[:4]);(root/'recorded-terrain-comparison.json').write_text(json.dumps(metrics))
