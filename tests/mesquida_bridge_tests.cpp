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
unsigned calls=0;
void __fastcall original(Object*,void*,UpdateData*,unsigned){calls++;}
int main(int argc,char** argv){
 if(argc>1&&!strcmp(argv[1],"--landing-gate")){
  for(int hz:{30,60,120}){
   LandingGate gate;gate.update(0,1,0,true);
   for(int i=1;i<hz*4;i++)assert(gate.update(double(i)/hz,1-double(i)/hz*.2,i%8<3?2:0,true));
   gate={};gate.update(0,1,0,true);assert(!gate.update(.01,1.02,1,true));assert(!gate.update(.1,1.1,2,true));assert(!gate.update(.2,1,0,true));assert(!gate.update(.3,1,0,true));
   gate.update(.4,1,0,true);gate.update(.5,1,0,true);gate.update(.6,1,0,true);assert(gate.update(.7,1,0,true));
   gate={};gate.update(0,1,0,true);gate.update(.1,.9,2,false);assert(!gate.update(.2,.6,2,false));assert(gate.flight);assert(!gate.update(.3,.5,0,true));
  }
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
  puts("Body local publication survives later world evaluation and restores native controllers");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"--actor-context")){
  // Two actors interleaved through the same hook must resume their own complete
  // state. Fresh actors must start from neutral scratch, including socket/pose.
  auto a=std::make_unique<ActorContext>(),b=std::make_unique<ActorContext>();
  assert(a->saved_channel==INVALID_SOCKET&&a->saved_lastTime==-1);
  for(unsigned i=0;i<100;i++){
   a->exchange();assert(sequence==i);sequence++;session=11;count=17;
   nativeRifleLanding.dip=-.02;weaponFrame.type=3;pendingMeleeHit={1,2,3};
   worldContacts.feet[0]={};a->exchange();
   assert(sequence==0&&count==0&&session==0&&nativeRifleLanding.dip==0);
   b->exchange();assert(sequence==i*2);sequence+=2;session=22;count=31;
   nativeRifleLanding.dip=-.08;weaponFrame.type=6;pendingMeleeHit={4,5,6};b->exchange();
   a->exchange();assert(session==11&&count==17&&weaponFrame.type==3&&nativeRifleLanding.dip==-.02&&pendingMeleeHit.x==1);a->exchange();
   b->exchange();assert(session==22&&count==31&&weaponFrame.type==6&&nativeRifleLanding.dip==-.08&&pendingMeleeHit.x==4);b->exchange();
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
 assert(headAimWeight>.99&&headAimPitch>.59);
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
