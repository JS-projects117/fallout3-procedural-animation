"""Run the compiled weapon solver on actual recorded game body poses."""
import csv,json,os,subprocess,sys
from pathlib import Path
root=Path(__file__).resolve().parents[2]
folder=root/'out/reference-comparison'
logs=Path(os.environ['LOCALAPPDATA'])/'FalloutProceduralAnimation'
native={}
pid=sys.argv[1] if len(sys.argv)>1 else '27056'
for line in (logs/f'full-pose-{pid}.jsonl').open():
 f=json.loads(line);native[f['time']]=f
actions=list(csv.DictReader((logs/f'weapon-motion-{pid}.csv').open()))
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
for kind,form,typ,reload,parts in [('rifle','0001FFEC',6,0,['Weapon','##G3Clip','##G3Lever',None]),('shotgun','00004327',5,3,['Weapon','##CSDrum','##CSLever','##CSChamberCover'])]:
 data=json.loads((folder/f'weapon-recorded-{kind}-contacts.json').read_text());names=data['names'];lookup={n:i for i,n in enumerate(names)}
 grip=(root/f'out/weapon-research/grip-{form}.txt').read_text().splitlines()[1:]
 for i,line in enumerate(grip[3:]):
  tokens=line.split();tokens[0]=str(lookup.get(parts[i],-1) if i<len(parts) and parts[i] else -1);grip[3+i]=' '.join(tokens)
 row=lambda xs:' '.join(str(x) for x in xs)
 requests=[str(len(names)),row(data['parents']),row(lookup[n] for n in canonical),*grip]
 frames=data['clips'][0]['frames']
 for i,f in enumerate(frames):
  time=f['recordedTime'];captured=native[time];action=min(actions,key=lambda a:abs(float(a['time'])-time))
  mode=int(action['mode']) if kind=='rifle' else 2
  phase=float(action['phase']) if kind=='rifle' else 0
  pitch=float(action['pitch']) if kind=='rifle' else 0
  requests.append(row([int(i==0),mode,typ,reload,captured['yaw'],time,phase,pitch,-1]))
  for p,q in zip(f['p'],f['q']):requests.append(row(p+q+p+q+[1]))
 result=subprocess.run([str(root/'build/win32/Release/fpa_mesquida_tests.exe'),'--weapon-replay',str(root/'out/weapon-research/rifle-motion.bin'),'--review-mechanics'],input='\n'.join(requests)+'\n',text=True,capture_output=True,cwd=root)
 if result.returncode:raise RuntimeError(result.stderr)
 rows=result.stdout.splitlines();assert len(rows)==len(frames)
 for f,line in zip(frames,rows):
  values=list(map(float,line.split()));f['p']=[values[i*7:i*7+3] for i in range(len(names))];f['q']=[values[i*7+3:i*7+7] for i in range(len(names))];f.pop('collisionPoints',None)
 data['clips'][0]['label']='Revised solver on recorded body movement'+(' - shotgun aim scenario' if kind=='shotgun' else '')
 data['limitations']=['Revised compiled solver on recorded body transforms. Shotgun uses an explicit level-aim scenario because the old overlay produced no action trace. Attachment switching is tested separately.']
 path=folder/f'weapon-recorded-{kind}-corrected.json';path.write_text(json.dumps(data));print(path)
