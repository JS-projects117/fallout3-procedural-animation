"""Summarize post-EC visibility and body mapping logs without controlling the game.

These samples precede the native camera world update and render culling. They
establish EC's ownership decision, not proof of pixels appearing on screen.
"""
import argparse
import collections
import csv
import json
import math
import os
from pathlib import Path


def hidden(node):
    return node is None or bool(node.get('flags', 0) & 1) or node.get('ancestorHidden', False)


def requested_first_person(frame):
    raw = frame.get('cameraStateRaw')
    return isinstance(raw, list) and len(raw) == 4 and raw[1:] == [0, 0, 0]


def camera_coordinates(pose, point):
    """Actual NiCamera coordinates: +X forward, +Y right, -Z up.

    Do not pass the WorldRoot CameraNode parent pose here.
    """
    x, y, z, w = pose['q']
    v = [a - b for a, b in zip(point, pose['p'])]
    q = [-x, -y, -z]
    cross = lambda a, b: [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
    t = [2*a for a in cross(q, v)]
    c = cross(q, t)
    local = [v[i] + w*t[i] + c[i] for i in range(3)]
    return dict(forward=local[0], right=local[1], up=-local[2])


def analyze_menu(directory, pid):
    stages = collections.defaultdict(collections.Counter)
    counters = collections.Counter()
    incomplete = 0
    path = directory / f'menu-observer-{pid}.jsonl'
    if path.exists():
        for line in path.read_text(encoding='utf-8').splitlines():
            try:
                frame = json.loads(line)
            except json.JSONDecodeError:
                incomplete += 1
                continue
            state = stages[frame.get('stage', 'unknown')]
            state['samples'] += 1
            read_mask = frame.get('readMask', 0)
            state_read = (read_mask & 17) == 17
            state['menu_state_unread'] += int(not state_read)
            controls_read = bool(read_mask & 128)
            state['player_controls_unread'] += int(not controls_read)
            state['pipboy_control_disabled'] += int(controls_read and frame.get('pipboyControlDisabled') is True)
            active = state_read and bool(frame.get('uiEnabled')) and bool(set(frame.get('menuIds', [])) & {1002, 1003, 1023, 1035})
            state['pipboy_menu_active'] += int(active)
            state['transition_nonzero'] += int(bool(frame.get('uiStateByte', frame.get('uiState', 0))))
            for field, mask in (('body', 4), ('firstPerson', 8), ('managerCamera', 32),
                                ('managerMenuRoot', 32), ('managerWorldRoot', 32)):
                state[f'{field}_unread'] += int(not (read_mask & mask))
                state[f'{field}_missing'] += int(bool(read_mask & mask) and frame.get(field) is None)
                state[f'{field}_fault'] += int(bool((frame.get(field) or {}).get('fault')))
            if frame.get('stage', '').startswith('render_'):
                state['render_camera_missing'] += int(frame.get('renderCamera') is None)
                state['render_scene_missing'] += int(frame.get('renderScene') is None)
                state['projection_missing'] += int(frame.get('projection') is None)
                for field in ('renderCamera', 'renderScene'):
                    state[f'{field}_fault'] += int(bool((frame.get(field) or {}).get('fault')))
                state['scene_tree_fault'] += int(bool(frame.get('sceneTreeFault')))
                state['scene_tree_truncated'] += int(bool(frame.get('sceneTreeTruncated')))
                tree = frame.get('sceneTree', [])
                state['render_tree_records'] += len(tree)
                screens = [n for n in tree if n.get('name', '').lower() == 'pipboyscreen']
                state['screen_node_records'] += len(screens)
                state['screen_node_hidden'] += sum(hidden(n) for n in screens)
            for field in ('firstPersonScreenParent', 'bodyScreenParent'):
                screen = frame.get(field)
                state[f'{field}_present'] += int(screen is not None)
                if screen is not None:
                    state[f'{field}_fault'] += int(bool(screen.get('fault')))
                    state[f'{field}_hidden'] += int(hidden(screen))
                    scale = (screen.get('world') or {}).get('s')
                    state[f'{field}_tiny_scale'] += int(scale is not None and scale < .1)
            for name, value in frame.get('counts', {}).items():
                counters[name] = max(counters[name], value)
    return {'stages': {k: dict(v) for k, v in stages.items()}, 'counters': dict(counters),
            'incomplete_lines': incomplete, 'rendered_visibility_proven': False,
            'status': 'Menu observations recorded; inspect render stages and faults.' if stages else
                      'No independent menu observations; Pip-Boy behavior is unverified.'}


def sphere_volume(bound, planes, mask=63):
    """Use observed inward world planes only; never infer FOV or mesh coverage."""
    if not bound or not planes or len(planes) != 6 or not mask:
        return 'unknown'
    p, radius = bound.get('p', []), bound.get('r')
    if len(p) != 3 or radius is None or radius < 0 or not all(math.isfinite(v) for v in [*p, radius]):
        return 'unknown'
    outside, intersecting = False, False
    for i, plane in enumerate(planes):
        if not (mask & (1 << i)):
            continue
        if not isinstance(plane, list) or len(plane) != 4 or not all(math.isfinite(v) for v in plane):
            return 'unknown'
        norm = math.sqrt(sum(v*v for v in plane[:3]))
        if norm < 1e-12:
            return 'unknown'
        distance = (sum(a*b for a, b in zip(plane[:3], p)) - plane[3]) / norm
        outside |= distance < -radius - .0001
        intersecting |= distance <= radius + .0001
    return 'outside' if outside else 'intersecting' if intersecting else 'inside'


def analyze_world(directory, pid):
    groups = collections.defaultdict(collections.Counter)
    evidence = []
    incomplete = 0
    path = directory / f'world-render-{pid}.jsonl'
    if path.exists():
        for line in path.read_text(encoding='utf-8').splitlines():
            try:
                frame = json.loads(line)
            except json.JSONDecodeError:
                incomplete += 1
                continue
            if frame.get('requestedFirstPerson') is not True:
                groups['other_or_unknown_view']['frames'] += 1
                continue
            flags = frame.get('poseFlags', 0)
            age = frame.get('tick', 0) - frame.get('poseTick', 0)
            known = frame.get('poseStateKnown') and flags & 4 and not flags & 2 and 0 <= age <= 250
            label = ('adapter_on' if flags & 1 else 'adapter_off') if known else 'adapter_unknown'
            counts = groups[label]
            counts['frames'] += 1
            for owner in frame.get('owners', []):
                if owner.get('view') != 'body':
                    continue
                counts['owner_faults'] += int(bool(owner.get('fault')))
                counts['owner_truncated'] += int(bool(owner.get('truncated')))
                for geometry in owner.get('geometry', []):
                    counts['geometry_samples'] += 1
                    node = geometry.get('node') or {}
                    counts['hidden_geometry_samples'] += int(hidden(node))
                    if geometry.get('classification') != 'rigid':
                        counts['unsupported_or_policy_unknown'] += 1
                        continue
                    stored, expected = geometry.get('storedBound'), geometry.get('expectedBound')
                    if not stored or not expected:
                        counts['bound_unavailable'] += 1
                        continue
                    error = math.dist(stored['p'], expected['p'])
                    matching = error <= .001 and abs(stored['r'] - expected['r']) <= .001
                    conservative = error + expected['r'] <= stored['r'] + .001
                    counts['matching_bounds'] += int(matching)
                    inconsistent = not matching and not conservative
                    counts['inconsistent_bounds'] += int(inconsistent)
                    planes, mask = frame.get('planes'), frame.get('activePlaneMask', 0)
                    stored_volume = sphere_volume(stored, planes, mask)
                    expected_volume = sphere_volume(expected, planes, mask)
                    counts['unclassified_frustum_samples'] += int('unknown' in (stored_volume, expected_volume))
                    risk = inconsistent and stored_volume == 'outside' and expected_volume in ('inside', 'intersecting')
                    counts['possible_incorrect_rejections'] += int(risk)
                    if risk and len(evidence) < 20:
                        evidence.append({'tick': frame.get('tick'), 'state': label, 'name': node.get('name'),
                                         'address': node.get('address'), 'center_error_m': error,
                                         'stored': stored_volume, 'expected': expected_volume})
    return {'groups': {k: dict(v) for k, v in groups.items()}, 'rejection_candidates': evidence,
            'incomplete_lines': incomplete, 'rendered_visibility_proven': False,
            'note': 'Rigid-bound disagreement and sphere-plane tests identify candidates, not visible pixels. Adapter enabled does not mean every pose was modified.'}


def analyze(directory, pid):
    result = {'pid': pid, 'stage': 'after_ec_culling_before_camera_world_update',
              'frames': 0, 'pipboy_states': {}, 'mapping': {}, 'incomplete_lines': 0,
              'live_rendering_proven': False}
    states = collections.defaultdict(collections.Counter)
    view_samples = []
    path = directory / f'ec-camera-{pid}.jsonl'
    if path.exists():
        with path.open(encoding='utf-8') as stream:
            for line in stream:
                try:
                    frame = json.loads(line)
                except json.JSONDecodeError:
                    result['incomplete_lines'] += 1
                    continue
                if frame.get('stage') != result['stage']:
                    continue
                result['frames'] += 1
                state = states[str(frame.get('pipboyTransition', 'unknown'))]
                state['frames'] += 1
                body, first = frame.get('body', []), frame.get('firstPersonTree', [])
                actual_camera = frame.get('actualCameraPose')
                weapon = next((n for n in body if n.get('name') == 'Weapon'), None)
                if requested_first_person(frame) and actual_camera and weapon and weapon.get('world'):
                    view_samples.append(camera_coordinates(actual_camera, weapon['world']['p']))
                body_root, first_root = next(iter(body), None), next(iter(first), None)
                state['body_root_missing'] += int(body_root is None)
                state['first_person_root_missing'] += int(first_root is None)
                state['body_root_hidden'] += int(hidden(body_root))
                state['first_person_root_hidden'] += int(hidden(first_root))
                state['both_roots_hidden'] += int(hidden(body_root) and hidden(first_root))
                if frame.get('pipboyTransition'):
                    manager = frame.get('pipboyManager')
                    state['pipboy_manager_recorded'] += int(manager is not None)
                    if manager is not None:
                        state['pipboy_manager_missing'] += int(not manager.get('managerAddress'))
                        state['pipboy_manager_camera_missing'] += int(manager.get('camera') is None)
                        state['pipboy_menu_root_missing'] += int(manager.get('menuRoot') is None)
                        state['pipboy_world_root_missing'] += int(manager.get('worldRoot') is None)
                for label, tree in [('body', body), ('first_person', first)]:
                    for wanted, name in [('weapon', 'Weapon'), ('pipboy_screen', 'pipboyscreen')]:
                        node = next((n for n in tree if n.get('name') == name), None)
                        state[f'{label}_{wanted}_present'] += int(node is not None)
                        if node is not None:
                            state[f'{label}_{wanted}_hidden'] += int(hidden(node))
                            scale = (node.get('world') or {}).get('s', 0)
                            state[f'{label}_{wanted}_tiny_scale'] += int(scale < .1)
    result['pipboy_states'] = {key: dict(value) for key, value in states.items()}
    path = directory / f'body-weapon-view-{pid}.csv'
    mapping = collections.Counter()
    if path.exists():
        with path.open(newline='', encoding='utf-8') as stream:
            for row in csv.DictReader(stream):
                if 'aligned' not in row and 'camera_valid' in row:
                    mapping['body_pose_samples_without_remapping'] += 1
                    mapping['camera_unavailable'] += int(row['camera_valid'] == '0')
                    continue
                if row.get('aligned') not in ('0', '1'):
                    continue
                mapping['samples'] += 1
                mapping['aligned'] += int(row['aligned'])
                mapping['camera_unavailable'] += int(row.get('camera_valid') == '0')
                try:
                    mapping['reference_older_than_100ms'] += int(int(row['reference_age_ms']) > 100)
                except (ValueError, TypeError, KeyError):
                    mapping['invalid_reference_age'] += 1
    result['mapping'] = dict(mapping)
    result['menu_observer'] = analyze_menu(directory, pid)
    result['world_render'] = analyze_world(directory, pid)
    result['body_weapon_view_meters'] = {
        'samples': len(view_samples),
        'behind_camera': sum(v['forward'] <= 0 for v in view_samples),
        'ranges': {axis: [min(v[axis] for v in view_samples), max(v[axis] for v in view_samples)]
                   for axis in ('forward', 'right', 'up')} if view_samples else {},
        'note': 'Requested first-person samples only. Weapon socket position does not establish mesh visibility or screen coverage.'}
    if not result['frames']:
        result['status'] = 'No post-EC camera samples for this process; runtime behavior is not verified.'
    elif not any(key.isdecimal() and int(key) > 0 for key in states):
        result['status'] = 'Camera samples exist, but no Pip-Boy transition was recorded.'
    else:
        result['status'] = 'Post-EC ownership and Pip-Boy transitions recorded; inspect counts alongside mapping.'
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--directory', type=Path,
                        default=Path(os.environ.get('LOCALAPPDATA', '.')) / 'FalloutProceduralAnimation')
    args = parser.parse_args()
    print(json.dumps(analyze(args.directory, args.pid), indent=2))
