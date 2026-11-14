"""Export local, root-relative comparison recordings. No uploads or game writes."""
import csv
import json
import math
import os
import statistics
from pathlib import Path
from full_pose import read_full_pose

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent

def export(path, pid, label):
    rows = list(csv.DictReader(path.open()))
    if pid is None:
        pid = rows[-1]['pid']
    rows = [r for r in rows if r['pid'] == str(pid)]
    if not rows:
        return None
    def v(r, key):
        return [float(r[key + a]) for a in 'xyz']
    def distance(a, b):
        return math.dist(a, b)
    start = v(rows[0], 'root_')
    t0 = float(rows[0]['time'])
    frames, upper, lower, widths = [], [], [], []
    for r in rows:
        hips = [v(r, s + '_hip_') for s in 'lr']
        knees = [v(r, s + '_knee_') for s in 'lr']
        ankles = [v(r, s + '_out_') for s in 'lr']
        for h, k, a in zip(hips, knees, ankles):
            upper.append(distance(h, k))
            lower.append(distance(k, a))
        widths.append(distance(*hips))
        # Heading was not logged: infer from the hip axis, which includes pelvis twist.
        heading = math.atan2(hips[1][2]-hips[0][2], hips[1][0]-hips[0][0])
        root = v(r, 'root_')
        frames.append(dict(t=round(float(r['time'])-t0, 6),
            p=[round(a-b, 6) for a,b in zip(root,start)],
            velocity=v(r,'v_'), yaw=heading, hips=hips,knees=knees,ankles=ankles,
            grounded=r['controller']=='0', armed=r['armed']=='1',group=int(r['group'])))
    return dict(id=f'pid-{pid}',label=label,pid=int(pid),
        duration=frames[-1]['t'],frames=frames,
        proportions=dict(upper=statistics.median(upper),lower=statistics.median(lower),
                         width=statistics.median(widths)))

recordings = []
for path,pid,label in [
    (Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation/motion-trace-v2.csv',30456,'Combined rollback · session 30456'),
    (ROOT/'out/backups/ik-handoff-20261112-005834/motion-trace-pid21112.csv',21112,'Earlier combined · session 21112'),
    (ROOT/'out/traces/session-26560.csv',26560,'Later experiment · session 26560')]:
    if path.exists():
        result=export(path,pid,label)
        if result: recordings.append(result)
capture_dir=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation'
diagnostics=list(capture_dir.glob('motion-trace-v*.csv'))
full=[]
for path in sorted(capture_dir.glob('full-pose-*.jsonl'),key=lambda p:p.stat().st_mtime,reverse=True)[:3]:
    full.extend(read_full_pose(path,diagnostics))
recordings=full+recordings
if not recordings:
    raise SystemExit('No compatible local trace found')
dest=HERE/'public/recordings.json'
dest.parent.mkdir(exist_ok=True)
dest.write_text(json.dumps(recordings,separators=(',',':')))
print(f'Exported {len(recordings)} recordings, {sum(len(r["frames"]) for r in recordings)} frames to {dest}')
