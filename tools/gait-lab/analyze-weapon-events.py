"""Audit reload timing without changing game events or asserting unobserved contacts."""
from pathlib import Path
import csv
import hashlib
import json
import math

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'out/weapon-research'


def main():
    source = OUT / 'quaternius-clips.json'
    data = json.loads(source.read_text())
    native = json.loads((OUT / 'native-weapon-kf-events.json').read_text())
    clip = next(c for c in data['clips'] if c['name'] == 'Pistol_Reload')
    mapping = data['skeleton']['canonicalMapping']
    left, right = (mapping[k]['index'] for k in ['leftHand', 'rightHand'])
    rows = []
    for f in clip['frames']:
        lp, rp = f['worldPositions'][left], f['worldPositions'][right]
        rows.append(dict(time=f['time'], phase=f['time']/clip['duration'],
                         wristDistance=math.dist(lp, rp),
                         leftX=lp[0], leftY=lp[1], leftZ=lp[2],
                         relativeX=lp[0]-rp[0], relativeY=lp[1]-rp[1], relativeZ=lp[2]-rp[2]))
    for i, r in enumerate(rows):
        a, b = rows[max(0, i-1)], rows[min(len(rows)-1, i+1)]
        dt = b['time']-a['time']
        r['relativeSpeed'] = math.sqrt(sum((b[k]-a[k])**2 for k in ['relativeX','relativeY','relativeZ']))/dt
    far = max(rows, key=lambda r:r['wristDistance'])
    release = next(r for r in rows if r['wristDistance'] >= .2)
    approach = next(r for r in rows if r['time'] > far['time'] and r['wristDistance'] <= .30)
    close = next(r for r in rows if r['time'] > far['time'] and r['wristDistance'] <= .13)
    reloads = []
    for record in native:
        for seq in record['sequences']:
            if 'reload' not in seq['name'].lower():
                continue
            events = seq['textKeys']
            item = dict(path=record['path'], **seq)
            if '1hp' in record['path'].lower():
                # Deliberately a review proposal, not an automatic runtime map.
                src = {'Out': release['time'], 'In': approach['time'], 'Chamber': close['time']}
                anchors = [{'nativeTime':seq['start'],'sourceTime':0.,'label':'start'}]
                for e in events:
                    for label, t in src.items():
                        if e['value'].endswith('Reload'+label):
                            anchors.append({'nativeTime':e['time'],'sourceTime':t,'label':label,
                                            'evidence':'native audio cue; source wrist-distance proxy, NOT verified contact'})
                anchors.append({'nativeTime':seq['stop'],'sourceTime':clip['duration'],'label':'end'})
                item['candidatePiecewiseTimeWarp'] = anchors
                item['segmentSourceSecondsPerNativeSecond'] = [(b['sourceTime']-a['sourceTime'])/(b['nativeTime']-a['nativeTime']) for a,b in zip(anchors,anchors[1:])]
            else:
                item['candidatePiecewiseTimeWarp'] = None
                item['reason'] = 'Single combined sound cue cannot identify separate eject/insert/chamber phases; pistol clip is not a hunting-rifle action.'
            reloads.append(item)
    report = dict(source=str(source.relative_to(ROOT)), sourceSha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                  clip=clip['name'], duration=clip['duration'], units='meters, seconds',
                  measuredLandmarks={'separationCrosses20cm':release,'maxSeparation':far,'returnWithin30cm':approach,'returnWithin13cm':close},
                  nativeReloads=reloads,
                  integration=['Preserve native timing, text keys, sounds, attachments and ammo state; warp only licensed body pose sampling.',
                               'Use actual native sequence playback time, not time since reload button; handle interruption, speed modifiers and restart.',
                               'Keep accepted HOLD lower-body animation; limit action layer to appropriate upper-body bones.',
                               'Verify weapon-specific left-hand/socket contact in recorded game replay before enabling proposed anchors.',
                               'Once verified, use monotone smooth phase interpolation and bound phase speed; linear segment map is an audit baseline only.'],
                  limitations=['No magazine or weapon prop/socket exists in source clip; wrist distance is not physical contact.',
                               'Native reload text keys inspected here contain sounds, not explicit magazine attach/detach events.',
                               'A 13cm wrist separation does not prove slide-rack/chamber action; chamber proxy is provisional.',
                               'Third-person mesh geometry, magazine origin and finger contact require independent inspection.',
                               'Pistol animation is not an appropriate generic rifle, revolver, shell-by-shell or energy reload.'])
    (OUT/'weapon-reload-phase-audit.json').write_text(json.dumps(report,indent=2))
    with (OUT/'weapon-reload-kinematics.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]));writer.writeheader();writer.writerows(rows)
    print(json.dumps({'duration':clip['duration'],'landmarkTimes':{k:v['time'] for k,v in report['measuredLandmarks'].items()},'reloadSequences':len(reloads)},indent=2))


if __name__ == '__main__':
    main()
