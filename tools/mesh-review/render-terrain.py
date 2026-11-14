import importlib.util,json,math
spec=importlib.util.spec_from_file_location('skin','tools/mesh-review/render-skin.py');s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s)
np=s.np;data=json.load(open('tools/gait-lab/public/terrain-simulation.json'));im=s.Image.new('RGB',(1800,1050),(25,29,35));d=s.ImageDraw.Draw(im)
for row,name in enumerate(['down','up','fastDown']):
 for col,t in enumerate([.8,1,1.2,1.4,1.6,1.8]):
  f=min(data[name],key=lambda f:abs(f['t']-t));r=np.array([[0,0,1],[0,1,0],[-1,0,0]])
  project=lambda p:(col*300+150+p[0]*140,row*350+275-p[1]*140)
  for tread in f['treads']:
   z=tread['z'];y=tread['y'];depth=tread['depth'];a=project(np.array([z-depth/2,y,0]));b=project(np.array([z+depth/2,y,0]));
   if col*300<a[0]<(col+1)*300 and col*300<b[0]<(col+1)*300:d.line([a,b],fill='#c7a76a',width=3)
  faces=[]
  for mesh in s.meshes:
   v=s.skin(mesh,f['bones'])@r.T
   for ids in mesh['triangles']:
    tri=v[ids];n=np.cross(tri[1]-tri[0],tri[2]-tri[0]);n/=max(np.linalg.norm(n),1e-10);shade=.35+.65*abs(np.dot(n,np.array([.3,.5,.812])));faces.append((tri[:,2].mean(),[project(p) for p in tri],tuple(int(c*shade) for c in (176,198,215))))
  for _,pts,color in sorted(faces,key=lambda f:f[0]):d.polygon(pts,fill=color)
  d.text((col*300+8,row*350+8),name+f' t={t:.1f} synthetic stairs',fill='white')
im.save('out/mesh-review/terrain-review.png')
