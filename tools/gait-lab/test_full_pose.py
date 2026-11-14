import csv
import json
import tempfile
import unittest
from pathlib import Path
from full_pose import read_full_pose, MAPPING

class FullPoseTests(unittest.TestCase):
    def test_exact_transforms_diagnostics_and_segment_boundaries(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);capture=root/'full-pose-77.jsonl'
            points={'hips':[0,.9,0],'head':[0,1.6,0],'chest':[0,1.3,0]}
            for side,sign in [('left',-1),('right',1)]:
                points[side+'Thigh']=[sign*.1,.9,0]
                points[side+'Shin']=[sign*.1,.47,-.02]
                points[side+'Foot']=[sign*.1,.04,0]
            frames=[]
            for i in range(4):
                bones=[]
                for j,(key,p) in enumerate(points.items()):
                    transform=dict(p=p,q=[0,0,.6,.8],s=1)
                    bones.append(dict(id=j,parent=-1,name=MAPPING[key][0],world=transform,local=dict(p=[0,.1,0],q=[0,0,0,1],s=1)))
                frames.append(dict(schema=1,pid=77,frame=i,tick=1000+i*33,time=(i%2)*.033,segmentStart=i%2==0,root=[10+i*.01,20,30],yaw=.75,bones=bones))
            capture.write_text('\n'.join(json.dumps(f) for f in frames)+'\n{"incomplete":')
            trace=root/'motion.csv'
            trace.write_text('pid,tick,v_x,v_y,v_z,armed,controller,group,l_weight\n77,1002,1,0,0,1,0,3,0.8\n')
            result=read_full_pose(capture,[trace]);self.assertEqual(len(result),2)
            f=result[0]['frames'][0]
            self.assertEqual(f['poses']['head']['q'],[0,0,.6,.8])
            self.assertEqual(f['yaw'],.75)
            self.assertEqual(f['bones'][0]['local']['p'],[0,.1,0])
            self.assertEqual(f['calculations']['l_weight'],'0.8')
            self.assertEqual(f['diagnosticTickDelta'],2)
            self.assertIsNone(result[0]['frames'][1]['calculations'])
            self.assertAlmostEqual(result[1]['frames'][0]['t'],0)
            self.assertTrue(.85<result[0]['proportions']['upper']+result[0]['proportions']['lower']<.9)

if __name__=='__main__':unittest.main()
