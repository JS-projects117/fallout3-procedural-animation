"""Local recorded-pose review: sample weapon vertices against the skinned body.

Two orthogonal ray-parity tests must agree. Reports sampled intersections,
not a continuous collision guarantee; open meshes and exact tangencies can
remain ambiguous. No Bethesda assets are exported outside the local workspace.
"""
import json, os, sys
from pathlib import Path
import numpy as np
from collections import Counter
from scipy.spatial.transform import Rotation
from scipy.spatial import cKDTree

root=Path(__file__).resolve().parents[2]
pid=sys.argv[1] if len(sys.argv)>1 else '27056'
directory=root/'out/reference-comparison'
private=root/'out/weapon-research/private-geometry'
body=json.loads((directory/'candidates/body-skin.json').read_text())
# Nearest skinned surface's dominant bone distinguishes likely torso contact
# from gripping-arm contact. This is a diagnostic classification, not anatomy.
body_labels=[]
for mesh in body:
    labels=np.full(len(mesh['vertices']),'unknown',dtype=object)
    strongest=np.zeros(len(labels))
    for bone in mesh['bones']:
        for index,weight in bone['weights']:
            if weight>strongest[index]:strongest[index]=weight;labels[index]=bone['name']
    body_labels.extend(labels)
body_labels=np.asarray(body_labels)
C=np.array([[1,0,0],[0,0,1],[0,-1,0]])/70

def skin(mesh,bones):
    lookup={b['name']:b['world'] for b in bones}
    v=np.asarray(mesh['vertices']);out=np.zeros_like(v)
    for b in mesh['bones']:
        if not b['weights']:continue
        w=lookup[b['name']];idx=np.asarray([x[0] for x in b['weights']]);weights=np.asarray([x[1] for x in b['weights']])
        local=(np.c_[v[idx],np.ones(len(idx))]@np.asarray(b['bind']))[:,:3]@C.T
        out[idx]+=(Rotation.from_quat(w['q']).apply(local)*w.get('s',1)+w['p'])*weights[:,None]
    return out

def inside(points,triangles,axis):
    # Moller-Trumbore, vectorized over triangles; deduplicate shared-edge hits.
    direction=np.zeros(3);direction[axis]=1
    a=triangles[:,0];e1=triangles[:,1]-a;e2=triangles[:,2]-a
    h=np.cross(direction,e2);det=(e1*h).sum(1);valid=np.abs(det)>1e-10
    inv=np.divide(1,det,out=np.zeros_like(det),where=valid)
    result=[]
    for p in points:
        s=p-a;u=(s*h).sum(1)*inv;q=np.cross(s,e1);v=q[:,axis]*inv;t=(e2*q).sum(1)*inv
        hit=t[valid&(u>=-1e-8)&(v>=-1e-8)&(u+v<=1+1e-8)&(t>1e-6)]
        unique=np.unique(np.round(hit,6));result.append(len(unique)%2==1)
    return np.asarray(result)

profiles={'rifle':('##G3Clip','meshes__weapons__2handautomatic__g3assaultrifle-animated-skin.json'),
          'shotgun':('##CSDrum','combatshotgun-animated-skin.json')}
captures={k:[] for k in profiles};last={k:-1e9 for k in profiles}
source=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation'/f'full-pose-{pid}.jsonl'
suffix='-candidate' if len(sys.argv)>2 else ''
if suffix:
    candidate=json.loads(Path(sys.argv[2]).read_text())
    inputs=[{'time':f.get('recordedTime',f['t']),'bones':[{'name':n,'parent':candidate['parents'][i],'world':{'p':f['p'][i],'q':f['q'][i],'s':1}} for i,n in enumerate(candidate['names'])]} for f in candidate['clips'][0]['frames']]
else:inputs=(json.loads(line) for line in source.open())
for f in inputs:
    names={b['name'] for b in f['bones']}
    for key,(marker,_) in profiles.items():
        if marker in names and f['time']-last[key]>=.2:
            captures[key].append(f);last[key]=f['time']

summary={}
for key,frames in captures.items():
    if not frames:continue
    weapon_file=private/profiles[key][1];weapon=json.loads(weapon_file.read_text())
    signature=lambda f:tuple((b['name'],b['parent']) for b in f['bones'])
    common=Counter(signature(f) for f in frames).most_common(1)[0][0]
    frames=[f for f in frames if signature(f)==common]
    names=[b['name'] for b in frames[0]['bones']];parents=[b['parent'] for b in frames[0]['bones']]
    for mesh in weapon:
        for bone in mesh['bones']:
            if bone['name'] not in names:
                assert mesh['name'] in names
                bone['name']=mesh['name'];bone['bind']=np.eye(4).tolist()
    weapon_file=private/f'recorded-{key}-contact-skin.json'
    weapon_file.write_text(json.dumps(weapon))
    output=[];records=[]
    for f in frames:
        if [b['name'] for b in f['bones']]!=names:continue
        bones=f['bones'];lookup={b['name']:b['world'] for b in bones}
        surfaces=[skin(m,bones) for m in body]
        triangles=np.concatenate([vertices[np.asarray(m['triangles'])] for m,vertices in zip(body,surfaces)])
        points=np.concatenate([skin(m,bones) for m in weapon])
        points=np.unique(np.round(points,5),axis=0)
        # Test only torso-height samples; fingers gripping the gun are expected.
        low=lookup['Bip01 Pelvis']['p'][1]+.05;high=lookup['Bip01 Neck']['p'][1]-.025
        points=points[(points[:,1]>low)&(points[:,1]<high)]
        if len(points):
            bounds=(points>=triangles.min((0,1))).all(1)&(points<=triangles.max((0,1))).all(1)
            points=points[bounds]
        hit=points[inside(points,triangles,0)&inside(points,triangles,2)] if len(points) else points
        # Retain the points as body contact candidates: hand/forearm contacts
        # are visible for review and are not automatically called torso faults.
        regions=dict(Counter(body_labels[cKDTree(np.concatenate(surfaces)).query(hit)[1]])) if len(hit) else {}
        records.append({'time':f['time'],'candidateCount':len(hit),'testedVertices':len(points),'nearestSurfaceBones':regions})
        output.append({'t':f['time']-frames[0]['time'],'recordedTime':f['time'],
            'p':[b['world']['p'] for b in bones],'q':[b['world']['q'] for b in bones],
            'collisionPoints':hit.tolist(),'visible':[True]*len(bones)})
    artifact=directory/f'weapon-recorded-{key}-contacts{suffix}.json'
    artifact.write_text(json.dumps({'names':names,'parents':parents,'nativeReplay':True,
        'weaponSkin':str(weapon_file),'clips':[{'id':'recorded','label':('Revised solver on recorded movement' if suffix else 'Actual game recording')+' - red points are body contact candidates','frames':output}],
        'limitations':(['Candidate solver output; shotgun uses a level-aim scenario, not recorded action timing.'] if suffix else [])+['Red samples are inside the skinned body by two ray tests; intentional arm/hand contact may be included. Sampling is 5 Hz, not continuous collision detection.'],
        'bank':'actual recorded game pose'}))
    summary[key]={'frames':len(output),'framesWithCandidates':sum(r['candidateCount']>0 for r in records),'records':records,'worst':sorted(records,key=lambda r:r['candidateCount'],reverse=True)[:8], 'artifact':str(artifact)}
    print(key,summary[key],flush=True)
(directory/f'weapon-body-contact-{pid}{suffix}-{next(iter(summary),"empty")}.json').write_text(json.dumps(summary,indent=2))
