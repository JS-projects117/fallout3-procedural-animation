#define FPA_WEAPON_REVIEW
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/mesquida_bridge.cpp"
#include "../src/plugin/weapon_motion.hpp"
#include "../src/plugin/classic_motion.hpp"
#include "../src/plugin/camera_pose.hpp"
#include "../src/plugin/player_view_runtime.cpp"
#include <cassert>
#include <limits>
namespace fpa::binding {bool findOwner(void*,Owner& result) noexcept {result={};return false;}}
Object* __fastcall leaf(Object*,void*){return nullptr;}
Object* __fastcall chaseTestNode(Object* p,void*){return p;}
fpa::enhanced_camera::CameraFrame testCameraFrame{};
bool testCameraAvailable=true;unsigned testCameraQueries=0;
bool testBodyCamera(fpa::enhanced_camera::CameraFrame& out){++testCameraQueries;out=testCameraFrame;return testCameraAvailable;}
struct BoundsFixture {
 Object object;unsigned pad9c{};Object** children{};unsigned short capacity{},size{},grow{},pad{};
 fpa::Vec3 center{},modelCenter{};double radius{},modelRadius{};bool geometry{},fixed{};unsigned updates{};
};
static_assert(offsetof(BoundsFixture,children)==0xA0&&offsetof(BoundsFixture,size)==0xA6);
Object* __fastcall boundsFixtureNode(Object* node,void*){return reinterpret_cast<BoundsFixture*>(node)->geometry?nullptr:node;}
void updateFixtureBounds(Object* node){
 auto& f=*reinterpret_cast<BoundsFixture*>(node);++f.updates;if(f.fixed)return;
 if(f.geometry){f.center=position(node->world)+rotate(runtime::rotation(node->world.rotation),f.modelCenter)*node->world.scale;f.radius=f.modelRadius*std::abs(node->world.scale);return;}
 f.radius=0;
 for(unsigned i=0;i<f.size;i++)if(f.children[i]){
  const auto& c=*reinterpret_cast<BoundsFixture*>(f.children[i]);if(c.radius<=0)continue;
  if(f.radius==0){f.center=c.center;f.radius=c.radius;continue;}
  const Vec3 delta=c.center-f.center;const double d=length(delta);
  if(d+c.radius<=f.radius)continue;
  if(d+f.radius<=c.radius){f.center=c.center;f.radius=c.radius;continue;}
  const double radius=(d+f.radius+c.radius)*.5;if(d>1e-12)f.center=f.center+delta*((radius-f.radius)/d);f.radius=radius;
 }
}
unsigned calls=0;
void __fastcall original(Object*,void*,UpdateData*,unsigned){calls++;}
int main(int argc,char** argv){

 if(argc>1&&!strcmp(argv[1],"--weapon-support-grips")){
  Object graph[22]{};count=22;int indices[21];Transform identity{};identity.scale=1;
  for(int k=0;k<3;k++)identity.rotation.m[k][k]=1;
  const int parents[]={-1,0,1,2,3,0,5,6,7,2,9,10,11,0,13,14,15,2,17,18,19,20};
  Vec3 points[22]{};points[3]={0,1.55,0};points[4]={0,1.75,0};
  for(int side=0;side<2;side++){double sign=side?1.:-1.;int c=side?17:9;
   points[c]={sign*.07,1.4,0};points[c+1]={sign*.2,1.4,0};points[c+2]={sign*.23,1.15,-.1};points[c+3]={sign*.12,1.15,-.4};}
  points[21]=points[20]+Vec3{0,0,-.15};
  for(int i=0;i<21;i++)indices[i]=i;
  double largestDrop=0;
  for(double yaw:{0.,.9,-2.4})for(bool view:{false,true})for(unsigned frame=0;frame<120;frame++){
   actorVisibleFirstPerson=view;const Quat heading{std::cos(yaw*.5),0,std::sin(yaw*.5),0};
   for(unsigned i=0;i<count;i++){graph[i].world=identity;graph[i].world.rotation=rotated(identity.rotation,heading);setPosition(graph[i].world,rotate(heading,points[i]));nodes[i]={&graph[i],graph[i].world,graph[i].world,parents[i]};}
   const auto head=graph[4].world,neck=graph[3].world,gun=graph[21].world;
   weapon_support::Output output{};output.leftShoulderDrop=.04+.02*std::sin(frame*.1);output.rightShoulderDrop=.05;output.spinePitch=.02;output.spineRoll=.01;
   applyShoulderSupportPose(indices,heading,output);
   assert(!memcmp(&head,&graph[4].world,sizeof(Transform))&&!memcmp(&neck,&graph[3].world,sizeof(Transform)));
   assert(length(position(graph[21].world)-position(gun))<1e-5);
   assert(length(position(graph[12].world)-rotate(heading,points[12]))<1e-5&&length(position(graph[20].world)-rotate(heading,points[20]))<1e-5);
   for(int side=0;side<2;side++){int c=side?17:9;largestDrop=std::max(largestDrop,points[c+1].y-position(graph[c+1].world).y);
    for(int j=0;j<3;j++)assert(std::abs(length(position(graph[c+j+1].world)-position(graph[c+j].world))-length(points[c+j+1]-points[c+j]))<1e-5);}
   for(int row=0;row<3;row++)for(int col=0;col<3;col++)assert(std::abs(graph[21].world.rotation.m[row][col]-gun.rotation.m[row][col])<1e-5);
  }
  assert(largestDrop>.004);actorVisibleFirstPerson=false;
  for(unsigned i=0;i<count;i++){graph[i].world=identity;setPosition(graph[i].world,points[i]);}
  setPosition(graph[19].world,{.2,1.4,-.3});setPosition(graph[20].world,{.2,1.4,-.6});
  const auto straightShoulder=graph[18].world,straightHand=graph[20].world,straightGun=graph[21].world;
  weapon_support::Output unsafeReach{};unsafeReach.rightShoulderDrop=.08;applyShoulderSupportPose(indices,Quat{},unsafeReach);
  assert(!memcmp(&straightShoulder,&graph[18].world,sizeof(Transform))&&!memcmp(&straightHand,&graph[20].world,sizeof(Transform))&&!memcmp(&straightGun,&graph[21].world,sizeof(Transform)));

  puts("Shoulder support moves shoulders while preserving arm lengths, both grips, gun frame and EC head in both views");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--npc-transition-capture")){
  BoundsFixture branch{},bones[21]{};void* table[4]{};table[3]=reinterpret_cast<void*>(&boundsFixtureNode);
  branch.object.name="Bip01 NonAccum";branch.object.vtable=table;
  branch.object.world.scale=branch.object.local.scale=1;
  for(unsigned k=0;k<3;k++)branch.object.world.rotation.m[k][k]=branch.object.local.rotation.m[k][k]=1;
  Object* children[21]{};branch.children=children;branch.size=21;
  for(unsigned j=0;j<21;j++){bones[j].object=branch.object;bones[j].object.name=names[j];bones[j].object.parent=&branch.object;bones[j].geometry=true;setPosition(bones[j].object.world,{double(j)*.01,1,0});children[j]=&bones[j].object;}
  unsigned char actor[0x40]{};binding::Owner owner{};owner.actor=actor;
  *reinterpret_cast<float*>(actor+0x2C)=70;
  npc_capture::Snapshot sample{};Transform before[21]{};for(unsigned j=0;j<21;j++)before[j]=bones[j].object.world;
  assert(npc_capture::snapshot(&branch.object,owner,sample));assert(sample.valid&&sample.root.x==1);
  for(unsigned j=0;j<21;j++){assert(!memcmp(&before[j],&bones[j].object.world,sizeof(Transform)));assert(sample.joints[j].parentValid);assert(std::abs(sample.joints[j].p.x-(double(j)*.01-1))<1e-6);}
  bones[0].object.name="missing";assert(!npc_capture::snapshot(&branch.object,owner,sample));bones[0].object.name=names[0];
  bones[0].object.parent=nullptr;assert(!npc_capture::snapshot(&branch.object,owner,sample));
  puts("NPC recorder snapshots preserve poses and reject missing/reparented joints");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--pose-bound-publication")){
  BoundsFixture world{},actor{},bip{},nonAccum{},gun{},part{},sibling{},replacement{};
  void* vtable[4]{};vtable[3]=reinterpret_cast<void*>(&boundsFixtureNode);
  for(auto* f:{&world,&actor,&bip,&nonAccum,&gun,&part,&sibling,&replacement}){
   f->object.vtable=vtable;f->object.world.scale=f->object.local.scale=1;
   for(unsigned k=0;k<3;k++)f->object.world.rotation.m[k][k]=f->object.local.rotation.m[k][k]=1;
  }
  part.geometry=sibling.geometry=replacement.geometry=true;part.modelCenter={.1,0,0};part.modelRadius=.05;sibling.modelRadius=.3;replacement.modelRadius=.07;
  actor.object.parent=&world.object;bip.object.parent=&actor.object;nonAccum.object.parent=&bip.object;gun.object.parent=&nonAccum.object;part.object.parent=&gun.object;sibling.object.parent=&actor.object;replacement.object.parent=&gun.object;
  Object* actorChildren[]={&bip.object,&sibling.object};actor.children=actorChildren;actor.size=2;
  Object* bipChildren[]={&nonAccum.object};bip.children=bipChildren;bip.size=1;
  Object* branchChildren[]={&gun.object};nonAccum.children=branchChildren;nonAccum.size=1;
  Object* gunChildren[]={&part.object};gun.children=gunChildren;gun.size=1;
  setPosition(gun.object.world,{1,0,0});setPosition(part.object.world,{1,0,0});setPosition(sibling.object.world,{-2,0,0});
  setPosition(gun.object.local,{1,0,0});
  updateFixtureBounds(&part.object);updateFixtureBounds(&gun.object);updateFixtureBounds(&nonAccum.object);updateFixtureBounds(&bip.object);updateFixtureBounds(&sibling.object);updateFixtureBounds(&actor.object);
  auto seed=[&](){count=3;nodes[0]={&nonAccum.object,nonAccum.object.world,nonAccum.object.world,-1,nonAccum.object.local,nonAccum.object.local,false};nodes[1]={&gun.object,gun.object.world,gun.object.world,0,gun.object.local,gun.object.local,false};nodes[2]={&part.object,part.object.world,part.object.world,1,part.object.local,part.object.local,false};};
  seed();boundsUpdater=updateFixtureBounds;currentBoundRoot=&actor.object;actorIsPlayer=true;lastSkeleton=&nonAccum.object;
  const auto nativePart=part.object.world;const auto nativeCenter=part.center;const unsigned siblingUpdates=sibling.updates;
  transform(1,{},Vec3{0,1,0});commitPose(true);
  assert(length(part.center-nativeCenter-Vec3{0,1,0})<1e-6);
  assert(length(gun.center-part.center)<1e-9&&length(nonAccum.center-part.center)<1e-9&&length(bip.center-part.center)<1e-9);
  assert(length(actor.center-part.center)+part.radius<=actor.radius+1e-8);
  assert(length(actor.center-sibling.center)+sibling.radius<=actor.radius+1e-8);
  assert(sibling.updates==siblingUpdates&&world.updates==0); // aggregate siblings, never refresh outside actor
  restore(&nonAccum.object);assert(count==0&&length(part.center-nativeCenter)<1e-6&&!memcmp(&part.object.world,&nativePart,sizeof(Transform)));
  // F8/view restoration must tolerate a detached/freed old attachment. The
  // refreshed tree contains a replacement, while Saved[] retains poison.
  seed();transform(1,{},Vec3{0,.5,0});commitPose(true);
  gunChildren[0]=&replacement.object;setPosition(replacement.object.world,{1,.2,0});const auto replacementPose=replacement.object.world;
  nodes[2].node=reinterpret_cast<Object*>(1);restore(&nonAccum.object);
  assert(replacement.updates==1&&!memcmp(&replacement.object.world,&replacementPose,sizeof(Transform)));
  assert(length(actor.center-replacement.center)+replacement.radius<=actor.radius+1e-8&&world.updates==0);
  // Rollback repairs metadata as well as worlds; fixed policy stays native.
  gunChildren[0]=&part.object;part.object.world=nativePart;seed();transform(1,{},Vec3{0,.4,0});commitPose(true);rollbackGuarded();
  assert(length(part.center-nativeCenter)<1e-6);
  seed();part.fixed=true;const auto fixed=part.center;transform(1,{},Vec3{0,.2,0});commitPose(true);assert(length(part.center-fixed)<1e-9);
  boundsUpdater=nullptr;currentBoundRoot=nullptr;
  puts("Pose bounds: leaf-first publication and actor-parent aggregation, native restoration/rollback, detached attachment safety and fixed policy passed");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--body-weapon-routing")){
  weaponFrame={};weaponFrame.form=reinterpret_cast<void*>(17);weaponFrame.drawn=true;weaponFrame.mode=weapon_motion::Mode::relaxed;
  struct Case{unsigned type,reload;bool native;};
  for(auto c:{Case{3,0,false},Case{3,1,false},Case{4,5,false},Case{3,3,true},Case{3,6,true},Case{5,3,true},Case{6,0,true},Case{8,2,true},Case{9,0,true}})
   for(bool view:{false,true})for(bool airborne:{false,true}){
    actorVisibleFirstPerson=view;weaponFrame.type=c.type;weaponFrame.reloadKind=c.reload;
    assert(nativeGunBodyController(airborne)==c.native);
   }
  actorVisibleFirstPerson=false;
  puts("Body weapon routing: pistols retain overlay and long guns retain native-body handling in ground/air passes, independent of EC camera view");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--recorded-camera-basis")){
  // PID27748 tick8505750, actual post-EC camera argument and both gun frames.
  Transform identity{};identity.rotation.m[0][0]=identity.rotation.m[1][1]=identity.rotation.m[2][2]=1;identity.scale=1;
  Transform camera=identity,bodyWeapon=identity,sourceCamera=identity,sourceWeapon=identity;
  setPosition(camera,{-48.8094622,182.8763393,291.4361886});camera.rotation=rotated(identity.rotation,{-0.24705462,-0.04408493,0.95294546,-0.17004552});
  setPosition(bodyWeapon,{-48.7414934,182.8654018,291.7780971});bodyWeapon.rotation=rotated(identity.rotation,{0.69063541,0.53510451,-0.24115146,0.42253031});
  setPosition(sourceCamera,{-48.8094622,182.8763393,291.4361886});sourceCamera.rotation=rotated(identity.rotation,{-0.24707991,-0.043943,0.95304299,-0.16949808});
  setPosition(sourceWeapon,{-48.6628592,182.9266462,291.9174944});sourceWeapon.rotation=rotated(identity.rotation,{0.69415851,0.52267286,-0.23651142,0.4347636});

  WeaponViewReference reference{sourceCamera,sourceWeapon,nullptr,nullptr,0,true};
  weapon_motion::Targets target{};target.hand[1]=position(bodyWeapon);target.hand[0]=target.hand[1]+Vec3{.1,.1,.2};
  const auto original=target;
  const auto source=rotate(inverse(runtime::rotation(sourceCamera.rotation)),position(sourceWeapon)-position(sourceCamera));
  assert(source.x>.10&&source.x<.12&&source.y<-.11&&source.y>-.14&&source.z<-.47&&source.z>-.49);
  assert(mapBodyWeaponView(camera,bodyWeapon,reference,target));
  // EC argument is CameraNode, NOT NiCamera. BSSceneGraph's actual camera
  // child uses this verified fixed LOCAL engine matrix (AAF1A0 constructor).
  probe::Matrix child{};child.m[0][2]=child.m[1][0]=child.m[2][1]=1;
  const Quat renderedCamera=runtime::rotation(camera.rotation)*runtime::rotation(child);
  const auto view=rotate(inverse(renderedCamera),target.hand[1]-position(camera));
  // Actual NiCamera axes after composing its child: +X forward,+Y right,-Z up.
  assert(view.x>.47&&view.x<.49&&view.y>.10&&view.y<.12&&view.z>.11&&view.z<.14);
  assert(std::abs(length(target.hand[0]-target.hand[1])-length(original.hand[0]-original.hand[1]))<1e-6);
  puts("Recorded camera basis: EC camera-parent mapping yields 48cm-forward/12cm-down in actual NiCamera child frame, without double basis conversion");return 0;
 }
 if(argc>1&&(!strcmp(argv[1],"--recorded-weapon-reach")||!strcmp(argv[1],"--body-hold-reference-independence")||!strcmp(argv[1],"--pistol-hold-reference-independence")||!strcmp(argv[1],"--airborne-sidearm-carry"))){
  const bool airReplay=!strcmp(argv[1],"--airborne-sidearm-carry");
  const bool pistolOverlay=airReplay||!strcmp(argv[1],"--pistol-hold-reference-independence");
  // PID10664 tick6334312: exact body joint positions and observed FP
  // camera-to-weapon translation, in metres relative to Scene Root.
  // Historical FP rotations/final EC camera were not recorded, so this is
  // explicitly a translation/reach replay, not proof of rendered alignment.
  const Vec3 points[]={
   {.1216285714,1.4292857143,.1432857143},{.1573714286,1.201,.2334285714},{-.0178571429,1.228,.4222857143},
   {-.1594857143,1.4065714286,-.1204285714},{-.2635857143,1.1835714286,-.1511428571},{-.2081571429,1.178,.1018571429},
   {-.1627428571,1.1255714286,.1961428571}};
  Object graph[7]{},scene{};count=7;
  Transform identity{};identity.rotation.m[0][0]=identity.rotation.m[1][1]=identity.rotation.m[2][2]=1;identity.scale=1;
  scene.world=identity;currentBodyViewRoot=&scene;
  const int parents[]={-1,0,1,-1,3,4,5};
  for(unsigned i=0;i<count;i++){graph[i].world=identity;setPosition(graph[i].world,points[i]);nodes[i]={&graph[i],graph[i].world,graph[i].world,parents[i]};}
  graph[6].name="Weapon";int indices[21]{};indices[10]=0;indices[11]=1;indices[12]=2;indices[18]=3;indices[19]=4;indices[20]=5;
  weaponFrame={};weaponFrame.type=3;weaponFrame.drawn=true;weaponFrame.mode=weapon_motion::Mode::relaxed;weaponFrame.form=reinterpret_cast<void*>(17);
  actorVisibleFirstPerson=true;actorIsPlayer=true;logPath[0]=0;bodyCameraProvider=testBodyCamera;testCameraAvailable=true;
  testCameraFrame={};testCameraFrame.valid=true;testCameraFrame.bodyRoot=&scene;testCameraFrame.tick=GetTickCount64();
  testCameraFrame.position={.0203142857,1.6907142857,.303};
  weaponViewReference={identity,identity,nullptr,weaponFrame.form,GetTickCount64(),true};
  setPosition(weaponViewReference.weapon,{-.0580571429,-.1155714286,.3268571429});
  currentBodyViewPosition={};currentBodyViewYaw=0;
  const Vec3 wantedGun=testCameraFrame.position+position(weaponViewReference.weapon);
  const Vec3 wantedHand=points[5]+wantedGun-points[6];
  const double a=length(points[4]-points[3]),b=length(points[5]-points[4]);
  assert(length(wantedHand-points[3])-(a+b)>.18); // real overreach case
  Transform baseline[120][7]{};double peak=0;
  for(unsigned run=0;run<3;run++){
   poseTransition={};nativeRifleAirborne=false;actorGrounded=true;
   nativeRifleDynamics={};nativeRifleWeight={};nativeRifleSway={};nativeRifleRecoil={};nativeRifleSession=0;
   pistolWeight={};pistolLoadForm=nullptr;pistolSway={};pistolRecoil={};weaponFilter={};weaponDynamics={};weaponSession=0;
   for(unsigned frame=0;frame<120;frame++){
    const double time=1+frame/60.;const Vec3 bob{.03*std::sin(time*4),.02*std::sin(time*8),.04*frame/60.};
    currentBodyViewPosition=bob; // authoritative actor translation drives load, independently of FP camera
    for(unsigned i=0;i<count;i++){graph[i].world=identity;setPosition(graph[i].world,points[i]+bob);nodes[i].base=graph[i].world;}
    nativeRifleAirborne=airReplay&&frame>=60;actorGrounded=!nativeRifleAirborne;
    transitionSource=nativeRifleAirborne?PoseSource::nativeAir:PoseSource::proceduralGround;
    if(nativeRifleAirborne){
     // Native jump raises the gun arm by 0.9rad. The held gun should keep
     // its accepted body carry while native torso/legs remain authoritative.
     transform(3,rotationExp({.9,0,0}));
     for(unsigned i=0;i<count;i++)nodes[i].base=graph[i].world;
     assert(length(position(graph[5].world)-points[5]-bob)>.15);
    }
    setVisibleFirstPerson(run==0?false:run==1?true:frame%2==0);
    // One plausible and one impossible hidden-FP pose: neither may steer
    // the actual body or attenuate its procedural response by camera view.
    setPosition(weaponViewReference.weapon,run==2?Vec3{900,-400,700}:Vec3{-.058,-.115,.327});
    weaponViewReference.weapon.rotation=rotated(identity.rotation,{std::cos(frame*.1),0,std::sin(frame*.1),0});
    weaponFrame.mode=frame>=30&&frame<36?weapon_motion::Mode::fire:weapon_motion::Mode::relaxed;
    weaponFrame.phase=frame>=30&&frame<36?(frame-30)/6.:0;
    weaponFrame.loaded=frame<30?12:11;
    if(pistolOverlay)applyWeapon(indices,0,time);else applyNativeRifle(indices,0,time,frame==0);
    const Vec3 shoulder=position(graph[3].world),elbow=position(graph[4].world),hand=position(graph[5].world),gun=position(graph[6].world);
    assert(std::abs(length(elbow-shoulder)-a)<1e-5&&std::abs(length(hand-elbow)-b)<1e-5);
    const Vec3 socket=rotate(inverse(runtime::rotation(graph[5].world.rotation)),gun-hand);
    assert(length(socket-(points[6]-points[5]))<1e-5);
    if(!pistolOverlay)assert(length(position(graph[2].world)-points[2]-bob)<1e-6);
    peak=std::max(peak,length(gun-points[6]-bob));
    if(nativeRifleAirborne){
     assert(poseTransition.sidearmCarry.valid);
     assert(length(hand-points[5]-bob)<.10);
     // The free arm is native; the gun arm continues actual weight response.
     if(frame>90)assert(length(position(graph[2].world)-points[2]-bob)<1e-5);
    }
    for(unsigned i=0;i<count;i++)if(run==0)baseline[frame][i]=graph[i].world;else assert(!memcmp(&baseline[frame][i],&graph[i].world,sizeof(Transform)));
   }
  }
  if(airReplay){
   weapon_motion::Input input{};input.type=3;input.mode=weapon_motion::Mode::relaxed;input.time=4;
   input.walk[1]=proceduralWalkingArm(indices,18);const auto authored=input.walk[1];
   const auto accepted=poseTransition.sidearmCarry;
   session++;preserveAirSidearmCarry(input,indices);assert(!poseTransition.sidearmCarry.valid&&length(input.walk[1].hand-authored.hand)<1e-9);session--;
   poseTransition.sidearmCarry=accepted;weaponFrame.form=reinterpret_cast<void*>(19);preserveAirSidearmCarry(input,indices);assert(!poseTransition.sidearmCarry.valid);weaponFrame.form=reinterpret_cast<void*>(17);
   for(auto mode:{weapon_motion::Mode::aim,weapon_motion::Mode::reload,weapon_motion::Mode::equip}){poseTransition.sidearmCarry=accepted;input.mode=mode;preserveAirSidearmCarry(input,indices);assert(!poseTransition.sidearmCarry.valid);}
   input.mode=weapon_motion::Mode::relaxed;poseTransition.sidearmCarry={};preserveAirSidearmCarry(input,indices);assert(length(input.walk[1].hand-authored.hand)<1e-9);
   nativeRifleAirborne=false;actorGrounded=true;
  }
  assert(peak>.001); // response was exercised, not disabled to pass equality
  if(!pistolOverlay){weaponFrame.mode=weapon_motion::Mode::reload;
  Transform beforeReload[7];for(unsigned i=0;i<count;i++)beforeReload[i]=graph[i].world;
  applyNativeRifle(indices,0,4,false);
  for(unsigned i=0;i<count;i++)assert(!memcmp(&beforeReload[i],&graph[i].world,sizeof(Transform)));}
  bodyCameraProvider=latestBodyCamera;actorVisibleFirstPerson=false;currentBodyViewRoot=nullptr;
  puts(pistolOverlay?"Pistol body overlay: 120-frame response identical across views and FP references; native lengths/socket retained":"Native gun body hold: 120-frame response identical across views and FP references; native lengths/socket retained and reload untouched");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--melee-axial-reference")){
  Object graph[21]{};int indices[21];count=21;
  Transform identity{};identity.scale=1;for(int k=0;k<3;k++)identity.rotation.m[k][k]=1;
  const int parents[]={-1,0,1,2,3,0,5,6,7,2,9,10,11,0,13,14,15,2,17,18,19};
  Vec3 neutral[21]{};neutral[1]={0,1,0};neutral[2]={0,1.2,.035};neutral[3]={0,1.5,0};neutral[4]={0,1.7,.012};
  neutral[9]={-.08,1.4,0};neutral[17]={.08,1.4,0};neutral[10]={-.21,1.37,0};neutral[18]={.21,1.37,0};
  const Quat source=rotationExp({-.22,0,0})*rotationExp({0,.31,0});
  const Quat arbitraryBoneAxes=rotationExp({.5,.2,-.8});Vec3 desired[21];
  for(int i=0;i<21;i++){indices[i]=i;desired[i]=rotate(source,neutral[i]);}
  for(double captureYaw:{-.8,0.,.8})for(bool nativeAction:{false,true}){
   const Quat capture=source*rotationExp({0,captureYaw,0});
   for(int i=0;i<21;i++){
    graph[i].world=identity;setPosition(graph[i].world,rotate(capture,neutral[i]));
    graph[i].world.rotation=rotated(identity.rotation,capture*arbitraryBoneAxes);
    graph[i].parent=parents[i]>=0?&graph[parents[i]]:nullptr;nodes[i]={&graph[i],graph[i].world,graph[i].world,parents[i]};
   }
   Transform before[21];for(int i=0;i<21;i++)before[i]=graph[i].world;
   if(neutralMeleeTorso(!nativeAction,nativeAction,32|128)){
    alignMeleeChest(indices,desired);
    // Production resolves source segment directions after chest framing;
    // include a curved spine so axial correction cannot hide segment drift.
    for(int start:{1,2,3})aim(start,start+1,desired[start+1]-desired[start]);
   }
   if(nativeAction){for(int i=0;i<21;i++)assert(!memcmp(&before[i],&graph[i].world,sizeof(Transform)));continue;}
   for(int i:{1,2,3,9,17})assert(length(position(graph[i].world)-desired[i])<2e-6);
   const Quat actual=runtime::rotation(graph[2].world.rotation),expected=source*arbitraryBoneAxes;
   assert(std::abs(actual.w*expected.w+actual.x*expected.x+actual.y*expected.y+actual.z*expected.z)>.999999);
   assert(!memcmp(&before[0],&graph[0].world,sizeof(Transform)));
   const auto headBefore=runtime::rotation(before[4].rotation),headAfter=runtime::rotation(graph[4].world.rotation);
   assert(std::abs(headBefore.w*headAfter.w+headBefore.x*headAfter.x+headBefore.y*headAfter.y+headBefore.z*headAfter.z)>.999999);
   for(double sign:{-1.,1.}){
    const Vec3 reference=rotate(rotationExp({0,captureYaw,0}),{sign*.13,-.03,0});
    const Vec3 corrected=neutralMeleeShoulder(reference,sign);
    assert(length(corrected-Vec3{sign*.13,-.03,0})<1e-9);
    assert(std::abs(length(corrected)-length(reference))<1e-12);
   }
  }
  assert(!neutralMeleeTorso(true,false,32));
  puts("Melee axial reference: captured +/- yaw removed with source tilt/twist and arbitrary bone axes; native actions/head orientation and shoulder lengths preserved");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--weapon-switch-torso")){
  // The native armed capture leans 25 degrees. Source HOLD adds 15 degrees;
  // composing the animated rest caused ~40 degrees permanently after switch.
  Object graph[4]{};const int parents[]={-1,0,1,2};count=4;
  Transform identity{};identity.rotation.m[0][0]=identity.rotation.m[1][1]=identity.rotation.m[2][2]=1;identity.scale=1;
  const Vec3 captured=rotate(rotationExp({-.436332313,0,0}),{0,.23,0});
  const auto source=rotationExp({-.261799388,0,0});
  for(unsigned frame=0;frame<120;frame++){
   // Repeatedly rebuilding from the same retained armed calibration must
   // neither retain its hunch nor accumulate correction over weapon changes.
   for(unsigned i=0;i<4;i++){graph[i].world=identity;setPosition(graph[i].world,captured*double(i));graph[i].parent=i?&graph[i-1]:nullptr;nodes[i]={&graph[i],graph[i].world,graph[i].world,parents[i]};}
   for(int start=0;start<3;start++)aim(start,start+1,rotate(source,locomotionTorsoAnatomy(captured,32|128)));
   const Vec3 torso=position(graph[3].world)-position(graph[0].world);
   assert(std::abs(std::atan2(-torso.z,torso.y)-.261799388)<1e-5);
   for(unsigned i=1;i<4;i++)assert(std::abs(length(position(graph[i].world)-position(graph[i-1].world))-.23)<1e-6);
  }
  assert(length(locomotionTorsoAnatomy(captured,32)-captured)<1e-12);
  puts("Weapon-switch torso: captured armed lean is not added to 100STYLE neutral-relative spine/neck; native segment lengths and legacy basis retained");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--weapon-view-order")){
  Object root{},branch{},camera{},weapon{};
  Transform identity{};identity.rotation.m[0][0]=identity.rotation.m[1][1]=identity.rotation.m[2][2]=1;identity.scale=1;
  for(auto* node:{&root,&branch,&camera,&weapon}){node->local=node->world=identity;}
  branch.parent=&root;camera.parent=&root;weapon.parent=&branch;
  setPosition(branch.local,{0,1,0});setPosition(camera.local,{0,1.7,0});setPosition(weapon.local,{.1,.5,-.4});
  // Snapshot happens after NonAccum, before its camera sibling updates.
  setPosition(camera.world,{100,100,100});setPosition(weapon.world,{-200,-200,-200});root.world.scale=.001f;
  WeaponViewReference reference{};assert(makeWeaponViewReference(&root,&camera,&weapon,reinterpret_cast<void*>(17),1,reference));
  assert(length(position(reference.weapon)-position(reference.camera)-Vec3{.1,-.2,-.4})<1e-6);
  // Root visibility/reposition is irrelevant to a camera-relative reference.
  root.local.scale=.001f;setPosition(root.local,{300,400,500});WeaponViewReference second{};
  assert(makeWeaponViewReference(&root,&camera,&weapon,reinterpret_cast<void*>(17),2,second));
  assert(!memcmp(&reference.camera,&second.camera,sizeof(Transform))&&!memcmp(&reference.weapon,&second.weapon,sizeof(Transform)));
  weapon.parent=&weapon;assert(!makeWeaponViewReference(&root,&camera,&weapon,reinterpret_cast<void*>(17),3,second)&&!second.valid);
  puts("FP view snapshot composes sibling camera and current weapon locals in shared root space; stale worlds/root hide scale cannot corrupt view offsets; cycles rejected");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--body-weapon-view")){
  Transform camera{},weapon{},fpCamera{},fpWeapon{};
  for(auto* t:{&camera,&weapon,&fpCamera,&fpWeapon}){t->rotation.m[0][0]=t->rotation.m[1][1]=t->rotation.m[2][2]=1;t->scale=1;}
  setPosition(camera,{10,2,4});setPosition(weapon,{10.08,1.33,4});
  setPosition(fpCamera,{-20,2,30});setPosition(fpWeapon,{-19.9,1.8,29.6});
  weapon_motion::Targets target{};target.hand[1]={10.08,1.33,4};target.hand[0]={9.98,1.35,3.8};
  target.pole[0]={9.7,1.6,4};target.pole[1]={10.3,1.6,4};
  const auto original=target;const auto beforeCamera=camera,beforeWeapon=weapon;
  WeaponViewReference reference{fpCamera,fpWeapon,nullptr,nullptr,0,true};
  assert(mapBodyWeaponView(camera,weapon,reference,target));
  const Vec3 wanted{10.1,1.8,3.6};
  assert(length(target.hand[1]-wanted)<1e-5);
  assert(std::abs(length(target.hand[0]-target.hand[1])-length(original.hand[0]-original.hand[1]))<1e-6);
  assert(!memcmp(&camera,&beforeCamera,sizeof(camera))&&!memcmp(&weapon,&beforeWeapon,sizeof(weapon)));
  // A detached reference cannot drag a body hand into another scene.
  setPosition(reference.weapon,{300,0,0});const auto mapped=target;
  assert(!mapBodyWeaponView(camera,weapon,reference,target));assert(!memcmp(&mapped,&target,sizeof(target)));
  reference.weapon=fpWeapon;camera.rotation=rotated(camera.rotation,{std::cos(.35),0,std::sin(.35),0});
  target=original;assert(mapBodyWeaponView(camera,weapon,reference,target));
  const auto relative=rotate(inverse(runtime::rotation(camera.rotation)),target.hand[1]-position(camera));
  assert(length(relative-(position(fpWeapon)-position(fpCamera)))<1e-5);
  // Native view is input only, and tiny EC hidden-arm scales are not admitted.
  camera.scale=.001f;assert(!mapBodyWeaponView(camera,weapon,reference,target));
  // NiNode's child pointer is at A0, after four bytes following Object.
  alignas(4) unsigned char rootStorage[0xB0]{};
  auto scene=reinterpret_cast<Object*>(rootStorage);Object branch{},cameraNode{},gun{};
  void* nodeVtable[4]{};nodeVtable[3]=reinterpret_cast<void*>(&chaseTestNode);
  void* leafVtable[4]{};leafVtable[3]=reinterpret_cast<void*>(&leaf);
  scene->vtable=nodeVtable;scene->name="Scene Root";
  branch.vtable=leafVtable;branch.name="Bip01 NonAccum";branch.parent=scene;
  cameraNode.vtable=leafVtable;cameraNode.name="Camera3rd";cameraNode.parent=scene;cameraNode.world=beforeCamera;
  Object* children[]={&branch,&cameraNode};
  *reinterpret_cast<Object***>(rootStorage+0xA0)=children;*reinterpret_cast<unsigned short*>(rootStorage+0xA6)=2;
  gun.world=beforeWeapon;gun.name="Weapon";gun.parent=&branch;count=1;nodes[0]={&gun,gun.world,gun.world,-1};
  currentBodyViewRoot=scene;actorVisibleFirstPerson=true;weaponFrame.form=reinterpret_cast<void*>(17);
  scene->world=beforeCamera;setPosition(scene->world,{10,0,4});
  testCameraFrame={};testCameraFrame.valid=true;testCameraFrame.bodyRoot=scene;testCameraFrame.tick=GetTickCount64();
  testCameraFrame.position=position(beforeCamera);testCameraFrame.rotation=runtime::rotation(beforeCamera.rotation);
  testCameraFrame.bodyPosition=position(scene->world);testCameraFrame.bodyRotation=runtime::rotation(scene->world.rotation);
  testCameraFrame.actorPosition=position(scene->world);currentBodyViewPosition=testCameraFrame.actorPosition;currentBodyViewYaw=0;
  bodyCameraProvider=testBodyCamera;
  // Named Camera3rd is deliberately wrong: production must use the verified
  // EC argument snapshot rather than searching this sibling node.
  setPosition(cameraNode.world,{200,200,200});
  weaponViewReference={fpCamera,fpWeapon,nullptr,weaponFrame.form,GetTickCount64(),true};
  target=original;weaponViewReference.valid=false;const unsigned beforeQuery=testCameraQueries;
  assert(!alignBodyWeaponView(target)&&testCameraQueries==beforeQuery+1); // lazy installation cannot deadlock on missing first reference
  weaponViewReference.valid=true;
  target=original;assert(find("Camera3rd")==-1);assert(alignBodyWeaponView(target));
  assert(length(target.hand[1]-wanted)<1e-5);
  Transform transported{};setPosition(scene->world,{10.2,0,4});assert(bodyViewCamera(transported));
  assert(length(position(transported)-position(beforeCamera))<1e-5); // EC render-root displacement isn't actor movement
  currentBodyViewPosition.x+=.2;assert(bodyViewCamera(transported));
  assert(length(position(transported)-position(beforeCamera)-Vec3{.2,0,0})<1e-5);
  testCameraAvailable=false;assert(!bodyViewCamera(transported));testCameraAvailable=true;
  testCameraFrame.tick=GetTickCount64()-101;assert(!bodyViewCamera(transported));testCameraFrame.tick=GetTickCount64();
  testCameraFrame.bodyRoot=&branch;assert(!bodyViewCamera(transported));testCameraFrame.bodyRoot=scene;
  weaponViewReference.tick=GetTickCount64()-101;target=original;assert(!alignBodyWeaponView(target));
  weaponViewReference.tick=GetTickCount64();weaponViewReference.form=nullptr;assert(!alignBodyWeaponView(target));
  currentBodyViewRoot=nullptr;actorVisibleFirstPerson=false;bodyCameraProvider=latestBodyCamera;
  puts("Full-body weapon view uses verified EC camera despite wrong sibling camera, transports actor motion but ignores EC transient render-root shifts, preserves grip, rejects missing/stale/wrong-root/weapon references");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--relaxed-wrist-frame")){
  Object shoulder{},forearm{},hand{},weapon{};Object* graph[]={&shoulder,&forearm,&hand,&weapon};
  count=4;int indices[21]{};indices[18]=0;indices[19]=1;indices[20]=2;
  for(unsigned i=0;i<count;i++){
   graph[i]->world.rotation.m[0][0]=graph[i]->world.rotation.m[1][1]=graph[i]->world.rotation.m[2][2]=1;
   graph[i]->world.scale=1;setPosition(graph[i]->world,{.2,-.25*double(i),0});
   nodes[i]={graph[i],graph[i]->world,graph[i]->world,int(i)-1};
  }
  const Quat expected{std::cos(.2),std::sin(.2),0,0};
  hand.world.rotation=rotated(hand.world.rotation,expected);
  const auto before=proceduralWalkingArm(indices,18);
  for(double nativeTwist:{-.9,0.,.9}){
   nodes[2].base.rotation=rotated(nodes[1].base.rotation,{std::cos(nativeTwist),0,std::sin(nativeTwist),0});
   const auto walking=proceduralWalkingArm(indices,18);
   assert(length(rotate(walking.wrist,{0,0,1})-rotate(expected,{0,0,1}))<1e-6);
   assert(length(walking.hand-before.hand)<1e-9);
   // Actual carry publication must retain the accepted hand frame while
   // moving the native gun socket rigidly with that hand.
   const auto socket=rotate(inverse(runtime::rotation(nodes[2].base.rotation)),position(nodes[3].base)-position(nodes[2].base));
   carryHand(2,walking.wrist);
   assert(length(position(weapon.world)-walking.hand-rotate(walking.wrist,socket))<1e-6);
  }
  puts("Relaxed pistol carry retains canonical walking wrist across native aim/idle twists and preserves gun socket");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--helper-handoff")){
  Object root{},pelvis{};count=2;restCount=0;
  for(auto* node:{&root,&pelvis}){node->world.rotation.m[0][0]=node->world.rotation.m[1][1]=node->world.rotation.m[2][2]=1;node->world.scale=1;setPosition(node->world,{0,1,0});}
  nodes[0]={&root,root.world,root.world,-1};nodes[1]={&pelvis,pelvis.world,pelvis.world,0};
  session=7;received=0;latest={};
  assert(!canonicalPoseForResponse({},0,1,false)&&restCount==0);
  // A prior calibrated pose must not replace a moving native handoff frame.
  canonicalPose({},0,1,false);const auto reference=root.world;
  for(unsigned frame=0;frame<4;frame++){
   setPosition(root.world,{.02*frame,.85,0});setPosition(pelvis.world,{.02*frame,.85,0});
   nodes[0].base=root.world;nodes[1].base=pelvis.world;
   const auto native=root.world;received=123;latest.session=6;
   assert(!canonicalPoseForResponse({},0,1,false));assert(!memcmp(&root.world,&native,sizeof(Transform)));
   latest.session=7;received=0;
   assert(!canonicalPoseForResponse({},0,1,false));assert(!memcmp(&root.world,&native,sizeof(Transform)));
  }
  latest.session=7;received=123;
  assert(canonicalPoseForResponse({},0,1,false));assert(!memcmp(&root.world,&reference,sizeof(Transform)));
  puts("Helper handoff: current native motion preserved until first matching-session response; stale session cannot publish calibration pose");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--cell-transition")){
  Object bone{};void* table[4]{};table[3]=reinterpret_cast<void*>(&leaf);bone.vtable=table;
  bone.world.rotation.m[0][0]=bone.world.rotation.m[1][1]=bone.world.rotation.m[2][2]=1;bone.world.scale=1;
  setPosition(bone.world,{0,1,0});const auto base=bone.world;setPosition(bone.world,{.1,.8,0});
  auto context=std::make_unique<ActorContext>();auto* retained=context.get();
  binding::Owner owner{};owner.actor=reinterpret_cast<void*>(1);owner.loadedRoot=&bone;owner.cell=reinterpret_cast<void*>(2);owner.formId=20;
  context->actor=owner.actor;context->root=owner.loadedRoot;context->cell=owner.cell;context->form=owner.formId;context->touched=GetTickCount64();
  context->saved_lastSkeleton=&bone;context->saved_count=1;context->saved_nodes[0]={&bone,base,bone.world,-1};
  context->saved_restCount=1;context->saved_rest[0].node=&bone;context->saved_canonicalStartup.samples=5;
  context->saved_session=77;context->saved_latest.session=77;context->saved_latest.sequence=42;context->saved_received=123;
  context->saved_lastTime=12;context->saved_resetPending=false;context->saved_terrainSession=77;context->saved_contactSession=77;context->saved_landingGate.flight=true;
  actorContexts.emplace(owner.formId,std::move(context));
  owner.cell=reinterpret_cast<void*>(3);
  assert(contextFor(owner)==retained&&retained->cell==owner.cell);
  assert(retained->saved_restCount==1&&retained->saved_canonicalStartup.samples==5);
  assert(retained->saved_session==77&&retained->saved_latest.session==77&&retained->saved_latest.sequence==42&&retained->saved_received==123);
  assert(retained->saved_lastTime==12&&!retained->saved_resetPending);
  assert(!retained->saved_terrainSession&&!retained->saved_contactSession&&!retained->saved_landingGate.flight);
  // Ownership must survive so the next native pass restores the previous
  // correction. Losing this snapshot can bake the procedural pose into input.
  retained->exchange();beforeGuarded(&bone);assert(!memcmp(&bone.world,&base,sizeof(Transform)));retained->exchange();
  owner.loadedRoot=reinterpret_cast<void*>(4);
  auto* replaced=contextFor(owner);
  assert(!replaced||(replaced->root==owner.loadedRoot&&replaced->saved_restCount==0&&replaced->saved_session==0));
  actorContexts.clear();
  puts("Cell handoff: canonical/helper/ownership retained, terrain reset, native pose restored, genuine root replacement invalidated");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--locomotion-transition")){
  assert(helperPoseFresh(300,100)&&!helperPoseFresh(351,100)&&!helperPoseFresh(99,100)&&!helperPoseFresh(0,0));
  assert(nativeAirPoseRoute(1,true,false,0,false,false));assert(nativeAirPoseRoute(0,false,true,168,false,false));
  assert(nativeAirPoseRoute(0,false,true,170,true,true));assert(!nativeAirPoseRoute(0,false,true,170,false,false));assert(!nativeAirPoseRoute(0,false,true,178,false,false));assert(!nativeAirPoseRoute(3,true,true,168,true,true));
  Object outer{},bones[24]{};void* table[4]{};table[3]=reinterpret_cast<void*>(&leaf);
  const probe::Matrix identity{{{1,0,0},{0,1,0},{0,0,1}}};outer.world={identity,{},1};currentBoundRoot=&outer;actorIsPlayer=true;actorVisibleFirstPerson=false;enabled=true;faulted=false;currentBodyViewPosition={};currentBodyViewYaw=0;count=24;
  const int parent[]={-1,0,0,2,3,4,1,6,7,8,3,10,11,12,1,14,15,16,3,18,19,20,21,21};
  const Vec3 positions[]={{0,0,0},{0,1,0},{0,1.1,0},{0,1.35,0},{0,1.55,0},{0,1.7,0},{-.12,.95,0},{-.12,.55,.05},{-.12,.15,0},{-.12,.15,-.15},{-.1,1.45,0},{-.3,1.45,0},{-.55,1.3,0},{-.75,1.2,0},{.12,.95,0},{.12,.55,.05},{.12,.15,0},{.12,.15,-.15},{.1,1.45,0},{.3,1.45,0},{.55,1.3,0},{.75,1.2,0},{.75,1.2,-.2},{.77,1.2,-.02}};
  for(unsigned i=0;i<count;i++){bones[i].vtable=table;bones[i].name=i==0?"Bip01 NonAccum":i<22?names[i-1]:i==22?"Weapon":"Finger";bones[i].parent=parent[i]<0?&outer:&bones[parent[i]];bones[i].world={identity,{},1};setPosition(bones[i].world,positions[i]);bones[i].local=bones[i].world;nodes[i]={&bones[i],bones[i].world,bones[i].world,parent[i]};}
  auto native=[&](bool air){for(unsigned i=0;i<count;i++){bones[i].world={identity,{},1};setPosition(bones[i].world,positions[i]);nodes[i].base=bones[i].world;}if(air){transform(7,rotationExp({2.,0,0}));transform(0,{},Vec3{0,-.16,0});}transitionProtectUpper=true;transitionPlanted[0]=false;transitionPlanted[1]=!air;};
  auto run=[&](unsigned rate){poseTransition={};native(true);transitionSource=PoseSource::nativeAir;transitionTime=0;finishPoseTransition();const auto oldFoot=position(bones[8].world),oldHip=position(bones[1].world);native(false);const auto rawFoot=position(bones[8].world),contact=position(bones[16].world),grip=position(bones[22].world)-position(bones[21].world);transitionSource=PoseSource::proceduralGround;transitionTime=.01;finishPoseTransition();
   assert(length(position(bones[8].world)-oldFoot)<1e-5&&length(position(bones[8].world)-rawFoot)>.3);assert(length(position(bones[1].world)-oldHip)<1e-5);assert(length(position(bones[16].world)-contact)<1e-5);assert(length(position(bones[22].world)-position(bones[21].world)-grip)<1e-5);
   for(unsigned frame=1;frame<=rate/5;frame++){native(false);transitionTime=.01+double(frame)/rate;finishPoseTransition();assert(length(position(bones[16].world)-contact)<1e-5);assert(bones[22].world.scale==1);}
   return position(bones[8].world);};
  const auto at30=run(30),at60=run(60),at120=run(120);assert(length(at30-at60)<2e-4&&length(at60-at120)<2e-4);
  // Helper restart supplies nativeWait, then a fresh reply reverses the blend
  // before it settles. Both output position and inherited velocity stay finite.
  for(const auto source:{PoseSource::nativeWait,PoseSource::proceduralGround,PoseSource::nativeAir,PoseSource::nativeWait}){
   const auto lastFoot=position(bones[8].world),lastHip=position(bones[1].world);const double nextTime=poseTransition.time+.01;
   native(source!=PoseSource::proceduralGround);transitionPlanted[0]=transitionPlanted[1]=false;transitionSource=source;transitionTime=nextTime;finishPoseTransition();
   assert(length(position(bones[8].world)-lastFoot)<1e-5&&length(position(bones[1].world)-lastHip)<1e-5);assert(finite(poseTransition.pelvisVelocity));for(const auto& r:poseTransition.rotations)assert(finite(r.angularVelocity));
  }
  // Same-time source alternation holds prior output and never advances history.
  const auto previousSource=poseTransition.source;const double previousTime=poseTransition.time;native(true);transitionSource=PoseSource::nativeAir;transitionTime=previousTime;finishPoseTransition();assert(poseTransition.source==previousSource&&poseTransition.time==previousTime);
  // Large deferred translation remains bounded; native actor position untouched.
  native(true);transform(0,{},Vec3{0,2,0});const auto beforeHip=position(bones[1].world);finishPoseTransition();assert(length(position(bones[1].world)-beforeHip)<=.25001&&length(currentBodyViewPosition)<1e-12);
  // Unsafe release, rewind, teleport and graph replacement discard residuals.
  transitionSource=PoseSource::unsafe;finishPoseTransition();assert(!poseTransition.initialized);native(true);transitionSource=PoseSource::nativeAir;transitionTime=1;finishPoseTransition();native(false);transitionSource=PoseSource::proceduralGround;transitionTime=.5;finishPoseTransition();assert(length(poseTransition.pelvisOffset.value)<1e-12);
  currentBodyViewPosition={5,0,0};native(true);transitionSource=PoseSource::nativeAir;transitionTime=.51;finishPoseTransition();assert(length(poseTransition.pelvisOffset.value)<1e-12);
  Object replacement=bones[0];for(unsigned i=1;i<count;i++)if(bones[i].parent==&bones[0])bones[i].parent=&replacement;nodes[0].node=&replacement;
  transitionTime=.52;finishPoseTransition();assert(poseTransition.root==&replacement&&length(poseTransition.pelvisOffset.value)<1e-12);
  for(unsigned i=1;i<count;i++)if(bones[i].parent==&replacement)bones[i].parent=&bones[0];nodes[0].node=&bones[0];
  currentBodyViewPosition={};actorVisibleFirstPerson=true;poseTransition={};
  native(true);outer.world={identity,{},1};transitionSource=PoseSource::nativeAir;transitionTime=0;finishPoseTransition();
  // Native presentation shifts/rotates independently, but normalized anatomy does not.
  const auto turn=rotationExp({0,.6,0});outer.world.rotation=rotated(identity,turn);setPosition(outer.world,{.4,.2,.3});native(true);for(unsigned i=0;i<count;i++){setPosition(bones[i].world,Vec3{.4,.2,.3}+rotate(turn,position(bones[i].world)));bones[i].world.rotation=rotated(bones[i].world.rotation,turn);nodes[i].base=bones[i].world;}
  transitionTime=.05;finishPoseTransition();native(false);transitionSource=PoseSource::proceduralGround;transitionTime=.06;finishPoseTransition();assert(std::abs(position(bones[1].world).x)<1e-5&&std::abs(position(bones[1].world).y-.84)<1e-5);
  puts("Locomotion handoff: real air/queued jump/landing routes, >90-degree swing continuity, planted ankle/grip preservation, 30/60/120Hz agreement, EC frame normalization and unsafe resets passed");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--startup")){
  Object bones[23]{};void* table[4]{};table[3]=reinterpret_cast<void*>(&leaf);
  int indices[21]{};count=22;restCount=0;canonicalStartup={};
  for(unsigned i=0;i<23;i++){
   bones[i].vtable=table;bones[i].world.rotation.m[0][0]=bones[i].world.rotation.m[1][1]=bones[i].world.rotation.m[2][2]=1;
   bones[i].world.scale=1;setPosition(bones[i].world,{.2,1.+i*.01,0});bones[i].local=bones[i].world;
   nodes[i]={&bones[i],bones[i].world,bones[i].world,i?0:-1};
   if(i<21)indices[i]=int(i+1);
  }
  Transform coldNative[23]{};for(unsigned i=0;i<count;i++)coldNative[i]=bones[i].world;
  assert(!canonicalReady(0,{},0,indices));
  for(unsigned i=0;i<count;i++)assert(!memcmp(&bones[i].world,&coldNative[i],sizeof(Transform)));
  for(int i=0;i<8;i++)assert(!canonicalReady(0,{},0,indices));
  assert(canonicalStartup.samples==1&&restCount==0);
  // The first native pose was displaced while loading. It must never become
  // the permanent reference just because the render graph exists already.
  for(unsigned i=0;i<count;i++){setPosition(bones[i].world,{0,1.+i*.01,0});nodes[i].base=bones[i].world;}
  assert(!canonicalReady(.04,{},0,indices));
  for(unsigned i=0;i<count;i++)assert(!memcmp(&bones[i].world,&nodes[i].base,sizeof(Transform)));
  assert(!canonicalReady(.08,{},0,indices));
  assert(!canonicalReady(.12,{},0,indices));
  assert(canonicalReady(.17,{},0,indices));canonicalPose({},0,1,false);
  assert(restCount==22&&std::abs(rest[0].position.x)<1e-9);
  // An established frame survives a normal weapon/prop attachment mutation.
  weaponBank.ready=true;auto savedRoot=rest[0].position;count=23;
  nodes[0].base.p[0]+=7;canonicalPose({},0,1,false);
  assert(length(rest[0].position-savedRoot)<1e-9);
  // Save-load rewind/re-enable invalidation must discard helper and anatomical
  // calibration even when the same native node addresses are reused.
  latest.session=17;received=99;lastTime=3;
  invalidateCanonical();assert(restCount==0&&received==0&&latest.session==0&&lastTime<0&&resetPending);
  for(unsigned i=0;i<count;i++){setPosition(bones[i].world,{0,1.15+i*.01,0});nodes[i].base=bones[i].world;}
  assert(!canonicalReady(0,{},0,indices));assert(!canonicalReady(.06,{},0,indices));
  assert(canonicalReady(.13,{},0,indices));canonicalPose({},0,1,false);
  assert(std::abs(rest[0].position.y-1.15)<1e-6);
  // Swapping a core node while warming restarts the window; no stale object is
  // dereferenced merely to compare its identity.
  invalidateCanonical();assert(!canonicalReady(0,{},0,indices));
  auto old=nodes[indices[4]].node;nodes[indices[4]].node=&bones[0];
  assert(!canonicalReady(.13,{},0,indices)&&canonicalStartup.samples==1);
  nodes[indices[4]].node=old;
  // EC presentation is a rigid loaded-root offset, not physical actor motion.
  invalidateCanonical();weaponBank.ready=false;actorVisibleFirstPerson=true;actorIsPlayer=true;
  Object scene{},foreign{};scene.world.rotation.m[0][0]=scene.world.rotation.m[1][1]=scene.world.rotation.m[2][2]=1;scene.world.scale=2;currentBoundRoot=&scene;bones[0].parent=&scene;
  for(unsigned i=1;i<count;i++)bones[i].parent=&bones[0];
  auto presented=[&](Vec3 physical,double yaw,unsigned sample){
   const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};const double angle=sample%2?.4:-.3;const Quat cameraTurn{std::cos(angle*.5),0,std::sin(angle*.5),0};const auto sceneQ=heading*cameraTurn;
   scene.world.rotation=rotated(Transform{{{{1,0,0},{0,1,0},{0,0,1}}},{},1}.rotation,sceneQ);
   const auto origin=physical+Vec3{sample%2?.4:-.5,.2,.3};setPosition(scene.world,origin);
   for(unsigned i=0;i<count;i++){auto& world=bones[i].world;world.rotation=scene.world.rotation;world.scale=2;setPosition(world,origin+rotate(sceneQ,Vec3{i*.03,2.+i*.02,i*.01}));nodes[i].base=world;}
  };
  presented({10,0,4},.1,0);assert(!canonicalReady(0,{10,0,4},.1,indices));
  presented({11,0,5},.5,1);assert(!canonicalReady(.06,{11,0,5},.5,indices));
  presented({12,0,6},1.,2);assert(canonicalReady(.13,{12,0,6},1.,indices));assert(canonicalPose({12,0,6},1.,1,true));
  assert(std::abs(rest[0].position.y-2)<1e-5&&std::abs(rest[1].position.y-2.02)<1e-5); // retain physical scale2
  const Quat physicalHeading{std::cos(.5),0,-std::sin(.5),0};
  for(unsigned i=0;i<count;i++)assert(length(position(bones[i].world)-(Vec3{12,0,6}+rotate(physicalHeading,Vec3{i*.03,2.+i*.02,i*.01})))<1e-5);
  currentBoundRoot=&foreign;assert(!canonicalReady(.14,{12,0,6},1.,indices));const auto unchanged=bones[0].world;assert(!canonicalPose({12,0,6},1.,1,true)&&!memcmp(&unchanged,&bones[0].world,sizeof(Transform)));
  currentBoundRoot=&scene;scene.world.scale=0;assert(!canonicalReady(.15,{12,0,6},1.,indices));scene.world.scale=2;
  invalidateCanonical();presented({},0,0);assert(!canonicalReady(0,{},0,indices));presented({},0,1);assert(!canonicalReady(.06,{},0,indices));
  // Genuine local anatomy motion and elapsed-time discontinuities still reset.
  setPosition(nodes[0].base,position(nodes[0].base)+rotate(runtime::rotation(scene.world.rotation),Vec3{.1,0,0}));assert(!canonicalReady(.13,{},0,indices)&&canonicalStartup.samples==1);
  presented({},0,2);assert(!canonicalReady(.5,{},0,indices)&&canonicalStartup.samples==1);
  foreign.world=scene.world;currentBoundRoot=&foreign;bones[0].parent=&foreign;assert(!canonicalReady(.56,{},0,indices)&&canonicalStartup.samples==1);
  actorVisibleFirstPerson=false;currentBoundRoot=nullptr;
  puts("Startup calibration: fresh-time warmup, transitional pose rejection, attachment retention and same-address reload invalidation passed");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--surface")){
  struct Room {bool wall=true,ceiling=true,hole=false;};Room room;
  auto cast=+[](void* ctx,Vec3 a,Vec3 b,crawler_surface::Hit& out)->bool{
   auto& room=*static_cast<Room*>(ctx);double closest=2;bool found=false;
   auto plane=[&](double av,double bv,double level,Vec3 normal){
    if(std::abs(bv-av)<1e-8)return;double t=(level-av)/(bv-av);
    if(t<0||t>=1||t>=closest||dot(b-a,normal)>=0)return;
    Vec3 p=a+(b-a)*t;if(room.hole&&p.y>1)return;
    closest=t;out={p,normal};found=true;
   };
   plane(a.y,b.y,0,{0,1,0});
   if(room.wall)plane(a.x,b.x,0,{1,0,0});
   if(room.ceiling)plane(a.y,b.y,3,{0,-1,0});
   return found;
  };
  crawler_surface::State state;state.cooldown=0;Vec3 actor{.7,.05,0},target{4,0,-4};
  bool wall=false,ceiling=false,released=false;
  for(int i=0;i<1000;i++){
   bool prior=state.active;crawler_surface::step(state,&room,cast,actor,target,.02);
   if(state.active){actor=state.destination;assert(finite(actor));wall|=std::abs(state.normal.y)<.35;ceiling|=state.normal.y<-.65;}
   else if(prior){actor=state.destination;released=true;break;}
  }
  assert(wall&&ceiling&&released&&std::abs(actor.y-.06)<.001);
  state={};state.cooldown=0;room.ceiling=false;room.hole=true;
  actor={.7,.05,0};crawler_surface::step(state,&room,cast,actor,target,.02);assert(state.active);
  for(int i=0;i<100&&state.active;i++)crawler_surface::step(state,&room,cast,state.destination,target,.02);
  assert(!state.active&&finite(state.destination));
  room={};room.wall=false;state={};state.cooldown=0;
  for(int i=0;i<100;i++)crawler_surface::step(state,&room,cast,actor,target,.02);
  assert(!state.active); // No levitation in open space.
  room.wall=true;state.cooldown=0;crawler_surface::step(state,&room,cast,actor,target,.02);assert(state.active);
  auto point=state.point;crawler_surface::step(state,&room,cast,actor,target,2);assert(length(state.point-point)==0);
  puts("Surface traversal: wall acquisition, climb, ceiling transition, release, gaps, no surface and time discontinuity passed");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--crawler")){
  struct TestNode: Object {unsigned pad{};Object** children{};unsigned short capacity{},size{};};
  void* table[4]{};table[3]=reinterpret_cast<void*>(&chaseTestNode);
  TestNode bones[17]{};Object* children[17][8]{};
  const char* names[]={"Bip01","Bip01 Pelvis","Bip01 Spine","Bip01 Spine2","Bip01 Head",
   "Bip01 R UpperArm","Bip01 R Forearm","Bip01 R Hand","Bip01 L UpperArm","Bip01 L Forearm","Bip01 L Hand",
   "Bip01 R Thigh","Bip01 R Calf","Bip01 R Foot","Bip01 L Thigh","Bip01 L Calf","Bip01 L Foot"};
  const int parents[]={-1,0,0,2,3,3,5,6,3,8,9,1,11,12,1,14,15};
  Vec3 offsets[]={{0,0,0},{0,.95,0},{0,1.1,0},{0,1.35,0},{0,1.65,0},
   {.23,1.4,0},{.27,1.1,0},{.28,.82,0},{-.23,1.4,0},{-.27,1.1,0},{-.28,.82,0},
   {.12,.95,0},{.12,.52,0},{.12,.10,0},{-.12,.95,0},{-.12,.52,0},{-.12,.10,0}};
  for(int i=0;i<17;i++){
   auto& b=bones[i];b.name=names[i];b.vtable=table;b.children=children[i];b.local.scale=b.world.scale=1;
   for(int j=0;j<3;j++)b.local.rotation.m[j][j]=b.world.rotation.m[j][j]=1;
   if(parents[i]>=0){b.parent=&bones[parents[i]];children[parents[i]][bones[parents[i]].size++]=&b;}
  }
  alignas(4) unsigned char actor[0x40]{},base[0xE0]{};
  *reinterpret_cast<unsigned char**>(actor+0x1C)=base;*reinterpret_cast<unsigned*>(base+0xC)=0x31000805;
  *reinterpret_cast<const char**>(base+0xD4)="Diddy (crawler)";
  binding::Owner owner{};owner.actor=actor;
  assert(crawlerActor(owner));assert(nativeChaseActor(owner));
  chaseRun={};crawl={};groundAvailable=false;
  for(int f=0;f<1200;f++){
   Vec3 origin{285.+f*.015,157,271};if(f>=600)origin.z+=20; // teleport must reset plants
   *reinterpret_cast<float*>(actor+0x2C)=float(origin.x*70);*reinterpret_cast<float*>(actor+0x30)=float(-origin.z*70);*reinterpret_cast<float*>(actor+0x34)=float(origin.y*70);
   chaseRunRestore(&bones[0],owner);
   Transform before[17]{};
   for(int i=0;i<17;i++){for(int j=0;j<3;j++)for(int k=0;k<3;k++)bones[i].world.rotation.m[j][k]=j==k?1.f:0.f;setPosition(bones[i].world,origin+offsets[i]);before[i]=bones[i].world;}
   chaseCrawlApply(&bones[0],owner,10+f/60.);
   assert(!memcmp(&bones[0].world,&before[0],sizeof(Transform)));
   assert(std::abs(position(bones[1].world).y-origin.y-.52)<.016);
   assert(position(bones[3].world).y-origin.y<.72);
   for(int i=1;i<17;i++){
    assert(valid(bones[i].world)&&bones[i].world.scale==1);
    if(i!=1&&i!=2){double old=length(position(before[i])-position(before[parents[i]]));double current=length(position(bones[i].world)-position(bones[parents[i]].world));assert(std::abs(old-current)<.0002);}
   }
   // The sibling spine must move with the pelvis, preserving the waist gap.
   assert(std::abs(length(position(bones[2].world)-position(bones[1].world))-.15)<.0002);
   const Vec3 torso=position(bones[3].world)-position(bones[1].world);
   assert(std::abs(torso.y)<.06 && torso.z<-.38);
   if(f==0||f==600)for(int limb=0;limb<4;limb++){
    const int endpoint=limb<2?7+limb*3:13+(limb-2)*3;
    assert(length(position(bones[endpoint].world)-crawl.contacts[limb].point)<.002);
   }
   for(auto& c:crawl.contacts)assert(length(c.point-origin)<1.5);
   chaseRunRestore(&bones[0],owner);
   for(int i=0;i<17;i++)assert(!memcmp(&bones[i].world,&before[i],sizeof(Transform)));
  }
  // The same four-limb solve must stay finite and preserve bone lengths on vertical and inverted surfaces.
  for(Vec3 normal:{Vec3{1,0,0},Vec3{0,-1,0}}){
   Vec3 origin{285,157,271};
   *reinterpret_cast<float*>(actor+0x2C)=float(origin.x*70);*reinterpret_cast<float*>(actor+0x30)=float(-origin.z*70);*reinterpret_cast<float*>(actor+0x34)=float(origin.y*70);
   surface.state.active=true;surface.identity=actor;surface.state.normal=normal;surface.state.point=origin;surface.state.forward=normal.y<0?Vec3{0,0,-1}:Vec3{0,1,0};
   for(int i=0;i<17;i++){for(int j=0;j<3;j++)for(int k=0;k<3;k++)bones[i].world.rotation.m[j][k]=j==k?1.f:0.f;setPosition(bones[i].world,origin+offsets[i]);}
   chaseCrawlApply(&bones[0],owner,50);
   const Vec3 hip=position(bones[1].world)-origin;
   assert(std::abs(dot(hip,normal)-.52)<.016);
   for(int i=1;i<17;i++)assert(valid(bones[i].world));
   chaseRunRestore(&bones[0],owner);
  }
  surface={};
  owner.lifeState=1;chaseCrawlApply(&bones[0],owner,40);assert(chaseRun.count==0);
  puts("Crawler: 1200 frames, diagonal contacts, teleport reset, low torso, native lengths/root/scale, exact restore and death bypass passed");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--creepy-run")){
  for(int i=0;i<1000;i++){
   const double t=i*.013;
   const auto l=chaseRunOffset("Bip01 L UpperArm",t,1);
   const auto r=chaseRunOffset("Bip01 R UpperArm",t-chaseRunCycleSeconds*.5,1);
   assert(std::abs(l.w-r.w)<1e-8&&std::abs(l.x-r.x)<1e-8&&std::abs(l.y+r.y)<1e-8&&std::abs(l.z+r.z)<1e-8);
   const auto loop=chaseRunOffset("Bip01 L UpperArm",t+chaseRunCycleSeconds,1);
   assert(std::abs(l.x-loop.x)<1e-8);
  }
  struct TestNode: Object {unsigned pad{};Object** children{};unsigned short capacity{},size{};};
  static_assert(offsetof(TestNode,children)==0xA0);
  void* table[4]{};table[3]=reinterpret_cast<void*>(&chaseTestNode);
  TestNode root{},spine{},head{},leg{};
  Object* rc[]={&spine,&leg};Object* sc[]={&head};
  root.children=rc;root.size=2;spine.children=sc;spine.size=1;
  root.name="Bip01";spine.name="Bip01 Spine";head.name="Bip01 Head";leg.name="Bip01 L Thigh";
  spine.parent=&root;head.parent=&spine;leg.parent=&root;
  for(auto n:{&root,&spine,&head,&leg}){
   n->vtable=table;n->world.scale=n->local.scale=1;
   for(int j=0;j<3;j++)n->world.rotation.m[j][j]=n->local.rotation.m[j][j]=1;
   n->world.p[0]=20000;n->world.p[1]=-19000;n->world.p[2]=11000;
  }
  head.local.p[2]=40;head.world.p[2]+=40;
  unsigned char actor[0x40]{};binding::Owner owner{};owner.actor=actor;
  const Transform rootBefore=root.world,legBefore=leg.world,spineBefore=spine.world,headBefore=head.world;
  const Transform headLocal=head.local;
  chaseRun={};chaseRun.actor=actor;chaseRun.root=&root;
  for(int frame=0;frame<1000;frame++){
   chaseRun.weight=1;chaseRun.lastTime=GetTickCount64()*.001;
   chaseRunApply(&root,owner);
   assert(!memcmp(&root.world,&rootBefore,sizeof(Transform))&&!memcmp(&leg.world,&legBefore,sizeof(Transform)));
   assert(!memcmp(&head.local,&headLocal,sizeof(Transform))&&head.world.scale==1);
   assert(probe::validRotation(head.world.rotation)&&length(position(head.world)-position(root.world))<100);
   assert(memcmp(&spine.world.rotation,&spineBefore.rotation,sizeof(probe::Matrix)));
   chaseRunRestore(&root,owner);
   assert(!memcmp(&head.world,&headBefore,sizeof(Transform))&&!memcmp(&spine.world,&spineBefore,sizeof(Transform)));
  }
  owner.lifeState=1;chaseRunApply(&root,owner);assert(chaseRun.count==0);
  puts("Creepy run: 1000 frames preserve root, legs, local transforms, scale; restore exactly; bypass death");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--native-chase")){
  alignas(4) unsigned char actor[0x20]{},base[0xE0]{};
  *reinterpret_cast<unsigned char**>(actor+0x1C)=base;
  *reinterpret_cast<unsigned*>(base+0xC)=0x31000800;
  *reinterpret_cast<const char**>(base+0xD4)="Diddy (prototype)";
  binding::Owner owner{};owner.actor=actor;
  assert(nativeChaseActor(owner));
  *reinterpret_cast<unsigned*>(base+0xC)=0x18000800;
  assert(nativeChaseActor(owner));
  owner.isPlayer=true;assert(!nativeChaseActor(owner));owner.isPlayer=false;
  *reinterpret_cast<const char**>(base+0xD4)="Other NPC";assert(!nativeChaseActor(owner));
  *reinterpret_cast<const char**>(base+0xD4)="Diddy (prototype)";
  *reinterpret_cast<unsigned*>(base+0xC)=0x31000801;assert(!nativeChaseActor(owner));
  puts("Native chase animation exclusion matches only the prototype across load orders");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--first-person-native-view")){
  actorVisibleFirstPerson=false;nativeRifleSession=12;weaponSession=12;headAimWeight=1;
  setVisibleFirstPerson(true);
  assert(actorVisibleFirstPerson&&nativeRifleSession==12&&weaponSession==12&&headAimWeight==0);
  // No node access: EC camera/head is left exactly as native evaluated it.
  applyWeaponHead(nullptr,0,1);assert(headAimTime==-1&&headAimWeight==0);
  nativeRifleSession=13;weaponSession=13;setVisibleFirstPerson(true);
  assert(nativeRifleSession==13&&weaponSession==13); // don't reset each frame
  setVisibleFirstPerson(false);assert(!actorVisibleFirstPerson&&nativeRifleSession==13&&weaponSession==13);
  puts("EC camera switches preserve ongoing body-controller sessions while head-camera ownership resets");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--landing-gate")){
  for(int hz:{30,60,120}){
   LandingGate gate;gate.update(0,1,0,true);
   for(int i=1;i<hz*4;i++)assert(gate.update(double(i)/hz,1-double(i)/hz*.2,i%8<3?2:0,true));
   gate={};gate.update(0,1,0,true);assert(!gate.update(.01,1.02,1,true));assert(!gate.update(.1,1.1,2,true));assert(!gate.update(.2,1,0,true));assert(!gate.update(.3,1,0,true));
   gate.update(.4,1,0,true);gate.update(.5,1,0,true);gate.update(.6,1,0,true);assert(gate.update(.7,1,0,true));
   gate={};gate.update(0,1,0,true);gate.update(.1,.9,2,false);assert(!gate.update(.2,.6,2,false));assert(gate.flight);assert(!gate.update(.3,.5,0,true));
  }
  LandingGate drop;drop.update(0,1,0,true);drop.update(.02,1,2,true);
  assert(!drop.update(.12,.65,2,true));assert(drop.flight);
  assert(!drop.update(.14,.65,0,true));
  LandingGate jitter;jitter.update(0,1,0,true);
  assert(jitter.update(.02,.98,2,true));assert(jitter.update(.04,.96,0,true));
  assert(!jitter.update(.05,1.01,1,true));assert(jitter.flight);
  assert(!landingOrFallClip(168));assert(landingOrFallClip(170));assert(!landingOrFallClip(173));
  puts("Supported downhill gaps retain gait; real jumps/falls retain landing at 30/60/120Hz");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--hit-response")){
  for(const char* reason:{"native: special animation","native: full-body weapon action","native: scripted action"})assert(hit_response::nativeAction(reason));
  for(const char* reason:{"native: menu or VATS","native: no process or dead","native: knocked","native: sitting or sleeping","native: first person or forced camera"})assert(!hit_response::nativeAction(reason));
  for(double strength:{.20,.244,.261})for(bool energy:{false,true}){
   hit_response::State state;state.update(1000);state.add(impact::Region::torso,{0,0,1},strength,energy,121);double peak=0;
   for(int i=1;i<120;i++){state.update(1000+i/60.);peak=std::max(peak,length(state.joints[0].value));}
   assert(peak>.30&&peak<=.551);printf("Captured strength %.3f energy=%u peak %.2f degrees\n",strength,unsigned(energy),peak*57.2957795);
  }
  for(double yaw:{-3.0,-1.0,0.,1.,3.0})for(double pitch:{-.7,0.,.7}){
   const auto q=hit_response::look(yaw,pitch);const auto face=rotate(q,{0,0,-1});
   const Vec3 wanted{std::sin(yaw)*std::cos(pitch),-std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
   assert(length(face-wanted)<1e-9);
  }
  for(int hz:{30,60,120})for(unsigned region=0;region<impact::regionCount;region++){
   hit_response::State state;state.update(0);double peak=0;
   for(int i=1;i<hz*4;i++){if(i==1||i==hz/4)state.add(impact::Region(region),{1,0,.3},.9,region%2,17+i);state.update(double(i)/hz);for(auto& j:state.joints){assert(finite(j.value)&&length(j.value)<.901);peak=std::max(peak,length(j.value));}}
   assert(peak>.01);for(auto& j:state.joints)assert(length(j.value)<.00001);
  }
  {hit_response::State a,b,c;a.update(0);b.update(0);c.update(0);
   a.add(impact::Region::leftHand,{0,0,1},.244,false,100);b.add(impact::Region::leftHand,{0,0,1},.244,false,100);c.add(impact::Region::leftHand,{0,0,1},.244,false,101);
   assert(length(a.joints[9].velocity-b.joints[9].velocity)<1e-12);
   assert(length(a.joints[9].velocity-c.joints[9].velocity)>.1);
   assert(length(a.joints[9].velocity)>length(a.joints[0].velocity)*3);
   assert(length(a.joints[10].velocity)==0);
  }
  {Object objects[21]{};int indices[21];for(int i=0;i<21;i++){indices[i]=i;nodes[i].node=&objects[i];setPosition(objects[i].world,{double(i),0,0});}
   assert(refineImpact(impact::Region::leftArm,{12,0,0},indices)==impact::Region::leftHand);
   assert(refineImpact(impact::Region::rightArm,{20,0,0},indices)==impact::Region::rightHand);
   assert(refineImpact(impact::Region::torso,{0,0,0},indices)==impact::Region::pelvis);
   assert(refineImpact(impact::Region::leftLeg,{7,0,0},indices)==impact::Region::leftFoot);
   assert(refineImpact(impact::Region::leftArm,{20,0,0},indices)==impact::Region::leftArm);
   assert(refineImpact(impact::Region::torso,{100,0,0},indices)==impact::Region::torso);
  }
  puts("Impact regions bounded and settle at 30/60/120 Hz; head look matches camera pitch/yaw signs");return 0;
 }

 if(argc>1&&!strcmp(argv[1],"--npc-late-impact")){
  Object parent{},root{},spine{},head{};
  for(auto* n:{&parent,&root,&spine,&head}){n->world.scale=n->local.scale=1;for(int i=0;i<3;i++)n->world.rotation.m[i][i]=n->local.rotation.m[i][i]=1;}
  root.parent=&parent;spine.parent=&root;head.parent=&spine;
  root.name="Bip01 NonAccum";spine.name="Bip01 Spine";head.name="Bip01 Head";
  setPosition(spine.world,{0,1,0});setPosition(head.world,{0,1.6,0});
  nodes[0]={&root,root.world,root.world,-1,root.local,root.local,false};
  nodes[1]={&spine,spine.world,spine.world,0,spine.local,spine.local,false};
  nodes[2]={&head,head.world,head.world,1,head.local,head.local,false};count=3;
  int indices[21]{};indices[1]=1;indices[4]=2;actorIsPlayer=false;
  bodyHits={};bodyHits.update(100);bodyHits.joints[0].value={.12,0,0};
  const auto nativeHead=head.world;const auto nativeSpine=spine.world;
  deferredImpactParent=&parent;applyBodyHits(indices,0,100);
  assert(npcImpactPending&&!memcmp(&head.world,&nativeHead,sizeof(Transform)));
  // Simulate a later native parent transform update. The deferred impulse
  // must be applied after this, once, without requiring a new hit event.
  head.world=nativeHead;spine.world=nativeSpine;deferredImpactParent=nullptr;
  npcImpactPending=false;applyBodyHits(indices,0,100);commitPose();
  assert(length(position(head.world)-position(nativeHead))>.07);
  const auto q=runtime::rotation(spine.world.rotation);assert(std::abs(2*std::acos(q.w)-.12)<1e-5);
  const auto rebuilt=position(spine.world)+rotate(q,position(head.local));assert(length(rebuilt-position(head.world))<1e-6);
  assert(!npcImpactPending);puts("NPC impact defers past parent writes and publishes measurable final bone/local changes");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--camera-feedback")){
  const classic_motion::CameraPose local{{.01,.05,.02},{},1};
  auto displayed=local;double peak=0;
  for(int i=0;i<36000;i++){
   const double t=i/60.,yaw=t*.7;
   const Quat heading{std::cos(yaw*.5),0,std::sin(yaw*.5),0};
   const classic_motion::CameraPose parent{{std::sin(t)*3,1.7,std::cos(t)*3},heading,1};
   const auto native=classic_motion::cameraPose(parent,local);
   const double roll=i<18000?.0218166:0;const Vec3 axis=rotate(heading,{0,0,-1});
   const Quat correction{std::cos(roll*.5),axis.x*std::sin(roll*.5),axis.y*std::sin(roll*.5),axis.z*std::sin(roll*.5)};
   // Deliberately leave displayed at last frame's corrected result while parent
   // motion changes. The next result must not depend on that stale transform.
   displayed=classic_motion::cameraPose(parent,local,{0,.012*std::sin(t*12),0},correction);
   const auto actual=displayed.rotation*inverse(native.rotation);
   const double angle=2*std::acos(std::clamp(std::abs(actual.w),0.,1.));peak=std::max(peak,angle);
   assert(std::abs(angle-std::abs(roll))<1e-6);
   assert(length(displayed.position-native.position)<=.0120001);
  }
  assert(peak<.021817);
  // Exercise the actual game adapter as well, with stale corrected world
  // matrices and native changes to the camera local position between passes.
  using CameraObject=fpa::player_view::Object;
  CameraObject parent{},camera{};camera.name="Camera1st";camera.parent=&parent;
  for(auto* object:{&parent,&camera}){object->world.scale=object->local.scale=1;for(int j=0;j<3;j++)object->world.rotation.m[j][j]=object->local.rotation.m[j][j]=1;}
  for(int i=0;i<36000;i++){
   const double t=i/60.,yaw=t*.7;const Quat heading{std::cos(yaw*.5),0,std::sin(yaw*.5),0};
   fpa::player_view::setPosition(parent.world,{std::sin(t),1.7,std::cos(t)});
   parent.world.rotation={};for(int j=0;j<3;j++)parent.world.rotation.m[j][j]=1;
   parent.world.rotation=fpa::player_view::rotated(parent.world.rotation,heading);
   fpa::player_view::setPosition(camera.local,{0,.01*std::sin(t),0});const auto untouched=camera.local;
   fpa::player_view::before(&camera);
   fpa::player_view::Transform native{};assert(fpa::player_view::nativeWorld(&camera,native));
   const Quat delta{std::cos(.01),0,0,std::sin(.01)};
   assert(fpa::player_view::applyCamera(&camera,{0,.012,0},delta));
   assert(!memcmp(&untouched,&camera.local,sizeof(untouched)));
   const auto actual=runtime::rotation(camera.world.rotation)*inverse(runtime::rotation(native.rotation));
   assert(std::abs(2*std::acos(std::clamp(std::abs(actual.w),0.,1.))-.02)<1e-5);
   assert(std::abs(length(fpa::player_view::position(camera.world)-fpa::player_view::position(native))-.012)<1e-6);
  }
  fpa::player_view::before(&camera);fpa::player_view::Transform restored{};assert(fpa::player_view::nativeWorld(&camera,restored));assert(!memcmp(&restored,&camera.world,sizeof(restored)));
  // F8/disabled animation must not reclaim EC's camera from its head pose.
  fpa::player_view::externalHeadCamera=true;
  fpa::player_view::enabled=false;
  fpa::player_view::visibleBody=false;
  assert(fpa::player_view::externalCameraOwnsView(true));
  assert(!fpa::player_view::externalCameraOwnsView(false));
  fpa::player_view::setPosition(camera.world,{8,9,10});
  const auto externalWorld=camera.world;
  fpa::player_view::previousCamera=&camera;
  fpa::player_view::before(&camera);
  assert(!memcmp(&externalWorld,&camera.world,sizeof(externalWorld)));
  assert(fpa::player_view::previousCamera==nullptr);
  puts("36000 moving-parent camera frames: no accumulated roll, native locals untouched, disable restores view");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--classic-motion")){
  for(int fps:{30,60,120}){
   Vec3 v{};classic_motion::View view;
   for(int i=0;i<fps*5;i++){
    const Vec3 desired=i<fps?Vec3{0,0,-3}:i<fps*2?Vec3{3,0,0}:i<fps*3?Vec3{0,0,3}:Vec3{};
    v=classic_motion::velocity(v,desired,1./fps);assert(finite(v)&&length(v)<=3.00001);
    view.update(v,0,1./fps,true,false,.012,.0218166,.005);
    assert(std::abs(view.bob)<=.012&&std::abs(view.roll)<=.021817&&std::abs(view.side)<=.005);
   }
   assert(length(v)<.001&&std::abs(view.bob)<.00001&&std::abs(view.roll)<.00001);
  }
  for(int fps:{30,60,120}) {
   for(double direction:{-1.,1.}) {
    double previousPeak=0;
    for(double speed:{1.5,3.,4.4,5.8}) {
     classic_motion::View gait;
     double peak=0,bank=0,fore=0;
     for(int frame=0;frame<3*fps;++frame) {
      gait.update({0,0,direction*speed},0,1./fps,true,false,.02,.014,.0145);
      if(frame>fps) {
       peak=std::max(peak,std::abs(gait.bob));
       bank=std::max(bank,std::abs(gait.roll));
       fore=std::max(fore,std::abs(gait.shift));
      }
     }
     assert(peak>previousPeak+.002 && bank>.001 && fore>.001);
     previousPeak=peak;
    }
   }
  }
  StableKnee knee;Vec3 previous{};
  for(int i=0;i<3600;i++){
   const double t=i/60.,yaw=t*.4;const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
   const Vec3 hip{0,.88,0},ankle=rotate(heading,{.06,.02,.22*std::sin(t*8)});
   const Vec3 source=hip+rotate(heading,{.1,-.4,.3*std::sin(t*8)});
   const auto result=knee.solve(hip,ankle,source,.46,.44,heading,1./60,i==0);
   assert(result.status!=SolveStatus::invalid&&dot(result.bend,rotate(heading,{0,0,-1}))>=0);
   if(i)assert(length(result.joint-previous)<.04);previous=result.joint;
  }
  puts("Classic movement speed/stop bounds, camera settling at 30/60/120Hz, and continuous knees passed");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--knee-review")){
  StableKnee plane;double yaw;Vec3 hip,knee,ankle;
  while(scanf("%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf",&yaw,&hip.x,&hip.y,&hip.z,&knee.x,&knee.y,&knee.z,&ankle.x,&ankle.y,&ankle.z)==10){
   const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
   const auto result=plane.solve(hip,ankle,knee,length(knee-hip),length(ankle-knee),heading,1./60,true);assert(result.status!=SolveStatus::invalid);
   const auto forward=rotate(heading,{0,0,-1});assert(dot(result.bend,forward)>-1e-6);
   assert(std::abs(length(result.joint-hip)-length(knee-hip))<1e-6);
   assert(std::abs(length(result.end-result.joint)-length(ankle-knee))<1e-6);
   printf("%.8f %.8f %.8f %.8f %.8f %.8f\n",result.joint.x,result.joint.y,result.joint.z,result.end.x,result.end.y,result.end.z);
  }return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--slide-local-review")){
  unsigned n;int gun,slide;if(scanf("%u %d %d",&n,&gun,&slide)!=3||n>256||gun<0||slide<0||gun>=int(n)||slide>=int(n))return 2;
  Object objects[256]{};count=n;
  for(unsigned i=0;i<n;i++){int parent;if(scanf("%d",&parent)!=1||parent>=int(i))return 2;nodes[i].node=&objects[i];nodes[i].parent=parent;objects[i].parent=parent<0?nullptr:&objects[parent];}
  double time;
  while(scanf("%lf",&time)==1){
   for(unsigned i=0;i<n;i++)for(auto* t:{&objects[i].world,&objects[i].local}){
    Vec3 p;Quat q;if(scanf("%lf %lf %lf %lf %lf %lf %lf %f",&p.x,&p.y,&p.z,&q.x,&q.y,&q.z,&q.w,&t->scale)!=8)return 2;
    t->rotation={};for(int j=0;j<3;j++)t->rotation.m[j][j]=1;t->rotation=rotated(t->rotation,q);setPosition(*t,p);
   }
   const auto part=nativeLocalPart(&objects[gun],&objects[slide]);assert(part.valid);
   const auto gq=runtime::rotation(objects[gun].world.rotation);
   const auto p=position(objects[gun].world)+rotate(gq,part.position);const auto q=gq*part.rotation;
   transform(slide,q*inverse(runtime::rotation(objects[slide].world.rotation)),p-position(objects[slide].world));rebuildLocalChildren(slide);
   for(unsigned i=0;i<n;i++){const auto p=position(objects[i].world);const auto q=runtime::rotation(objects[i].world.rotation);printf("%.9f %.9f %.9f %.9f %.9f %.9f %.9f ",p.x,p.y,p.z,q.x,q.y,q.z,q.w);}puts("");
  }return 0;
 }
 if(argc>1&&(!strcmp(argv[1],"--npc-pose-persistence")||!strcmp(argv[1],"--player-body-persistence"))){
  const bool playerBody=!strcmp(argv[1],"--player-body-persistence");
  alignas(void*) unsigned char menuAnim[0x104]{},menuClip[0x48]{};
  *reinterpret_cast<void**>(menuAnim+0xE0)=menuClip;
  *reinterpret_cast<unsigned short*>(menuAnim+0x4C)=167;
  assert(!pipboyActive(menuAnim)); // Cached, inactive menu clip must not block.
  *reinterpret_cast<unsigned*>(menuClip+0x44)=1;
  assert(pipboyActive(menuAnim));
  *reinterpret_cast<unsigned short*>(menuAnim+0x4C)=178;
  assert(pipboyActive(menuAnim));
  *reinterpret_cast<unsigned short*>(menuAnim+0x4C)=3;
  assert(!pipboyActive(menuAnim)&&!pipboyActive(nullptr));
  unsigned char uiState[0x4BD]{};
  assert(!pipboyTransitionActive(nullptr)&&!pipboyTransitionActive(uiState));
  // Captured UI states while opening, menu-visible, and closing. These can
  // occur before either animation graph exposes a Pip-Boy clip.
  for(unsigned char state:{1,2,5}){uiState[0x4BC]=state;assert(pipboyTransitionActive(uiState));}
  Object root{},child{};void* vtable[4]{};vtable[3]=reinterpret_cast<void*>(&leaf);
  for(auto* object:{&root,&child}){object->vtable=vtable;object->world.scale=object->local.scale=1;for(int j=0;j<3;j++)object->world.rotation.m[j][j]=object->local.rotation.m[j][j]=1;}
  child.parent=&root;setPosition(root.world,{3,2,1});setPosition(child.local,{.4,.2,0});setPosition(child.world,{3.4,2.2,1});
  count=1;nodes[0]={&child,child.world,child.world,-1,child.local,child.local,false};
  const auto originalLocal=child.local;actorIsPlayer=playerBody;
  transform(0,Quat{std::cos(.3),0,std::sin(.3),0},{.1,.2,-.3});commitPose(playerBody);
  const auto expected=child.world;
  // Simulate a later native world pass using the local transforms we publish.
  setPosition(child.world,position(root.world)+rotate(runtime::rotation(root.world.rotation),position(child.local)*root.world.scale));
  child.world.rotation=rotated(child.local.rotation,runtime::rotation(root.world.rotation));
  assert(length(position(expected)-position(child.world))<1e-6);
  assert(std::abs(runtime::rotation(expected.rotation).w-runtime::rotation(child.world.rotation).w)<1e-6);
  unsigned visited=0;restoreTree(&child,0,visited);assert(!memcmp(&child.local,&originalLocal,sizeof(Transform)));
  // Enhanced Camera hides/unhides by changing scale after our pose write.
  // This must not block cleanup of our position/rotation or replay old scale.
  child.local=originalLocal;child.world=nodes[0].base;
  nodes[0]={&child,child.world,child.world,-1,child.local,child.local,false};
  transform(0,Quat{std::cos(.3),0,std::sin(.3),0},{.1,.2,-.3});commitPose(playerBody);
  child.local.scale=.001f;child.world.scale=.001f;
  visited=0;restoreTree(&child,0,visited);
  assert(child.local.scale==.001f&&child.world.scale==.001f);
  assert(!memcmp(child.local.p,originalLocal.p,sizeof(child.local.p)));
  assert(!memcmp(&child.local.rotation,&originalLocal.rotation,sizeof(child.local.rotation)));
  // A hidden world transform must never be baked into a native local scale.
  child.local=originalLocal;child.world=nodes[0].base;child.world.scale=.001f;
  nodes[0]={&child,child.world,child.world,-1,child.local,child.local,false};
  commitPose(playerBody);assert(child.local.scale==originalLocal.scale);
  // Native edits to one component remain authoritative; restore only the
  // components still equal to the values written by this adapter.
  child.local=originalLocal;child.world=nodes[0].base;
  nodes[0]={&child,child.world,child.world,-1,child.local,child.local,false};
  transform(0,Quat{std::cos(.3),0,std::sin(.3),0},{.1,.2,-.3});commitPose(playerBody);
  child.local.p[0]+=7;const float nativePosition=child.local.p[0];
  visited=0;restoreTree(&child,0,visited);
  assert(child.local.p[0]==nativePosition);
  assert(!memcmp(&child.local.rotation,&originalLocal.rotation,sizeof(child.local.rotation)));
  puts("Body local publication survives later world evaluation and restores native controllers");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--actor-context")){
  // Two actors interleaved through the same hook must resume their own complete
  // state. Fresh actors must start from neutral scratch, including socket/pose.
  auto a=std::make_unique<ActorContext>(),b=std::make_unique<ActorContext>();
  assert(a->saved_channel==INVALID_SOCKET&&a->saved_lastTime==-1);
  for(unsigned i=0;i<100;i++){
   a->exchange();assert(sequence==i);sequence++;session=11;count=17;
   nativeRifleLanding.dip=-.02;weaponFrame.type=3;pendingMeleeHit={1,2,3};actorVisibleFirstPerson=true;canonicalStartup.samples=7;
   worldContacts.feet[0]={};a->exchange();
   assert(sequence==0&&count==0&&session==0&&nativeRifleLanding.dip==0&&!actorVisibleFirstPerson&&canonicalStartup.samples==0);
   b->exchange();assert(sequence==i*2);sequence+=2;session=22;count=31;
   nativeRifleLanding.dip=-.08;weaponFrame.type=6;pendingMeleeHit={4,5,6};canonicalStartup.samples=3;assert(!actorVisibleFirstPerson);b->exchange();
   a->exchange();assert(session==11&&count==17&&weaponFrame.type==3&&nativeRifleLanding.dip==-.02&&pendingMeleeHit.x==1&&actorVisibleFirstPerson&&canonicalStartup.samples==7);a->exchange();
   b->exchange();assert(session==22&&count==31&&weaponFrame.type==6&&nativeRifleLanding.dip==-.08&&pendingMeleeHit.x==4&&!actorVisibleFirstPerson&&canonicalStartup.samples==3);b->exchange();
  }
  Object gun{},attachment{},slide{};
  for(auto* object:{&gun,&attachment,&slide}){object->local.scale=object->world.scale=1;for(int i=0;i<3;i++)object->local.rotation.m[i][i]=object->world.rotation.m[i][i]=1;}
  attachment.parent=&gun;slide.parent=&attachment;count=3;
  nodes[0].node=&gun;nodes[1].node=&attachment;nodes[2].node=&slide;
  gun.world.scale=1.1f;attachment.local.scale=.8f;
  setPosition(attachment.local,{.01,.02,.03});setPosition(slide.local,{.08,0,.012});
  // Deliberately stale world pose, matching the reported aim-layer failure.
  setPosition(slide.world,{5,8,9});const auto part=nativeLocalPart(&gun,&slide);
  assert(part.valid&&length(part.position-Vec3{.074,.02,.0396}*gun.world.scale)<1e-7);
  slide.parent=&slide;assert(!nativeLocalPart(&gun,&slide).valid);
  puts("Interleaved actor state and stale-world slide hierarchy passed");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--attachment-replay")){
  weapon_motion::AttachmentSettle settle;double t;unsigned reset,parent,back;Vec3 p;Quat q;
  while(scanf("%lf %u %u %u %lf %lf %lf %lf %lf %lf %lf",&t,&reset,&parent,&back,&p.x,&p.y,&p.z,&q.x,&q.y,&q.z,&q.w)==11){
   const auto out=settle.apply(p,q,parent,back!=0,t,reset!=0);
   printf("%.9f %.9f %.9f %.9f %.9f %.9f %.9f\n",out.position.x,out.position.y,out.position.z,out.rotation.x,out.rotation.y,out.rotation.z,out.rotation.w);
  }return 0;
 }

 if(argc>1&&strcmp(argv[1],"--weapon-replay")==0){
  wchar_t bankFile[MAX_PATH]=L"out/weapon-research/weapon-motion.bin";
  if(argc>2)MultiByteToWideChar(CP_UTF8,0,argv[2],-1,bankFile,MAX_PATH);
  weapon_motion::reviewMechanics=argc>3&&strcmp(argv[3],"--review-mechanics")==0;
  bool npcPublish=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--npc-publish"))npcPublish=true;actorIsPlayer=!npcPublish;
  bool nativeRifleReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--native-rifle"))nativeRifleReplay=true;
  bool landingReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--landing-review"))landingReplay=true;
  bool walkingMeleeReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--walking-melee"))walkingMeleeReplay=true;
  bool impactArmed=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--impact-armed"))impactArmed=true;
  bool impactReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--impact-review"))impactReplay=true;
  bool meleeReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--melee-review"))meleeReplay=true;
  bool upperReleaseReplay=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--upper-release"))upperReleaseReplay=true;
  bool headLook=false;for(int a=3;a<argc;a++)if(!strcmp(argv[a],"--head-look"))headLook=true;
  assert(weaponBank.load(bankFile));
  // The replay must execute exactly the requested bank, regardless of family.
  rifleBank=revolverBank=sniperBank=heavyBank=energyRifleBank=heavyRightBank=weaponBank;
  unsigned n=0;if(scanf("%u",&n)!=1||n>256)return 2;
  Object objects[256]{};int indices[21]{};count=n;
  for(unsigned i=0;i<n;i++){int parent;if(scanf("%d",&parent)!=1||parent>=int(i))return 2;nodes[i].node=&objects[i];nodes[i].parent=parent;objects[i].parent=parent>=0?&objects[parent]:nullptr;}
  for(auto& i:indices)if(scanf("%d",&i)!=1||i<0||i>=int(n))return 2;
  auto vector=[](Vec3& p){return scanf("%lf %lf %lf",&p.x,&p.y,&p.z)==3;};
  auto quat=[](Quat& q){return scanf("%lf %lf %lf %lf",&q.x,&q.y,&q.z,&q.w)==4;};
  if(!vector(weaponGrip.rightFromShoulder)||!vector(weaponGrip.leftFromRight)||!quat(weaponGrip.wrist[0])||!quat(weaponGrip.wrist[1]))return 2;
  if(!vector(weaponGrip.leftFromShoulder))return 2;
  if(!quat(weaponGrip.wristToPalm[0])||!quat(weaponGrip.wristToPalm[1]))return 2;weaponGrip.palms=true;
  for(unsigned role=0;role<weaponPartCount;role++){
   int index=-1;if(scanf("%d",&index)!=1)return 2;
   if(!vector(weaponPartReference[role].fromRight)||!quat(weaponPartReference[role].rotation))return 2;
   weaponPartReference[role].valid=index>=0;if(index>=int(n))return 2;weaponPartNodes[role]=index>=0?&objects[index]:nullptr;
  }
  weaponGrip.valid=true;weaponTrace=tmpfile();assert(weaponTrace);
  unsigned mode=0,reset=0;double yaw=0,time=0;
  while(scanf("%u %u %u %u %lf %lf %lf %lf %d",&reset,&mode,&weaponFrame.type,&weaponFrame.reloadKind,&yaw,&time,&weaponFrame.phase,&weaponFrame.pitch,&weaponFrame.loaded)==9){
   if(landingReplay){double rootHeight;unsigned grounded;if(scanf("%lf %u",&rootHeight,&grounded)!=2)return 2;nativeRifleLanding.apply(rootHeight,grounded!=0,time,reset!=0);}
   if(impactReplay){weaponFrame.drawn=impactArmed;int region,energy;double x,y,z,strength;if(scanf("%d %lf %lf %lf %lf %d",&region,&x,&y,&z,&strength,&energy)!=6)return 2;if(reset)bodyHits={};bodyHits.update(time);if(strength>0)bodyHits.add(impact::Region(region),{x,y,z},strength,energy!=0,unsigned(time*60));}
   if(meleeReplay){double hit;if(scanf("%lf",&hit)!=1)return 2;pendingMeleeHit={hit,.3*hit,.15*hit};weaponFrame.drawn=true;}
   weaponFrame.mode=weapon_motion::Mode(mode);if(reset)weaponFilter={};
   for(unsigned i=0;i<n;i++)for(unsigned pass=0;pass<2;pass++){
    Vec3 p;Quat q;if(!vector(p)||!quat(q))return 2;
    Transform t{};t.scale=1;t.rotation.m[0][0]=t.rotation.m[1][1]=t.rotation.m[2][2]=1;
    t.rotation=rotated(t.rotation,q);setPosition(t,p);
    if(pass){objects[i].world=t;unsigned visible=1;if(scanf("%u",&visible)!=1)return 2;unsigned flags=visible?0:1;memcpy(reinterpret_cast<char*>(&objects[i])+0x30,&flags,sizeof(flags));}else nodes[i].base=t;
   }
   for(unsigned i=0;i<n;i++){
    objects[i].local=objects[i].world;const int parent=nodes[i].parent;
    if(parent>=0){const auto inv=inverse(runtime::rotation(objects[parent].world.rotation));
     setPosition(objects[i].local,rotate(inv,position(objects[i].world)-position(objects[parent].world)));
     objects[i].local.rotation=rotated(objects[i].world.rotation,inv);
    }
   }
   Transform before[256];for(unsigned i=0;i<n;i++)before[i]=objects[i].world;
   if(impactReplay)applyBodyHits(indices,yaw,time);
   else if(walkingMeleeReplay)applyWalkingMeleeGrip(indices);
   else if(meleeReplay)applyMeleeWeight(indices,yaw,time,reset!=0);
   else if(upperReleaseReplay)applyUpperRelease(indices,mode!=0,false,time,reset!=0);
   else if(nativeRifleReplay)applyNativeRifle(indices,yaw,time,reset!=0);else applyWeapon(indices,yaw,time);
   if(npcPublish){
    commitPose();
    for(unsigned i=0;i<n;i++)if(objects[i].parent){
     const auto& parent=objects[i].parent->world;const auto& local=objects[i].local;
     const auto rebuilt=position(parent)+rotate(runtime::rotation(parent.rotation),position(local)*parent.scale);
     assert(length(rebuilt-position(objects[i].world))<2e-6);
     const auto q=runtime::rotation(parent.rotation)*runtime::rotation(local.rotation),expected=runtime::rotation(objects[i].world.rotation);
     assert(std::abs(q.w*expected.w+q.x*expected.x+q.y*expected.y+q.z*expected.z)>.999999);
    }
   }
   if(!meleeReplay&&weaponFrame.type==3&&weaponFrame.reloadKind==0&&weaponPartNodes[0]&&weaponPartNodes[2]){
    const auto gunIndex=weaponPartNodes[0]-objects,slideIndex=weaponPartNodes[2]-objects;
    const auto oldLocal=rotate(inverse(runtime::rotation(before[gunIndex].rotation)),position(before[slideIndex])-position(before[gunIndex]));
    const auto newLocal=rotate(inverse(runtime::rotation(objects[gunIndex].world.rotation)),position(objects[slideIndex].world)-position(objects[gunIndex].world));
    assert(length(oldLocal-newLocal)<3e-6);
    const auto oldRotation=inverse(runtime::rotation(before[gunIndex].rotation))*runtime::rotation(before[slideIndex].rotation);
    const auto newRotation=inverse(runtime::rotation(objects[gunIndex].world.rotation))*runtime::rotation(objects[slideIndex].world.rotation);
    assert(std::abs(oldRotation.w*newRotation.w+oldRotation.x*newRotation.x+oldRotation.y*newRotation.y+oldRotation.z*newRotation.z)>.999999);
   }
   if(walkingMeleeReplay)for(int j:{10,11,12,18,19,20})assert(!memcmp(&before[indices[j]],&objects[indices[j]].world,sizeof(Transform)));
   if(meleeReplay&&weaponFrame.type==1)for(unsigned i=0;i<n;i++)if(descendant(i,indices[10]))assert(!memcmp(&before[i],&objects[i].world,sizeof(Transform)));
   if(nativeRifleReplay||(meleeReplay&&weaponFrame.type==2)){
    if(mode!=unsigned(weapon_motion::Mode::relaxed)&&mode!=unsigned(weapon_motion::Mode::aim)&&mode!=unsigned(weapon_motion::Mode::fire)){
     for(unsigned i=0;i<n;i++)assert(!memcmp(&before[i],&objects[i].world,sizeof(Transform)));
    }
    const Vec3 oldGap=position(before[indices[12]])-position(before[indices[20]]);
    const Vec3 newGap=position(objects[indices[12]].world)-position(objects[indices[20]].world);
    if(nativeRifleReplay&&weaponFrame.type==3&&length(oldGap)>.32){
     for(unsigned i=0;i<n;i++)if(descendant(i,indices[10]))assert(!memcmp(&before[i],&objects[i].world,sizeof(Transform)));
    }else assert(std::abs(length(oldGap)-length(newGap))<2e-6);
    for(int hand:{indices[12],indices[20]})for(unsigned i=0;i<n;i++)if(descendant(i,hand)){
     const auto oldOffset=rotate(inverse(runtime::rotation(before[hand].rotation)),position(before[i])-position(before[hand]));
     const auto newOffset=rotate(inverse(runtime::rotation(objects[hand].world.rotation)),position(objects[i].world)-position(objects[hand].world));
     assert(length(oldOffset-newOffset)<3e-6);
    }
   }
   if(impactReplay){
    if(impactArmed)assert(std::abs(length(position(before[indices[12]])-position(before[indices[20]]))-length(position(objects[indices[12]].world)-position(objects[indices[20]].world)))<2e-6);
    for(int j:{0,7,15})assert(length(position(before[indices[j]])-position(objects[indices[j]].world))<2e-6);
    for(int leg:{5,13})for(int j=0;j<2;j++)assert(std::abs(length(position(before[indices[leg+j+1]])-position(before[indices[leg+j]]))-length(position(objects[indices[leg+j+1]].world)-position(objects[indices[leg+j]].world)))<2e-6);
   }
   if(headLook){
    if(reset){headAimTime=-1;headAimWeight=0;headAimPitch=0;const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};for(unsigned i=0;i<n;i++)rest[i].rotation=inverse(heading)*runtime::rotation(before[i].rotation);}
    applyWeaponHead(indices,yaw,time);
    assert(std::abs(length(position(objects[indices[4]].world)-position(objects[indices[3]].world))-length(position(before[indices[4]])-position(before[indices[3]])))<2e-6);
   }
   for(int start:{10,18})for(int j=0;j<2;j++){
    const int a=indices[start+j],b=indices[start+j+1];
    assert(std::abs(length(position(before[b])-position(before[a]))-length(position(objects[b].world)-position(objects[a].world)))<2e-6);
   }
   for(unsigned i=0;i<n;i++){
    if(!impactReplay&&!descendant(i,indices[10])&&!descendant(i,indices[18])&&!(headLook&&descendant(i,indices[3]))&&!(upperReleaseReplay&&descendant(i,indices[1])))assert(!memcmp(&before[i],&objects[i].world,sizeof(Transform)));
    const auto p=position(objects[i].world);const auto q=runtime::rotation(objects[i].world.rotation);
    assert(valid(objects[i].world));printf("%.9f %.9f %.9f %.9f %.9f %.9f %.9f ",p.x,p.y,p.z,q.x,q.y,q.z,q.w);
   }printf("%.9f %u %.9f %.9f %u %.9f %.9f %u %.9f\n",magazineWeight,unsigned(magazineContact.valid),magazineError,boltWeight,unsigned(boltContact.valid),boltError,loaderWeight,unsigned(loaderContact.valid),loaderError);
  }fclose(weaponTrace);return 0;
 }
 if(argc>1&&strcmp(argv[1],"--weapon-bank")==0){
  for(unsigned type=0;type<14;type++)assert(weapon_motion::nativeLongGun(type,0)==(type>=5&&type<=9));
  assert(weapon_motion::nativeLongGun(3,3)&&weapon_motion::nativeLongGun(3,6));
  for(unsigned reload:{0u,1u,2u,4u,10u})assert(!weapon_motion::nativeLongGun(3,reload));
  assert(weapon_motion::longGunResponse(6,0).weight==1&&weapon_motion::longGunResponse(6,0).recoil==1);
  assert(weapon_motion::residualNpcIdle(true,true,7,2));
  assert(!weapon_motion::residualNpcIdle(true,true,1,2));
  assert(!weapon_motion::residualNpcIdle(false,true,7,2));
  assert(!weapon_motion::residualNpcIdle(true,false,7,2));
  assert(!weapon_motion::residualNpcIdle(true,true,7,139));
  for(unsigned g:{3u,4u,5u,6u,7u,8u,9u,10u,15u,16u})assert(weapon_motion::directionalMove(g));
  for(unsigned g:{0u,1u,2u,11u,12u,23u,139u})assert(!weapon_motion::directionalMove(g));
  weaponFrame={};weaponFrame.type=5;weaponFrame.group=17;
  reconcileWeaponAttachment(false);assert(weaponFrame.mode==weapon_motion::Mode::none);
  reconcileWeaponAttachment(true);assert(weaponFrame.drawn&&weaponFrame.mode==weapon_motion::Mode::relaxed);
  weaponFrame.mode=weapon_motion::Mode::reload;reconcileWeaponAttachment(true);assert(weaponFrame.mode==weapon_motion::Mode::reload);
  weaponFrame={};
  using namespace fpa::weapon_motion;
  auto landingPeak=[](double height){
   NativeRifleLanding landing;landing.apply(height,true,0);double peak=0;
   for(unsigned frame=1;frame<180;frame++){
    const double t=frame/60.,y=std::max(0.,height-4.9*t*t);
    peak=std::min(peak,landing.apply(y,y==0,t));
   }
   assert(landing.landings==1&&landing.lastDistance>height*.95&&std::abs(landing.dip)<1e-6);
   return peak;
  };
  const double smallLanding=landingPeak(.15),largeLanding=landingPeak(.8);
  assert(largeLanding<smallLanding&&smallLanding<-.005&&largeLanding>=-.070);
  NativeRifleLanding groundedSteps;
  for(unsigned frame=0;frame<180;frame++)groundedSteps.apply(.03*std::sin(frame*.3),true,frame/60.);
  assert(groundedSteps.landings==0&&groundedSteps.dip==0);
  assert(walkingMelee(1,true,false,meleeMode(true,false,17)));
  for(unsigned group:{23u,24u,25u,26u,91u,139u,140u,141u})assert(!walkingMelee(1,true,false,meleeMode(true,false,group)));
  assert(!walkingMelee(1,true,true,meleeMode(true,true,17)));
  assert(!walkingMelee(2,true,false,Mode::relaxed)&&!walkingMelee(1,false,false,Mode::relaxed));
  MeleeWeight meleeTest;double hitPeak=0;
  for(unsigned frame=0;frame<240;frame++){
   meleeTest.apply({0,1,0},{.3,1.2,-.3},{-.1,0,0},{.1,0,0},{},frame/60.,true,0,frame==60?Vec3{1,.3,0}:Vec3{});
   if(frame>=60)hitPeak=std::max(hitPeak,length(meleeTest.angles-Vec3{-.070+meleeTest.body.pitch*1.8,0,0}));
  }
  assert(meleeTest.impacts==1&&hitPeak>.05&&length(meleeTest.angles-Vec3{-.070+meleeTest.body.pitch*1.8,0,0})<1e-6);
  for(int fps:{30,60,120}){
   MeleeWeight carry;Vec3 root{0,1,0};double dip=0,roll=0,turn=0;
   for(int frame=0;frame<fps*10;frame++){
    const double t=double(frame)/fps,yaw=std::clamp((t-2)*.9,0.,1.8),dt=1./fps;const bool walking=t>=1&&t<4;
    const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
    if(walking)root=root+rotate(heading,{0,0,-1.4})*dt;
    const double phase=std::clamp(t,1.,4.)*7.;
    const Vec3 left=root+rotate(heading,{-.1,-1+std::max(0.,std::sin(phase))*.06,.25*std::sin(phase)}),right=root+rotate(heading,{.1,-1+std::max(0.,-std::sin(phase))*.06,-.25*std::sin(phase)});
    const auto result=carry.apply(root,root+rotate(heading,{.2,.1,-.3}),left,right,heading,t,true,0);
    assert(finite(result.offset)&&length(result.offset)<=.160001&&length(carry.angles)<=.550001);
    dip=std::min(dip,result.offset.y);roll=std::max(roll,std::abs(carry.angles.z));turn=std::max(turn,std::abs(carry.angles.y));
   }
   assert(dip<-.045&&roll>.04&&turn>.08);
   assert(length(carry.angles-Vec3{-.070+carry.body.pitch*1.8,0,0})<.0001);
   printf("Melee carry %dHz: dip %.1fcm roll %.1fdeg turn lag %.1fdeg; settled after stop\n",fps,-dip*100,roll*57.2958,turn*57.2958);
  }
  NativeRifleRecoil recoilTest;double firstPeak=0,secondPeak=0,rollPeak=0;
  for(unsigned frame=0;frame<120;frame++){
   const double now=frame/60.;const bool firing=frame<60;
   const Vec3 r=recoilTest.apply(firing?Mode::fire:Mode::aim,std::fmod(now,.2)/.2,now);
   assert(r.x>=-.006001&&r.x<=.055001&&std::abs(r.y)<=.035001&&r.z>=-.002001&&r.z<=.016001);
   assert(std::abs(recoilTest.roll)<=.045001);rollPeak=std::max(rollPeak,std::abs(recoilTest.roll));
   if(frame<12)firstPeak=std::max(firstPeak,r.x);else if(frame<24)secondPeak=std::max(secondPeak,r.x);
  }
  assert(recoilTest.shots>=4&&std::abs(firstPeak-secondPeak)>1e-5);
  assert(length(recoilTest.pose)<1e-6); // settles after fire stops
  assert(rollPeak>.001&&std::abs(recoilTest.roll)<1e-6);
  NativeRifleRecoil ammoRecoil;
  ammoRecoil.apply(Mode::aim,0,0,false,20);
  ammoRecoil.apply(Mode::fire,.9,.016,false,19);
  ammoRecoil.apply(Mode::fire,.01,.032,false,19); // phase wrap must not double count
  ammoRecoil.apply(Mode::fire,.02,.048,false,18); // shot despite a stalled phase
  assert(ammoRecoil.shots==2);
  ammoRecoil.apply(Mode::reload,0,.064,false,24);
  ammoRecoil.apply(Mode::fire,0,.08,false,24); // no consumed round, no fake recoil
  assert(ammoRecoil.shots==2);
  auto recoilAtRate=[](unsigned fps){
   NativeRifleRecoil spring;std::vector<Vec3> samples;
   for(unsigned frame=0;frame<=fps*3;frame++){
    const double t=double(frame)/fps;const int fired=std::min(6,int((t+1e-7)/.2));
    const auto q=spring.apply(t<1.21?Mode::fire:Mode::aim,0,t,false,30-fired);
    if(frame%(fps/10)==0)samples.push_back(q);
   }assert(spring.shots==6);return samples;
  };
  const auto recoil30=recoilAtRate(30),recoil60=recoilAtRate(60),recoil120=recoilAtRate(120);
  double rateError=0;for(unsigned i=0;i<recoil30.size();i++)rateError=std::max(rateError,std::max(length(recoil30[i]-recoil120[i]),length(recoil60[i]-recoil120[i])));
  printf("Recoil 30/60/120 Hz maximum state difference: %.9f\n",rateError);fflush(stdout);
  assert(rateError<.0001);
  NativeRifleSway swayTest;double leftPeak=0,rightPeak=0;
  for(unsigned frame=0;frame<240;frame++){
   const double t=frame/60.,stride=.3*std::sin(t*7);
   const double value=swayTest.apply({}, {-.12,-1,stride},{.12,-1,-stride},{},Mode::relaxed,t);
   leftPeak=std::min(leftPeak,value);rightPeak=std::max(rightPeak,value);
   assert(std::abs(value)<=.036801);
  }
  assert(leftPeak<-.01&&rightPeak>.01&&swayTest.steps>5);
  for(unsigned frame=240;frame<480;frame++)swayTest.apply({}, {-.12,-1,.1},{.12,-1,-.1},{},Mode::relaxed,frame/60.);
  assert(std::abs(swayTest.position)<1e-6);
  assert(std::abs(swayTest.dip)<1e-6);
  AttachmentSettle attachmentTest;
  attachmentTest.apply({.3,1,0},{},1,false,0);
  const auto boundary=attachmentTest.apply({0,1,0},{},2,true,.016);
  assert(length(boundary.position-Vec3{.3,1,0})<1e-9);
  const auto settled=attachmentTest.apply({0,1,0},{},2,true,.16);
  assert(length(settled.position-Vec3{0,1,0})<1e-9);
  const auto redraw=attachmentTest.apply({.25,1,0},{},1,false,.17);
  assert(length(redraw.position-Vec3{.25,1,0})<1e-9); // never detach held gun
  NativeRifleSway turnTest;
  for(unsigned frame=0;frame<120;frame++){
   const double t=frame/60.,angle=std::min(t,.3)*4;const Quat heading{std::cos(angle*.5),0,std::sin(angle*.5),0};
   turnTest.apply({},rotate(heading,{-.12,-1,0}),rotate(heading,{.12,-1,0}),heading,Mode::relaxed,t);
   assert(std::abs(turnTest.turn)<=.090001);
   if(frame==18)assert(std::abs(turnTest.turn)>.04);
  }
  assert(std::abs(turnTest.turn)<1e-6);
  NativeRifleSway tighteningSway;tighteningSway.time=0;tighteningSway.position=.03;
  tighteningSway.feet[0]={-.12,-1,0};tighteningSway.feet[1]={.12,-1,0};
  const double afterAim=tighteningSway.apply({}, {-.12,-1,0},{.12,-1,0},{},Mode::aim,1./60);
  assert(afterAim>.025); // no instantaneous clamp from 3 cm to 8 mm
  NativeRifleWeight tighteningWeight;tighteningWeight.time=0;tighteningWeight.offset={0,-.03,0};tighteningWeight.pitch=-.04;
  const auto afterSupport=tighteningWeight.apply({}, {},Mode::aim,1./60);
  assert(afterSupport.y<-.025&&tighteningWeight.pitch<-.035);
  for(unsigned frame=2;frame<=120;frame++)tighteningWeight.apply({}, {},Mode::aim,frame/60.);
  assert(std::abs(tighteningWeight.offset.y+.004)<1e-6&&std::abs(tighteningWeight.pitch+.0048)<1e-6);
  NativeRifleWeight weightTest;
  Vec3 sag{};
  for(unsigned frame=0;frame<=180;frame++)sag=weightTest.apply({}, {}, Mode::relaxed,frame/60.);
  assert(std::abs(sag.y+.012)<1e-6&&std::abs(sag.z+.032)<1e-6&&std::abs(sag.x)<1e-12);
  for(unsigned frame=181;frame<=360;frame++){
   const double t=frame/60.;const auto p=weightTest.apply({.4*std::sin(t*4),.035*std::sin(t*14),0},{},Mode::aim,t);
   assert(length(p)<=.035001); // carry clearance eases out instead of snapping at aim entry
   if(frame>210)assert(length(p)<=.016001);
  }
  assert(length(weightTest.apply({20,0,0},{},Mode::aim,6.1))==0); // teleport resets derivatives
  assert(length(weightTest.apply({20,0,0},{},Mode::reload,6.11))==0);
  assert(profile(3,0).family==Family::pistol&&profile(3,0).reload);
  assert(profile(3,4).family==Family::revolver&&!profile(3,4).reload);
  assert(profile(3,10).family==Family::revolver);
  assert(profile(6,2).family==Family::sniper&&profile(6,2).mechanical&&profile(6,2).reload);
  assert(profile(6,0).family==Family::rifle&&profile(6,0).reload);
  assert(!profile(5,0).reload&&!profile(9,4).reload);
  assert(profile(8,4).family==Family::minigun);
  ContactCalibration contact;
  for(unsigned i=0;i<20;i++)contact.observe({.1+.04*std::sin(i*2.),0,0},{},i/60.,true);
  assert(!contact.valid); // Passing near a prop does not establish a grasp.
  for(unsigned i=20;i<30;i++)contact.observe({.12,0,0},{},i/60.,true);
  assert(contact.valid);const Vec3 fixed=contact.offset;
  contact.observe({.2,.1,0},{},.6,true);assert(length(contact.offset-fixed)<1e-12);
  assert(mode(3,true,false,0)==Mode::relaxed);
  assert(mode(3,true,true,20)==Mode::aim);
  assert(mode(5,true,false,26)==Mode::fire);
  assert(mode(7,true,false,142)==Mode::reload);
  assert(mode(9,true,false,153)==Mode::jam);
  assert(mode(3,false,false,0)==Mode::none);
  assert(mode(3,false,false,24)==Mode::equip&&mode(3,false,false,25)==Mode::holster);
  assert(!supportedAction(164)&&!supportedAction(173));
  // Installed Combat Shotgun WEAP: type=5, handGrip=0xAD. Its persistent
  // HandGrip3 layer previously failed group>163 and disabled the entire body.
  for(unsigned slot=0;slot<8;slot++){
   assert(rejectedLayer(slot,173,5,0xAD,true)==nullptr);
   assert(rejectedLayer(slot,173,5,0xFF,true)!=nullptr);
   assert(rejectedLayer(slot,173,5,0xAD,false)!=nullptr);
   for(unsigned unsafe:{1u,2u,164u,168u,169u,170u,174u,178u,182u})assert(rejectedLayer(slot,unsafe,5,0xAD,true)!=nullptr);
  }
  // All three explicit grip variants are passive, but never weapon actions.
  for(unsigned grip:{171u,172u,173u}){
   assert(passiveHandGrip(grip,5,grip));assert(!supportedAction(grip));
   assert(!passiveHandGrip(grip,1,grip));
  }
  assert(phase(1.,3.,2.)==.5&&phase(1.,1.,2.)==0&&phase(1.,3.,9.)==1);
  Bank bank;assert(bank.load(L"out/weapon-research/weapon-motion.bin"));
  for(unsigned clip=0;clip<clipCount;clip++)for(unsigned frame=0;frame<=100;frame++){
   const auto pose=bank.sample(Clip(clip),frame/100.);
   for(unsigned j=0;j<jointCount;j++){
    assert(finite(pose.p[j]));const auto q=pose.q[j];assert(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1)<.002);
   }
  }
  const auto begin=bank.sample(Clip::reload,0),middle=bank.sample(Clip::reload,.5);
  assert(length(begin.p[leftHand]-middle.p[leftHand])>.05);
  const auto neutral=bank.sample(Clip::aimNeutral,0);weapon_motion::Input input{};
  input.type=3;input.grip.valid=true;
  const unsigned uppers[2]={leftUpper,rightUpper},forearms[2]={leftForearm,rightForearm},hands[2]={leftHand,rightHand};
  for(unsigned s=0;s<2;s++){
   input.walk[s]={neutral.p[uppers[s]],neutral.p[forearms[s]],neutral.p[hands[s]],neutral.q[hands[s]]};
   input.grip.wrist[s]=neutral.q[hands[s]];
  }
  input.grip.rightFromShoulder=neutral.p[rightHand]-neutral.p[rightUpper];
  input.grip.leftFromRight=rotate(inverse(neutral.q[rightHand]),neutral.p[leftHand]-neutral.p[rightHand]);
  // Identical-rig reload must reproduce source hand separation even while the
  // weapon wrist rotates. This catches a double-rotation of the release path.
  input.mode=Mode::reload;
  for(unsigned i=0;i<=100;i++){
   input.phase=i/100.;const auto source=bank.sample(Clip::reload,input.phase);const auto out=targets(bank,input);
   assert(length((out.hand[0]-out.hand[1])-(source.p[leftHand]-source.p[rightHand]))<1e-6);
  }
  // Shooting is additive to the pitched aim frame, not neutral horizontal aim.
  input.mode=Mode::fire;input.phase=.2;
  input.pitch=-.7;const auto up=targets(bank,input);input.pitch=.7;const auto down=targets(bank,input);
  assert(length(rotate(up.wrist[1],{0,0,1})-rotate(down.wrist[1],{0,0,1}))>.2);
  // No continuous low-pass lag is allowed in settled relaxed HOLD hand motion.
  input.mode=Mode::relaxed;Filter filter{};
  for(unsigned i=0;i<180;i++){
   input.time=i/60.;input.walk[0].hand.x=neutral.p[leftHand].x+.12*std::sin(input.time*7);
   const auto out=filter.apply(targets(bank,input),input,i==0);
   assert(length(out.hand[0]-input.walk[0].hand)<1e-10);
  }
  Bank pistol;assert(pistol.load(L"out/weapon-research/pistol-motion.bin"));
  const auto pn=pistol.sample(Clip::aimNeutral,0);
  for(unsigned s=0;s<2;s++){input.walk[s]={pn.p[uppers[s]],pn.p[forearms[s]],pn.p[hands[s]],pn.q[hands[s]]};input.grip.wrist[s]=pn.q[hands[s]];}
  input.grip.rightFromShoulder=pn.p[rightHand]-pn.p[rightUpper];input.grip.leftFromRight=rotate(inverse(pn.q[rightHand]),pn.p[leftHand]-pn.p[rightHand]);
  PartReference magazineReference{true,{.03,-.08,-.10},{}};
  input.mode=Mode::reload;input.pitch=0;input.hasReloadAnchor=true;input.reloadAnchor=magazineReference.fromRight;
  for(unsigned i=30;i<=75;i++){
   input.phase=i/100.;const auto out=targets(pistol,input);const auto prop=part(pistol,input,out,magazine,magazineReference);
   assert(prop.valid);const auto source=pistol.sample(Clip::reload,input.phase);
   assert(std::abs(length(out.hand[0]-prop.position)-length(source.p[leftHand]-source.p[magazine]))<1e-6);
  }
  Bank heavy;assert(heavy.load(L"out/weapon-research/heavy-motion.bin"));const auto hn=heavy.sample(Clip::aimNeutral,0);
  Input hi{};hi.leftSupportReload=true;hi.type=8;hi.mode=Mode::reload;hi.grip.valid=true;
  for(unsigned s=0;s<2;s++){hi.walk[s]={hn.p[uppers[s]],hn.p[forearms[s]],hn.p[hands[s]],hn.q[hands[s]]};hi.grip.wrist[s]=hn.q[hands[s]];}
  hi.grip.rightFromShoulder=hn.p[rightHand]-hn.p[rightUpper];hi.grip.leftFromShoulder=hn.p[leftHand]-hn.p[leftUpper];hi.grip.leftFromRight=rotate(inverse(hn.q[rightHand]),hn.p[leftHand]-hn.p[rightHand]);
  PartReference hp{true,hn.p[weapon]-hn.p[rightHand],hn.q[weapon]};
  for(unsigned i=0;i<=100;i++){
   hi.phase=i/100.;const auto pose=targets(heavy,hi);const auto gun=part(heavy,hi,pose,weapon,hp);
   const auto source=heavy.sample(Clip::reload,hi.phase);const Vec3 held=rotate(inverse(source.q[weapon]),source.p[leftHand]-source.p[weapon]);
   assert(gun.valid&&length(rotate(inverse(gun.rotation),pose.hand[0]-gun.position)-held)<5e-5);
  }
  // Swapping the source hands and support convention must preserve contact
  // confidence; a right-loading minigun must not track its supporting hand.
  Bank swapped=heavy;
  for(auto& sequence:swapped.clips)for(auto& pose:sequence.frames){std::swap(pose.p[leftHand],pose.p[rightHand]);std::swap(pose.q[leftHand],pose.q[rightHand]);}
  Input reversed=hi;reversed.type=3;reversed.leftSupportReload=false;double peakContact=0;
  for(unsigned i=0;i<=240;i++){
   hi.phase=reversed.phase=i/240.;const double weight=sourceContact(heavy,hi);
   peakContact=std::max(peakContact,weight);
   assert(std::abs(weight-sourceContact(swapped,reversed))<1e-10);
  }
  assert(peakContact>.5);
  Bank mirrored;assert(mirrored.load(L"out/weapon-research/heavy-leftload-motion.bin"));
  Input leftLoad=hi;leftLoad.leftSupportReload=false;
  assert(mirrored.magazineDeparture>0&&mirrored.magazineReturn<1&&mirrored.magazineReturn>mirrored.magazineDeparture);
  for(unsigned i=0;i<=100;i++){
   leftLoad.phase=mirrored.magazineDeparture+(mirrored.magazineReturn-mirrored.magazineDeparture)*i/100.;
   assert(latchOpen(mirrored,leftLoad)==1);
  }
  leftLoad.phase=0;assert(latchOpen(mirrored,leftLoad)==0);
  leftLoad.phase=1;assert(latchOpen(mirrored,leftLoad)==0);
  for(unsigned i=0;i<=240;i++){
   hi.phase=leftLoad.phase=i/240.;
   assert(std::abs(sourceContact(heavy,hi)-sourceContact(mirrored,leftLoad))<2e-4);
   for(unsigned clip=0;clip<heavy.available;clip++){
    const auto a=heavy.sample(Clip(clip),hi.phase),b=mirrored.sample(Clip(clip),hi.phase);
    for(unsigned side=0;side<2;side++){
     const unsigned other=1-side;
     assert(std::abs(length(a.p[hands[side]]-a.p[forearms[side]])-length(b.p[hands[other]]-b.p[forearms[other]]))<2e-6);
     assert(std::abs(length(a.p[hands[side]]-a.p[weapon])-length(b.p[hands[other]]-b.p[weapon]))<2e-6);
    }
   }
  }
  // Re-entering the same reload group with a restarted phase must not snap.
  Filter restartFilter{};Input restartInput=input;restartInput.mode=Mode::reload;restartInput.phase=.8;restartInput.time=0;
  Targets first{};first.hand[0]={.3,1,0};first.hand[1]={-.2,1,0};
  const auto prior=restartFilter.apply(first,restartInput,true);
  Targets next=first;next.hand[0].x+=.4;restartInput.phase=0;restartInput.time=1./60.;
  const auto restarted=restartFilter.apply(next,restartInput,false);
  assert(length(restarted.hand[0]-prior.hand[0])<1e-10);
  auto lastRestarted=restarted;
  for(unsigned frame=0;frame<12;frame++){
   restartInput.time+=1./60.;
   const auto eased=restartFilter.apply(next,restartInput,false);
   assert(length(eased.hand[0]-lastRestarted.hand[0])<.05);
   assert(eased.hand[0].x>=lastRestarted.hand[0].x&&eased.hand[0].x<=next.hand[0].x);
   lastRestarted=eased;
  }
  restartInput.phase=.1;restartInput.time+=1./60.;restartInput.mode=Mode::fire;
  restartFilter.apply(first,restartInput,true);restartInput.phase=0;restartInput.time+=1./60.;
  const auto repeatedShot=restartFilter.apply(next,restartInput,false);
  assert(length(repeatedShot.hand[0]-next.hand[0])<1e-10); // No recoil smearing on shot wrap.
  Bank drum;assert(drum.load(L"out/weapon-research/rifle-motion.bin"));
  Input drumCycle{};drumCycle.mode=Mode::reload;
  for(unsigned i=0;i<=100;i++){
   drumCycle.phase=i/100.;const double stroke=drumBoltStroke(drum,drumCycle);
   assert(stroke>=0&&stroke<=1);
   if(drumCycle.phase>=drum.magazineDeparture&&drumCycle.phase<=drum.magazineReturn)assert(stroke>.999);
  }
  drumCycle.phase=1;assert(drumBoltStroke(drum,drumCycle)==0);
  drumCycle.mode=Mode::fire;drumCycle.phase=.08;assert(drumBoltStroke(drum,drumCycle)==1);
  drumCycle.phase=.3;assert(drumBoltStroke(drum,drumCycle)<1e-12);
  Bank cellBank;assert(cellBank.load(L"out/weapon-research/energy-rifle-motion.bin"));
  CellMechanism cellState;Input cellInput{};cellInput.mode=Mode::reload;
  cellInput.phase=(cellBank.magazineDeparture+cellBank.magazineReturn)*.5;
  cellState.apply(cellBank,cellInput,.95);assert(cellState.open>.99&&cellState.pull>.99);
  cellInput.mode=Mode::aim;cellInput.time=1./60.;cellState.apply(cellBank,cellInput,.95);
  assert(cellState.canceling&&cellState.open>.99&&cellState.pull>.99);
  double oldPull=cellState.pull;
  for(unsigned frame=1;frame<=19;frame++){
   cellInput.time=(frame+1)/60.;if(frame==5)cellInput.mode=Mode::fire;if(frame==12)cellInput.mode=Mode::holster;
   cellState.apply(cellBank,cellInput,.95);
   assert(cellState.pull<=oldPull+1e-12);oldPull=cellState.pull;
   if(frame<=10)assert(cellState.open>.99);
  }
  assert(!cellState.canceling&&cellState.open==0&&cellState.pull==0);
  FatManCycle launch;Input launchInput{};launchInput.mode=Mode::fire;
  for(unsigned i=0;i<=40;i++){launchInput.time=i/60.;launchInput.phase=i/40.;launch.apply(launchInput);}
  assert(launch.extension>.999&&launch.spent);
  launchInput.mode=Mode::aim;
  for(unsigned i=0;i<20;i++){launchInput.time+=1./60.;launch.apply(launchInput);assert(launch.extension>.999);}
  launchInput.mode=Mode::reload;launchInput.emptyReload=true;
  for(unsigned i=0;i<=180;i++){launchInput.time+=1./60.;launchInput.phase=i/180.;launch.apply(launchInput);if(launchInput.phase<.78)assert(launch.extension>.999);}
  assert(launch.extension<.001&&!launch.spent);
  FatManCycle emptyLaunch;Input emptyInput{};emptyInput.mode=Mode::aim;emptyInput.loaded=0;
  assert(emptyLaunch.apply(emptyInput)==1&&emptyLaunch.spent);
  emptyInput.mode=Mode::reload;emptyInput.phase=.9;
  for(unsigned i=0;i<8;i++){emptyInput.time+=1./60.;emptyLaunch.apply(emptyInput);}
  assert(emptyLaunch.extension<.3&&emptyLaunch.spent);
  const double beforeEmptyCancel=emptyLaunch.extension;
  emptyInput.mode=Mode::aim;emptyInput.time+=1./60.;emptyLaunch.apply(emptyInput);
  assert(std::abs(emptyLaunch.extension-beforeEmptyCancel)<1e-12);
  for(unsigned i=0;i<20;i++){emptyInput.time+=1./60.;emptyLaunch.apply(emptyInput);}
  assert(emptyLaunch.extension>.999&&emptyLaunch.spent);
  emptyInput.loaded=1;
  for(unsigned i=0;i<20;i++){emptyInput.time+=1./60.;emptyLaunch.apply(emptyInput);}
  assert(emptyLaunch.extension<.001&&!emptyLaunch.spent);
  Bank sniper;assert(sniper.load(L"out/weapon-research/sniper-motion.bin"));
  Input cycle{};cycle.mode=Mode::reload;
  for(unsigned i=0;i<=100;i++){
   cycle.phase=i/100.;const double stroke=sniperBoltStroke(sniper,cycle);
   assert(stroke>=0&&stroke<=1);
   if(cycle.phase<=sniper.magazineReturn)assert(stroke==0);
  }
  cycle.phase=0;assert(sniperBoltStroke(sniper,cycle)==0);
  cycle.phase=1;assert(sniperBoltStroke(sniper,cycle)==0);
  // The bolt hand can move without becoming the gun's attachment frame.
  Input independent=hi;independent.leftSupportReload=false;
  Targets detached=targets(mirrored,independent);detached.primaryFrame=true;
  detached.primaryPosition=detached.hand[1];detached.primaryRotation=detached.wrist[1];
  const auto anchored=part(mirrored,independent,detached,weapon,hp);
  detached.hand[1]=detached.hand[1]+Vec3{.1,-.1,.1};detached.wrist[1]={};
  const auto unchanged=part(mirrored,independent,detached,weapon,hp);
  assert(anchored.valid&&unchanged.valid&&length(anchored.position-unchanged.position)<1e-12);
  cycle.boltCycleBegin=1;cycle.phase=.9;assert(sniperBoltStroke(sniper,cycle)==0);
  cycle.boltCycleBegin=.84;cycle.phase=.8;assert(sniperBoltStroke(sniper,cycle)==0);
  cycle.phase=.9;assert(sniperBoltStroke(sniper,cycle)>.99);
  cycle.phase=1;assert(sniperBoltStroke(sniper,cycle)==0);
  PartTarget heldGun{true,{.3,1.2,-.4},{}};PartReference gunRest{true,{.2,0,0},{}},leverRest{true,{.4,.02,0},{}};
  const auto moved=slider(heldGun,gunRest,leverRest,{-.1,0,0});
  assert(moved.valid&&length(moved.position-Vec3{.4,1.22,-.4})<1e-10);
  Input loading{};loading.mode=Mode::reload;loading.phase=.64;
  Targets freeHand{};ContactCalibration loaderGrasp{};loaderGrasp.valid=true;
  PartTarget hingePose{true,{0,1,0},{}};
  PartReference hingeRest{true,{},{}},cylinderRest{true,{.1,0,0},{}},loaderRest{true,{.075,0,0},{}};
  const auto seated=loaderPath(loading,freeHand,hingePose,hingeRest,cylinderRest,loaderRest,loaderGrasp,true);
  assert(seated.pose.valid&&seated.control==1&&length(seated.pose.position-Vec3{.075,1,0})<1e-10);
  loading.phase=.73;const auto withdrawn=loaderPath(loading,freeHand,hingePose,hingeRest,cylinderRest,loaderRest,loaderGrasp,true);
  assert(withdrawn.control==1&&std::abs(withdrawn.pose.position.x-seated.pose.position.x+.05)<1e-10);
  assert(revolverOpening(loading)==1);loading.phase=1;assert(revolverOpening(loading)==0);
  LoaderRelease dropping;PartTarget heldLoader{true,{0,1,0},{}};
  dropping.apply(heldLoader,0,.82,.84);
  const auto releasePose=dropping.apply(heldLoader,.02,.84,.84);
  assert(dropping.released&&length(releasePose.position-heldLoader.position)<1e-12);
  heldLoader.position={1,2,3};const auto falling=dropping.apply(heldLoader,.12,.90,.84);
  assert(length(falling.position-Vec3{0,.95095,0})<1e-10); // Hand return cannot drag released loader.
  dropping.apply(heldLoader,.14,0,.84);assert(!dropping.released); // New reload resets the drop.
  // Physical response must preserve grip separation and decay after a shot.
  Dynamics dynamics;Input physical{};physical.type=5;physical.mode=Mode::aim;
  Targets hold{};hold.hand[0]={-.1,1.3,-.5};hold.hand[1]={.1,1.3,-.3};
  const double gap=length(hold.hand[0]-hold.hand[1]);
  auto response=hold;dynamics.apply(response,physical,true);double peak=0;
  for(int frame=1;frame<=240;frame++){
   physical.time=frame/120.;physical.mode=frame<=25?Mode::fire:Mode::aim;physical.phase=frame/30.;
   response=hold;dynamics.apply(response,physical);
   assert(std::abs(length(response.hand[0]-response.hand[1])-gap)<1e-8);
   peak=std::max(peak,dynamics.kick);
  }
  assert(peak>.01&&peak<.055&&dynamics.kick<.0001);
  physical.mode=Mode::reload;physical.time+=.02;response=hold;dynamics.apply(response,physical);
  assert(length(response.hand[1]-hold.hand[1])<1e-12);
  for(const char* path:{"out/weapon-research/grip-0001FFEC.txt","out/weapon-research/grip-00004327.txt"}){
   FILE* gripFile=nullptr;assert(!fopen_s(&gripFile,path,"r")&&gripFile);assert(readLocalWeaponGrip(gripFile));
   assert(weaponGrip.valid&&weaponGrip.palms&&weaponPartReference[0].valid&&length(weaponGrip.leftFromRight)>.1);
  }
  puts("Weapon banks, grip calibration, physical recoil, reload geometry and HOLD invariants passed");return 0;
 }
 // In-water is not swimming: shallow-water walking must retain the bridge.
 // Exercise the same Actor byte offsets read by runtime eligibility, including
 // entry/exit and a true swimming flag even before inWater catches up.
 unsigned char waterActor[0x142]{};
 assert(!swimming(waterActor));
 waterActor[0x140]=1;assert(!swimming(waterActor));
 waterActor[0x141]=1;assert(swimming(waterActor));
 waterActor[0x140]=0;assert(swimming(waterActor));
 waterActor[0x141]=0;assert(!swimming(waterActor));
 if(argc>1&&strcmp(argv[1],"--contact-replay")==0){
  contact::State state{};double dt,weight,reach[2];int reset,ls,rs;Vec3 pose[21];
  while(scanf("%lf %d %d %d %lf %lf %lf",&dt,&reset,&ls,&rs,&reach[0],&reach[1],&weight)==7){
   for(auto& p:pose)if(scanf("%lf %lf %lf",&p.x,&p.y,&p.z)!=3)return 2;
   bool stance[2]={ls!=0,rs!=0};contact::apply(state,pose,stance,reach,dt,reset!=0,weight);contact::applyLift(state,pose);
   printf("%d %d",int(state.feet[0].planted),int(state.feet[1].planted));
   for(auto p:pose)printf(" %.9f %.9f %.9f",p.x,p.y,p.z);puts("");
  }return 0;
 }

 // Complete foot frames follow both uphill pitch and cross-slope roll.
 for(const Vec3 normal:{Vec3{.4,.916515139,0},Vec3{0,.916515139,.4},Vec3{-.3,.905538514,-.3}}){
  for(auto& ray:footRays[0]){ray={};ray.accepted=true;ray.normal=normal;}
  const auto tilt=surfaceTilt(0,1./60,true);
  assert(length(rotate(tilt,{0,1,0})-normal*(1./length(normal)))<1e-6);
  const Vec3 forward=rotate(tilt,{0,0,-1});assert(std::abs(dot(forward,normal))<1e-6);
 }
 footRays[0][0].normal={0,1,0};footRays[0][1].normal={0,1,0};
 const Vec3 oldNormal=footSurfaceNormals[0];surfaceTilt(0,1./60,false);
 assert(length(footSurfaceNormals[0]-oldNormal)<.15);
 for(auto& ray:footRays[0])ray.accepted=false;
 for(int i=0;i<120;i++)surfaceTilt(0,1./60,false);
 assert(length(footSurfaceNormals[0]-Vec3{0,1,0})<1e-6);
 // World-space support survives root-relative helper drift and releases smoothly.
 contact::State locks{};Vec3 contactPose[21]{};bool plantedTest[2]={true,false};double reachTest[2]={.9,.9};
 for(int i=0;i<10;i++){
  contactPose[5]={.01*i,.8,0};contactPose[13]={.01*i+.2,.8,0};contactPose[7]={.01*i,0,0};contactPose[8]={.01*i,0,-.15};
  contact::apply(locks,contactPose,plantedTest,reachTest,1./60,i==0);
  assert(std::abs(contactPose[7].x)<1e-9);
 }
 plantedTest[0]=false;contactPose[7]={.10,0,0};contact::apply(locks,contactPose,plantedTest,reachTest,1./60,false);
 assert(std::abs(contactPose[7].x)<1e-9);
 contactPose[7]={.11,0,0};contact::apply(locks,contactPose,plantedTest,reachTest,1./60,false);
 assert(contactPose[7].x>0&&contactPose[7].x<.04);
 Response r{};r.magic=magic;r.session=5;r.sequence=8;r.time=1;r.points[0][1]=.9f;
 assert(validResponse(r,5,8,1.05f));assert(!validResponse(r,6,8,1.05f));assert(!validResponse(r,5,7,1.05f));assert(!validResponse(r,5,8,1.3f));
 r.points[7][0]=std::numeric_limits<float>::quiet_NaN();assert(!validResponse(r,5,8,1.05f));r.points[7][0]=0;
 Object root{},child{};void* vtable[4]{};vtable[3]=reinterpret_cast<void*>(&leaf);root.vtable=child.vtable=vtable;
 for(auto* node:{&root,&child}){node->world.rotation.m[0][0]=node->world.rotation.m[1][1]=node->world.rotation.m[2][2]=1;node->world.scale=1;node->local=node->world;}
 child.parent=&root;setPosition(child.world,{0,-.5,0});
 const auto local=root.local;nodes[0]={&root,root.world,root.world,-1};nodes[1]={&child,child.world,child.world,0};count=2;
 aim(0,1,{.5,0,0});assert(length(position(child.world)-Vec3{.5,0,0})<1e-6);assert(!memcmp(&root.local,&local,sizeof(local)));
 assert(valid(root.world)&&valid(child.world));
 nodes[0].corrected=root.world;unsigned visited=0;restoreTree(&root,0,visited);assert(!memcmp(&root.world,&nodes[0].base,sizeof(Transform)));
 setPosition(root.world,{2,0,0});visited=0;restoreTree(&root,0,visited);assert(position(root.world).x==2); // native overwrite wins
 previous[0]=reinterpret_cast<Pass>(&original);UpdateData update{};root.name="Bip01 NonAccum";dispatch(0,&root,&update,0);assert(calls==1);
 update.parallel=true;dispatch(0,&root,&update,0);assert(calls==2);
 // Real Fallout layout: pelvis and spine are siblings, not parent/child.
 Object pelvis=root,spine=root,leg=root;
 setPosition(root.world,{0,1,0});setPosition(pelvis.world,{0,1,0});
 setPosition(spine.world,{0,1.1,0});setPosition(leg.world,{0,.5,0});
 nodes[0]={&root,root.world,root.world,-1};nodes[1]={&pelvis,pelvis.world,pelvis.world,0};
 nodes[2]={&leg,leg.world,leg.world,1};nodes[3]={&spine,spine.world,spine.world,0};count=4;
 const auto waist=position(spine.world)-position(pelvis.world),thigh=position(leg.world)-position(pelvis.world);
 const auto spineLocal=spine.local;
 translateBodyToPelvis(1,{.02,.7,.03});
 assert(length(position(pelvis.world)-Vec3{.02,.7,.03})<1e-6);
 assert(length(position(spine.world)-position(pelvis.world)-waist)<1e-6);
 assert(length(position(leg.world)-position(pelvis.world)-thigh)<1e-6);
 assert(!memcmp(&spine.local,&spineLocal,sizeof(spineLocal)));
 canonicalPose({},0,1,false);
 Transform canonical[4];for(unsigned i=0;i<4;i++)canonical[i]=nodes[i].node->world;
 // Arbitrary native walk poses must not leak into the procedural base.
 transform(0,{.9238795,0,.3826834,0},{.12,-.08,.2});
 canonicalPose({},0,1,false);
 for(unsigned i=0;i<4;i++){
  assert(length(position(nodes[i].node->world)-position(canonical[i]))<1e-6);
  assert(valid(nodes[i].node->world));
 }
 Object upper=root,elbow=root,wrist=root;
 // Native armed root bob/turn must not separate Spine from canonical Pelvis.
 for(unsigned i=0;i<4;i++)nodes[i].node->world=canonical[i];
 transform(0,{.9238795325,0,.3826834324,0},{.12,-.25,.3});
 for(unsigned i=0;i<4;i++)nodes[i].base=nodes[i].node->world;
 canonicalPose({},0,1,true);
 for(unsigned i=0;i<4;i++)assert(length(position(nodes[i].node->world)-position(canonical[i]))<2e-6);
 assert(length(position(spine.world)-position(pelvis.world)-waist)<2e-6);
 // Aiming moves only neck/head, smoothly, without extending the neck or body.
 Object neck=root,head=root;
 setPosition(root.world,{});setPosition(neck.world,{0,1.5,0});setPosition(head.world,{0,1.58,0});
 nodes[0]={&root,root.world,root.world,-1};nodes[1]={&neck,neck.world,neck.world,0};nodes[2]={&head,head.world,head.world,1};count=3;restCount=0;
 canonicalPose({},0,0,false);
 int lookIndices[21]{};lookIndices[3]=1;lookIndices[4]=2;
 const Transform fixedRoot=root.world,neutralNeck=neck.world,neutralHead=head.world;
 weaponFrame.type=3;weaponFrame.mode=weapon_motion::Mode::aim;weaponFrame.pitch=-.6;
 for(int frame=0;frame<60;frame++){
  neck.world=neutralNeck;head.world=neutralHead;applyWeaponHead(lookIndices,0,frame/60.);
  assert(std::abs(length(position(head.world)-position(neck.world))-.08)<2e-6);
  assert(!memcmp(&root.world,&fixedRoot,sizeof(Transform)));
 }
 assert(headAimWeight>.99&&std::abs(headAimPitch-weaponFrame.pitch)<.01);
 const auto aimedFace=rotate(runtime::rotation(head.world.rotation),{0,0,-1});
 assert(length(aimedFace-Vec3{0,std::sin(.6),-std::cos(.6)})<.01);
 weaponFrame={};headAimTime=-1;headAimWeight=0;headAimPitch=0;
 // Reparenting changes the holster socket offset even if Weapon keeps its
 // pointer. Cached world-rest coordinates must not pull it into the chest.
 Object socket=root,holstered=root;socket.name="Bip01 Spine2";holstered.name="Weapon";
 setPosition(socket.world,{0,1.2,0});setPosition(holstered.world,{0,1.3,0});
 nodes[0]={&root,root.world,root.world,-1};nodes[1]={&socket,socket.world,socket.world,0};nodes[2]={&holstered,holstered.world,holstered.world,1};count=3;restCount=0;
 canonicalPose({},0,0,false);
 setPosition(nodes[2].base,position(nodes[1].base)+Vec3{.25,.2,.1});
 canonicalPose({},0,0,false);
 assert(length(position(holstered.world)-position(socket.world)-Vec3{.25,.2,.1})<2e-6);
 setPosition(upper.world,{});setPosition(elbow.world,{0,-.3,0});setPosition(wrist.world,{0,-.5,.1});
 nodes[0]={&upper,upper.world,upper.world,-1};nodes[1]={&elbow,elbow.world,elbow.world,0};nodes[2]={&wrist,wrist.world,wrist.world,1};count=3;
 const Vec3 upperDirection{.12,-.2,-.13},forearmDirection{.02,-.2,-.16};
 aimChain(0,1,2,upperDirection,forearmDirection);
 auto unit=[](Vec3 v){return v*(1/length(v));};
 assert(length(unit(position(elbow.world)-position(upper.world))-unit(upperDirection))<1e-5);
 assert(length(unit(position(wrist.world)-position(elbow.world))-unit(forearmDirection))<1e-5);
 assert(std::abs(length(position(elbow.world)-position(upper.world))-.3)<1e-6);
 assert(std::abs(length(position(wrist.world)-position(elbow.world))-std::sqrt(.05))<1e-6);
 terrain::State stairs{};Vec3 baseline[21]{};
 baseline[0]={0,.9,0};baseline[5]={-.1,.9,0};baseline[13]={.1,.9,0};
 baseline[7]={-.1,.09,0};baseline[15]={.1,.09,0};baseline[8]={-.1,.02,-.16};baseline[16]={.1,.02,-.16};
 terrain::Ground floors[2]={{true,0},{true,0}};bool contacts[2]={true,true};double reaches[2]={.88,.88};
 Vec3 pose[21];std::copy(std::begin(baseline),std::end(baseline),pose);
 terrain::adapt(stairs,pose,{},floors,contacts,reaches,1./60,true);
 assert(std::abs(stairs.pelvisOffset)<1e-8&&std::abs(pose[7].y-.09)<1e-8); // flat gait unchanged
 floors[0].height=-.2;contacts[0]=false;double previousPelvis=0;
 for(int frame=0;frame<30;frame++){
  std::copy(std::begin(baseline),std::end(baseline),pose);
  terrain::adapt(stairs,pose,{},floors,contacts,reaches,1./60,false);
  assert(std::abs(stairs.pelvisOffset-previousPelvis)<=.020001);previousPelvis=stairs.pelvisOffset;
 }
 assert(stairs.feet[0].surface<-.19&&std::abs(stairs.offsets[1])<1e-8);
 assert(stairs.offsets[0]>-.19); // Swing endpoint stays reachable instead of pulling pelvis toward it.
 const double footY=pose[7].y;
 std::copy(std::begin(baseline),std::end(baseline),pose);
 terrain::adapt(stairs,pose,{},floors,contacts,reaches,0,false);assert(std::abs(pose[7].y-footY)<1e-8);
 // A stance foot that travels to another tread must release the old height.
 terrain::State tread{};floors[0]={true,0};floors[1]={true,0};contacts[0]=contacts[1]=true;
 std::copy(std::begin(baseline),std::end(baseline),pose);
 terrain::adapt(tread,pose,{},floors,contacts,reaches,1./60,true);
 floors[0].height=-.18;
 for(int frame=0;frame<90;frame++){
  std::copy(std::begin(baseline),std::end(baseline),pose);pose[7].z=-.2;
  terrain::adapt(tread,pose,{},floors,contacts,reaches,1./60,false);
  assert(tread.pelvisOffset>=-.160001&&tread.pelvisOffset<=.180001);
 }
 assert(std::abs(tread.feet[0].anchor+.18)<1e-8);
 assert(std::abs(tread.feet[0].surface+.18)<.001);
 assert(length(pose[5]-pose[7])<=reaches[0]*.981); // Released contact stays within reach.
 // Calibration pitch cannot become permanent head pitch.
 const Quat pitched=swing({1,0,0},{0,.9396926,.3420201});
 const Quat upright=swing(rotate(pitched,{1,0,0}),{0,1,0})*pitched;
 assert(length(rotate(upright,{1,0,0})-Vec3{0,1,0})<1e-6);
 // Replay the measured descent rate (~2.5 m/s vertically) against nearby
 // verified support. The filter must not leave feet on a phantom floor above.
 terrain::State descent{};double worstOffset=0;
 for(int frame=0;frame<240;frame++){
  const double y=-2.6*frame/60.;Vec3 actor{0,y,-3.*frame/60.};
  std::copy(std::begin(baseline),std::end(baseline),pose);
  for(auto& v:pose)v=v+actor;
  floors[0]={true,y};floors[1]={true,y};contacts[0]=contacts[1]=true;
  terrain::adapt(descent,pose,actor,floors,contacts,reaches,1./60,frame==0);
  worstOffset=std::max(worstOffset,std::abs(descent.offsets[0]));
 }
 printf("Fast descent maximum false foot lift: %.4f m\n",worstOffset);fflush(stdout);
 assert(worstOffset<.12);
 // A single 18 cm root step must not teleport the body by 18 cm.
 terrain::State vertical{};floors[0]={true,0};floors[1]={true,0};contacts[0]=contacts[1]=true;
 std::copy(std::begin(baseline),std::end(baseline),pose);
 terrain::adapt(vertical,pose,{},floors,contacts,reaches,1./60,true);
 const double initialHeight=vertical.bodySupportY;
 std::copy(std::begin(baseline),std::end(baseline),pose);for(auto& v:pose)v.y+=.18;
 floors[0].height=floors[1].height=.18;
 terrain::adapt(vertical,pose,{0,.18,0},floors,contacts,reaches,1./60,false);
 assert(std::abs(vertical.bodySupportY-initialHeight)<.04);
 const double beforeResync=vertical.pelvisOffset;
 std::copy(std::begin(baseline),std::end(baseline),pose);for(auto& v:pose)v.y+=.18;
 terrain::adapt(vertical,pose,{0,.18,0},floors,contacts,reaches,1./60,true);
 assert(std::abs(vertical.pelvisOffset-beforeResync)<.04);
 // Exercise the actual diagnostic writer, including JSON coordinates.
 contactTrace=tmpfile();assert(contactTrace);contactTraceTime=-1;int diagnosticIndices[21]{};
 traceContacts(1.,{},0,diagnosticIndices,baseline,pose,false);fflush(contactTrace);rewind(contactTrace);
 FILE* diagnosticOutput=fopen("out/ground-trace-test.jsonl","w");assert(diagnosticOutput);int byte;
 while((byte=fgetc(contactTrace))!=EOF)fputc(byte,diagnosticOutput);
 fclose(diagnosticOutput);fclose(contactTrace);contactTrace=nullptr;
 puts("Mesquida packet validation, subtree geometry, local preservation, restore and dispatch passed");
}
