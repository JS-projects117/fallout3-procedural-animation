"""Read the observer's snapshots and join, never invent, existing IK diagnostics."""
import bisect
import csv
import json
import math
import statistics

MAPPING = {
    'hips': ('Bip01 Pelvis',), 'spine': ('Bip01 Spine',),
    'chest': ('Bip01 Spine2', 'Bip01 Spine1'), 'neck': ('Bip01 Neck',),
    'head': ('Bip01 Head',),
}
for side, code in [('left', 'L'), ('right', 'R')]:
    for key, suffix in [('Thigh','Thigh'),('Shin','Calf'),('Foot','Foot'),('Toe','Toe0'),
                        ('Shoulder','Clavicle'),('Arm','UpperArm'),('Forearm','Forearm'),('Hand','Hand')]:
        MAPPING[side+key] = (f'Bip01 {code} {suffix}',)

def read_full_pose(path, diagnostics=()):
    snapshots=[]
    with path.open(encoding='utf-8') as stream:
        for line in stream:
            try:
                frame=json.loads(line)
                if frame.get('schema')==1: snapshots.append(frame)
            except json.JSONDecodeError:
                continue  # A running capture can have a partially written last line.
    if not snapshots: return []
    pid=snapshots[0]['pid']; rows=[]
    for trace in diagnostics:
        with trace.open() as f:
            rows.extend(r for r in csv.DictReader(f) if r.get('pid')==str(pid))
    rows.sort(key=lambda r:int(r['tick']));ticks=[int(r['tick']) for r in rows]
    segments=[]
    for frame in snapshots:
        if not segments or frame['segmentStart']:segments.append([])
        segments[-1].append(frame)
    result=[]
    for segment, samples in enumerate(segments):
        if len(samples)<2:continue
        start=samples[0];frames=[];upper=[];lower=[];width=[]
        for index, frame in enumerate(samples):
            by_name={b['name']:b for b in frame['bones']}
            pose={}
            for name, aliases in MAPPING.items():
                found=next((by_name[a] for a in aliases if a in by_name),None)
                if found:pose[name]=found['world']
            needed=['hips','head','chest']+[s+k for s in ['left','right'] for k in ['Thigh','Shin','Foot']]
            if any(k not in pose for k in needed):continue
            nearest=bisect.bisect_left(ticks,frame['tick'])
            choices=[j for j in (nearest-1,nearest) if 0<=j<len(rows)]
            chosen=min(choices,key=lambda j:abs(ticks[j]-frame['tick'])) if choices else None
            diagnostic=rows[chosen] if chosen is not None and abs(ticks[chosen]-frame['tick'])<=25 else None
            previous=samples[max(0,index-1)];dt=frame['time']-previous['time']
            velocity=[(a-b)/dt if dt>0 else 0 for a,b in zip(frame['root'],previous['root'])]
            if diagnostic:velocity=[float(diagnostic['v_'+a]) for a in 'xyz']
            h=[pose[s+'Thigh']['p'] for s in ['left','right']]
            k=[pose[s+'Shin']['p'] for s in ['left','right']]
            a=[pose[s+'Foot']['p'] for s in ['left','right']]
            for hh,kk,aa in zip(h,k,a):upper.append(math.dist(hh,kk));lower.append(math.dist(kk,aa))
            width.append(math.dist(*h))
            frames.append(dict(t=frame['time']-start['time'],p=[a-b for a,b in zip(frame['root'],start['root'])],
                velocity=velocity,yaw=frame['yaw'],hips=h,knees=k,ankles=a,poses=pose,bones=frame['bones'],
                calculations=diagnostic,diagnosticTickDelta=(ticks[chosen]-frame['tick']) if diagnostic else None,
                grounded=diagnostic.get('controller')=='0' if diagnostic else None,
                armed=diagnostic.get('armed')=='1' if diagnostic else False,
                group=int(diagnostic['group']) if diagnostic else None))
        if len(frames)<2:continue
        result.append(dict(id=f'full-{pid}-{segment}',label=f'Full game pose · session {pid} / {segment+1}',pid=pid,
            fullPose=True,headingSource='actor yaw',captureFile=path.name,duration=frames[-1]['t'],frames=frames,
            proportions=dict(upper=statistics.median(upper),lower=statistics.median(lower),width=statistics.median(width))))
    return result
