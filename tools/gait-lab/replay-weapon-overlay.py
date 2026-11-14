"""Exercise the compiled native weapon layer on accepted HOLD poses.

Private installed-game calibration is an input, never a distributable asset.
The executable asserts every non-arm world transform remains byte-identical.
"""
from pathlib import Path
import json, math, subprocess, sys,struct
import numpy as np
from scipy.spatial.transform import Rotation as R

root=Path(__file__).resolve().parents[2]
fixture=Path(sys.argv[1]) if len(sys.argv)>1 else root/'out/weapon-research/private-geometry/native-family-fixtures-v2/native-1hpaimis-nonaccum.json'
bank=Path(sys.argv[2]) if len(sys.argv)>2 else root/'out/weapon-research/pistol-motion.bin'
weapon_type=int(sys.argv[3]) if len(sys.argv)>3 else 3
reload_kind=int(sys.argv[4]) if len(sys.argv)>4 else 0
review_mechanics='--review-mechanics' in sys.argv[5:]
head_look='--head-look' in sys.argv[5:]
native_rifle='--native-rifle' in sys.argv[5:]
landing_review='--landing-review' in sys.argv[5:]
weight_review='--weight-review' in sys.argv[5:]
attachment_review='--attachment-review' in sys.argv[5:]
if native_rifle:head_look=False
profiles={
 (6,4):('chinese-assault-rifle','2hareloade','assaultrifle',['Weapon','##Magazine','##Bolt',None]),
 (5,0):('hunting-rifle','2hrreloada','meshes__weapons__2handrifle__huntingrifle',['Weapon','##Clip','##Bolt',None]),
 (8,2):('gatling-laser','2hhreloadc','lasergatling',['Weapon','##MicroFusionCell',None,None]),
 (6,1):('plasma-rifle','2hareloadb','plasmarifle',['Weapon','##PLRBattery',None,'##PLRHarness']),
 (9,0):('fatman','2hlreloada','fatman',['Weapon','##NifRound','##FMHandle','##FMCradleSide','##FMShuttle1','##FMShuttle2','##FMShuttle3','##FMShuttle4']),
 (9,4):('missile-launcher','2hlreloade','missilelauncher',['Weapon','##NifRound','##mlBarrel','##mlLoader','##mlReloadCatch']),
 (4,8):('mesmetron','1hpreloadi','mesmetron',['Weapon','##MSmallEnergyCell',None,'##MBatteryBay']),
 (4,7):('plasma-pistol','1hpreloadh','plasmapistolstatic',['Weapon','##PPEnergyCell',None,None]),
 (4,9):('alien-blaster','1hpreloadj','alienblaster',['Weapon','##AlienPowerCell',None,None]),
 (4,5):('laser-pistol','1hpreloadf','laserpistol',['Weapon','##LPSmallEnergyCell',None,'##LPSideLatch']),
 (7,1):('laser-rifle','2hrreloadb','laserrifle',['Weapon','##MicroFusionCell',None,None]),
 (6,2):('sniper','2hareloadc','sniperrifle',['Weapon','##SRClip','##SRLever',None]),
 (3,0):('pistol','1hpreloada','10mmpistol',['Weapon','##Clip','##Slide',None]),
 (6,0):('rifle','2hareloada','meshes__weapons__2handautomatic__g3assaultrifle',['Weapon','##G3Clip','##G3Lever',None]),
 (3,4):('revolver44','1hpreloade','44magnumrevolver',['Weapon','##swmCrane','##SpeedLoader','##swmCylinder']),
 (3,10):('revolver32','1hpreloadk','32snubnose',['Weapon','##snBarrell','##SpeedLoader','##snCylinder']),
 (8,4):('minigun','2hhreloade','minigun',['Weapon','##MinigunAmmo',None,'##MinigunAmmoLock']),
 (5,3):('combat-shotgun','2hrreloadd','combatshotgun',['Weapon','##CSDrum','##CSLever','##CSChamberCover'])}
native_case=json.loads(Path(sys.argv[sys.argv.index('--native-case')+1]).read_text()) if '--native-case' in sys.argv else None
if native_case:profiles[(weapon_type,reload_kind)]=(native_case['name'],native_case['reloadStem'],native_case['skin'],['Weapon',None,None,None])
profile_name,reload_file,skin_name,part_names=profiles[(weapon_type,reload_kind)]
durations=[]
with bank.open('rb') as stream:
 magic,version,joints,clip_count,prop_mask=struct.unpack('<5I',stream.read(20))
 for _ in range(clip_count):
  count,duration=struct.unpack('<If',stream.read(8));durations.append(duration);stream.seek(count*joints*28,1)
