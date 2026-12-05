"""Compare schema-2 NPC poses. Standard library only; no game access.

Positions are metres relative to actor root, quaternions WORLD xyzw, ticks ms.
Native is the same-frame pre-procedural pose, not a separate vanilla playthrough.
Candidate thresholds are diagnostics, not proof of visual errors or acceptance.
"""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path


def add(a, b): return tuple(x + y for x, y in zip(a, b))
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def mul(a, s): return tuple(x * s for x in a)
def norm(a): return math.sqrt(sum(x*x for x in a))
def finite(a, size):
    return isinstance(a, (list, tuple)) and len(a) == size and all(isinstance(x, (int, float)) and math.isfinite(x) for x in a)


def quat(q):
    if not finite(q, 4) or norm(q) < 1e-8:
        return None
    return mul(q, 1 / norm(q))


def qi(q): return (-q[0], -q[1], -q[2], q[3])
def qm(a, b):
    x, y, z, w = a; X, Y, Z, W = b
    return (w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X,
            w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z)


def rotate(q, v): return qm(qm(q, (*v, 0)), qi(q))[:3]
def heading(yaw):
    # Recorder emits raw Fallout actor+0x28 yaw. Runtime core uses -Y rotation
    # after converting engine XYZ to core (X,Z,-Y), not a conventional +Y yaw.
    return (0, -math.sin(yaw/2), 0, math.cos(yaw/2))


def rotation_vector(q):
    # q and -q encode the same orientation. Use shortest angular displacement.
    q = quat(q)
    if q[3] < 0: q = mul(q, -1)
    s = norm(q[:3])
    return mul(q[:3], 2 if s < 1e-9 else 2 * math.atan2(s, q[3]) / s)


def distribution(values):
    values = sorted(values)
    def percentile(p):
        if not values: return None
        x = (len(values)-1)*p; i = int(x); j = min(i+1, len(values)-1)
        return values[i]*(j-x) + values[j]*(x-i) if i != j else values[i]
    return dict(count=len(values), p50=percentile(.5), p95=percentile(.95), maximum=values[-1] if values else None)


def context(frame):
    return {k: frame.get(k) for k in ('source', 'groups', 'controllerState', 'supported', 'flight', 'scripted', 'queuedIdle', 'nativeOnly')}


def poses(frame):
    joints = {j.get('name'): j for j in frame['joints'] if isinstance(j, dict) and isinstance(j.get('name'), str)}
    result = {}
    inverse_heading = qi(heading(frame['yaw']))
    for name, joint in joints.items():
        parent = joints.get(joint.get('parent'))
        for native in (False, True):
            pkey, qkey = ('native', 'native_q') if native else ('p', 'q')
            p, q = joint.get(pkey), quat(joint.get(qkey))
            if not finite(p, 3) or q is None: continue
            parent_q = quat(joint.get('native_parent_q' if native else 'parent_q'))
            if parent_q is None and parent: parent_q = quat(parent.get(qkey))
            rotation = qm(qi(parent_q), q) if parent_q else qm(inverse_heading, q)
            space = 'parent_local' if parent_q else 'heading_relative_world'
            result[name, native] = (rotate(inverse_heading, p), rotation, space)
    return joints, result


