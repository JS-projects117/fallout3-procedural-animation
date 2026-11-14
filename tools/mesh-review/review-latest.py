import importlib.util,os,json,math,sys
from pathlib import Path
spec=importlib.util.spec_from_file_location('skin',Path(__file__).with_name('render-skin.py'));s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s)
np=s.np;Image=s.Image;ImageDraw=s.ImageDraw
path=Path(os.environ['LOCALAPPDATA'])/('FalloutProceduralAnimation/full-pose-'+(sys.argv[1] if len(sys.argv)>1 else '13924')+'.jsonl')
frames=[json.loads(l) for l in path.open()];rows=[]
for f in frames:
 b={b['name']:b['world'] for b in f['bones']};a=f['yaw'];r=np.array([[math.cos(a),0,math.sin(a)],[0,1,0],[-math.sin(a),0,math.cos(a)]])
 up=r@s.rotation(b['Bip01 Head']['q'])@np.array([1,0,0]);pitch=math.degrees(math.atan2(up[2],up[1]));feet=[r@np.array(b['Bip01 '+side+' Foot']['p']) for side in ['L','R']];hip=b['Bip01 Pelvis']['p'][1]
 rows.append(dict(t=f['time'],headPitch=pitch,hip=hip,footWidth=feet[1][0]-feet[0][0],footHeightDifference=abs(feet[1][1]-feet[0][1])))
print('frames',len(frames),'duration',frames[-1]['time'])
for key in ['headPitch','hip','footWidth','footHeightDifference']:
 vals=np.array([r[key] for r in rows]);print(key,'min/median/max',np.percentile(vals,[0,50,100]).round(3).tolist(),'max-time',rows[int(np.argmax(vals))]['t'])
Path('out/mesh-review/latest-capture-metrics.json').write_text(json.dumps(rows))
def render(times,name):
 im=Image.new('RGB',(1500,900),(25,29,35));d=ImageDraw.Draw(im)
 for row,angle in enumerate([0,math.pi/2,math.pi/4]):
  for col,t in enumerate(times):
   f=min(frames,key=lambda f:abs(f['time']-t));a=f['yaw']+angle;r=np.array([[math.cos(a),0,math.sin(a)],[0,1,0],[-math.sin(a),0,math.cos(a)]])
   project=lambda p:(col*250+125+p[0]*135,row*300+280-p[1]*135)
   faces=[]
   for mesh in s.meshes:
    v=s.skin(mesh,f['bones'])@r.T
    for ids in mesh['triangles']:
     tri=v[ids];n=np.cross(tri[1]-tri[0],tri[2]-tri[0]);n/=max(np.linalg.norm(n),1e-10);shade=.35+.65*abs(np.dot(n,np.array([.3,.5,.812])));faces.append((tri[:,2].mean(),[project(p) for p in tri],tuple(int(c*shade) for c in (176,198,215))))
   for _,pts,color in sorted(faces,key=lambda f:f[0]):d.polygon(pts,fill=color)
   h=next(b['world'] for b in f['bones'] if b['name']=='Bip01 Head');origin=r@np.array(h['p']);rot=r@s.rotation(h['q']);up=rot@np.array([1,0,0]);front=rot@np.array([0,0,-1]);p=project(origin);q=project(origin+up*.19);d.line([p,q],fill='#7fe0ca',width=6);d.line([project(origin+up*.12),project(origin+up*.12+front*.12)],fill='#ffbc69',width=3)
   d.text((col*250+8,row*300+8),f't={f["time"]:.2f} '+['front','side','oblique'][row],fill='white')
 im.save('out/mesh-review/'+name+'.png')
render([1,6,11,16,21,26],'latest-overview')
render([27,27.2,27.4,27.6,27.8,28],'latest-detail')
render([8.1,8.3,8.5,29.9,30.1,30.3],'latest-extremes')