native=json.loads(fixture.read_text())
if isinstance(native,list):native=native[0]
private=root/'out/weapon-research/private-geometry'
reload_path=Path(native_case['reload']) if native_case else private/(reload_file+'-60hz.json')
reload_data=json.loads(reload_path.read_text())
fire_data=json.loads((private/'2hlattackleft-60hz.json').read_text()) if (weapon_type,reload_kind)==(9,0) else None
# Add actual moving weapon parts absent from a neutral skeleton-only fixture.
native_lookup={b['name']:i for i,b in enumerate(native['bones'])}
reload_bones=reload_data['frames'][0]['bones']
for bone in reload_bones:
 if bone['name'] in native_lookup:continue
 copied=json.loads(json.dumps(bone));copied['id']=len(native['bones'])
 copied['parent']=native_lookup[reload_bones[bone['parent']]['name']] if bone['parent']>=0 else -1
 if copied['parent']>=0:
  parent=native['bones'][copied['parent']]['world'];local=copied['local'];pq=R.from_quat(parent['q'])
  copied['world']={'p':(np.asarray(parent['p'])+pq.apply(local['p'])).tolist(),'q':(pq*R.from_quat(local['q'])).as_quat().tolist(),'s':1}
 native_lookup[bone['name']]=copied['id'];native['bones'].append(copied)
if native_rifle and weight_review:
 fire_data=json.loads((Path(native_case['fire']) if native_case else private/'2haattackloop-60hz.json').read_text())
 carry_data=json.loads((Path(native_case['carry']) if native_case else private/'2haaim-60hz.json').read_text())
 if attachment_review:
  draw_data=json.loads((private/'2haequip-60hz.json').read_text());holster_data=json.loads((private/'2haunequip-60hz.json').read_text())
base=json.loads((root/'out/reference-comparison/candidates/hold-controller-learned-walk.json').read_text())
bones=native['bones'];names=[b['name'] for b in bones];parents=[b['parent'] for b in bones];lookup={n:i for i,n in enumerate(names)}
base_lookup={n:i for i,n in enumerate(base['names'])}
canonical=['Bip01 Pelvis','Bip01 Spine','Bip01 Spine2','Bip01 Neck','Bip01 Head','Bip01 L Thigh','Bip01 L Calf','Bip01 L Foot','Bip01 L Toe0','Bip01 L Clavicle','Bip01 L UpperArm','Bip01 L Forearm','Bip01 L Hand','Bip01 R Thigh','Bip01 R Calf','Bip01 R Foot','Bip01 R Toe0','Bip01 R Clavicle','Bip01 R UpperArm','Bip01 R Forearm','Bip01 R Hand']
indices=[lookup[n] for n in canonical]
unheading=R.from_rotvec([0,native.get('yaw',0),0])
if native.get('privateFixture'):
 # A standalone KF has no Actor yaw. Its NonAccum basis includes the native
 # skeleton's quarter turn; align it to the same forward-zero root as HOLD.
 unheading=R.from_rotvec([0,math.pi/2,0])*R.from_quat(bones[0]['world']['q']).inv()
np0=unheading.apply(np.asarray([b['world']['p'] for b in bones]))
nq0=(unheading*R.from_quat([b['world']['q'] for b in bones])).as_quat()
left,right=indices[12],indices[20];shoulder=indices[18]
rq=R.from_quat(nq0[right]);grip=list(np0[right]-np0[shoulder])+list(rq.inv().apply(np0[left]-np0[right]))+list(nq0[left])+list(nq0[right])
if weapon_type==3 and not native_rifle and np.linalg.norm(np0[left]-np0[right])>.3:raise ValueError('Fixture is not a two-hand aimed pistol grip')
protected=[]
for i in range(len(bones)):
 j=i;arm=False
 while j>=0:
  if j in [indices[10],indices[18]] or (head_look and j==indices[3]):arm=True;break
  j=parents[j]
 if not arm:protected.append(i)
def row(values):return ' '.join(format(float(x),'.10g') for x in values)
header=[str(len(bones)),' '.join(map(str,parents)),' '.join(map(str,indices)),row(grip)]
header.append(row(np0[left]-np0[indices[10]]))
palms=[]
for side,hand in [('L',left),('R',right)]:
 y=np0[lookup[f'Bip01 {side} Finger2']]-np0[hand];y/=np.linalg.norm(y)
 x=np0[lookup[f'Bip01 {side} Finger1']]-np0[lookup[f'Bip01 {side} Finger4']];x-=y*np.dot(x,y);x/=np.linalg.norm(x)
 palm=R.from_matrix(np.column_stack([x,y,np.cross(x,y)]));palms.extend((R.from_quat(nq0[hand]).inv()*palm).as_quat())
