import importlib.util,json,os,math,sys
from pathlib import Path
spec=importlib.util.spec_from_file_location('skin','tools/mesh-review/render-skin.py');s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s);np=s.np
p=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation';gs=[json.loads(l) for l in (p/('ground-feet-'+os.environ.get('FPA_REVIEW_PID','9844')+'.jsonl')).open()];fs=[json.loads(l) for l in (Path(sys.argv[1]) if len(sys.argv)>1 else p/('full-pose-'+os.environ.get('FPA_REVIEW_PID','9844')+'.jsonl')).open()];ticks=np.array([f['tick'] for f in fs]);records=[]
for g in gs:
 i=int(np.argmin(abs(ticks-g['tick'])))
 if abs(ticks[i]-g['tick'])>20:continue
 f=fs[i];vertices=np.concatenate([s.skin(m,f['bones']) for m in s.meshes])+np.array(f['root']);minimum=0;valid=False
 for foot in g['feet']:
  for ray in foot['rays']:
   if not ray['accepted']:continue
   q=np.array(ray['point']);n=np.array(ray['normal']);d=vertices-q;near=np.linalg.norm(d[:,[0,2]],axis=1)<.045
   if near.any():valid=True;minimum=min(minimum,float(np.min(d[near]@n)))
 if valid:records.append({'time':g['time'],'penetration':-minimum,'captureIndex':i,'ground':g})
records.sort(key=lambda x:x['penetration'],reverse=True);print('Matched samples',len(records));print([(round(r['time'],3),round(r['penetration'],3)) for r in records[:10]])
Path('out/mesh-review/'+('candidate-' if len(sys.argv)>1 else '')+'contact-clearance-report.json').write_text(json.dumps([{k:v for k,v in r.items() if k!='ground'} for r in records],indent=2))
# Selected distinct moments; rays indicate local sampled patches, not a reconstructed stair mesh.
selected=[]
for r in records:
 if all(abs(r['time']-x['time'])>.5 for x in selected):selected.append(r)
 if len(selected)==6:break
im=s.Image.new('RGB',(1800,750),(25,29,35));d=s.ImageDraw.Draw(im)
for col,record in enumerate(selected):
 f=fs[record['captureIndex']];g=record['ground'];a=f['yaw']+math.pi/2;r=np.array([[math.cos(a),0,math.sin(a)],[0,1,0],[-math.sin(a),0,math.cos(a)]])
 for row in range(2):
  scale=160 if row==0 else 330;offset=0 if row==0 else .05
  project=lambda p:(col*300+150+p[0]*scale,row*375+340-(p[1]-offset)*scale)
  faces=[]
  for mesh in s.meshes:
   v=s.skin(mesh,f['bones'])@r.T
   for ids in mesh['triangles']:
    tri=v[ids]
    if row==1 and min(tri[:,1])>.9:continue
    n=np.cross(tri[1]-tri[0],tri[2]-tri[0]);n/=max(np.linalg.norm(n),1e-10);shade=.35+.65*abs(np.dot(n,[.3,.5,.812]));faces.append((tri[:,2].mean(),[project(v) for v in tri],tuple(int(c*shade) for c in (176,198,215))))
  for _,pts,color in sorted(faces,key=lambda x:x[0]):d.polygon(pts,fill=color)
  for foot in g['feet']:
   for ray in foot['rays']:
    if ray['accepted']:
     q=(np.array(ray['point'])-np.array(f['root']))@r.T;left=q.copy();left[0]-=.045;right=q.copy();right[0]+=.045;d.line([project(left),project(right)],fill='#ff6666',width=4)
  d.text((col*300+8,row*375+8),f't={record["time"]:.2f} depth={record["penetration"]*100:.1f}cm',fill='white')
im.save('out/mesh-review/'+('candidate-' if len(sys.argv)>1 else 'actual-')+'ground-clearance.png')
