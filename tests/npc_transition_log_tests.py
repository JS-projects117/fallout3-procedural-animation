import importlib.util
import json
import math
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('npc_logs', Path(__file__).parents[1]/'tools/analyze_npc_transitions.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def frame(i, x=0., yaw=0., root=(0.,0.,0.)):
    # Independently reproduce bridge Quat{cos(yaw/2),0,-sin(yaw/2),0},
    # serialized xyzw. Do not use the analyzer's heading implementation here.
    q=(0,-math.sin(yaw/2),0,math.cos(yaw/2))
    p=module.rotate(q,(x,1.,0.))
    return dict(schema=2,actor=123,tick=1000+i*20,stage='parent_complete',root=list(root),yaw=yaw,
        skeleton='0x1234',controller=9,controllerState=0,supported=True,flight=False,source=1,groups=[3,-1,-1,-1,-1,-1,-1,-1],
        scripted=False,queuedIdle=False,planted=None,nativeOnly=False,
        joints=[dict(name='Bip01 L Foot',parent=None,p=list(p),q=list(q),native=list(p),native_q=list(q))])


class NpcTransitionTests(unittest.TestCase):
    def test_continuous_fast_motion_is_not_a_snap(self):
        report=module.analyze([frame(i,i*.1) for i in range(20)])
        self.assertEqual(report['status'],'measured_candidates_only')
        self.assertAlmostEqual(report['metrics']['procedural_joint_speed_mps']['p95'],5.)
        self.assertEqual(report['candidates'],[])

    def test_snap_is_compared_with_unchanged_native_and_context(self):
        records=[frame(i) for i in range(20)]
        for r in records[10:]: r['joints'][0]['p'][0]=.2
        records[10]['groups'][0]=0
        report=module.analyze(records)
        events=report['candidates']
        self.assertEqual(len(events),1)
        self.assertEqual(events[0]['pose'],'procedural')
        self.assertIn('groups',events[0]['changed'])
        self.assertEqual(events[0]['tick'],1200)

    def test_quaternion_sign_flip_is_equivalent(self):
        records=[frame(i) for i in range(20)]
        for r in records[1::2]: r['joints'][0]['q']=[0,0,0,-1]
        report=module.analyze(records)
        self.assertEqual(report['metrics']['procedural_heading_relative_world_angular_speed_radps']['maximum'],0.)
        self.assertFalse(report['candidates'])

    def test_heading_rotation_removed_for_positions_and_world_orientation(self):
        report=module.analyze([frame(i,x=.5,yaw=i*.12) for i in range(20)])
        self.assertLess(report['metrics']['procedural_joint_speed_mps']['maximum'],1e-10)
        self.assertLess(report['metrics']['procedural_heading_relative_world_angular_speed_radps']['maximum'],1e-10)

    def test_rotation_step_detected_not_constant_spin(self):
        records=[frame(i) for i in range(20)]
        for i,r in enumerate(records): r['joints'][0]['q']=list(module.heading(i*.3))
        self.assertFalse(module.analyze(records)['candidates'])
        for i,r in enumerate(records):r['joints'][0]['q']=list(module.heading(0 if i<10 else .6))
        self.assertEqual(len(module.analyze(records)['candidates']),1)

    def test_gaps_teleports_and_identity_clear_derivative_history(self):
        for kind in ('gap','teleport','identity','backward'):
            with self.subTest(kind=kind):
                records=[frame(i) for i in range(20)]
                for r in records[10:]:
                    r['joints'][0]['p'][0]=.4
                    if kind=='gap':r['tick']+=500
                    if kind=='teleport':r['root'][0]=100
                    if kind=='identity':r['skeleton']='replacement'
                    if kind=='backward':r['tick']-=500
                report=module.analyze(records)
                self.assertFalse(report['candidates'])
                self.assertEqual(sum(report['skipped'].values()),1)

    def test_controller_state_transitions_preserved_identity_change_resets(self):
        records=[frame(i) for i in range(20)]
        for r in records[5:10]:r['controllerState']=2
        report=module.analyze(records)
        self.assertEqual(report['frames']['usable_intervals'],19)
        self.assertEqual([e['tick'] for e in report['transitions'] if 'controllerState' in e['changed']],[1100,1200])
        self.assertNotIn('identity_reset',report['skipped'])
        for r in records[15:]:r['controller']=10;r['joints'][0]['p'][0]=.5
        report=module.analyze(records)
        self.assertEqual(report['skipped']['identity_reset'],1)
        self.assertEqual(report['frames']['usable_intervals'],18)
        self.assertFalse(report['candidates'])

    def test_plant_flags_required_and_root_motion_included(self):
        records=[frame(i,root=(i*.02,0,0)) for i in range(20)]
        self.assertNotIn('planted_foot_horizontal_speed_mps',module.analyze(records)['metrics'])
        for r in records:r['planted']=[True,False]
        report=module.analyze(records)
        self.assertAlmostEqual(report['metrics']['planted_foot_horizontal_speed_mps']['maximum'],1.)
        for r in records:r['joints'][0]['p'][0]=-r['root'][0]
        self.assertLess(module.analyze(records)['metrics']['planted_foot_horizontal_speed_mps']['maximum'],1e-12)

    def test_actual_parent_required_for_length_and_local_rotation(self):
        records=[frame(i) for i in range(20)]
        for r in records:
            j=r['joints'][0];j['parent']='omitted';j['parent_q']=list(module.heading(.3));j['native_parent_q']=list(module.heading(.3))
        report=module.analyze(records)
        self.assertIn('procedural_parent_local_angular_speed_radps',report['metrics'])
        self.assertNotIn('parent_segment_length_delta_m',report['metrics'])
        for r in records:r['joints'].append(dict(name='omitted',parent=None,p=[0,0,0],native=[0,.1,0],q=[0,0,0,1],native_q=[0,0,0,1]))
        self.assertAlmostEqual(module.analyze(records)['metrics']['parent_segment_length_delta_m']['maximum'],.1)

    def test_scripted_candidates_are_retained_but_masked(self):
        records=[frame(i) for i in range(20)]
        for r in records[10:]:r['joints'][0]['p'][0]=.2;r['queuedIdle']=True
        self.assertTrue(module.analyze(records)['candidates'][0]['scripted_context'])

    def test_legacy_and_low_rate_do_not_pass(self):
        self.assertEqual(module.analyze([{'tick':i*200} for i in range(100)])['status'],'insufficient_temporal_coverage')
        records=[frame(i) for i in range(30)]
        for i,r in enumerate(records):r['tick']=i*200
        report=module.analyze(records)
        self.assertEqual(report['status'],'insufficient_temporal_coverage')
        self.assertEqual(report['skipped']['frame_gap'],29)

    def test_empty_and_invalid_joints_do_not_establish_coverage(self):
        records=[frame(i) for i in range(30)]
        for r in records:r['joints'][0]['q']=[0,0,0,0]
        report=module.analyze(records)
        self.assertEqual(report['status'],'insufficient_temporal_coverage')
        self.assertEqual(report['skipped']['no_comparable_procedural_joints'],29)

    def test_report_and_recording_boundary(self):
        with tempfile.TemporaryDirectory() as directory:
            paths=[Path(directory)/f'{i}.jsonl' for i in range(2)]
            paths[0].write_text('\n'.join(json.dumps(frame(i)) for i in range(10))+'\n{partial')
            paths[1].write_text('\n'.join(json.dumps(frame(i,.5)) for i in range(10,20)))
            records,bad=module.read_jsonl(paths);report=module.analyze(records)
            self.assertEqual(bad,1);self.assertFalse(report['candidates'])
            report['limitations'].append('</script><script>alert(1)</script>')
            output=Path(directory)/'report.html';module.write_html(report,output)
            content=output.read_text();self.assertNotIn('</script><script>alert',content)
            self.assertIn('procedural',content)


if __name__=='__main__':unittest.main()