header.append(row(palms))
for name in part_names+[None]*(8-len(part_names)):
 i=lookup.get(name,-1)
 header.append(row([i]+list(np0[i]-np0[right] if i>=0 else np.zeros(3))+list(nq0[i] if i>=0 else [0,0,0,1])))
if '--export-grip' in sys.argv:
 # Private, locally extracted neutral geometry only; not a motion recording.
 destination=Path(sys.argv[sys.argv.index('--export-grip')+1])
 destination.write_text('FPA_GRIP_1\n'+'\n'.join(header[3:])+'\n')
 if '--export-grip-only' in sys.argv:print(destination);sys.exit(0)
clips=[];pending=[];requests=list(header)
scenarios=[('relaxed',1,3,0),('aim',2,3,0),('aim-up',2,3,-.7),('aim-down',2,3,.7),('fire',3,3,0),('fire-up',3,3,-.7),('reload',4,3,0),('reload-cached',4,3,0),('equip',5,3,0),('holster',6,3,0),('interrupt-reload',2,3,0),('interrupt-bolt',2,3,0)]
if native_rifle and weight_review:scenarios=[('walking-rifle',1,6,0),('walking-firing',3,6,0),('standing-firing',3,6,0),('reload',4,6,0),('standing-reload',4,6,0)]
if attachment_review:scenarios=[('equip',5,6,0),('holster',6,6,0)]
if landing_review:scenarios=[('small-drop',1,6,0),('large-drop',1,6,0),('jump-landing',1,6,0)]
if fire_data and not native_rifle:scenarios.extend([('fire-reload-cycle',2,weapon_type,0),('empty-reload-cancel',2,weapon_type,0)])
if native_case and not native_case.get('reloadAvailable',True):scenarios=[c for c in scenarios if 'reload' not in c[0]]
for name,mode,kind,pitch in scenarios:
 kind=weapon_type
 duration=durations[{3:5,4:4,5:6,6:7}[mode]] if mode in (3,4,5,6) else 2
 if mode==4:duration=reload_data['duration']
 if attachment_review:duration=(draw_data if mode==5 else holster_data)['duration']
 if mode==3 and fire_data:duration=fire_data['duration']
 if name=='fire-reload-cycle':duration=4.6
 if name=='empty-reload-cancel':duration=3.3
 scenario_mode=mode
 clip={'id':name,'label':name,'sourceDuration':duration,'frames':[]};clips.append(clip)
 review_length=12 if native_rifle and weight_review and mode in (1,3) else max(3,duration+.2)
 if landing_review:review_length=4
 for fi,walk in enumerate(f for f in base['frames'] if f['t']<review_length):
  mode=scenario_mode
  if name in ('standing-firing','standing-reload') or landing_review:walk=dict(base['frames'][0],t=walk['t'])
  t=walk['t'];phase=min(1,t/duration) if mode in (5,6) else (t%duration)/duration
  if name in ('walking-firing','standing-firing'):
   burst=t%4
   if burst<.4 or burst>=2.4:mode=2;phase=0
   else:phase=((burst-.4)%fire_data['duration'])/fire_data['duration']
  if name=='interrupt-reload':
   if t<.5:mode=2;phase=0
   elif t<1.2:mode=4;phase=(t-.5)/reload_data['duration']
   elif t<1.6:mode=2;phase=0
   elif t<1.9:mode=3;phase=min(1,(t-1.6)/durations[5])
   elif t<2.3:mode=4;phase=.65+(t-1.9)*.3
   else:mode=4;phase=(t-2.3)/reload_data['duration']
  if name=='interrupt-bolt':
   if t<.3:mode=2;phase=0
   elif t<1.1:mode=4;phase=.65+(t-.3)*.30
   elif t<1.5:mode=2;phase=0
   elif t<1.8:mode=3;phase=min(1,(t-1.5)/durations[5])
   else:mode=4;phase=(t-1.8)/reload_data['duration']
  if name=='fire-reload-cycle':
   if t<.3:mode=2;phase=0
   elif t<.3+fire_data['duration']:mode=3;phase=(t-.3)/fire_data['duration']
   elif t<1.3:mode=2;phase=0
   elif t<4.3:mode=4;phase=(t-1.3)/reload_data['duration']
   else:mode=2;phase=0
  loaded=-1
  if name=='fire-reload-cycle':loaded=1 if t<.3+fire_data['duration']*.10 or t>=4.1 else 0
  if name=='empty-reload-cancel':
   loaded=0 if t<2.85 else 1
   if t<.3:mode=2;phase=0
   elif t<1.2:mode=4;phase=.65+(t-.3)*.3
   elif t<1.8:mode=2;phase=0
   elif t<3.0:mode=4;phase=.6+(t-1.8)/3
   else:mode=2;phase=0
  # Replay forward locomotion. No inferred hip yaw contaminates weapon aim.
  yaw=0;heading=R.identity();offset=np.asarray(walk['p'][base_lookup['Bip01 Pelvis']])-np0[indices[0]]
  npw=np0+offset;nqw=nq0.copy();wp=[];wq=[];visible=[b.get("worldVisible",True) for b in bones]
  native_action=reload_data if mode==4 else fire_data if mode==3 else None
  if attachment_review:native_action=draw_data if mode==5 else holster_data
  native_phase=phase
  if name in ('walking-firing','standing-firing') and mode==2:
   native_action=fire_data;native_phase=0 if t%4<.4 else 1
  if native_rifle and weight_review and mode==1:native_action=carry_data;native_phase=(t%carry_data['duration'])/carry_data['duration']
  if name=='fire-reload-cycle' and mode==2 and t>=.3:
   native_action=fire_data if t<1.3 else reload_data;native_phase=1
  if native_action:
   sample=native_action['frames'][min(len(native_action['frames'])-1,round(native_phase*(len(native_action['frames'])-1)))];sample_lookup={b['name']:b for b in sample['bones']}
   align=R.from_rotvec([0,math.pi/2,0])*R.from_quat(native_action['frames'][0]['bones'][0]['world']['q']).inv()
   pelvis=align.apply(sample_lookup['Bip01 Pelvis']['world']['p']);carry=np.asarray(walk['p'][base_lookup['Bip01 Pelvis']])-pelvis
   for i,n in enumerate(names):
    if n in sample_lookup:
     bone=sample_lookup[n];visible[i]=bone.get('worldVisible',True);npw[i]=align.apply(bone['world']['p'])+carry;nqw[i]=(align*R.from_quat(bone['world']['q'])).as_quat()
  for i,n in enumerate(names):
   ancestor=i
   while ancestor>=0 and ancestor!=indices[1]:ancestor=parents[ancestor]
   native_upper=native_rifle and ancestor==indices[1]
   if native_upper:
    wp.append(npw[i]);wq.append(nqw[i])
   elif n in base_lookup:
    j=base_lookup[n];wp.append(np.asarray(walk['p'][j]));wq.append(np.asarray(walk['q'][j]))
   else:
    parent=parents[i]
    if parent<0:wp.append(npw[i]);wq.append(nqw[i]);continue
    delta=R.from_quat(wq[parent])*R.from_quat(nqw[parent]).inv()
    wp.append(np.asarray(wp[parent])+delta.apply(npw[i]-npw[parent]));wq.append((delta*R.from_quat(nqw[i])).as_quat())
  flight_height=0;grounded=True
  if landing_review:
   airborne_time=max(0,t-.5)
   if name=='jump-landing':flight_height=max(0,3.8*airborne_time-4.9*airborne_time**2)
   else:flight_height=max(0,(.15 if name=='small-drop' else .8)-4.9*airborne_time**2)
   grounded=t<=.5 or flight_height==0
   wp=[p+np.asarray([0,flight_height,0]) for p in wp]
   npw=npw+np.asarray([0,flight_height,0])
  requests.append(row([fi==0,mode,kind,reload_kind,yaw,t,phase,pitch,loaded]+([flight_height,int(grounded)] if landing_review else [])))
  requests.extend(row(list(npw[i])+list(nqw[i])+list(wp[i])+list(wq[i])+[visible[i]]) for i in range(len(bones)))
  action_duration=reload_data['duration'] if mode==4 else (fire_data['duration'] if fire_data else durations[5]) if mode==3 else duration
  pending.append((clip,t,phase*action_duration,np.asarray(wp),np.asarray(wq),visible,mode,phase,loaded))
