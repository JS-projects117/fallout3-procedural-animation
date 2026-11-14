"""CPU-skin offline weapon previews on the captured Fallout body for review."""
from pathlib import Path
import json
import math
import sys
import numpy as np
from PIL import Image, ImageDraw

root=Path(__file__).resolve().parents[2]
directory=root/'out/reference-comparison'
input_path=Path(sys.argv[1]) if len(sys.argv)>1 else directory/'weapon-preview.json'
data=json.loads(input_path.read_text())
prefix='weapon-'+input_path.stem.removeprefix('weapon-')+'-private'
meshes=json.loads((directory/'candidates/body-skin.json').read_text())
lookup={name:i for i,name in enumerate(data['names'])}
private=root/'out/weapon-research/private-geometry'
meshes+=json.loads((private/'hands-skin.json').read_text())
has_head=(private/'head-skin.json').exists()
if has_head:meshes+=json.loads((private/'head-skin.json').read_text())
has_weapon='Weapon' in lookup
if has_weapon:meshes+=json.loads(Path(data.get('weaponSkin',str(private/'10mmpistol-skin.json'))).read_text())

def rotation(q):
    x,y,z,w=np.asarray(q)/np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                     [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                     [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])

C=np.array([[1,0,0],[0,0,1],[0,-1,0]])/70
prepared=[]
for mesh in meshes:
    vertices=np.asarray(mesh['vertices'])
    influences=[]
    for bone in mesh['bones']:
        if not bone['weights']:continue
        indices=np.asarray([p[0] for p in bone['weights']])
        weights=np.asarray([p[1] for p in bone['weights']])
        local=(np.c_[vertices[indices],np.ones(len(indices))]@np.asarray(bone['bind']))[:,:3]@C.T
        influences.append((lookup[bone['name']],indices,weights,local))
    prepared.append((len(vertices),np.asarray(mesh['triangles']),influences))

def skin(frame):
    positions=np.asarray(frame['p']);rotations=[rotation(q) for q in frame['q']]
    result=[]
    for count,triangles,influences in prepared:
        if influences and not any(frame.get('visible',[True]*len(positions))[joint] for joint,_,_,_ in influences):continue
        out=np.zeros((count,3))
        for joint,indices,weights,local in influences:
            out[indices]+=(local@rotations[joint].T+positions[joint])*weights[:,None]
        result.append((out,triangles))
    return result

metrics={'source':str(input_path),'privateLocalReviewOnly':True,'weaponMeshIncluded':has_weapon,'limitations':data.get('limitations',[])+[
    'Bethesda body, hands and weapon geometry are private local review inputs. Do not distribute these assets. Generic native head geometry is included when available.',
    'Wrist-center separation measures relative placement, not palm-contact error; anatomical grip offsets must be calibrated.'],
    'previousJSPreviewReviewNotAssessmentOfNewInput':{
        'aimFire':'Support wrist is visibly below/behind primary wrist; directional retarget alone does not preserve a two-handed grip.',
        'reload':'Reach-down and return are recognizable, but no magazine/slide socket or timed contact constraint exists. Returned support hand remains displaced.',
        'relaxed':'Uses unchanged accepted learned HOLD arm poses; placeholder follows right wrist with an illustrative forearm direction.',
        'twist':'Actual hand skin included; inspect grip, palm orientation, cuff seam and inherited finger pose in these images.',
        'recommendation':'Use calibrated weapon-relative contact IK for aim/fire and phase-specific reload targets. Validate real hand mesh before approving grip or twist.'},'clips':[]}
