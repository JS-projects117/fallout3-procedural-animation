import json,os,math,subprocess
from pathlib import Path
root=Path.cwd();rows=[json.loads(l) for l in open(Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/npc-poses-30488.jsonl')];samples=[];request=[]
for f in rows:
 b=f['bones']
 for h,k,a in [(2,3,4),(6,7,8)]:
  if b[k]['parent']!=h or b[a]['parent']!=k:continue
  points=[b[i]['p'] for i in [h,k,a]];samples.append((f,points));request.append(' '.join(map(str,[f['yaw']]+sum(points,[]))))
r=subprocess.run(['build/win32/Release/fpa_mesquida_tests.exe','--knee-review'],input='\n'.join(request)+'\n',capture_output=True,text=True);assert r.returncode==0,r.stderr
output=[list(map(float,l.split())) for l in r.stdout.splitlines()];assert len(output)==len(samples)
def signed(points,yaw):
 h,k,a=points;axis=[a[j]-h[j] for j in range(3)];v=[k[j]-h[j] for j in range(3)];t=sum(v[j]*axis[j] for j in range(3))/sum(x*x for x in axis);bend=[v[j]-axis[j]*t for j in range(3)];return bend[0]*math.sin(yaw)-bend[2]*math.cos(yaw)
bad=[];after=0;peak=0
for (f,p),v in zip(samples,output):
 old=signed(p,f['yaw']);new=[p[0],v[:3],v[3:]];after+=signed(new,f['yaw'])<-.02
 if old<-.02:bad.append((old,f,p,new))
 peak=max(peak,math.dist(p[2],v[3:]))
report=dict(legSamples=len(samples),invertedBefore=len(bad),invertedAfter=after,maxEndpointAdjustmentMeters=peak)
Path('out/weapon-research/npc-knee-review.json').write_text(json.dumps(report,indent=2));print(report)
from PIL import Image,ImageDraw
image=Image.new('RGB',(1500,680),'#171c23');draw=ImageDraw.Draw(image)
draw.text((20,12),'RECORDED NPC KNEES: red = before, green = corrected. Facing right. Same segment lengths.',fill='white')
for col,(value,f,p,new) in enumerate(sorted(bad,key=lambda x:x[0])[:6]):
 x=col*250+115;y=170;heading=f['yaw'];hip=p[0]
 def screen(point):return (x+((point[0]-hip[0])*math.sin(heading)-(point[2]-hip[2])*math.cos(heading))*420,y-(point[1]-hip[1])*420)
 for points,color in [(p,'#ff6b78'),(new,'#67e5a6')]:
  xy=[screen(pt) for pt in points];draw.line(xy,fill=color,width=4)
  for a,b in xy:draw.ellipse((a-5,b-5,a+5,b+5),fill=color)
 draw.text((col*250+12,60),f"NPC {f['actor']:08X}\ntime {f['time']:.2f}\nbackward knee {value*100:.1f} cm",fill='white')
image.save('out/reference-comparison/npc-knee-correction.png')