binary=root/'build/win32/Release/fpa_mesquida_tests.exe'
result=subprocess.run([str(binary),'--weapon-replay',str(bank)]+(['--review-mechanics'] if review_mechanics else [])+(['--head-look'] if head_look else [])+(['--native-rifle'] if native_rifle else [])+(['--landing-review'] if landing_review else [])+(['--npc-publish'] if '--npc-publish' in sys.argv else []),input='\n'.join(requests)+'\n',text=True,capture_output=True,cwd=root)
if result.returncode:raise RuntimeError(f'Native replay failed {result.returncode}: {result.stderr}\n{result.stdout[-1000:]}')
rows=result.stdout.splitlines()
if len(rows)!=len(pending):raise ValueError(f'Expected {len(pending)} frames, got {len(rows)}')
max_error=0
for line,(clip,t,source_time,wp,wq,visible,mode,phase,loaded) in zip(rows,pending):
 raw=np.fromstring(line,sep=' ');values=raw[:len(bones)*7].reshape((-1,7));p=values[:,:3];q=values[:,3:];contact=raw[len(bones)*7:]
 max_error=max(max_error,float(np.max(np.linalg.norm(p[protected]-wp[protected],axis=1))))
 clip['frames'].append({'t':t,'mode':mode,'phase':phase,'loaded':loaded,'sourceTime':source_time,'p':p.tolist(),'q':q.tolist(),'visible':visible,'contactWeight':float(contact[0]),'contactCalibrated':bool(contact[1]),'contactError':float(contact[2]),'boltWeight':float(contact[3]),'boltCalibrated':bool(contact[4]),'boltError':float(contact[5]),'loaderWeight':float(contact[6]),'loaderCalibrated':bool(contact[7]),'loaderError':float(contact[8])})