for clip in data['clips']:
    # Cover early, middle and late action phases without wrapping the last frame.
    times=clip.get('reviewTimes',[clip.get('sourceDuration',clip['frames'][-1]['t'])*f for f in [0,.2,.45,.7,.95]])
    selected=[min(clip['frames'],key=lambda f:abs(f['t']-t)) for t in times]
    image=Image.new('RGB',(1800,960),(25,29,35));draw=ImageDraw.Draw(image)
    draw.text((12,10),clip.get('label',clip['id'])+' | PRIVATE Fallout body+hands'+('+weapon' if has_weapon else '')+' skin'+(' + generic head' if has_head else ', red head marker')+' | local review only',fill='white')
    clip_metrics={'id':clip['id'],'frames':[]}
    for col,frame in enumerate(selected):
        positions=np.asarray(frame['p']);posed=skin(frame)
        center=positions[lookup['Bip01 Pelvis']].copy();center[1]+=data.get('reviewCamera',{}).get('centerHeight',.38)
        hand_gap=np.linalg.norm(positions[lookup['Bip01 L Hand']]-positions[lookup['Bip01 R Hand']])
        item={'time':frame['t'],'sourceTime':frame.get('sourceTime',frame['t']),'handDistanceMeters':float(hand_gap),'elbowAngleDegrees':{}}
        for side in ['L','R']:
            a,b,c=[positions[lookup[f'Bip01 {side} {name}']] for name in ['UpperArm','Forearm','Hand']]
            u=a-b;v=c-b;item['elbowAngleDegrees'][side]=float(np.degrees(np.arccos(np.clip(np.dot(u,v)/(np.linalg.norm(u)*np.linalg.norm(v)),-1,1))))
        clip_metrics['frames'].append(item)
        # Account for accepted body's turning when presenting fixed body views.
        across=positions[lookup['Bip01 R Thigh']]-positions[lookup['Bip01 L Thigh']]
        yaw=math.atan2(across[2],across[0])
        for row,(label,offset) in enumerate([('FRONT 3/4',math.pi+.35),('SIDE',math.pi/2)]):
            angle=yaw+offset
            camera=np.array([[math.cos(angle),0,math.sin(angle)],[0,1,0],[-math.sin(angle),0,math.cos(angle)]])
            scale=data.get('reviewCamera',{}).get('scale',290 if row else 370)
            horizontal=data.get('reviewCamera',{}).get('horizontal',260 if row else 180)
            vertical=data.get('reviewCamera',{}).get('vertical',310)
            def project(points):
                p=(np.asarray(points)-center)@camera.T
                return np.c_[col*360+horizontal+p[...,0]*scale,row*455+vertical-p[...,1]*scale]
            faces=[]
            for vertices,triangles in posed:
                world=(vertices-center)@camera.T
                for ids in triangles:
                    triangle=world[ids];normal=np.cross(triangle[1]-triangle[0],triangle[2]-triangle[0]);normal/=max(np.linalg.norm(normal),1e-10)
                    shade=.35+.65*abs(np.dot(normal,[.3,.5,.812]))
                    points=[(col*360+horizontal+p[0]*scale,row*455+vertical-p[1]*scale) for p in triangle]
                    faces.append((triangle[:,2].mean(),points,tuple(int(c*shade) for c in (176,198,215))))
            # Clip each rendered panel so body legs cannot overlap neighboring panels.
            panel=Image.new('RGB',(360,430),(25,29,35));pd=ImageDraw.Draw(panel)
            for _,points,color in sorted(faces,key=lambda f:f[0]):
                pd.polygon([(x-col*360,y-row*455-35) for x,y in points],fill=color)
            image.paste(panel,(col*360,row*455+35))
            for point in frame.get('collisionPoints',[]):
                contact=project([point])[0]
                draw.ellipse((contact[0]-2,contact[1]-2,contact[0]+2,contact[1]+2),fill='#ff364e')
            head=project([positions[lookup['Bip01 Head']]])[0];radius=25
            if not has_head:draw.ellipse((head[0]-radius,head[1]-radius,head[0]+radius,head[1]+radius),outline='#ff7e8d',width=3)
            if not has_weapon and 'placeholder' in frame:
                gun=project([frame['placeholder']['handle'],frame['placeholder']['muzzle']]);draw.line([tuple(p) for p in gun],fill='#ffb347',width=6)
            for side,color in [('L','#7dffa8'),('R','#e2adff')]:
                wrist=project([positions[lookup[f'Bip01 {side} Hand']]])[0]
                draw.ellipse((wrist[0]-4,wrist[1]-4,wrist[0]+4,wrist[1]+4),fill=color)
            draw.text((col*360+8,row*455+38),f'{label}  t {frame["t"]:.2f}s  phase {frame.get("phase",0):.2f}',fill='white')
            draw.text((col*360+8,row*455+56),f'wrist separation {hand_gap*100:.1f}cm',fill='#b4c3d3')
    file=directory/f'{prefix}-{clip["id"]}-contact-sheet.png';image.save(file);print(file)
    metrics['clips'].append(clip_metrics)
(directory/f'{prefix}-render-metrics.json').write_text(json.dumps(metrics,indent=2))