def analyze(records, max_gap_ms=100, position_jump_m=.04, speed_change_mps=2.5,
            angle_jump_degrees=12, angular_speed_change=12, teleport_m=3):
    """Consume acquisition order; never sort/reset timestamps into false continuity."""
    skipped = Counter(); frames = Counter(); measurements = defaultdict(list)
    candidates = []; transitions = []; timeline = []; previous = {}; velocities = {}; last_dt = {}
    actor_intervals = Counter(); actor_frames = Counter(); segment = Counter()
    for frame in records:
        if isinstance(frame,dict) and frame.get('stage') == 'input_boundary':
            for actor in previous: segment[actor] += 1
            previous.clear(); velocities.clear(); last_dt.clear(); continue
        if not isinstance(frame, dict) or frame.get('schema') != 2:
            skipped['legacy_or_unknown_schema'] += 1; continue
        if frame.get('stage') != 'parent_complete':
            skipped['other_stage'] += 1; continue
        if not (isinstance(frame.get('actor'), int) and isinstance(frame.get('tick'), int)
                and finite(frame.get('root'), 3) and isinstance(frame.get('yaw'), (float, int))
                and math.isfinite(frame['yaw']) and isinstance(frame.get('joints'), list)
                and frame.get('skeleton') is not None and frame.get('controller') is not None):
            skipped['invalid_frame'] += 1; continue
        actor = frame['actor']; actor_frames[actor] += 1; frames['schema2'] += 1
        old = previous.get(actor); previous[actor] = frame
        joints, current = poses(frame)
        for name, j in joints.items():
            parent = joints.get(j.get('parent'))
            if parent and all(finite(x, 3) for x in (j.get('p'), parent.get('p'), j.get('native'), parent.get('native'))):
                delta = abs(norm(sub(j['p'], parent['p'])) - norm(sub(j['native'], parent['native'])))
                measurements['parent_segment_length_delta_m'].append(delta)
        if old is None: continue
        ms = frame['tick'] - old['tick']; reason = None
        if frame['skeleton'] != old['skeleton'] or frame['controller'] != old['controller']: reason = 'identity_reset'
        elif ms <= 0: reason = 'nonpositive_time'
        elif ms > max_gap_ms: reason = 'frame_gap'
        elif norm(sub(frame['root'], old['root'])) > teleport_m or norm(sub(frame['root'], old['root']))/(ms*.001) > 30: reason = 'teleport_or_implausible_root_speed'
        if reason:
            skipped[reason] += 1; segment[actor] += 1; velocities.pop(actor, None); last_dt.pop(actor, None); continue
        _, prior = poses(old)
        shared = [key for key in current if key in prior and current[key][2] == prior[key][2]]
        if not any(not key[1] for key in shared):
            skipped['no_comparable_procedural_joints'] += 1; segment[actor] += 1
            velocities.pop(actor,None); last_dt.pop(actor,None); continue
        dt = ms*.001; actor_intervals[actor] += 1; frames['usable_intervals'] += 1
        measurements['interval_ms'].append(ms)
        changed = [k for k in context(frame) if frame.get(k) != old.get(k)]
        if changed: transitions.append(dict(actor=actor, tick=frame['tick'], changed=changed, before=context(old), after=context(frame)))
        this_velocity = {}; prior_velocity = velocities.get(actor, {})
        peak = {False: 0., True: 0.}; masked = bool(frame.get('scripted') or frame.get('queuedIdle') or old.get('scripted') or old.get('queuedIdle'))
        for key, (p, q, space) in current.items():
            if key not in prior or prior[key][2] != space: continue
            old_p, old_q, _ = prior[key]; delta = sub(p, old_p); dr = rotation_vector(qm(q, qi(old_q)))
            velocity, angular = mul(delta, 1/dt), mul(dr, 1/dt); this_velocity[key] = (velocity, angular)
            name, native = key; prefix = 'native' if native else 'procedural'
            peak[native] = max(peak[native], norm(velocity))
            measurements[prefix+'_joint_speed_mps'].append(norm(velocity))
            measurements[prefix+'_'+space+'_angular_speed_radps'].append(norm(angular))
            if key in prior_velocity:
                pv, av = prior_velocity[key]
                dv, da = norm(sub(velocity, pv)), norm(sub(angular, av))
                window = .5*(dt+last_dt[actor])
                measurements[prefix+'_joint_acceleration_mps2'].append(dv/window)
                # Require both a sizeable pose step and abrupt velocity change.
                # Constant fast travel must not be mistaken for a discontinuity.
                flags = []
                if norm(delta) > position_jump_m and dv > speed_change_mps: flags.append('position_step_and_speed_change')
                if norm(dr) > math.radians(angle_jump_degrees) and da > angular_speed_change: flags.append('rotation_step_and_speed_change')
                if flags:
                    candidates.append(dict(actor=actor,tick=frame['tick'],joint=name,pose=prefix,
                        flags=flags,position_step_m=norm(delta),angle_step_degrees=math.degrees(norm(dr)),
                        speed_change_mps=dv,angular_speed_change_radps=da,rotation_space=space,
                        scripted_context=masked,changed=changed,context=context(frame)))
        velocities[actor] = this_velocity; last_dt[actor] = dt
        old_joints = {j.get('name'): j for j in old['joints'] if isinstance(j, dict)}
        for side, token in enumerate((' L Foot', ' R Foot')):
            plant, old_plant = frame.get('planted'), old.get('planted')
            if not (isinstance(plant,list) and isinstance(old_plant,list) and len(plant)==len(old_plant)==2 and plant[side] is True and old_plant[side] is True): continue
            for name, j in joints.items():
                oj = old_joints.get(name)
                if not name.endswith(token) or not oj or not finite(j.get('p'),3) or not finite(oj.get('p'),3): continue
                step = sub(add(frame['root'],j['p']),add(old['root'],oj['p']))
                measurements['planted_foot_horizontal_speed_mps'].append(math.hypot(step[0],step[2])/dt)
        timeline.append(dict(actor=actor,tick=frame['tick'],segment=segment[actor],procedural=peak[False],native=peak[True],scripted_context=masked))
    sufficient = frames['usable_intervals'] >= 10
    return dict(schema=1, status='measured_candidates_only' if sufficient else 'insufficient_temporal_coverage',
        visual_quality_proven=False, frames=dict(frames), skipped=dict(skipped),
        actors=[dict(actor=a,frames=n,usable_intervals=actor_intervals[a]) for a,n in sorted(actor_frames.items())],
        thresholds=dict(max_gap_ms=max_gap_ms,position_jump_m=position_jump_m,speed_change_mps=speed_change_mps,
            angle_jump_degrees=angle_jump_degrees,angular_speed_change_radps=angular_speed_change,teleport_m=teleport_m),
        metrics={k:distribution(v) for k,v in measurements.items()}, candidates=candidates,
        transitions=transitions,timeline=timeline,
        limitations=['Native is the same-frame pre-procedural pose, not an independent vanilla capture.',
          'High rates and candidate flags are not proof of visible glitches; scripted actions remain labeled.',
          'No rates bridge gaps, resets or detected teleports. Legacy low-rate samples cannot establish smoothness.',
          'Rotation uses true parent orientation when available; otherwise only actor yaw is removed.',
          'Planted sliding requires explicit flags in both samples; absent flags do not imply planted feet.',
          'Segment lengths are compared only when the actual named parent is also recorded.'])