out=root/('out/reference-comparison/weapon-native-preview.json' if profile_name=='pistol' else f'out/reference-comparison/weapon-native-{profile_name}-preview.json')
if native_rifle: out=out.with_name(out.stem+('-weight-review' if weight_review else '-native-foundation')+out.suffix)
if attachment_review:out=out.with_name(out.stem+'-attachment-review'+out.suffix)
if landing_review:out=out.with_name('weapon-'+('ar' if native_rifle and not native_case else profile_name)+'-landing-review.json')
if review_mechanics: out=out.with_name(out.stem+'-experimental'+out.suffix)
if native_rifle and not landing_review:
 # Only show actions with actual native samples. Do not label neutral fixtures
 # as native draw/fire/aim-up animation coverage.
 clips=[c for c in clips if c['id'] in (('equip','holster') if attachment_review else ('walking-rifle','walking-firing','standing-firing','reload','standing-reload') if weight_review else ('aim','reload'))]
 for c in clips:
  c['label']='Native rifle '+c['id']+' + procedural walking/weight'
  if weight_review:c['label']={'walking-rifle':'WALKING ? rifle carry + weight','walking-firing':'WALKING + FIRING ? native fire + weight','standing-firing':'FIRING ? standing, native fire + recovery','reload':'WALKING + RELOAD ? native handling preserved','standing-reload':'RELOAD ? standing, native handling preserved','equip':'DRAW ? attachment timing diagnostic','holster':'HOLSTER ? attachment timing diagnostic'}[c['id']]
weapon_skin=skin_name+'-animated-skin.json'
if landing_review:
 for c in clips:
  c['label']={'small-drop':'15 cm drop — weapon impact response','large-drop':'80 cm drop — weapon impact response','jump-landing':'Jump and landing — weapon impact response'}[c['id']]
  impact=.5+((3.8/9.8)*2 if c['id']=='jump-landing' else math.sqrt((.15 if c['id']=='small-drop' else .8)/4.9))
  c['reviewTimes']=[impact-.04,impact+.04,impact+.10,impact+.22,impact+.55]
preview_limits=['Private installed-game fixtures; native engine still owns weapon choreography.']
if native_case and not native_case.get('reloadAvailable',True):preview_limits.append('No matching third-person reload KF in the installed archive; reload is not simulated here. Runtime preserves engine reload handling unchanged.')
if native_case and fire_data and fire_data.get('approximateTCBPropRotation'):preview_limits.append('Offline barrel spin uses key-exact SLERP between TCB prop keys; in-game native TCB interpolation is unchanged. Body/arm keys are not approximated.')
out.write_text(json.dumps({'names':names,'parents':parents,'clips':clips,'protectedIndices':protected,'privateFixture':str(fixture),'bank':str(bank),'weaponType':weapon_type,'weaponSkin':str(private/weapon_skin),'nativeReloadFixture':str(reload_path),'nativeReplay':True,'experimentalMechanics':review_mechanics,'maxProtectedSerializationError':max_error,'limitations':preview_limits+['Equip/holster attachment changes and interruption sequences require live validation.']}))
print(json.dumps({'output':str(out),'frames':len(pending),'protectedPositionError':max_error}))
if landing_review:
 data=json.loads(out.read_text());data['limitations']=['Synthetic ballistic root movement with frozen lower-body pose and the exact compiled weapon solver. This isolates gun response; it is not a full jump-animation preview.','15 cm and 80 cm drops plus a jump/landing. Viewer framing follows the torso. Live controller ground-state routing still needs in-game validation.'];out.write_text(json.dumps(data))
