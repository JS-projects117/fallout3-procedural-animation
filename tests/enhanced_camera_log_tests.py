import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('ec_logs', Path(__file__).parents[1] / 'tools/analyze_enhanced_camera.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class LogTests(unittest.TestCase):
    def test_world_bounds_candidate_requires_observed_planes_and_first_person(self):
        planes = [[1,0,0,0],[-1,0,0,-10],[0,1,0,-10],[0,-1,0,-10],[0,0,1,-10],[0,0,-1,-10]]
        geometry = {'classification': 'rigid', 'node': {'name': 'GunPart', 'flags': 0},
                    'storedBound': {'p': [-2,0,0], 'r': .1}, 'expectedBound': {'p': [2,0,0], 'r': .1}}
        frame = {'tick': 1000, 'poseTick': 999, 'poseFlags': 5, 'poseStateKnown': True,
                 'requestedFirstPerson': True, 'planes': planes, 'activePlaneMask': 63,
                 'owners': [{'view': 'body', 'geometry': [geometry]}]}
        with tempfile.TemporaryDirectory() as directory:
            frames = [frame, dict(frame, planes=None), dict(frame, requestedFirstPerson=False)]
            (Path(directory) / 'world-render-1.jsonl').write_text('\n'.join(map(json.dumps, frames)))
            result = module.analyze_world(Path(directory), 1)
            self.assertEqual(result['groups']['adapter_on']['possible_incorrect_rejections'], 1)
            self.assertEqual(result['groups']['adapter_on']['unclassified_frustum_samples'], 1)
            self.assertEqual(result['groups']['other_or_unknown_view']['frames'], 1)
            self.assertFalse(result['rendered_visibility_proven'])

    def test_invalid_plane_does_not_claim_outside(self):
        planes = [[1,0,0,0]] * 5 + [[0,0,0,0]]
        self.assertEqual(module.sphere_volume({'p': [-2,0,0], 'r': .1}, planes), 'unknown')
        planes[-1] = None
        self.assertEqual(module.sphere_volume({'p': [-2,0,0], 'r': .1}, planes), 'unknown')

    def test_disabled_pipboy_controls_require_valid_read(self):
        with tempfile.TemporaryDirectory() as directory:
            frames = [{'stage': 'timer_state', 'readMask': 127, 'pipboyControlDisabled': True},
                      {'stage': 'timer_state', 'readMask': 255, 'pipboyControlDisabled': True}]
            (Path(directory) / 'menu-observer-1.jsonl').write_text('\n'.join(map(json.dumps, frames)))
            result = module.analyze_menu(Path(directory), 1)['stages']['timer_state']
            self.assertEqual(result['player_controls_unread'], 1)
            self.assertEqual(result['pipboy_control_disabled'], 1)

    def test_body_native_trace_is_counted_without_alignment(self):
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory) / 'body-weapon-view-1.csv').write_text('time,mode,camera_valid\n1,1,1\n')
            result = module.analyze(Path(directory), 1)
            self.assertEqual(result['mapping']['body_pose_samples_without_remapping'], 1)
            self.assertNotIn('aligned', result['mapping'])

    def test_menu_can_be_active_without_transition_or_roots(self):
        with tempfile.TemporaryDirectory() as directory:
            frame = {'stage': 'timer_state', 'uiEnabled': True, 'uiStateByte': 0, 'readMask': 127,
                     'menuIds': [1002], 'counts': {'faults': 1}}
            path = Path(directory) / 'menu-observer-1.jsonl'
            path.write_text(json.dumps(frame) + '\n' + json.dumps(dict(frame, stage='render_menu_before_cull')))
            result = module.analyze(Path(directory), 1)['menu_observer']
            self.assertEqual(result['stages']['timer_state']['pipboy_menu_active'], 1)
            self.assertEqual(result['stages']['timer_state']['body_missing'], 1)
            self.assertEqual(result['stages']['render_menu_before_cull']['render_camera_missing'], 1)
            self.assertEqual(result['counters']['faults'], 1)
            self.assertFalse(result['rendered_visibility_proven'])

    def test_view_metrics_exclude_third_person_and_unknown_state(self):
        with tempfile.TemporaryDirectory() as directory:
            frame = {'stage': 'after_ec_culling_before_camera_world_update',
                     'actualCameraPose': {'p': [0, 0, 0], 'q': [0, 0, 0, 1]},
                     'body': [{'name': 'Weapon', 'world': {'p': [.5, .1, .2], 's': 1}}]}
            frames = [frame, dict(frame, cameraStateRaw=[0, 1, 0, 0]),
                      dict(frame, cameraStateRaw=[0, 0, 0, 0])]
            (Path(directory) / 'ec-camera-1.jsonl').write_text('\n'.join(map(json.dumps, frames)))
            result = module.analyze(Path(directory), 1)
            self.assertEqual(result['body_weapon_view_meters']['samples'], 1)
            self.assertEqual(result['body_weapon_view_meters']['ranges']['forward'], [.5, .5])

    def test_actual_camera_coordinates(self):
        pose = {'p': [10, 20, 30], 'q': [0, 0, 0, 1]}
        self.assertEqual(module.camera_coordinates(pose, [10.5, 20.25, 30.125]),
                         {'forward': .5, 'right': .25, 'up': -.125})

    def test_missing_trace_is_not_success(self):
        with tempfile.TemporaryDirectory() as directory:
            result = module.analyze(Path(directory), 1)
            self.assertEqual(result['frames'], 0)
            self.assertFalse(result['live_rendering_proven'])

    def test_stage_and_inherited_visibility(self):
        with tempfile.TemporaryDirectory() as directory:
            root = {'name': 'Scene Root', 'flags': 1, 'world': {'s': 1}}
            gun = {'name': 'Weapon', 'flags': 0, 'ancestorHidden': True, 'world': {'s': 1}}
            frame = {'stage': 'after_ec_culling_before_camera_world_update', 'pipboyTransition': 2,
                     'body': [root, gun], 'firstPersonTree': [dict(root, flags=0)]}
            path = Path(directory) / 'ec-camera-1.jsonl'
            path.write_text(json.dumps(dict(frame, stage='skeleton_update')) + '\n' + json.dumps(frame) + '\n{"partial":')
            result = module.analyze(Path(directory), 1)
            self.assertEqual(result['frames'], 1)
            self.assertEqual(result['incomplete_lines'], 1)
            self.assertEqual(result['pipboy_states']['2']['body_weapon_hidden'], 1)
            self.assertEqual(result['pipboy_states']['2']['both_roots_hidden'], 0)


if __name__ == '__main__':
    unittest.main()
