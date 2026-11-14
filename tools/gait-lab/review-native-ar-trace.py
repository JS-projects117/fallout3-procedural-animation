"""Summarize actual native-firearm reactions without treating missing capture as success.

Usage: python tools/gait-lab/review-native-ar-trace.py PID
Reads a snapshot so the running game can keep writing. Never modifies the game.
"""
import csv
import io
import json
import math
import os
import sys
from pathlib import Path

pid = int(sys.argv[1])
root = Path(__file__).resolve().parents[2]
source = Path(os.environ['LOCALAPPDATA']) / 'FalloutProceduralAnimation' / f'native-longgun-weight-{pid}.csv'
if not source.exists():source=source.with_name(f'native-ar-weight-{pid}.csv')
read_error = None
try:
    text = source.read_text() if source.exists() else ''
except PermissionError:
    text = ''
    read_error = 'Capture is not readable while this session is running; retry after the game releases the file.'
# Ignore an incomplete final line while the writer is active.
text = text[:text.rfind('\n') + 1]
rows = []
for row in csv.DictReader(io.StringIO(text)):
    if None in row.values():
        continue
    values = {k: float(v) for k, v in row.items()}
    if not all(math.isfinite(v) for v in values.values()):
        raise ValueError('Non-finite runtime reaction in capture')
    rows.append(values)
report = dict(pid=pid, source=str(source), samples=len(rows), status='no complete samples yet', weaponFamilies=sorted({(int(r['type']),int(r['reload'])) for r in rows if 'type' in r}))
if read_error:
    report.update(status='capture unreadable', reason=read_error)
if rows:
    gaps = [b['time'] - a['time'] for a, b in zip(rows, rows[1:])]
    fields = ['weight_x', 'weight_y', 'weight_z', 'recoil_pitch', 'recoil_yaw',
              'recoil_push', 'applied_x', 'applied_y', 'applied_z', 'body_vertical_speed']
    fields += [k for k in ['step_dip', 'roll', 'sway', 'turn', 'stock_shift_x',
                          'stock_shift_y', 'stock_shift_z', 'recoil_response', 'fall_distance',
                          'impact_speed', 'landing_dip', 'landings', 'grounded'] if k in rows[0]]
    report.update(status='captured', firstTime=rows[0]['time'], lastTime=rows[-1]['time'],
                  modes=sorted({int(r['mode']) for r in rows}),
                  shotCounterMaximum=max(int(r['shots']) for r in rows),
                  discontinuities=sum(dt <= 0 or dt > .15 for dt in gaps),
                  ranges={k: [min(r[k] for r in rows), max(r[k] for r in rows)] for k in fields})
    # Only consecutive samples in the same action are comparable. These are
    # diagnostic displacement rates, not acceleration or collision proofs.
    pairs = [(a, b) for a, b in zip(rows, rows[1:])
             if a['mode'] == b['mode'] and 0 < b['time'] - a['time'] <= .15]
    report['largestReactionChanges'] = sorted(
        [dict(time=b['time'], mode=int(b['mode']),
              metres=math.sqrt(sum((b[k] - a[k]) ** 2 for k in ['applied_x', 'applied_y', 'applied_z'])))
         for a, b in pairs], key=lambda r: r['metres'], reverse=True)[:8]
report['limitations'] = 'Diagnostic runtime values, not visual approval. Applied displacement includes IK constraints; stock_shift is requested correction before reach projection. Mesh contact is not captured. Older traces omit roll, step dip and reset fields.'
output = root / 'out/weapon-research' / f'native-ar-trace-{pid}-review.json'
output.write_text(json.dumps(report, indent=2))
print(json.dumps(report, indent=2))
