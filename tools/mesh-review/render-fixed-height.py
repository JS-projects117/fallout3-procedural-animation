import importlib.util,json,os,math
from pathlib import Path
spec=importlib.util.spec_from_file_location('skin','tools/mesh-review/render-skin.py');s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s);np=s.np
p=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation';actual=[json.loads(l) for l in (p/'full-pose-9844.jsonl').open()];candidate=[json.loads(l) for l in Path('out/mesh-review/ground-candidate.jsonl').open()];ground=[json.loads(l) for l in (p/'ground-feet-9844.jsonl').open()]
for start in [9.35,11.35,37.35]:
 times=[start+i*.08 for i in range(6)];selected=[[min(frames,key=lambda f:abs(f['time']-t)) for t in times] for frames in [actual,candidate]]
 reference=selected[0][0]['root'][1];ys=[f['root'][1]-reference for row in selected for f in row];low=min(ys)-.2;high=max(ys)+2;scale=360/(high-low)
 im=s.Image.new('RGB',(1800,880),(25,29,35));d=s.ImageDraw.Draw(im)
 for row,frames in enumerate(selected):
  for col,f in enumerate(frames):
   a=f['yaw']+math.pi/2;r=np.array([[math.cos(a),0,math.sin(a)],[0,1,0],[-math.sin(a),0,math.cos(a)]])
   dy=f['root'][1]-reference
   project=lambda p:(col*300+150+p[0]*scale,row*440+420-(p[1]-low)*scale)
   for y in np.arange(math.floor(low*2)/2,high,.5):
    liney=project([0,y,0])[1];d.line([(col*300,liney),((col+1)*300,liney)],fill='#34424f');d.text((col*300+3,liney-12),f'{y:+.1f}m',fill='#718798')
   faces=[]
   for mesh in s.meshes:
    v=s.skin(mesh,f['bones'])@r.T;v[:,1]+=dy
    for ids in mesh['triangles']:
     tri=v[ids];n=np.cross(tri[1]-tri[0],tri[2]-tri[0]);n/=max(np.linalg.norm(n),1e-10);shade=.35+.65*abs(np.dot(n,[.3,.5,.812]));faces.append((tri[:,2].mean(),[project(v) for v in tri],tuple(int(c*shade) for c in (176,198,215))))
   for _,pts,color in sorted(faces,key=lambda f:f[0]):d.polygon(pts,fill=color)
   g=min(ground,key=lambda g:abs(g['tick']-f['tick']))
   for foot in g['feet']:
    for ray in foot['rays']:
     if not ray['accepted']:continue
     q=(np.array(ray['point'])-f['root'])@r.T;q[1]+=dy;l=q.copy();rr=q.copy();l[0]-=.045;rr[0]+=.045;d.line([project(l),project(rr)],fill='#ff8066',width=3)
   d.text((col*300+8,row*440+8),('Recorded' if row==0 else 'Candidate')+f' t={f["time"]:.3f}',fill='white')
 im.save(f'out/mesh-review/fixed-height-{start:g}.png')