def read_jsonl(paths):
    malformed = 0; records = []
    for path in paths:
        # Separate input recordings cannot share derivative history, even with repeated identities.
        if records: records.append({'schema':2,'stage':'input_boundary'})
        for line in Path(path).read_text(encoding='utf-8',errors='replace').splitlines():
            try: records.append(json.loads(line))
            except (ValueError, TypeError): malformed += 1
    return records, malformed


def write_html(report, path):
    # Embedded JSON is escaped against script termination; report remains fully offline.
    payload = json.dumps(report).replace('<','\\u003c').replace('>','\\u003e').replace('&','\\u0026')
    page = '''<!doctype html><meta charset="utf-8"><title>NPC transition comparison</title>
<style>body{font:15px system-ui;max-width:1100px;margin:2em auto;padding:0 1em;background:#111827;color:#e5e7eb}table{border-collapse:collapse;width:100%}td,th{padding:.4em;text-align:left;border-bottom:1px solid #374151}svg{width:100%;background:#1f2937}select{padding:.4em}pre{white-space:pre-wrap} .native{color:#fbbf24}.proc{color:#38bdf8}</style>
<h1>NPC transition comparison</h1><p id="status"></p><p>Peak joint speed: <span class="proc">procedural blue</span>, <span class="native">same-frame native yellow</span>. Gaps break lines. High speed alone does not mean a snap.</p>
<label>Actor <select id="actor"></select></label><svg id="plot" viewBox="0 0 1000 250" role="img" aria-label="Joint speed over recording time"></svg>
<h2>Coverage and rate distributions</h2><pre id="coverage"></pre><table id="metrics"></table>
<h2>Candidate discontinuities</h2><p>Includes native and scripted candidates for comparison. Select an actor to inspect its events.</p><table id="events"></table>
<h2>Interpretation limits</h2><ul id="limits"></ul>
<script>const data=PAYLOAD;
const txt=(tag,text)=>{let e=document.createElement(tag);e.textContent=text;return e};
document.querySelector('#status').textContent=data.status+' — visual quality is not established by these measurements.';
document.querySelector('#coverage').textContent=JSON.stringify({frames:data.frames,skipped:data.skipped,thresholds:data.thresholds},null,2);
for(const l of data.limitations)document.querySelector('#limits').append(txt('li',l));
const table=document.querySelector('#metrics');for(const [k,v] of Object.entries(data.metrics)){let r=document.createElement('tr');r.append(txt('td',k),txt('td',JSON.stringify(v)));table.append(r)}
const select=document.querySelector('#actor');for(const a of data.actors){let o=txt('option',a.actor.toString(16).toUpperCase()+' ('+a.usable_intervals+' intervals)');o.value=a.actor;select.append(o)}
function draw(){let id=+select.value, points=data.timeline.filter(x=>x.actor===id),svg=document.querySelector('#plot');svg.replaceChildren();if(points.length){let lo=points[0].tick,span=Math.max(1,points.at(-1).tick-lo),max=Math.max(.1,...points.map(x=>Math.max(x.procedural,x.native)));for(const [key,color] of [['procedural','#38bdf8'],['native','#fbbf24']]){let d='',last=-Infinity,lastSegment=-1;for(const p of points){d+=(p.segment!==lastSegment||p.tick-last>data.thresholds.max_gap_ms?'M':'L')+(30+940*(p.tick-lo)/span)+','+(220-195*p[key]/max)+' ';last=p.tick;lastSegment=p.segment}let path=document.createElementNS('http://www.w3.org/2000/svg','path');path.setAttribute('d',d);path.setAttribute('stroke',color);path.setAttribute('fill','none');svg.append(path)}let label=document.createElementNS('http://www.w3.org/2000/svg','text');label.setAttribute('x',30);label.setAttribute('y',18);label.setAttribute('fill','white');label.textContent='0–'+max.toFixed(2)+' m/s; '+(span/1000).toFixed(2)+' seconds';svg.append(label)}let events=document.querySelector('#events');events.replaceChildren();for(const e of data.candidates.filter(x=>x.actor===id)){let r=document.createElement('tr');r.append(txt('td',e.tick),txt('td',e.pose),txt('td',e.joint),txt('td',e.flags.join(', ')),txt('td',e.scripted_context?'scripted / queued idle':e.changed.join(', ')||'no metadata change'));events.append(r)}}select.onchange=draw;draw();</script>'''
    Path(path).write_text(page.replace('PAYLOAD',payload),encoding='utf-8')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs',nargs='+',type=Path)
    parser.add_argument('--json',type=Path,help='Write full machine-readable analysis')
    parser.add_argument('--html',type=Path,help='Write self-contained interactive report')
    args=parser.parse_args();records,bad=read_jsonl(args.logs); report=analyze(records)
    report['skipped']['malformed_json_lines']=bad
    if args.json: args.json.write_text(json.dumps(report,indent=2),encoding='utf-8')
    if args.html: write_html(report,args.html)
    print(json.dumps({k:report[k] for k in ('status','frames','skipped','actors')},indent=2))


if __name__=='__main__': main()
