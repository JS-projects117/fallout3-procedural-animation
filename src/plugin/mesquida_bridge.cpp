// Per-human world-pose adapter for the identical controller used by Gait Lab.
// The localhost helper generates poses; this hook never waits for networking.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <share.h>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <type_traits>
#include "actor_binding.hpp"
#include "development_capture.hpp"
#include "enhanced_camera_runtime.hpp"
#include "rotation_bridge.hpp"
#include "world_ground_query.hpp"
#include "terrain_steps.hpp"
#include "fpa/locomotion.hpp"
#include "contact_lock.hpp"
#include "turn_response.hpp"
#include "turn_steps.hpp"
#include "armed_stride.hpp"
#include "foot_sole_samples.hpp"
#include "weapon_overlay.hpp"
#include "weapon_load.hpp"
#include "weapon_support.hpp"
#include "hit_response.hpp"
#include "landing_gate.hpp"
#include "native_idle.hpp"
#include "landing_support.hpp"
#include "chase_run_samples.hpp"
#include "weapon_profiles.hpp"
#include "weapon_loader.hpp"
#include "weapon_launcher.hpp"
#include "melee_weight.hpp"
#include "stable_knee.hpp"
#ifdef FPA_WEAPON_GAME_TRIAL
#include "hit_events.hpp"
#include "movement_runtime.hpp"
#include "player_view_runtime.hpp"
#include "first_person_runtime.hpp"
#endif
using UInt32=std::uint32_t;
using UInt16=std::uint16_t;
#include "fose/PluginAPI.h"
#include "fose/CommandTable.h"
#include "crawler_surface.hpp"
#include "fose_common/fose_version.h"
namespace {
using namespace fpa;
struct Transform {probe::Matrix rotation;float p[3],scale;};
struct Object {void** vtable;unsigned refs;const char* name;char a[12];Object* parent;void* collision;char b[20];Transform local,world;};
static_assert(sizeof(Object)==0x9C);
struct UpdateData {float time;bool controllers,parallel;char pad[6];};
using Pass=void(__thiscall*)(Object*,UpdateData*,unsigned);
bool actorIsPlayer=true;bool actorVisibleFirstPerson=false;unsigned actorFormId=0;unsigned nextSession=0;
Pass previous[3]{};std::atomic_flag busy=ATOMIC_FLAG_INIT;
struct Saved {Object* node;Transform base,corrected;int parent;Transform baseLocal{},correctedLocal{};bool localWritten{};};
Saved nodes[256]{};unsigned count=0;Object* lastSkeleton=nullptr;
struct Rest {Object* node{};Vec3 position{};Quat rotation{};};
Rest rest[256]{};unsigned restCount=0;
struct CanonicalStartup {
 Object* core[21]{};Object* frameRoot{};Vec3 rootOffset{};Quat rootRotation{};
 double since{-1},time{-1};unsigned samples{};
} canonicalStartup;
weapon_motion::Bank weaponBank;
weapon_motion::Bank rifleBank;
weapon_motion::Bank revolverBank,sniperBank,heavyBank,energyRifleBank,heavyRightBank;
const weapon_motion::Bank& weaponFamilyBank(unsigned type,unsigned reload){
 using weapon_motion::Family;const auto family=weapon_motion::profile(type,reload).family;
 const auto* selected=&weaponBank;
 switch(family){case Family::rifle:selected=&rifleBank;break;case Family::revolver:selected=&revolverBank;break;case Family::sniper:selected=&sniperBank;break;case Family::minigun:selected=&heavyBank;break;case Family::energyRifle:selected=&energyRifleBank;break;case Family::heavyRight:selected=&heavyRightBank;break;default:break;}
 return *selected;
}
const weapon_motion::Bank& weaponMotionBank(unsigned type,unsigned reload){
 const auto& selected=weaponFamilyBank(type,reload);return selected.ready?selected:weaponBank;
}
struct WeaponFrame {
 void* form{};unsigned type{},reloadKind{},group{},formId{};bool drawn{},aiming{},fistCarry{};double phase{},pitch{};
 int loaded{-1};unsigned capacity{};bool lastShot{},emptyReload{true};
 weapon_motion::Mode mode{weapon_motion::Mode::none};
};
WeaponFrame weaponFrame{};void* gripForm=nullptr;weapon_motion::Grip weaponGrip{};
void reconcileWeaponAttachment(bool inHand){
 if(!inHand||!weapon_motion::gun(weaponFrame.type))return;
 weaponFrame.drawn=true;
 if(weaponFrame.mode==weapon_motion::Mode::none)weaponFrame.mode=weapon_motion::mode(weaponFrame.type,true,weaponFrame.aiming,weaponFrame.group);
}
struct WeaponMemory {void* form{};weapon_motion::Mode mode{weapon_motion::Mode::none};int loaded{-1};double phase{};bool lastShot{},emptyReload{true};} weaponMemory;
weapon_motion::Filter weaponFilter{};unsigned weaponSession=0;
weapon_motion::Dynamics weaponDynamics{};
weapon_motion::Grip gripCandidate{};double gripCandidateTime=-1,gripStableSince=-1;unsigned gripSession=0;
constexpr unsigned weaponPartCount=8;
weapon_motion::PartReference weaponPartReference[weaponPartCount]{};Object* weaponPartNodes[weaponPartCount]{};
weapon_motion::ContactCalibration magazineContact{},boltContact{},loaderContact{};
weapon_motion::LoaderRelease loaderRelease{};
weapon_motion::CellMechanism cellMechanism{};
weapon_motion::FatManCycle fatManCycle{};
double magazineAcquired{-1};
struct FingerContact {Object* node{};int parent{-1};Vec3 local{};Quat rotation{};};
FingerContact contactFingers[24]{};unsigned contactFingerCount=0;
FingerContact boltFingers[24]{};unsigned boltFingerCount=0;
FingerContact loaderFingers[24]{};unsigned loaderFingerCount=0;double loaderWeight=0,loaderError=0;bool loaderVisible=false;
double boltVisualStroke=0,boltCancelTime=-1,boltCancelWeight=0,boltCancelStroke=0;
weapon_motion::Mode boltPreviousMode=weapon_motion::Mode::none;
double boltWeight=0,boltError=0,boltDelayedBegin=-1,boltLastPhase=0;
double magazineWeight=0,magazineTime=-1,magazineError=0;
FILE* weaponTrace=nullptr;double weaponTraceTime=-1;
SOCKET channel=INVALID_SOCKET;sockaddr_in endpoint{};
constexpr unsigned magic=0x31415046;
struct Request {unsigned magic,session,sequence,flags;float time,x,y,z,yaw,upper,lower,width;};
struct Response {unsigned magic,session,sequence,flags;float time,yaw,points[21][3];};
static_assert(sizeof(Request)==48&&sizeof(Response)==276);
Response latest{};unsigned session=0,sequence=0;ULONGLONG received=0,lastLog=0;
float lastTime=-1;bool resetPending=true,enabled=true,lastF8=false,faulted=false;
// Read-only render diagnostics publish only after a complete player pass,
// including restoration when the adapter is disabled.
std::atomic<unsigned long long> playerPoseDiagnosticState{0};
wchar_t logPath[MAX_PATH]{};unsigned applied=0,stale=0;double maximumError=0;
FILE* trace=nullptr;float traceTime=-1;
bool groundAvailable=false;terrain::State terrainState{};float terrainTime=-1;unsigned terrainSession=0;ULONGLONG lastGroundedTick=0;
unsigned terrainHits=0,terrainMisses=0;
struct RayDiagnostic {Vec3 from{},to{},point{},normal{};bool hit{},accepted{};unsigned layer{};unsigned long long support{},tick{};int status{};};
RayDiagnostic footRays[2][2]{};FILE* contactTrace=nullptr;float contactTraceTime=-1;unsigned contactTraceFrames=0;
contact::State worldContacts{};float contactTime=-1;unsigned contactSession=0;
StableKnee kneePlanes[2]{};
Vec3 footSurfaceNormals[2]={{0,1,0},{0,1,0}};
Quat surfaceTilt(int side,double dt,bool reset){
 Vec3 target{};double weight=0;
 // Use actual hit normals, never the chord between different stair treads.
 for(int j=0;j<2;j++){const auto& ray=footRays[side][j];
  if(ray.accepted&&finite(ray.normal)&&ray.normal.y>.65){
   const double w=j?1.:2.;target=target+ray.normal*w;weight+=w;
  }
 }
 if(weight>0&&length(target)>1e-6)target=target*(1./length(target));else target={0,1,0};
 auto& normal=footSurfaceNormals[side];
 if(reset)normal=target;
 else if(dt>0){const double a=1-std::exp(-18.*std::min(.1,dt));normal=normal+(target-normal)*a;normal=normal*(1./length(normal));}
 return swing({0,1,0},normal);
}
const char* names[]={"Bip01 Pelvis","Bip01 Spine","Bip01 Spine2","Bip01 Neck","Bip01 Head",
 "Bip01 L Thigh","Bip01 L Calf","Bip01 L Foot","Bip01 L Toe0","Bip01 L Clavicle","Bip01 L UpperArm","Bip01 L Forearm","Bip01 L Hand",
 "Bip01 R Thigh","Bip01 R Calf","Bip01 R Foot","Bip01 R Toe0","Bip01 R Clavicle","Bip01 R UpperArm","Bip01 R Forearm","Bip01 R Hand"};
template<class T>T read(void* p,unsigned offset){return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+offset);}
template<class T>T call(void* p,unsigned offset){return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);}
bool startupComplete=false;
void log(const char* message){if(!developmentCapture&&startupComplete&&!faulted)return;FILE* f=nullptr;if(!_wfopen_s(&f,logPath,L"a")&&f){fprintf(f,"tick=%llu pid=%lu actor=%08X %s\n",GetTickCount64(),GetCurrentProcessId(),actorFormId,message);fclose(f);}}
Vec3 position(const Transform& t){return {t.p[0]/70.,t.p[2]/70.,-t.p[1]/70.};}
void setPosition(Transform& t,Vec3 p){t.p[0]=float(p.x*70);t.p[1]=float(-p.z*70);t.p[2]=float(p.y*70);}
probe::Matrix rotated(probe::Matrix m,Quat q){for(int c=0;c<3;c++){Vec3 v=rotate(q,{m.m[0][c],m.m[2][c],-m.m[1][c]});m.m[0][c]=float(v.x);m.m[1][c]=float(-v.z);m.m[2][c]=float(v.y);}return m;}
bool valid(const Transform& t){return finite(position(t))&&probe::validRotation(t.rotation)&&std::isfinite(t.scale)&&t.scale>0;}
bool collect(Object* node,int parent,unsigned depth){
 if(!node||count>=256||depth>48||!valid(node->world))return false;
 for(unsigned i=0;i<count;i++)if(nodes[i].node==node)return false;
 const unsigned index=count++;nodes[index]={node,node->world,node->world,parent,node->local,node->local,false};
 if(!call<Object*>(node,12))return true;
 auto children=read<Object**>(node,0xA0);auto size=read<unsigned short>(node,0xA6);
 if(size>256||(!children&&size))return false;
 for(unsigned j=0;j<size;j++)if(children[j]&&(children[j]->parent!=node||!collect(children[j],int(index),depth+1)))return false;
 return true;
}
ULONGLONG npcPoseTraceTick=0;unsigned previousNpcLocalMatches=0,previousNpcLocalCount=0;
// This adapter owns translation and orientation, never render visibility scale.
// Enhanced Camera can change scale between our publication and restoration;
// a whole-transform comparison would then leave our pose in the native input.
// Update only culling metadata after direct pose writes. The executable's
// verified +BC virtual handles rigid/skinned/fixed-bound policy itself.
Object* currentBoundRoot{};
Vec3 currentBodyViewPosition{};double currentBodyViewYaw{};
void nativeUpdateBound(Object* node){call<void>(node,0xBC);}
#ifdef FPA_WEAPON_GAME_TRIAL
void (*boundsUpdater)(Object*)=nativeUpdateBound;
#else
void (*boundsUpdater)(Object*)=nullptr;
#endif
void refreshBoundAncestors(Object* root){
 if(!root||!currentBoundRoot||root==currentBoundRoot)return;
 Object* chain[48]{};unsigned size=0;
 for(auto parent=root->parent;parent&&size<48;parent=parent->parent){
  for(unsigned i=0;i<size;i++)if(chain[i]==parent)return;
  chain[size++]=parent;
  if(parent==currentBoundRoot){for(unsigned i=0;i<size;i++)boundsUpdater(chain[i]);return;}
 }
 // Never propagate into a cell/world graph if the verified actor root isn't
 // in this chain. No retained ancestor pointer is consulted on a later pass.
}
void refreshCollectedBounds(){
 if(!boundsUpdater||!count)return;
 for(unsigned i=count;i>0;i--)boundsUpdater(nodes[i-1].node);
 refreshBoundAncestors(nodes[0].node);
}
bool gatherBoundNodes(Object* node,Object** current,unsigned& size,unsigned depth){
 if(!node||depth>48||size>=256)return false;
 for(unsigned i=0;i<size;i++)if(current[i]==node)return false;
 current[size++]=node;
 if(!call<Object*>(node,12))return true;
 const auto n=read<unsigned short>(node,0xA6);auto children=read<Object**>(node,0xA0);
 if(n>256||(!children&&n))return false;
 for(unsigned i=0;i<n;i++)if(children[i]&&(children[i]->parent!=node||!gatherBoundNodes(children[i],current,size,depth+1)))return false;
 return true;
}
void refreshCurrentBounds(Object* root){
 if(!boundsUpdater||!root)return;
 // Restoration walks the current graph; old attachments may already have
 // disappeared, so never dereference the previous Saved[] list here.
 Object* current[256]{};unsigned size=0;
 if(!gatherBoundNodes(root,current,size,0))return;
 for(unsigned i=size;i>0;i--)boundsUpdater(current[i-1]);
 refreshBoundAncestors(root);
}
void restoreOwnedPose(Transform& live,const Transform& corrected,const Transform& base){
 if(!memcmp(&live.rotation,&corrected.rotation,sizeof(live.rotation)))live.rotation=base.rotation;
 if(!memcmp(live.p,corrected.p,sizeof(live.p)))memcpy(live.p,base.p,sizeof(live.p));
}
void restoreTree(Object* node,unsigned depth,unsigned& visited){
 if(!node||depth>48||++visited>256)return;
 for(unsigned i=0;i<count;i++)if(nodes[i].node==node){if(nodes[i].localWritten){previousNpcLocalCount++;if(!memcmp(&node->local,&nodes[i].correctedLocal,sizeof(Transform)))previousNpcLocalMatches++;}restoreOwnedPose(node->world,nodes[i].corrected,nodes[i].base);if(nodes[i].localWritten)restoreOwnedPose(node->local,nodes[i].correctedLocal,nodes[i].baseLocal);break;}
 if(!call<Object*>(node,12))return;
 auto children=read<Object**>(node,0xA0);auto size=read<unsigned short>(node,0xA6);
 if(size>256||(!children&&size))return;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)restoreTree(children[i],depth+1,visited);
}
enum class PoseSource : unsigned {unsafe,nativeAir,nativeWait,proceduralGround};
struct AirSidearmCarry {
 Object* root{};Object* arm[3]{};void* form{};unsigned session{};double time{-1};
 weapon_motion::Arm relative{};bool valid{};
};
struct PoseTransition {
 Object* root{};Object* bones[21]{};RotationInertia rotations[21]{};Vec3 previousPelvis{},pelvisVelocity{},previousTargetPelvis{};VecSpring pelvisOffset{};bool pelvisDerivativePending{};
 Vec3 actorPosition{};double time{-1},elapsed{};PoseSource source{PoseSource::unsafe};bool initialized{};ULONGLONG logged{};
 AirSidearmCarry sidearmCarry{};
} poseTransition;
PoseSource transitionSource=PoseSource::unsafe;double transitionTime=-1;bool transitionProtectUpper=false;bool transitionPlanted[2]{};bool transitionFinished=false;
void invalidateCanonical(){
 resetPending=true;lastTime=-1;latest={};received=0;restCount=0;canonicalStartup={};poseTransition={};
 weaponGrip={};weaponFilter={};gripStableSince=-1;
}
void restore(Object* node){if(node==lastSkeleton){unsigned visited=0;restoreTree(node,0,visited);refreshCurrentBounds(node);}else invalidateCanonical();count=0;lastSkeleton=node;}
int find(const char* name){for(unsigned i=0;i<count;i++)if(nodes[i].node->name&&!strcmp(nodes[i].node->name,name))return int(i);return -1;}
bool descendant(unsigned index,int ancestor){for(int j=int(index);j>=0;j=nodes[j].parent)if(j==ancestor)return true;return false;}
void transform(int index,Quat q,Vec3 translation={}){
 if(index<0)return;Vec3 pivot=position(nodes[index].node->world);
 for(unsigned j=unsigned(index);j<count;j++)if(descendant(j,index)){auto& t=nodes[j].node->world;setPosition(t,pivot+rotate(q,position(t)-pivot)+translation);t.rotation=rotated(t.rotation,q);}
}
void translateBodyToPelvis(int pelvisIndex,Vec3 target){
 // Fallout's Spine and Pelvis are siblings under Bip01 NonAccum. Carry the
 // complete skeleton, including the spine branch and attachments, with the hip
 // displacement. Translating the pelvis subtree alone stretches the waist mesh.
 transform(0,{},target-position(nodes[pelvisIndex].node->world));
}
void aim(int start,int end,Vec3 direction){if(start<0||end<0||length(direction)<.001)return;transform(start,swing(position(nodes[end].node->world)-position(nodes[start].node->world),direction));}
// Calibration removes only the camera's rigid presentation frame. Distances
// already include the actor's physical scale and must not be divided by it.
bool canonicalCaptureFrame(Vec3 actorRoot,double yaw,Vec3& origin,Quat& inverseRotation,Object*& frameRoot){
 if(!finite(actorRoot)||!std::isfinite(yaw))return false;
 origin=actorRoot;inverseRotation=inverse(Quat{std::cos(yaw*.5),0,-std::sin(yaw*.5),0});frameRoot=nullptr;
 if(!actorIsPlayer||!actorVisibleFirstPerson)return true;
 if(!count||!nodes[0].node||!currentBoundRoot||currentBoundRoot==nodes[0].node||!valid(currentBoundRoot->world))return false;
 bool owned=false;auto parent=nodes[0].node->parent;
 for(unsigned depth=0;parent&&depth<32;depth++,parent=parent->parent)if(parent==currentBoundRoot){owned=true;break;}
 if(!owned)return false;
 origin=position(currentBoundRoot->world);inverseRotation=inverse(runtime::rotation(currentBoundRoot->world.rotation));frameRoot=currentBoundRoot;return true;
}
bool canonicalReady(double time,Vec3 actorRoot,double yaw,const int* indices){
 Vec3 origin{};Quat frameInverse{};Object* frameRoot{};
 if(!canonicalCaptureFrame(actorRoot,yaw,origin,frameInverse,frameRoot)){canonicalStartup={};return false;}
 if(restCount)return true;
 const Vec3 offset=rotate(frameInverse,position(nodes[0].base)-origin);
 const Quat orientation=frameInverse*runtime::rotation(nodes[0].base.rotation);
 bool restart=canonicalStartup.time<0||time<canonicalStartup.time||time-canonicalStartup.time>.15||canonicalStartup.frameRoot!=frameRoot;
 for(unsigned i=0;i<21&&!restart;i++)restart=canonicalStartup.core[i]!=nodes[indices[i]].node;
 if(!restart){
  const Quat delta=orientation*inverse(canonicalStartup.rootRotation);
  restart=length(offset-canonicalStartup.rootOffset)>.025||std::abs(delta.w)<std::cos(.035*.5);
 }
 if(restart){
  canonicalStartup={};canonicalStartup.since=canonicalStartup.time=time;
  canonicalStartup.rootOffset=offset;canonicalStartup.rootRotation=orientation;canonicalStartup.samples=1;canonicalStartup.frameRoot=frameRoot;
  for(unsigned i=0;i<21;i++)canonicalStartup.core[i]=nodes[indices[i]].node;
  return false;
 }
 // Repeated scene passes at the same animation time are not fresh native poses.
 if(time>canonicalStartup.time){canonicalStartup.time=time;++canonicalStartup.samples;}
 return canonicalStartup.samples>=3&&time-canonicalStartup.since>=.12;
}
bool canonicalPose(Vec3 root,double yaw,int pelvisIndex,bool armed){
 Vec3 origin{};Quat frameInverse{};Object* frameRoot{};if(!canonicalCaptureFrame(root,yaw,origin,frameInverse,frameRoot))return false;
 const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
 bool rebuild=restCount!=count;
 for(unsigned i=0;i<count&&!rebuild;i++)rebuild=rest[i].node!=nodes[i].node;
 if(rebuild){
  Rest retained[256]{};
  for(unsigned i=0;i<count;i++){
   retained[i]={nodes[i].node,rotate(frameInverse,position(nodes[i].base)-origin),frameInverse*runtime::rotation(nodes[i].base.rotation)};
   // Equipping a prop changes tree size. It must not recapture the walking
   // skeleton from the current native weapon animation.
   if(weaponBank.ready)for(unsigned j=0;j<restCount;j++)if(rest[j].node==nodes[i].node){retained[i]=rest[j];break;}
  }
  std::copy(retained,retained+count,rest);
  restCount=count;
 }
 // Native animation may evaluate for gameplay, but it does not supply the
 // displayed walking pose. Preserve its weapon upper body only when armed.
 // Native upper-body actions and the procedural pelvis must share one root
 // frame. Keeping the native NonAccum translation while replacing only Pelvis
 // separates the sibling branches by the native walk/attack root displacement.
 const Vec3 nativeRoot=position(nodes[0].base);
 const Vec3 canonicalRoot=root+rotate(heading,rest[0].position);
 const Quat rootDelta=heading*rest[0].rotation*inverse(runtime::rotation(nodes[0].base.rotation));
 for(unsigned i=0;i<count;i++)if(!armed||descendant(i,pelvisIndex)){
  auto& world=nodes[i].node->world;
  setPosition(world,root+rotate(heading,rest[i].position));
  world.rotation=rotated(world.rotation,heading*rest[i].rotation*inverse(runtime::rotation(world.rotation)));
 }else{
  auto& world=nodes[i].node->world;
  setPosition(world,canonicalRoot+rotate(rootDelta,position(nodes[i].base)-nativeRoot));
  world.rotation=rotated(nodes[i].base.rotation,rootDelta);
 }
 // A holstered weapon is parented to a hip/back socket, not the hand. Its
 // current attachment offset must survive canonicalization and reparenting.
 const int attached=find("Weapon"),rightHand=find("Bip01 R Hand");
 if(attached>=0&&nodes[attached].parent>=0&&(rightHand<0||!descendant(attached,rightHand))){
  const int parent=nodes[attached].parent;
  const Quat delta=runtime::rotation(nodes[parent].node->world.rotation)*inverse(runtime::rotation(nodes[parent].base.rotation));
  for(unsigned i=unsigned(attached);i<count;i++)if(descendant(i,attached)){
   auto& world=nodes[i].node->world;
   setPosition(world,position(nodes[parent].node->world)+rotate(delta,position(nodes[i].base)-position(nodes[parent].base)));
   world.rotation=rotated(nodes[i].base.rotation,delta);
  }
 }
 return true;
}
bool helperPoseFresh(ULONGLONG now,ULONGLONG sample){return sample&&now>=sample&&now-sample<=250;}
bool canonicalPoseForResponse(Vec3 root,double yaw,int pelvisIndex,bool armed){
 // After native actions/load, the next helper session has no pose yet. Do not
 // expose the fixed calibration pose while waiting for its first response.
 if(!received||latest.session!=session)return false;
 return canonicalPose(root,yaw,pelvisIndex,armed);
}
double headAimPitch=0,headAimWeight=0,headAimTime=-1;unsigned headAimSession=0;double headTraceTime=-1,hitTraceTime=-1;
void applyWeaponHead(const int* indices,double yaw,double time){
 // Enhanced Camera follows this native head frame. Independently replacing
 // its orientation with the third-person look target moves the camera away
 // from the gun's authored shoulder/aim frame.
 if(actorVisibleFirstPerson){headAimTime=-1;headAimWeight=0;return;}
 const bool looking=actorIsPlayer||(weapon_motion::gun(weaponFrame.type)&&(weaponFrame.mode==weapon_motion::Mode::aim||weaponFrame.mode==weapon_motion::Mode::fire));
 const double dt=headAimTime<0||headAimSession!=session||time<headAimTime?0:std::clamp(time-headAimTime,0.,.1);
 if(headAimSession!=session||time<headAimTime){headAimPitch=0;headAimWeight=0;}
 headAimTime=time;headAimSession=session;
 const double blendWeight=1-std::exp(-dt/.075);
 headAimWeight+=(double(looking)-headAimWeight)*blendWeight;
 headAimPitch+=(std::clamp(weaponFrame.pitch,-.85,.85)-headAimPitch)*blendWeight;
 if(headAimWeight<.0001)return;
 const Quat target=hit_response::look(yaw,headAimPitch);
 const Quat current=runtime::rotation(nodes[indices[4]].node->world.rotation);
 // Absolute look target avoids doubling the native aiming tilt or inheriting
 // a turned torso's roll. Rotate about the neck/head joints, never translate bones.
 transform(indices[4],blend(current,target,headAimWeight)*inverse(current));
 if(developmentCapture&&actorIsPlayer&&logPath[0]&&(time<headTraceTime||time-headTraceTime>.1)){
  static FILE* output=nullptr;if(!output){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"head-look-%lu.csv",GetCurrentProcessId());_wfopen_s(&output,path,L"w");if(output)fputs("time,yaw,camera_pitch,smoothed_pitch,weight,face_x,face_y,face_z\n",output);}}
  if(output){const auto face=rotate(runtime::rotation(nodes[indices[4]].node->world.rotation),{0,0,-1});fprintf(output,"%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",time,yaw,weaponFrame.pitch,headAimPitch,headAimWeight,face.x,face.y,face.z);fflush(output);}headTraceTime=time;
 }
}
hit_response::State bodyHits{};
// The enclosing Bip01 pass can still update transforms after NonAccum returns.
// Leave locomotion in its accepted stage and defer only NPC impacts until that
// parent pass has completed. Thread-local scope never defers another actor.
thread_local Object* deferredImpactParent=nullptr;
bool npcImpactPending=false,npcImpactNativeOverlay=false;unsigned npcLatePasses=0;
// Resolve within the engine's confirmed limb only. Reject distant candidate points.
impact::Region refineImpact(impact::Region broad,Vec3 point,const int* indices){
 const unsigned r=unsigned(broad);unsigned best=r;double distance=.45;
 const int slots[]={1,4,10,18,5,13,0,11,19,12,20,6,14,7,15,3,4};
 for(unsigned j=0;j<impact::regionCount;j++){
  const bool allowed=j==r||(r==0&&(j==6||j==15))||(r==1&&(j==15||j==16))||(r==2&&(j==7||j==9))||(r==3&&(j==8||j==10))||(r==4&&(j==11||j==13))||(r==5&&(j==12||j==14));
  if(!allowed||indices[slots[j]]<0)continue;
  const double d=length(point-position(nodes[indices[slots[j]]].node->world));
  if(d<distance){distance=d;best=j;}
 }
 // The face shares the head bone; a head hit uses the same head/neck response.
 return impact::Region(best);
}
void applyBodyHits(const int* indices,double yaw,double time,bool nativeOverlay=false){
 bodyHits.update(time);
 if(!actorIsPlayer&&deferredImpactParent&&count&&nodes[0].node->parent==deferredImpactParent){npcImpactPending=true;npcImpactNativeOverlay=nativeOverlay;return;}
 double activity=0;for(const auto& joint:bodyHits.joints)activity+=length(joint.value)+length(joint.velocity);
 if(developmentCapture&&activity>.0001&&logPath[0]&&(time<hitTraceTime||time-hitTraceTime>.033)){
  static FILE* output=nullptr;if(!output){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"body-impact-%lu.csv",GetCurrentProcessId());_wfopen_s(&output,path,L"w");if(output)fputs("actor,time,events,energy_events,chest_angle,head_angle,left_arm,right_arm,left_leg,right_leg,pelvis,left_forearm,right_forearm,left_hand,right_hand,left_calf,right_calf,left_foot,right_foot,neck,face,native_overlay\n",output);}}
  if(output){fprintf(output,"%08X,%.6f,%u,%u",actorFormId,time,bodyHits.events,bodyHits.energyEvents);for(const auto& joint:bodyHits.joints)fprintf(output,",%.6f",length(joint.value));fprintf(output,",%u\n",unsigned(nativeOverlay));fflush(output);}hitTraceTime=time;
 }

 const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
 const auto rotation=[&](unsigned r){return heading*rotationExp(bodyHits.joints[r].value)*inverse(heading);};
 Vec3 torso=bodyHits.joints[0].value;
 if(weaponFrame.drawn)for(unsigned r:{2u,3u,7u,8u,9u,10u})torso=torso+bodyHits.joints[r].value*.6;
 // Preserve world foot contacts when the pelvis and leg chain react.
 const Transform contacts[]={nodes[indices[7]].node->world,nodes[indices[15]].node->world};
 if(length(bodyHits.joints[6].value)>.000001){
  const Vec3 pivot=position(nodes[indices[0]].node->world);double weight=1;
  for(unsigned attempt=0;attempt<16;attempt++){
   const auto q=heading*rotationExp(bodyHits.joints[6].value*weight)*inverse(heading);bool fits=true;
   for(int leg:{5,13}){const auto h=position(nodes[indices[leg]].node->world),k=position(nodes[indices[leg+1]].node->world),f=position(nodes[indices[leg+2]].node->world);
    const double a=length(k-h),b=length(f-k),reach=length(f-(pivot+rotate(q,h-pivot)));
    if(reach>a+b-1e-5||reach<std::abs(a-b)+1e-5)fits=false;
   }
   if(fits){transform(indices[0],q);break;}weight*=.5;
  }
 }
 const double torsoSize=length(torso);if(torsoSize>.60)torso=torso*(.60/torsoSize);
 if(length(torso)>.000001)transform(indices[1],heading*rotationExp(torso)*inverse(heading));
 if(length(bodyHits.joints[1].value)>.000001)transform(indices[4],rotation(1));
 if(length(bodyHits.joints[15].value)>.000001)transform(indices[3],rotation(15));
 if(length(bodyHits.joints[16].value)>.000001)transform(indices[4],rotation(16));
 for(unsigned side=0;side<2;side++){
  if(!weaponFrame.drawn){transform(indices[side?19:11],rotation(7+side));transform(indices[side?20:12],rotation(9+side));}
  const int arm=side?18:10;if(!weaponFrame.drawn&&length(bodyHits.joints[side+2].value)>.000001)transform(indices[arm],rotation(side+2));
  const int leg=side?13:5;const auto foot=contacts[side];
  const Vec3 hip=position(nodes[indices[leg]].node->world),knee=position(nodes[indices[leg+1]].node->world),ankle=position(foot);
  const Vec3 legResponse=bodyHits.joints[side+4].value+bodyHits.joints[11+side].value+bodyHits.joints[13+side].value;
  if(length(legResponse)+length(bodyHits.joints[6].value)>.00000001){
   const Vec3 pole=hip+rotate(heading*rotationExp(legResponse)*inverse(heading),knee-hip);
   const auto solved=solveTwoBone({hip,ankle,pole,length(knee-hip),length(position(nodes[indices[leg+2]].node->world)-knee)});
   if(solved.status!=SolveStatus::invalid){
    aim(indices[leg],indices[leg+1],solved.joint-hip);
    aim(indices[leg+1],indices[leg+2],solved.end-position(nodes[indices[leg+1]].node->world));
    transform(indices[leg+2],runtime::rotation(foot.rotation)*inverse(runtime::rotation(nodes[indices[leg+2]].node->world.rotation)));
   }
  }
 }
}
bool preserveVisibleBodyLocals(){
#ifdef FPA_WEAPON_GAME_TRIAL
 return player_view::bodyEnabled();
#else
 return false;
#endif
}
void commitPose(bool preservePlayerLocals=preserveVisibleBodyLocals()){
 for(unsigned i=0;i<count;i++){
  auto& saved=nodes[i];auto& object=*saved.node;
  // NPC and Enhanced Camera scene passes can rebuild world matrices after
  // this skeleton callback. Keep the visible player's attachments and body
  // in the same pose even when a later pass consumes parent-local transforms.
  // Publish the same pose in parent-local space so those passes preserve it.
  // Restore the native locals before the next controller evaluation.
  if((!actorIsPlayer||preservePlayerLocals)&&object.parent&&valid(object.parent->world)&&valid(object.world)){
   const auto& parent=object.parent->world;const auto inv=inverse(runtime::rotation(parent.rotation));
   setPosition(object.local,rotate(inv,position(object.world)-position(parent))*(1./parent.scale));
   object.local.rotation=rotated(object.world.rotation,inv);
   saved.localWritten=true;saved.correctedLocal=object.local;
  }
  saved.corrected=object.world;
 }
 refreshCollectedBounds();
}
// Cross-controller rotation continuity lives in parent-local anatomical frames.
// Physical actor motion and bone scales are untouched; a bounded visual pelvis
// carry travels with the whole assembly. On ground,
// restore the already-solved ankle contacts after blending the leg rotations.
bool transitionLower(unsigned i){return (i>=5&&i<=8)||(i>=13&&i<=16);}
void finishPoseTransition(){
 transitionFinished=true;
 if(transitionSource==PoseSource::unsafe||!enabled||faulted||!count||!std::isfinite(transitionTime)){poseTransition={};return;}
 int index[21]{};Quat target[21]{};
 for(unsigned i=0;i<21;i++){
  index[i]=find(names[i]);if(index[i]<0){poseTransition={};return;}
  auto bone=nodes[index[i]].node;if(!bone->parent||!valid(bone->world)||!valid(bone->parent->world)){poseTransition={};return;}
  target[i]=inverse(runtime::rotation(bone->parent->world.rotation))*runtime::rotation(bone->world.rotation);
 }
 bool reset=!poseTransition.initialized||poseTransition.root!=nodes[0].node||transitionTime<poseTransition.time||transitionTime-poseTransition.time>.2||length(currentBodyViewPosition-poseTransition.actorPosition)>1.5;
 for(unsigned i=0;i<21&&!reset;i++)reset=poseTransition.bones[i]!=nodes[index[i]].node;
 const bool deferred=!reset&&transitionTime==poseTransition.time&&poseTransition.source!=transitionSource;
 const bool changed=!reset&&!deferred&&poseTransition.source!=transitionSource;
 Vec3 frameOrigin=currentBodyViewPosition;Quat frameInverse=inverse(Quat{std::cos(currentBodyViewYaw*.5),0,-std::sin(currentBodyViewYaw*.5),0});Object* frameRoot{};
 if(transitionSource!=PoseSource::proceduralGround&&!canonicalCaptureFrame(currentBodyViewPosition,currentBodyViewYaw,frameOrigin,frameInverse,frameRoot)){poseTransition={};return;}
 const auto frameRotation=inverse(frameInverse);const Vec3 targetPelvis=rotate(frameInverse,position(nodes[index[0]].node->world)-frameOrigin);
 Quat previousActual[21]{};for(unsigned i=0;i<21;i++)previousActual[i]=poseTransition.rotations[i].output;
 const double dt=reset?0:std::max(0.,transitionTime-poseTransition.time);
 if(reset){poseTransition={};poseTransition.initialized=true;poseTransition.root=nodes[0].node;}
 if(changed){
  poseTransition.elapsed=0;
  poseTransition.pelvisOffset={poseTransition.previousPelvis-targetPelvis,poseTransition.pelvisVelocity};poseTransition.pelvisDerivativePending=true;const auto n=length(poseTransition.pelvisOffset.value);if(n>.25)poseTransition.pelvisOffset.value=poseTransition.pelvisOffset.value*(.25/n);
  const auto now=GetTickCount64();if(now-poseTransition.logged>=150){char message[192];sprintf_s(message,"Pose transition: source=%u -> %u upper_protected=%u",unsigned(poseTransition.source),unsigned(transitionSource),unsigned(transitionProtectUpper));log(message);poseTransition.logged=now;}
 }else poseTransition.elapsed+=dt;

 if(!changed&&!reset&&dt>0){if(poseTransition.pelvisDerivativePending){auto velocity=(targetPelvis-poseTransition.previousTargetPelvis)*(1/dt);const auto speed=length(velocity);if(speed>6)velocity=velocity*(6/speed);poseTransition.pelvisOffset.velocity=poseTransition.pelvisOffset.velocity-velocity;poseTransition.pelvisDerivativePending=false;}spring(poseTransition.pelvisOffset,{},24.,std::min(dt,.1));}
 Vec3 contacts[2]{};Quat footRotation[2]{};
 for(unsigned k=0;k<2;k++){const int foot=index[k?15:7];contacts[k]=position(nodes[foot].node->world);footRotation[k]=runtime::rotation(nodes[foot].node->world.rotation);}
 Vec3 pelvisShift=rotate(frameRotation,deferred?poseTransition.previousPelvis-targetPelvis:poseTransition.pelvisOffset.value);
 const auto shiftLength=length(pelvisShift);if(shiftLength>.25)pelvisShift=pelvisShift*(.25/shiftLength);
 if(transitionSource==PoseSource::proceduralGround){
  for(unsigned attempt=0;attempt<12;attempt++){bool reachable=true;for(unsigned k=0;k<2;k++)if(transitionPlanted[k]){const int start=k?13:5;const auto hip=position(nodes[index[start]].node->world),knee=position(nodes[index[start+1]].node->world),foot=position(nodes[index[start+2]].node->world);const double a=length(knee-hip),b=length(foot-knee),d=length(contacts[k]-hip-pelvisShift);reachable=reachable&&d<=a+b+.00001&&d>=std::abs(a-b);}if(reachable)break;pelvisShift=pelvisShift*.5;}
 }
 if(!reset&&length(pelvisShift)>1e-8)transform(0,{},pelvisShift);
 for(unsigned i=0;i<21;i++){
  auto& inertia=poseTransition.rotations[i];const bool protectedBone=i==0||(transitionProtectUpper&&!transitionLower(i));
  Quat local=target[i];if(protectedBone)inertia={};
  else if(reset)local=inertialize(inertia,target[i],false,0,true,.24);
  else if(deferred)local=inertia.output;
  else if(changed)local=inertialize(inertia,target[i],true,std::clamp(dt,1e-6,.1),false,.24);
  else if(dt>0)local=inertialize(inertia,target[i],false,std::min(dt,.1),false,.24);
  else local=evaluateInertia(inertia,target[i]);
  if(!protectedBone){auto bone=nodes[index[i]].node;const auto parent=runtime::rotation(bone->parent->world.rotation);transform(index[i],parent*local*inverse(runtime::rotation(bone->world.rotation)));}
 }
 if(!reset){
  if(transitionSource==PoseSource::proceduralGround){
   for(unsigned k=0;k<2;k++)if(transitionPlanted[k]){
    const int start=k?13:5;auto at=[&](int i){return position(nodes[index[i]].node->world);};
    const auto hip=at(start),knee=at(start+1),ankle=at(start+2);
    const auto solved=solveTwoBone({hip,contacts[k],knee,length(knee-hip),length(ankle-knee)});
    if(solved.status!=SolveStatus::invalid){aim(index[start],index[start+1],solved.joint-hip);aim(index[start+1],index[start+2],solved.end-at(start+1));}
    transform(index[start+2],footRotation[k]*inverse(runtime::rotation(nodes[index[start+2]].node->world.rotation)));
   }
  }
 }
 if(deferred)return;
 for(unsigned i=0;i<21;i++){auto bone=nodes[index[i]].node;poseTransition.bones[i]=bone;auto& inertia=poseTransition.rotations[i];if(inertia.initialized){inertia.output=inverse(runtime::rotation(bone->parent->world.rotation))*runtime::rotation(bone->world.rotation);inertia.offset=rotationVector(inertia.output*inverse(target[i]));if(dt>0){inertia.angularVelocity=rotationVector(inertia.output*inverse(previousActual[i]))*(1/dt);const auto speed=length(inertia.angularVelocity);if(speed>20)inertia.angularVelocity=inertia.angularVelocity*(20/speed);}}}
 const auto actualPelvis=rotate(frameInverse,position(nodes[index[0]].node->world)-frameOrigin);if(dt>0){poseTransition.pelvisVelocity=(actualPelvis-poseTransition.previousPelvis)*(1/dt);const auto speed=length(poseTransition.pelvisVelocity);if(speed>6)poseTransition.pelvisVelocity=poseTransition.pelvisVelocity*(6/speed);}
 poseTransition.previousPelvis=actualPelvis;poseTransition.previousTargetPelvis=targetPelvis;
 poseTransition.source=transitionSource;poseTransition.time=transitionTime;poseTransition.actorPosition=currentBodyViewPosition;
}
// Match both segment directions, not only the first axis. This removes native
// upper-arm twist, aligns the elbow plane, and gives the shoulder real swing.
void aimChain(int start,int middle,int end,Vec3 first,Vec3 second){
 const Vec3 desiredSecond=second;
 aim(start,middle,first);
 const Vec3 axis=first*(1/std::max(length(first),1e-9));
 Vec3 current=position(nodes[end].node->world)-position(nodes[middle].node->world);
 current=current-axis*dot(current,axis);second=second-axis*dot(second,axis);
 if(length(current)>.0001&&length(second)>.0001){
  const Vec3 cross{current.y*second.z-current.z*second.y,current.z*second.x-current.x*second.z,current.x*second.y-current.y*second.x};
  const double angle=std::atan2(dot(axis,cross),dot(current,second));
  const double sine=std::sin(angle*.5);transform(start,{std::cos(angle*.5),axis.x*sine,axis.y*sine,axis.z*sine});
 }
 aim(middle,end,desiredSecond);
}
bool validResponse(const Response& response,unsigned expectedSession,unsigned sent,float time){
 if(response.magic!=magic||response.session!=expectedSession||response.sequence>sent||!std::isfinite(response.time)||!std::isfinite(response.yaw)||time-response.time<-.01f||time-response.time>.15f)return false;
 for(auto& p:response.points){Vec3 v{p[0],p[1],p[2]};if(!finite(v)||length(v)>3)return false;}
 return response.points[0][1]>.25f&&response.points[0][1]<1.8f;
}
unsigned lastBlockedGroup=~0u,lastBlockedSlot=~0u;void* lastBlockedForm=nullptr;
void* reportedForm=nullptr;int reportedOverlay=-1;
const char* eligibilityReason="startup";
bool nativeRifleAirborne=false,actorGrounded=true;
LandingGate landingGate{};
const char* previousMode="startup";
bool rejectAction(const char* reason){eligibilityReason=reason;return false;}
void reportMode(const char* reason){if(strcmp(previousMode,reason)){log(reason);previousMode=reason;}}
bool nearbyStepSupport(binding::Owner owner,double& supportHeight){
 if(!groundAvailable)return false;
 const float x=read<float>(owner.actor,0x2C),y=read<float>(owner.actor,0x30),z=read<float>(owner.actor,0x34);
 const auto support=nearbyLandingSupport(owner.cell,x,y,z);
 supportHeight=support.height;return support.found;
}
bool swimming(void* actor){
 // FOSE Actor layout distinguishes inWater (0x140) from isSwimming (0x141).
 // Wading sets the former while ordinary grounded locomotion still applies.
 // Verified in both YetAnotherFOSEExtender and ButcherPeteFOSE GameObjects.h.
 return read<unsigned char>(actor,0x141)!=0;
}
bool relaxedFists(void* proc, void* anim) {
    if (!call<bool>(proc,0x450) || call<bool>(proc,0x400)) return false;
    for (unsigned slot=0; slot<8; ++slot) {
        auto clip=read<void*>(anim,0xE0+slot*4);
        if (!clip || !read<unsigned>(clip,0x44)) continue;
        const unsigned group=read<unsigned short>(anim,0x4C+slot*2)&255;
        if (!(group==0 || weapon_motion::directionalMove(group) || (group>=17 && group<=22))) return false;
    }
    return true;
}
WeaponFrame inspectWeapon(void* actor,void* proc,void* anim){
 WeaponFrame out{};out.pitch=read<float>(actor,0x20);if(!std::isfinite(out.pitch))out.pitch=0;
 if(!weaponBank.ready)return out;
 auto entry=call<void*>(proc,0x148);if(!entry){out.fistCarry=relaxedFists(proc,anim);return out;}
 out.form=read<void*>(entry,8);if(!out.form||read<unsigned char>(out.form,4)!=0x28)return {};
 out.formId=read<unsigned>(out.form,0xC);
 out.type=read<unsigned char>(out.form,0xF4);if(out.type==0){out.fistCarry=relaxedFists(proc,anim);return out;}
 if(!weapon_motion::gun(out.type)&&!weapon_motion::melee(out.type))return out;
 out.reloadKind=read<unsigned char>(out.form,0x103);
 out.drawn=call<bool>(proc,0x450);out.aiming=call<bool>(proc,0x400);
 out.pitch=read<float>(actor,0x20);if(!std::isfinite(out.pitch))out.pitch=0;
 // Match the actual active action sequence first; layered aim clips must not
 // hide reload/equip state. Slot clocks, not actor time, drive action sampling.
 auto action=call<void*>(proc,0x3E4);int best=-1;
 for(unsigned slot=0;slot<8;slot++){
  auto clip=read<void*>(anim,0xE0+4*slot);if(!clip||!read<unsigned>(clip,0x44))continue;
  const unsigned group=read<unsigned short>(anim,0x4C+2*slot)&255;
  if(!weapon_motion::supportedAction(group)&&!(weapon_motion::melee(out.type)&&group>=139&&group<=141))continue;
  const int rank=clip==action?100:group>=142?50:group>=23&&group<=25?40:group>=26?30:10;
  if(rank<=best)continue;best=rank;out.group=group;
  out.phase=weapon_motion::phase(read<float>(clip,0x2C),read<float>(clip,0x30),read<float>(clip,0x3C));
 }
 out.mode=weapon_motion::mode(out.type,out.drawn||out.aiming,out.aiming,out.group);
 if(weapon_motion::melee(out.type)){out.mode=weapon_motion::meleeMode(out.drawn,out.aiming,out.group);return out;}
 out.capacity=read<unsigned char>(out.form,0xB0);
 if(read<unsigned>(proc,0x28)==0){auto ammo=call<void*>(proc,0x14C);if(ammo&&read<void*>(ammo,8)){const int rounds=read<int>(ammo,4);if(rounds>=0&&rounds<=int(std::max(1u,out.capacity)))out.loaded=rounds;}}
 auto& memory=weaponMemory;if(memory.form!=out.form){memory={};memory.form=out.form;}
 const bool newFire=out.mode==weapon_motion::Mode::fire&&(memory.mode!=out.mode||out.phase+.05<memory.phase);
 const bool consumed=out.loaded>=0&&memory.loaded>=0&&out.loaded<memory.loaded;
 if(out.mode==weapon_motion::Mode::fire){
  if(consumed)memory.lastShot=out.loaded==0;
  else if(newFire){const int before=std::max(memory.loaded,out.loaded);memory.lastShot=before>=0&&before<=1;}
 }
 if(out.mode==weapon_motion::Mode::reload&&memory.mode!=out.mode){const int before=memory.loaded>=0?memory.loaded:out.loaded;memory.emptyReload=before<=0;}
 out.lastShot=memory.lastShot;out.emptyReload=memory.emptyReload;
 memory.mode=out.mode;memory.loaded=out.loaded;memory.phase=out.phase;return out;
}
bool pipboyActive(void* anim){
 if(!anim)return false;
 for(unsigned slot=0;slot<8;slot++){
  auto clip=read<void*>(anim,0xE0+4*slot);if(!clip||!read<unsigned>(clip,0x44))continue;
  const auto group=read<unsigned short>(anim,0x4C+2*slot)&255;
  if(group==167||group==178)return true;
 }
 return false;
}
bool pipboyTransitionActive(void* interfaceManager){
 // Enhanced Camera 1.4a uses the same UI state for its Pip-Boy visibility
 // handoff. Nonzero includes opening/closing, not just the paused menu.
 return interfaceManager&&read<unsigned char>(interfaceManager,0x4BC)!=0;
}
bool nativeAirPoseRoute(unsigned controller,bool unsupported,bool active,unsigned group,bool nativeHistory,bool landingWindow){
 if(controller>2)return false;
 if(unsupported)return true;
 if(!active)return false;
 if(group==168)return true; // queued authored jump before controller becomes airborne
 return (nativeHistory||landingWindow)&&landingOrFallClip(group);
}
bool eligible(binding::Owner owner,float& time,bool& armed,bool& lowerOnly){
 lowerOnly=false;
 auto actor=owner.actor,proc=owner.process;if(!proc||owner.lifeState)return rejectAction("native: no process or dead");
 if(owner.isPlayer&&pipboyTransitionActive(*reinterpret_cast<void**>(0x1075B24)))return rejectAction("native: Pip-Boy UI handoff");
 bool visibleFirstBody=false;
#ifdef FPA_WEAPON_GAME_TRIAL
 visibleFirstBody=player_view::bodyEnabled();
#endif
 if(owner.isPlayer&&((!read<unsigned char>(actor,0x5A8)&&!visibleFirstBody)||read<unsigned char>(actor,0x5AB)))return rejectAction("native: first person or forced camera");
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<int*>(0x108D0A0))return rejectAction("native: menu or VATS");
 if(swimming(actor))return rejectAction("native: swimming");
 if(call<unsigned>(actor,0x214))return rejectAction("native: sitting or sleeping");
 if(call<unsigned>(proc,0x408))return rejectAction("native: knocked");
 auto cc=call<void*>(proc,0x288);if(!cc)return rejectAction("native: missing ground controller");
 const unsigned controller=read<unsigned>(cc,0x270);
 actorGrounded=controller==0;
 double supportHeight=std::numeric_limits<double>::quiet_NaN();
 const bool nearSupport=controller==0||nearbyStepSupport(owner,supportHeight);
 const bool supportedTransition=landingGate.update(GetTickCount64()*.001,read<float>(actor,0x34)/70.,controller,nearSupport,supportHeight);
 actorGrounded=controller==0||supportedTransition;
 const bool unsupportedAir=controller>2||controller==1||landingGate.flight||(controller!=0&&!supportedTransition);
 if(controller==0)lastGroundedTick=GetTickCount64();
 if(owner.isPlayer){auto mover=read<void*>(actor,0x184);if(!mover||read<unsigned>(mover,0)!=0xE1EE04||(read<unsigned>(mover,0x94)&0x400))return rejectAction("native: crouch or unsupported mover");}
 auto anim=call<void*>(proc,109*4);if(!anim)return rejectAction("native: missing animation data");
 // Opening/closing the Pip-Boy can precede MenuMode. It must not enter the
 // special-animation impact overlay, which would republish the menu arm pose.
 if(pipboyActive(anim)||(owner.isPlayer&&pipboyActive(read<void*>(actor,0x5EC))))return rejectAction("native: Pip-Boy transition");
 auto moveClip=read<void*>(anim,0xE4);
 const bool directional=moveClip&&read<unsigned>(moveClip,0x44)&&weapon_motion::directionalMove(read<unsigned short>(anim,0x4E)&255);
 // Verified native idle channels; +128 is replay history, never pending idle.
 const auto idle=native_idle::read(anim);
 auto special=read<void*>(anim,0xFC);
 lowerOnly=native_idle::movingUnderIdle(owner.isPlayer,actorGrounded&&!unsupportedAir,
     read<unsigned short>(anim,0x4E)&255,directional,idle,reinterpret_cast<std::uintptr_t>(special),
     read<unsigned short>(anim,0x5A)&255,special?read<unsigned>(special,0x44):0);
 if(native_idle::blocking(idle)&&!lowerOnly){
  if(!owner.isPlayer&&strcmp(previousMode,"native: scripted action")){
   unsigned active=0;unsigned groups[8]{};
   for(unsigned slot=0;slot<8;slot++){auto clip=read<void*>(anim,0xE0+slot*4);if(clip&&read<unsigned>(clip,0x44)){active|=1u<<slot;groups[slot]=read<unsigned short>(anim,0x4C+slot*2)&255;}}
   char message[320];sprintf_s(message,"NPC native action entry: controller=%u supported=%u flight=%u active_slots=%02X groups=%u/%u/%u/%u/%u/%u/%u/%u pendingIdle=%u",controller,unsigned(supportedTransition),unsigned(landingGate.flight),active,groups[0],groups[1],groups[2],groups[3],groups[4],groups[5],groups[6],groups[7],unsigned(idle.pending!=0));log(message);
  }
  return rejectAction("native: scripted action");
 }
 weaponFrame=inspectWeapon(actor,proc,anim);
 auto primary=read<void*>(anim,0xE4);unsigned primaryGroup=read<unsigned short>(anim,0x4E)&255;
 if(!primary||!read<unsigned>(primary,0x44)){primary=read<void*>(anim,0xE0);primaryGroup=read<unsigned short>(anim,0x4C)&255;}
 nativeRifleAirborne=nativeAirPoseRoute(controller,unsupportedAir,primary&&read<unsigned>(primary,0x44),primaryGroup,poseTransition.source==PoseSource::nativeAir,GetTickCount64()*.001<landingGate.landingUntil);
 if(unsupportedAir&&!nativeRifleAirborne)return rejectAction("native: airborne without nearby step support");
 if(!weaponFrame.form||!weapon_motion::gun(weaponFrame.type))weaponMemory={};
 // WEAP handGrip is byte 0x101 (the SDK's repeated 0x100 comments are stale).
 // Combat Shotgun requests 0xAD: the persistent HandGrip3 finger layer.
 const unsigned configuredGrip=weaponFrame.form&&weapon_motion::gun(weaponFrame.type)?read<unsigned char>(weaponFrame.form,0x101):255;
 for(unsigned slot=0;slot<8;slot++){
  auto clip=read<void*>(anim,0xE0+4*slot);if(!clip||!read<unsigned>(clip,0x44))continue;
  const auto group=read<unsigned short>(anim,0x4C+slot*2)&255;
  if(weapon_motion::residualNpcIdle(!owner.isPlayer,directional,slot,group))continue;
  if((supportedTransition||nativeRifleAirborne)&&(landingOrFallClip(group)||group==168))continue;
  const bool nativeMeleeAction=weapon_motion::melee(weaponFrame.type)&&(weapon_motion::supportedAction(group)||(group>=139&&group<=141));
  if(const auto reason=nativeMeleeAction?nullptr:weapon_motion::rejectedLayer(slot,group,weaponFrame.type,configuredGrip,weaponBank.ready)){
   // Include the exact blocker so an unrelated passive layer cannot silently
   // disable the complete procedural body again.

   if(group!=lastBlockedGroup||slot!=lastBlockedSlot||weaponFrame.form!=lastBlockedForm){
    char message[192];sprintf_s(message,"Animation eligibility blocked: slot=%u group=%u type=%u configuredGrip=%u",slot,group,weaponFrame.type,configuredGrip);log(message);
    lastBlockedGroup=group;lastBlockedSlot=slot;lastBlockedForm=weaponFrame.form;
   }
   return rejectAction(reason);
  }
 }
 time=read<float>(anim,0xD0);armed=call<bool>(proc,0x450)||call<bool>(proc,0x400);
 eligibilityReason=lowerOnly?"procedural: NPC locomotion with native upper idle":nativeRifleAirborne?"native: jump or landing continuity":read<unsigned char>(actor,0x140)?"procedural: wading locomotion":controller==0?"procedural: normal locomotion":"procedural: supported step transition";
 return std::isfinite(time);
}
terrain::Ground sampleGround(void* cell,Vec3 ankle,Vec3 toe,Vec3 root,int side){
 terrain::Ground result{};
 int rayIndex=0;for(const auto point:{ankle,toe}){
  float start[3]={float(point.x*70),float(-point.z*70),float((root.y+.45)*70)};
  float end[3]={start[0],start[1],float((root.y-.65)*70)};
  world_ground_query::Hit hit{};world_ground_query::Status status{};
  auto& ray=footRays[side][rayIndex++];ray={};ray.tick=GetTickCount64();
  ray.from={start[0]/70.,start[2]/70.,-start[1]/70.};ray.to={end[0]/70.,end[2]/70.,-end[1]/70.};
  ray.hit=world_ground_query::cast(cell,start,end,hit,&status);ray.status=int(status);
  if(ray.hit){ray.point={hit.point[0]/70.,hit.point[2]/70.,-hit.point[1]/70.};ray.normal={hit.normal[0],hit.normal[2],-hit.normal[1]};ray.layer=hit.layer;ray.support=hit.supportId;}
  ray.accepted=ray.hit&&hit.normal[2]>.65f&&std::isfinite(ray.point.y)&&std::abs(ray.point.y-root.y)<.65;
  if(ray.accepted){
   const double height=hit.point[2]/70.;if(std::isfinite(height)&&std::abs(height-root.y)<.65){result.height=result.hit?std::max(result.height,height):height;result.hit=true;}
  }
 }
 if(result.hit)terrainHits++;else terrainMisses++;return result;
}
TurnSteps playerTurnSteps{};
void traceContacts(float time,Vec3 root,double yaw,const int* indices,const Vec3* raw,const Vec3* adjusted,bool armed){
 if(!developmentCapture)return;
 if(!actorIsPlayer)return;
 if(time>=contactTraceTime&&time-contactTraceTime<.032f)return;contactTraceTime=time;
 if(!contactTrace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(!slash)return;
  swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"ground-feet-%lu.jsonl",GetCurrentProcessId());_wfopen_s(&contactTrace,path,L"w");}
 if(!contactTrace)return;
 auto vec=[&](Vec3 v){fprintf(contactTrace,"[%.7f,%.7f,%.7f]",v.x,v.y,v.z);};
 fprintf(contactTrace,"{\"schema\":1,\"units\":\"meters\",\"space\":\"world Y-up negative-Z-forward\",\"tick\":%llu,\"time\":%.6f,\"session\":%u,\"sequence\":%u,\"armed\":%s,\"yaw\":%.7f,\"root\":",GetTickCount64(),time,session,latest.sequence,armed?"true":"false",yaw);vec(root);
 FILETIME utc{};GetSystemTimeAsFileTime(&utc);ULARGE_INTEGER stamp{};stamp.LowPart=utc.dwLowDateTime;stamp.HighPart=utc.dwHighDateTime;
 fprintf(contactTrace,",\"utcMs\":%llu",(stamp.QuadPart/10000ULL)-11644473600000ULL);
 fprintf(contactTrace,",\"sourceContacts\":%u,\"turnStepWeight\":%.4f",(latest.flags>>3)&3u,playerTurnSteps.weight);
 fprintf(contactTrace,",\"pelvisOffset\":%.7f,\"feet\":[",terrainState.pelvisOffset);
 for(int side=0;side<2;side++){
  const auto& foot=terrainState.feet[side];fprintf(contactTrace,"%s{\"side\":\"%s\",\"stance\":%s,\"anchorHeight\":%.7f,\"surfaceHeight\":%.7f,\"offset\":%.7f,\"missingSeconds\":%.5f,\"anchorPosition\":",side?",":"",side?"right":"left",foot.stance?"true":"false",foot.anchor,foot.surface,terrainState.offsets[side],foot.missing);vec(foot.anchorPosition);
  fputs(",\"orientationNormal\":",contactTrace);vec(footSurfaceNormals[side]);
  fputs(",\"rays\":[",contactTrace);
  for(int j=0;j<2;j++){const auto& ray=footRays[side][j];fprintf(contactTrace,"%s{\"kind\":\"%s\",\"tick\":%llu,\"hit\":%s,\"accepted\":%s,\"status\":%d,\"layer\":%u,\"supportId\":%llu,\"from\":",j?",":"",j?"toe":"ankle",ray.tick,ray.hit?"true":"false",ray.accepted?"true":"false",ray.status,ray.layer,ray.support);vec(ray.from);fputs(",\"to\":",contactTrace);vec(ray.to);fputs(",\"point\":",contactTrace);vec(ray.point);fputs(",\"normal\":",contactTrace);vec(ray.normal);fputs("}",contactTrace);}
  fputs("]}",contactTrace);
 }
 fputs("],\"joints\":[",contactTrace);
 for(int i=0;i<21;i++){
  fprintf(contactTrace,"%s{\"name\":\"%s\",\"requested\":",i?",":"",names[i]);vec(raw[i]);fputs(",\"terrainTarget\":",contactTrace);vec(adjusted[i]);fputs(",\"actual\":",contactTrace);vec(position(nodes[indices[i]].node->world));
  const auto q=runtime::rotation(nodes[indices[i]].node->world.rotation);fprintf(contactTrace,",\"q\":[%.8f,%.8f,%.8f,%.8f]}",q.x,q.y,q.z,q.w);
 }
 fputs("]}\n",contactTrace);if(++contactTraceFrames%30==0)fflush(contactTrace);
}
bool measurePalm(int hand,int index,int middle,int little,Quat& wristToPalm){
 if(hand<0||index<0||middle<0||little<0)return false;
 const Vec3 origin=position(nodes[hand].base);
 Vec3 y=position(nodes[middle].base)-origin,x=position(nodes[index].base)-position(nodes[little].base);
 if(length(y)<.001)return false;y=y*(1/length(y));x=x-y*dot(x,y);if(length(x)<.001)return false;x=x*(1/length(x));
 Quat frame=swing({0,1,0},y);const Vec3 current=rotate(frame,{1,0,0});
 const Vec3 cross{current.y*x.z-current.z*x.y,current.z*x.x-current.x*x.z,current.x*x.y-current.y*x.x};
 const double angle=std::atan2(dot(y,cross),dot(current,x)),sine=std::sin(angle*.5);
 frame=Quat{std::cos(angle*.5),y.x*sine,y.y*sine,y.z*sine}*frame;
 wristToPalm=inverse(runtime::rotation(nodes[hand].base.rotation))*frame;return true;
}
bool readLocalWeaponGrip(FILE* file){
 char magicText[32]{};bool good=fscanf_s(file,"%31s",magicText,unsigned(sizeof(magicText)))==1&&!strcmp(magicText,"FPA_GRIP_1");
 weapon_motion::Grip grip{};weapon_motion::PartReference refs[weaponPartCount]{};
 auto v=[&](Vec3& p){return fscanf_s(file,"%lf %lf %lf",&p.x,&p.y,&p.z)==3&&finite(p)&&length(p)<3;};
 auto q=[&](Quat& p){if(fscanf_s(file,"%lf %lf %lf %lf",&p.x,&p.y,&p.z,&p.w)!=4)return false;const double n=p.x*p.x+p.y*p.y+p.z*p.z+p.w*p.w;return std::isfinite(n)&&std::abs(n-1)<.01;};
 good=good&&v(grip.rightFromShoulder)&&v(grip.leftFromRight)&&q(grip.wrist[0])&&q(grip.wrist[1])&&v(grip.leftFromShoulder)&&q(grip.wristToPalm[0])&&q(grip.wristToPalm[1]);
 for(unsigned i=0;i<weaponPartCount&&good;i++){int index=-1;good=fscanf_s(file,"%d",&index)==1&&v(refs[i].fromRight)&&q(refs[i].rotation);refs[i].valid=index>=0;}
 fclose(file);if(!good)return false;
 grip.valid=grip.palms=true;weaponGrip=grip;
 std::copy(std::begin(refs),std::end(refs),weaponPartReference);
 log("Weapon neutral grip loaded from local skeleton calibration");return true;
}
bool loadLocalWeaponGrip(){
 const auto form=read<unsigned>(weaponFrame.form,0xC);

 wchar_t path[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,path,MAX_PATH))return false;
 auto slash=wcsrchr(path,L'\\');if(!slash||size_t(slash-path)>MAX_PATH-100)return false;
 swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"Data\\FOSE\\Plugins\\mesquida-runtime\\grip-%08X.txt",form);
 FILE* file=nullptr;
 if(_wfopen_s(&file,path,L"r")||!file){
  swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"Data\\FOSE\\Plugins\\mesquida-runtime\\grip-family-%u-%u.txt",weaponFrame.type,weaponFrame.reloadKind);
  if(_wfopen_s(&file,path,L"r")||!file)return false;
 }
 return readLocalWeaponGrip(file);
}
void captureWeaponGrip(const int* indices,double yaw,double time){
 if(weaponFrame.form!=gripForm||gripSession!=session){gripForm=weaponFrame.form;gripSession=session;weaponGrip={};weaponFilter={};magazineContact={};magazineAcquired=-1;boltContact={};loaderContact={};loaderRelease={};cellMechanism={};fatManCycle={};loaderFingerCount=0;loaderWeight=0;loaderVisible=false;boltWeight=0;boltVisualStroke=0;boltCancelTime=-1;boltPreviousMode=weapon_motion::Mode::none;boltDelayedBegin=-1;boltLastPhase=0;boltFingerCount=0;magazineWeight=0;magazineTime=-1;contactFingerCount=0;gripCandidateTime=gripStableSince=-1;for(unsigned i=0;i<weaponPartCount;i++){weaponPartReference[i]={};weaponPartNodes[i]=nullptr;}}
 if(!weapon_motion::gun(weaponFrame.type))return;
 const bool localGrip=weaponGrip.valid||loadLocalWeaponGrip();
 if(!localGrip){
 if(!weaponFrame.drawn)return;
 // Fallout's ordinary pistol Aim is one-handed; AimIS supplies the support
 // contact. A relaxed hold must not calibrate that free hand as a gun socket.
 if(weapon_motion::sidearm(weaponFrame.type)&&weaponFrame.mode!=weapon_motion::Mode::aim){gripStableSince=-1;return;}
 if(weaponFrame.type==6&&(weaponFrame.reloadKind==0||weaponFrame.reloadKind==4)&&weaponFrame.mode!=weapon_motion::Mode::aim){gripStableSince=-1;return;}
 // A stable native hold provides only rig/prop calibration. Never capture a
 // reload or equip gesture as a permanent grip/stock offset.
 if((weaponFrame.mode!=weapon_motion::Mode::relaxed&&weaponFrame.mode!=weapon_motion::Mode::aim)||std::abs(weaponFrame.pitch)>.2){gripStableSince=-1;return;}
 if(time==gripCandidateTime)return;
 const Quat heading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
 const auto& right=nodes[indices[20]].base;const auto& left=nodes[indices[12]].base;
 const auto rightQ=runtime::rotation(right.rotation);
 weapon_motion::Grip candidate{};
 candidate.rightFromShoulder=rotate(inverse(heading),position(right)-position(nodes[indices[18]].base));
 candidate.leftFromShoulder=rotate(inverse(heading),position(left)-position(nodes[indices[10]].base));
 candidate.leftFromRight=rotate(inverse(rightQ),position(left)-position(right));
 candidate.wrist[0]=inverse(heading)*runtime::rotation(left.rotation);candidate.wrist[1]=inverse(heading)*rightQ;
 candidate.palms=measurePalm(indices[12],find("Bip01 L Finger1"),find("Bip01 L Finger2"),find("Bip01 L Finger4"),candidate.wristToPalm[0])&&measurePalm(indices[20],find("Bip01 R Finger1"),find("Bip01 R Finger2"),find("Bip01 R Finger4"),candidate.wristToPalm[1]);
 const auto delta=candidate.wrist[1]*inverse(gripCandidate.wrist[1]);
 const bool stable=gripStableSince>=0&&time>gripCandidateTime&&time-gripCandidateTime<.1&&length(candidate.rightFromShoulder-gripCandidate.rightFromShoulder)<.015&&length(candidate.leftFromRight-gripCandidate.leftFromRight)<.01&&std::abs(delta.w)>.999;
 if(!stable)gripStableSince=time;
 gripCandidate=candidate;gripCandidateTime=time;
 if(time-gripStableSince<.12)return;
 weaponGrip=candidate;
 weaponGrip.valid=true;log("Weapon grip calibrated from stable native hold; upper-body motion uses licensed bank");
 }
 const Quat partHeading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
 const char* candidates[weaponPartCount][20]={{"Weapon",nullptr},{"##Clip","##cmClip","##SMGClip","##G3Clip","##Magazine","##SRClip","##MinigunAmmo","##CSDrum","##swmCrane","##snBarrell","##MicroFusionCell","##LPSmallEnergyCell","##PPEnergyCell","##AlienPowerCell","##MSmallEnergyCell","##NifRound","##PLRBattery",nullptr},{"##Slide","##cmSlide","##G3Lever","##Bolt","##SRLever","##CSLever","##SpeedLoader","##mlBarrel","##FMHandle",nullptr},{"##MinigunAmmoLock","##CSChamberCover","##swmCylinder","##snCylinder","##LPSideLatch","##MBatteryBay","##mlLoader","##FMCradleSide","##PLRHarness",nullptr},{"##mlReloadCatch","##FMShuttle1",nullptr},{"##FMShuttle2",nullptr},{"##FMShuttle3",nullptr},{"##FMShuttle4",nullptr}};
 for(auto& part:weaponPartNodes)part=nullptr;
 for(unsigned role=0;role<weaponPartCount;role++)for(unsigned k=0;candidates[role][k];k++){
  const int index=find(candidates[role][k]);if(index<0)continue;
  const auto& part=nodes[index].base;weaponPartNodes[role]=nodes[index].node;
  if(!localGrip)weaponPartReference[role]={true,rotate(inverse(partHeading),position(part)-position(nodes[indices[20]].base)),inverse(partHeading)*runtime::rotation(part.rotation)};break;
 }
}
void carryHand(int index,Quat target){
 const Vec3 destination=position(nodes[index].node->world),origin=position(nodes[index].base);
 const Quat delta=target*inverse(runtime::rotation(nodes[index].base.rotation));
 for(unsigned j=unsigned(index);j<count;j++)if(descendant(j,index)){
  auto& world=nodes[j].node->world;world=nodes[j].base;
  setPosition(world,destination+rotate(delta,position(nodes[j].base)-origin));
  world.rotation=rotated(nodes[j].base.rotation,delta);
 }
}
void observeMagazineContact(const int* indices,const weapon_motion::Input& input){
 int partIndex=-1;for(unsigned i=0;i<count;i++)if(nodes[i].node==weaponPartNodes[1]){partIndex=int(i);break;}
 if(partIndex<0)return;
 const unsigned supportSide=weapon_motion::leftSupports(input)?0:1;
 const int loadingIndex=indices[supportSide?12:20],supportIndex=indices[supportSide?20:12];
 int weaponIndex=-1;for(unsigned i=0;i<count;i++)if(nodes[i].node==weaponPartNodes[0]){weaponIndex=int(i);break;}
 const auto& hand=nodes[loadingIndex].base;const auto& magazine=nodes[partIndex].base;const auto& right=nodes[supportIndex].base;
 const Quat q=runtime::rotation(magazine.rotation),rq=runtime::rotation(right.rotation);
 const Vec3 relative=rotate(inverse(q),position(hand)-position(magazine));
 const Vec3 inGrip=rotate(inverse(rq),position(magazine)-position(right));
 const Vec3 supportOffset=supportSide?Vec3{}:rotate(input.grip.wrist[1],input.grip.leftFromRight);
 const Vec3 home=rotate(inverse(input.grip.wrist[supportSide]),weaponPartReference[1].fromRight-supportOffset);
 bool visible=true;for(int ancestor=partIndex;ancestor>=0;ancestor=nodes[ancestor].parent)if(read<unsigned>(nodes[ancestor].node,0x30)&1){visible=false;break;}
 const bool candidate=visible&&input.mode==weapon_motion::Mode::reload&&length(relative)<.28&&length(inGrip-home)>.025&&!(read<unsigned>(nodes[partIndex].node,0x30)&1);
 if(!magazineContact.observe(relative,inverse(q)*runtime::rotation(hand.rotation),input.time,candidate))return;
 magazineAcquired=input.time;
 contactFingerCount=0;
 for(unsigned i=0;i<count&&contactFingerCount<24;i++)if(int(i)!=loadingIndex&&descendant(i,loadingIndex)&&nodes[i].parent>=0&&(weaponIndex<0||!descendant(i,weaponIndex))){
  const int parent=nodes[i].parent;const auto& p=nodes[parent].base;const auto pq=runtime::rotation(p.rotation);
  contactFingers[contactFingerCount++]={nodes[i].node,parent,rotate(inverse(pq),position(nodes[i].base)-position(p)),inverse(pq)*runtime::rotation(nodes[i].base.rotation)};
 }
}
void applyFingerContact(const FingerContact* fingers,unsigned fingerCount,double weight){
 if(weight<=0)return;
 for(unsigned f=0;f<fingerCount;f++){
  const auto& grip=fingers[f];int index=-1;
  for(unsigned i=0;i<count;i++)if(nodes[i].node==grip.node){index=int(i);break;}
  if(index<0||nodes[index].parent!=grip.parent)continue;
  auto& world=nodes[index].node->world;const auto& parent=nodes[grip.parent].node->world;
  const Quat pq=runtime::rotation(parent.rotation);
  const Quat live=inverse(runtime::rotation(nodes[grip.parent].base.rotation))*runtime::rotation(nodes[index].base.rotation);
  const Quat target=pq*blend(live,grip.rotation,weight);
  setPosition(world,position(parent)+rotate(pq,grip.local));world.rotation=rotated(world.rotation,target*inverse(runtime::rotation(world.rotation)));
 }
}
void observeBoltContact(const int* indices,const weapon_motion::Input& input){
 int partIndex=-1,weaponIndex=-1;
 for(unsigned i=0;i<count;i++){if(nodes[i].node==weaponPartNodes[2])partIndex=int(i);if(nodes[i].node==weaponPartNodes[0])weaponIndex=int(i);}
 if(partIndex<0)return;
 const int handIndex=indices[20];const auto& hand=nodes[handIndex].base;const auto& lever=nodes[partIndex].base;
 const Quat q=runtime::rotation(lever.rotation);const Vec3 relative=rotate(inverse(q),position(hand)-position(lever));
 bool visible=true;for(int i=partIndex;i>=0;i=nodes[i].parent)if(read<unsigned>(nodes[i].node,0x30)&1){visible=false;break;}
 const bool candidate=visible&&input.mode==weapon_motion::Mode::reload&&input.phase>.65&&length(relative)<.20;
 if(!boltContact.observe(relative,inverse(q)*runtime::rotation(hand.rotation),input.time,candidate))return;
 boltDelayedBegin=std::min(.90,input.phase+.05);
 boltFingerCount=0;
 for(unsigned i=0;i<count&&boltFingerCount<24;i++)if(int(i)!=handIndex&&descendant(i,handIndex)&&nodes[i].parent>=0&&(weaponIndex<0||!descendant(i,weaponIndex))){
  const int parent=nodes[i].parent;const auto& p=nodes[parent].base;const Quat pq=runtime::rotation(p.rotation);
  boltFingers[boltFingerCount++]={nodes[i].node,parent,rotate(inverse(pq),position(nodes[i].base)-position(p)),inverse(pq)*runtime::rotation(nodes[i].base.rotation)};
 }
}
void observeLoaderContact(const int* indices,const weapon_motion::Input& input){
 int partIndex=-1,weaponIndex=-1;
 for(unsigned i=0;i<count;i++){if(nodes[i].node==weaponPartNodes[2])partIndex=int(i);if(nodes[i].node==weaponPartNodes[0])weaponIndex=int(i);}
 if(partIndex<0)return;
 const int handIndex=indices[12];const auto& hand=nodes[handIndex].base;const auto& lever=nodes[partIndex].base;
 const Quat q=runtime::rotation(lever.rotation);const Vec3 relative=rotate(inverse(q),position(hand)-position(lever));
 bool visible=true;for(int i=partIndex;i>=0;i=nodes[i].parent)if(read<unsigned>(nodes[i].node,0x30)&1){visible=false;break;}
 loaderVisible=visible;
 const bool candidate=visible&&input.mode==weapon_motion::Mode::reload&&input.phase>.30&&length(relative)<.20;
 bool acquired=loaderContact.observe(relative,inverse(q)*runtime::rotation(hand.rotation),input.time,candidate);
 // The top-break loader's native track slips relative to the hand throughout
 // its short visible interval. Use its first visible grasp as a static seed,
 // then constrain the newly authored motion instead of following that slip.
 if(!acquired&&!loaderContact.valid&&weaponFrame.reloadKind==10&&candidate&&input.phase<.60){
  loaderContact.valid=true;loaderContact.offset=relative;loaderContact.wrist=inverse(q)*runtime::rotation(hand.rotation);loaderContact.time=input.time;acquired=true;
 }
 if(!acquired)return;
 loaderFingerCount=0;
 for(unsigned i=0;i<count&&loaderFingerCount<24;i++)if(int(i)!=handIndex&&descendant(i,handIndex)&&nodes[i].parent>=0&&(weaponIndex<0||!descendant(i,weaponIndex))){
  const int parent=nodes[i].parent;const auto& p=nodes[parent].base;const Quat pq=runtime::rotation(p.rotation);
  loaderFingers[loaderFingerCount++]={nodes[i].node,parent,rotate(inverse(pq),position(nodes[i].base)-position(p)),inverse(pq)*runtime::rotation(nodes[i].base.rotation)};
 }
}
// Long guns: the engine supplies each weapon's authored upper-body pose and
// attachment choreography. HOLD still owns pelvis and both legs.
bool nativeLongGun(){return weaponFrame.form&&weapon_motion::nativeLongGun(weaponFrame.type,weaponFrame.reloadKind);}
// Ground and airborne passes share weapon-family ownership. View mode is not
// an input: EC changes the camera, not the controller for the displayed body.
bool nativeGunBodyController(bool airborne){return nativeLongGun()&&(airborne||weaponFrame.drawn||weaponFrame.mode!=weapon_motion::Mode::none);}

weapon_motion::CarrySwayGain nativeCarrySwayGain{};
weapon_motion::Dynamics nativeRifleDynamics{};weapon_motion::HeldWeaponLoad nativeRifleWeight{};weapon_motion::NativeRifleRecoil nativeRifleRecoil{};weapon_motion::NativeRifleSway nativeRifleSway{};unsigned nativeRifleSession=0;void* nativeLongGunForm=nullptr;unsigned nativeLongGunType=0,nativeLongGunReload=0;
weapon_motion::NativeRifleLanding nativeRifleLanding{};
weapon_motion::MeleeWeight meleeWeight{};Vec3 pendingMeleeHit{};void* meleeForm=nullptr;
void applyWalkingMeleeGrip(const int* indices){
 // Preserve the accepted walking shoulder, elbow and wrist exactly. Only
 // native closed fingers and the attached prop follow that walking hand.
 meleeWeight={};pendingMeleeHit={};
 const auto hand=nodes[indices[20]].node->world;
 carryHand(indices[20],runtime::rotation(hand.rotation));
 nodes[indices[20]].node->world=hand;
}
void applyMeleeWeight(const int* indices,double yaw,double time,bool reset=false){
 using namespace weapon_motion;
 if(!weaponFrame.drawn||!melee(weaponFrame.type)){meleeWeight={};pendingMeleeHit={};return;}
 const bool twoHands=weaponFrame.type==2;
 Input input{};input.type=weaponFrame.type;input.mode=Mode::relaxed;input.contact=twoHands;
 input.heading={std::cos(yaw*.5),0,-std::sin(yaw*.5),0};Targets target{};
 for(unsigned side=0;side<2;side++){
  const int j=side?18:10;auto& arm=input.walk[side];
  arm.shoulder=position(nodes[indices[j]].node->world);arm.elbow=position(nodes[indices[j+1]].node->world);arm.hand=position(nodes[indices[j+2]].node->world);arm.wrist=runtime::rotation(nodes[indices[j+2]].node->world.rotation);
  target.hand[side]=arm.hand;target.pole[side]=arm.elbow;target.wrist[side]=arm.wrist;
 }
 const bool changed=meleeForm!=weaponFrame.form;meleeForm=weaponFrame.form;
 const auto response=meleeWeight.apply(position(nodes[indices[0]].node->world),target.hand[1],position(nodes[indices[7]].node->world),position(nodes[indices[15]].node->world),input.heading,time,twoHands,nativeRifleLanding.dip,pendingMeleeHit,reset||changed);pendingMeleeHit={};
 const auto pivot=target.hand[1];
 for(unsigned side=twoHands?0:1;side<2;side++){
  target.hand[side]=pivot+rotate(response.rotation,target.hand[side]-pivot)+response.offset;
  target.wrist[side]=response.rotation*target.wrist[side];
 }
 if(twoHands)constrain(target,input);
 for(unsigned side=twoHands?0:1;side<2;side++){
  const int j=side?18:10;const auto& arm=input.walk[side];
  const auto solution=solveTwoBone({arm.shoulder,target.hand[side],arm.elbow+response.offset*.5,length(arm.elbow-arm.shoulder),length(arm.hand-arm.elbow)});
  if(solution.status==SolveStatus::invalid)continue;
  aimChain(indices[j],indices[j+1],indices[j+2],solution.joint-arm.shoulder,solution.end-solution.joint);carryHand(indices[j+2],target.wrist[side]);
 }
 static FILE* trace=nullptr;static double traceTime=-1;
 if(developmentCapture&&actorIsPlayer&&logPath[0]&&(time<traceTime||time-traceTime>=.032)){
  if(!trace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"melee-weight-%lu.csv",GetCurrentProcessId());_wfopen_s(&trace,path,L"w");if(trace)fputs("time,type,mode,impacts,pitch,yaw,roll,shift_x,shift_y,shift_z,landing_dip,group,phase,aiming\n",trace);}}
  if(trace){fprintf(trace,"%.6f,%u,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%u,%.6f,%u\n",time,weaponFrame.type,unsigned(weaponFrame.mode),meleeWeight.impacts,meleeWeight.angles.x,meleeWeight.angles.y,meleeWeight.angles.z,response.offset.x,response.offset.y,response.offset.z,nativeRifleLanding.dip,weaponFrame.group,weaponFrame.phase,unsigned(weaponFrame.aiming));fflush(trace);}traceTime=time;
 }
}
// Historical camera-reference experiments are retained only by the review
// harness. Production body holding never reads hidden first-person poses.
#if defined(FPA_WEAPON_REVIEW) && !defined(FPA_WEAPON_GAME_TRIAL)
struct WeaponViewReference {Transform camera{},weapon{};void* root{};void* form{};ULONGLONG tick{};bool valid{};};
WeaponViewReference weaponViewReference{};
#endif
// Refreshed from the verified owner at the start of each serialized body pass.
Object* currentBodyViewRoot{};

#if defined(FPA_WEAPON_REVIEW) && !defined(FPA_WEAPON_GAME_TRIAL)
Object* viewNode(Object* node,const char* name,unsigned depth,unsigned& visited){
 if(!node||depth>48||++visited>256)return nullptr;
 if(node->name&&!strcmp(node->name,name))return node;
 if(!call<Object*>(node,12))return nullptr;
 const auto size=read<unsigned short>(node,0xA6);auto children=read<Object**>(node,0xA0);
 if(size>256||(!children&&size))return nullptr;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)if(auto found=viewNode(children[i],name,depth+1,visited))return found;
 return nullptr;
}
bool viewRelativeFrame(Object* node,Object* root,Transform& result){
 Object* chain[64]{};unsigned size=0;
 for(auto p=node;p!=root;p=p->parent){if(!p||size==64||!valid(p->local))return false;chain[size++]=p;}
 Vec3 p{};Quat q{};double scale=1;
 while(size){const auto& local=chain[--size]->local;p=p+rotate(q,position(local))*scale;q=q*runtime::rotation(local.rotation);scale*=local.scale;}
 result={};result.scale=float(scale);result.rotation.m[0][0]=result.rotation.m[1][1]=result.rotation.m[2][2]=1;
 result.rotation=rotated(result.rotation,q);setPosition(result,p);return valid(result);
}
bool makeWeaponViewReference(Object* root,Object* camera,Object* weapon,void* form,ULONGLONG tick,WeaponViewReference& result){
 result={};Transform cameraFrame{},weaponFrame{};
 if(!root||!camera||!weapon||!form||!viewRelativeFrame(camera,root,cameraFrame)||!viewRelativeFrame(weapon,root,weaponFrame))return false;
 if(cameraFrame.scale<.1f||weaponFrame.scale<.1f)return false;
 result={cameraFrame,weaponFrame,root,form,tick,true};return true;
}
// Both references are camera PARENT nodes (+X right,+Y up,-Z forward).
// The actual NiCamera child has an extra fixed local basis; do not apply it
// to only one side of this parent-node-to-parent-node mapping.
bool mapBodyWeaponView(const Transform& camera,const Transform& weapon,const WeaponViewReference& reference,weapon_motion::Targets& target){
 if(!reference.valid||!valid(camera)||!valid(weapon)||!valid(reference.camera)||!valid(reference.weapon))return false;
 if(camera.scale<.1f||weapon.scale<.1f||reference.camera.scale<.1f||reference.weapon.scale<.1f)return false;
 const Quat view=runtime::rotation(camera.rotation)*inverse(runtime::rotation(reference.camera.rotation));
 const Vec3 viewOffset=position(reference.weapon)-position(reference.camera);
 // Reject detached/uninitialized snapshots and remote scene roots.
 if(length(viewOffset)>1.5||length(viewOffset)<.03)return false;
 const Vec3 destination=position(camera)+rotate(view,viewOffset);
 if(length(destination-position(weapon))>1.2)return false;
 const Quat delta=view*runtime::rotation(reference.weapon.rotation)*inverse(runtime::rotation(weapon.rotation));
 for(unsigned side=0;side<2;side++){
  target.hand[side]=destination+rotate(delta,target.hand[side]-position(weapon));
  target.pole[side]=destination+rotate(delta,target.pole[side]-position(weapon));
  target.wrist[side]=delta*target.wrist[side];
 }
 return true;
}
#endif // Historical pose-reference helpers exist only in the review harness.
bool latestBodyCamera(fpa::enhanced_camera::CameraFrame& frame){
#ifdef FPA_WEAPON_GAME_TRIAL
 return fpa::enhanced_camera::latestView(frame);
#else
 return false;
#endif
}
bool (*bodyCameraProvider)(fpa::enhanced_camera::CameraFrame&)=latestBodyCamera;
bool bodyViewCamera(Transform& camera){
 fpa::enhanced_camera::CameraFrame frame{};
 if(!currentBodyViewRoot||!bodyCameraProvider(frame)||!frame.valid||frame.bodyRoot!=currentBodyViewRoot)return false;
 const auto now=GetTickCount64();
 if(now<frame.tick||now-frame.tick>100||!valid(currentBodyViewRoot->world)||!finite(frame.position)||!finite(frame.bodyPosition)||frame.bodyScale<.1||frame.scale<.1)return false;
 if(!finite(currentBodyViewPosition)||!finite(frame.actorPosition)||!std::isfinite(currentBodyViewYaw)||!std::isfinite(frame.actorYaw))return false;
 // EC temporarily displaces the rendered Scene Root. That is not gameplay
 // movement and must not be added a second time to the captured camera.
 const double turn=currentBodyViewYaw-frame.actorYaw;
 const Quat delta{std::cos(turn*.5),0,-std::sin(turn*.5),0};
 camera={};camera.scale=float(frame.scale);
 camera.rotation.m[0][0]=camera.rotation.m[1][1]=camera.rotation.m[2][2]=1;
 camera.rotation=rotated(camera.rotation,delta*frame.rotation);
 setPosition(camera,currentBodyViewPosition+rotate(delta,frame.position-frame.actorPosition));
 return valid(camera);
}
#if defined(FPA_WEAPON_REVIEW) && !defined(FPA_WEAPON_GAME_TRIAL)
bool alignBodyWeaponView(weapon_motion::Targets& target){
 if(!actorVisibleFirstPerson)return false;
 // Query the provider even before the first reference exists: it retries
 // installing after plugin load order settles, then publishes both snapshots.
 Transform camera{};if(!bodyViewCamera(camera))return false;
 if(!weaponViewReference.valid||weaponViewReference.form!=weaponFrame.form)return false;
 const auto now=GetTickCount64();if(now<weaponViewReference.tick||now-weaponViewReference.tick>100)return false;
#ifdef FPA_WEAPON_GAME_TRIAL
 auto player=*reinterpret_cast<void**>(0x107A104);
 if(!player||read<void*>(player,0x5F0)!=weaponViewReference.root)return false;
#endif
 const int weapon=find("Weapon");
 return weapon>=0&&mapBodyWeaponView(camera,nodes[weapon].node->world,weaponViewReference,target);
}
#endif
void applyNativeRifle(const int* indices,double yaw,double time,bool reset=false){
 using namespace weapon_motion;
 // Compact SMGs/shotguns share the two-hand reach constraint, despite WEAP type 3.
 Input in{};in.type=weaponFrame.type==3?6:weaponFrame.type;in.mode=weaponFrame.mode;in.phase=weaponFrame.phase;in.time=time;
 in.heading={std::cos(yaw*.5),0,-std::sin(yaw*.5),0};in.contact=true;
 Targets target{};
 for(unsigned side=0;side<2;side++){
  const int j=side?18:10;auto& arm=in.walk[side];
  arm.shoulder=position(nodes[indices[j]].node->world);arm.elbow=position(nodes[indices[j+1]].node->world);arm.hand=position(nodes[indices[j+2]].node->world);
  arm.wrist=runtime::rotation(nodes[indices[j+2]].node->world.rotation);
  target.hand[side]=arm.hand;target.pole[side]=arm.elbow;target.wrist[side]=arm.wrist;
 }
 const bool freeSupport=weaponFrame.type==3&&length(target.hand[0]-target.hand[1])>.32;
 // Body-native hands are the baseline in every view. Hidden first-person
 // animation and camera placement never become arm or gun pose targets.
 const auto native=target;
 const bool resetLoad=reset||nativeLongGunForm!=weaponFrame.form||nativeLongGunType!=weaponFrame.type||nativeLongGunReload!=weaponFrame.reloadKind;
 const bool resetWeight=resetLoad||nativeRifleSession!=session;
 nativeLongGunForm=weaponFrame.form;nativeLongGunType=weaponFrame.type;nativeLongGunReload=weaponFrame.reloadKind;
 auto response=longGunResponse(weaponFrame.type,weaponFrame.reloadKind);
 if(in.mode==Mode::relaxed)response.weight=longGunResponse(9,0).weight;
 Input inertia=in;if(inertia.mode==Mode::fire)inertia.mode=Mode::aim;
 nativeRifleDynamics.apply(target,inertia,resetWeight);
 const Vec3 weight=nativeRifleWeight.apply(currentBodyViewPosition,in.heading,in.mode,time,resetLoad,.032,weaponFrame.type,weaponFrame.pitch,actorGrounded,weaponFrame.type==3,3);
 const double sway=nativeRifleSway.apply(position(nodes[indices[0]].node->world),position(nodes[indices[7]].node->world),position(nodes[indices[15]].node->world),in.heading,in.mode,time,resetWeight)*nativeCarrySwayGain.apply(carrySwayScale(weaponFrame.type,weaponFrame.reloadKind,in.mode,weaponFrame.formId),time,resetWeight);
 const Vec3 recoil=nativeRifleRecoil.apply(in.mode,in.phase,time,resetWeight,weaponFrame.loaded)*response.recoil;
 nativeRifleSession=session;
 const bool supported=in.mode==Mode::relaxed||in.mode==Mode::aim||in.mode==Mode::fire;
 if(!supported)return; // Native reload, jam and attachment events stay exact.
 // Keep added motion small: native recoil is already present. Translate both
 // grips together, preserving the original gun/wrist rotation and grip span.
 Vec3 offset=(target.hand[1]-native.hand[1])*.18+weight+rotate(in.heading,{sway+recoil.y*.7,recoil.x*.12+(nativeRifleSway.dip+nativeRifleLanding.dip)*response.weight,recoil.z});
 target=native;
 const double pitch=nativeRifleWeight.pitch;
 const double muzzlePitch=pitch+recoil.x;
 // Roll is rotation about the gun's forward axis, separate from sideways
 // translation/yaw. Foot loading and turn lag bank the entire two-hand frame;
 // each shot adds its own spring-driven roll and a small upward lift.
 const double sideYaw=recoil.y-sway*.8+nativeRifleSway.turn*.35+nativeRifleWeight.yaw;
 const double rawRoll=sway*2.8+nativeRifleSway.turn*.20+nativeRifleRecoil.roll*response.recoil+nativeRifleWeight.roll;
 const double roll=std::clamp(rawRoll,-.15,.15);
 const Quat rock=in.heading*Quat{std::cos(sideYaw*.5),0,std::sin(sideYaw*.5),0}*Quat{std::cos(muzzlePitch*.5),std::sin(muzzlePitch*.5),0,0}*inverse(in.heading);
 // Use the two-hand grip line for roll, including when the rifle points down.
 // Rotating around the actor's forward axis instead swings a lowered stock.
 const Vec3 gripAxis=(native.hand[0]-native.hand[1])*(1/std::max(1e-6,length(native.hand[0]-native.hand[1])));
 const Quat gripRoll{std::cos(roll*.5),gripAxis.x*std::sin(roll*.5),gripAxis.y*std::sin(roll*.5),gripAxis.z*std::sin(roll*.5)};
 const Vec3 pivot=in.walk[1].shoulder;
 for(unsigned side=freeSupport?1:0;side<2;side++){
  target.hand[side]=pivot+rotate(rock,target.hand[side]-pivot)+offset;
  target.wrist[side]=rock*gripRoll*target.wrist[side];
 }
 // Keep the rear rifle envelope from moving farther into the torso than the
 // native pose. Samples are in the AR's right-hand frame; this is a bounded
 // stock-clearance proxy, not general mesh collision. Aimed recoil retains
 // 2 cm of rearward travel. Correct the shared frame before reach projection.
 const Vec3 chest=position(nodes[indices[2]].node->world);
 Vec3 stockShift{};
 const double rearAllowance=in.mode==Mode::relaxed?0:.020;
 if(weaponFrame.type==6&&weaponFrame.reloadKind==0)for(unsigned pass=0;pass<3;pass++)for(double x:{-.237,-.006})for(double y:{.003,.124})for(double z:{-.061,-.030}){
  const Vec3 sample{x,y,z};
  const Vec3 reference=native.hand[1]+rotate(native.wrist[1],sample);
  const Vec3 moved=target.hand[1]+rotate(target.wrist[1],sample)+stockShift;
  const Vec3 radial{reference.x-chest.x,0,reference.z-chest.z};
  const double radius=length(radial);if(radius<.05)continue;
  const Vec3 outward=radial*(1/radius);
  const Vec3 delta=reference-moved;
  const double intrusion=delta.x*outward.x+delta.z*outward.z-rearAllowance;
  if(intrusion>0)stockShift=stockShift+outward*intrusion;
  const double distance=length(stockShift);if(distance>.040)stockShift=stockShift*(.040/distance);
 }
 for(auto& hand:target.hand)hand=hand+stockShift;
 if(freeSupport){const auto& arm=in.walk[1];target.hand[1]=within(target.hand[1],arm.shoulder,(length(arm.elbow-arm.shoulder)+length(arm.hand-arm.elbow))*.995);}
 else constrain(target,in);
 for(unsigned side=freeSupport?1:0;side<2;side++){
  const int j=side?18:10;const auto& arm=in.walk[side];
  const Vec3 down=arm.shoulder+rotate(in.heading,{side?.13:-.13,-.30,0});
  const double gravity=in.mode==Mode::relaxed?.14:.08;
  const Vec3 pole=arm.elbow*(1-gravity)+down*gravity;
  const auto solution=solveTwoBone({arm.shoulder,target.hand[side],pole,length(arm.elbow-arm.shoulder),length(arm.hand-arm.elbow)});
  if(solution.status==SolveStatus::invalid)continue;
  aimChain(indices[j],indices[j+1],indices[j+2],solution.joint-arm.shoulder,solution.end-solution.joint);
  carryHand(indices[j+2],target.wrist[side]);
 }
 static FILE* viewTrace=nullptr;static double viewTraceTime=-1;
 if(developmentCapture&&actorVisibleFirstPerson&&logPath[0]&&(time<viewTraceTime||time-viewTraceTime>=.1)){
  if(!viewTrace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"body-weapon-view-%lu.csv",GetCurrentProcessId());_wfopen_s(&viewTrace,path,L"w");if(viewTrace)fputs("time,mode,camera_valid,camera_x,camera_y,camera_z,weapon_x,weapon_y,weapon_z\n",viewTrace);}}
  Transform camera{};const int gun=find("Weapon");
  const bool cameraValid=bodyViewCamera(camera);
  if(viewTrace&&gun>=0){const Vec3 c=cameraValid?position(camera):Vec3{},w=position(nodes[gun].node->world);fprintf(viewTrace,"%.6f,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",time,unsigned(in.mode),unsigned(cameraValid),c.x,c.y,c.z,w.x,w.y,w.z);fflush(viewTrace);}viewTraceTime=time;
 }
 static FILE* weightTrace=nullptr;static double lastWeightTrace=-1;
 if(developmentCapture&&actorIsPlayer&&logPath[0]&&(time<lastWeightTrace||time-lastWeightTrace>=.032)){
  if(!weightTrace){
   wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');
   if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"native-longgun-weight-%lu.csv",GetCurrentProcessId());_wfopen_s(&weightTrace,path,L"w");
    if(weightTrace)fputs("time,mode,phase,loaded,shots,weight_x,weight_y,weight_z,recoil_pitch,recoil_yaw,recoil_push,applied_x,applied_y,applied_z,body_vertical_speed,session,explicit_reset,step_dip,roll,sway,turn,stock_shift_x,stock_shift_y,stock_shift_z,recoil_response,fall_distance,impact_speed,landing_dip,landings,grounded,type,reload,load_pitch,load_yaw,load_roll\n",weightTrace);}
  }
  if(weightTrace){const Vec3 actual=position(nodes[indices[20]].node->world)-native.hand[1];
   fprintf(weightTrace,"%.6f,%u,%.6f,%d,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f",time,unsigned(in.mode),in.phase,weaponFrame.loaded,nativeRifleRecoil.shots,weight.x,weight.y,weight.z,recoil.x,recoil.y,recoil.z,actual.x,actual.y,actual.z,nativeRifleWeight.velocity.y);
   fprintf(weightTrace,",%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f",session,unsigned(resetWeight),nativeRifleSway.dip,roll,sway,nativeRifleSway.turn,stockShift.x,stockShift.y,stockShift.z,nativeRifleRecoil.response);
   fprintf(weightTrace,",%.6f,%.6f,%.6f,%u,%u,%u,%u,%.6f,%.6f,%.6f\n",nativeRifleLanding.airborne?nativeRifleLanding.distance:nativeRifleLanding.lastDistance,nativeRifleLanding.airborne?nativeRifleLanding.peakSpeed:nativeRifleLanding.lastImpact,nativeRifleLanding.dip,nativeRifleLanding.landings,unsigned(actorGrounded),weaponFrame.type,weaponFrame.reloadKind,nativeRifleWeight.pitch,nativeRifleWeight.yaw,nativeRifleWeight.roll);fflush(weightTrace);}
  lastWeightTrace=time;
 }
}
// Preserve local anatomy while easing the AR upper body back into HOLD.
// Never blend pelvis/legs, and never reuse a weapon offset across reparenting.
struct UpperReleasePose {Object* node{};Object* parent{};Vec3 p{};Quat q{};};
struct UpperReleaseState {UpperReleasePose previous[256]{},source[256]{};double time{-1},begin{-1};unsigned session{};bool native{};} upperRelease;
void applyUpperRelease(const int* indices,bool nativeRifle,bool otherNative,double time,bool reset=false){
 UpperReleasePose target[256]{};
 const bool cold=reset||upperRelease.session!=session||upperRelease.time<0||time<upperRelease.time||time-upperRelease.time>.2;
 if(cold){upperRelease={};upperRelease.session=session;}
 for(unsigned i=0;i<count;i++)if(descendant(i,indices[1])&&nodes[i].parent>=0){
  const auto& parent=nodes[nodes[i].parent];const auto& world=nodes[i].node->world;const auto pq=runtime::rotation(parent.node->world.rotation);
  target[i]={nodes[i].node,parent.node,rotate(inverse(pq),position(world)-position(parent.node->world)),inverse(pq)*runtime::rotation(world.rotation)};
 }
 if(!cold&&upperRelease.native&&!nativeRifle&&!otherNative){
  std::copy(std::begin(upperRelease.previous),std::end(upperRelease.previous),upperRelease.source);upperRelease.begin=time;
 }
 if(nativeRifle||otherNative)upperRelease.begin=-1;
 const double u=upperRelease.begin<0?1:std::clamp((time-upperRelease.begin)/.18,0.,1.);
 const double weight=u*u*u*(10+u*(-15+6*u));
 if(weight<1)for(unsigned i=0;i<count;i++)if(target[i].node){
  const auto& from=upperRelease.source[i];const auto& to=target[i];
  const bool match=from.node==to.node&&from.parent==to.parent;
  const auto& parent=nodes[nodes[i].parent].node->world;const Quat pq=runtime::rotation(parent.rotation);
  // Fixed child offsets keep bone lengths exact. Only the spine root's offset
  // is blended because native and procedural torso roots can differ slightly.
  const Vec3 local=(int(i)==indices[1]&&match)?from.p*(1-weight)+to.p*weight:to.p;
  const Quat q=pq*(match?blend(from.q,to.q,weight):to.q);auto& world=nodes[i].node->world;
  setPosition(world,position(parent)+rotate(pq,local));world.rotation=rotated(world.rotation,q*inverse(runtime::rotation(world.rotation)));
 }
 for(unsigned i=0;i<count;i++)if(target[i].node){
  const auto& parent=nodes[nodes[i].parent].node->world;const auto pq=runtime::rotation(parent.rotation);const auto& world=nodes[i].node->world;
  upperRelease.previous[i]={nodes[i].node,nodes[nodes[i].parent].node,rotate(inverse(pq),position(world)-position(parent)),inverse(pq)*runtime::rotation(world.rotation)};
 }
 upperRelease.native=nativeRifle;upperRelease.time=time;
}
weapon_motion::AttachmentSettle nativeRifleAttachment{};unsigned attachmentSession=0;
void settleNativeRifleAttachment(double time){
 if(!nativeLongGun()){nativeRifleAttachment={};return;}
 const int weapon=find("Weapon"),back=find("Bip01 Spine2");
 if(weapon<0||nodes[weapon].parent<0){nativeRifleAttachment={};return;}
 const int parent=nodes[weapon].parent;const auto& root=nodes[0].node->world;
 const auto& world=nodes[weapon].node->world;const Quat basis=runtime::rotation(root.rotation);
 const Vec3 positionBefore=position(world);const Quat rotationBefore=runtime::rotation(world.rotation);
 const auto result=nativeRifleAttachment.apply(rotate(inverse(basis),positionBefore-position(root)),inverse(basis)*rotationBefore,
  reinterpret_cast<std::uintptr_t>(nodes[parent].node),parent==back,time,attachmentSession!=session);
 attachmentSession=session;
 if(nativeRifleAttachment.begin<0)return;
 const Vec3 wanted=position(root)+rotate(basis,result.position);const Quat wantedRotation=basis*result.rotation;
 transform(weapon,wantedRotation*inverse(rotationBefore),wanted-positionBefore);
}
weapon_motion::HeldWeaponLoad pistolWeight{};
void* pistolLoadForm=nullptr;
weapon_motion::CarrySwayGain pistolCarrySwayGain{};
weapon_motion::NativeRifleSway pistolSway{};
weapon_motion::NativeRifleRecoil pistolRecoil{};
void applyPistolResponse(weapon_motion::Targets& target,const weapon_motion::Input& in,const int* indices,bool reset){
 using namespace weapon_motion;
 const auto hip=position(nodes[indices[0]].node->world);
 const bool resetLoad=pistolLoadForm!=weaponFrame.form;pistolLoadForm=weaponFrame.form;
 const auto weight=pistolWeight.apply(currentBodyViewPosition,in.heading,in.mode,in.time,resetLoad,0,weaponFrame.type,weaponFrame.pitch,actorGrounded,false,3);
 const double sway=pistolSway.apply(hip,position(nodes[indices[7]].node->world),position(nodes[indices[15]].node->world),in.heading,in.mode,in.time,reset)*pistolCarrySwayGain.apply(carrySwayScale(weaponFrame.type,weaponFrame.reloadKind,in.mode,weaponFrame.formId),in.time,reset||resetLoad);
 const auto recoil=pistolRecoil.apply(in.mode,in.phase,in.time,reset,in.loaded);
 if(in.mode!=Mode::relaxed&&in.mode!=Mode::aim&&in.mode!=Mode::fire)return;
 const bool carry=in.mode==Mode::relaxed;
 const double pitch=pistolWeight.pitch+recoil.x*1.15;
 const double yaw=recoil.y+pistolSway.turn*.25-sway*.6+pistolWeight.yaw;
 const double roll=std::clamp(sway*2.0+pistolRecoil.roll*2.4+pistolWeight.roll,-.18,.18);
 const Quat rotation=in.heading*Quat{std::cos(yaw*.5),0,std::sin(yaw*.5),0}*Quat{std::cos(pitch*.5),std::sin(pitch*.5),0,0}*Quat{std::cos(roll*.5),0,0,std::sin(roll*.5)}*inverse(in.heading);
 const Vec3 shift=weight+rotate(in.heading,{sway*.55+recoil.y*.25,pistolSway.dip*.65+nativeRifleLanding.dip*.7+recoil.x*.06,recoil.z*.7});
 const Vec3 pivot=target.hand[1];
 for(unsigned side=carry?1:0;side<2;side++){
  target.hand[side]=pivot+rotate(rotation,target.hand[side]-pivot)+shift;
  target.wrist[side]=rotation*target.wrist[side];
  target.pole[side]=target.pole[side]+shift*.5;
 }
 static FILE* trace=nullptr;static double traceTime=-1;
 if(developmentCapture&&actorIsPlayer&&logPath[0]&&(in.time<traceTime||in.time-traceTime>=.032)){
  if(!trace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"pistol-weight-%lu.csv",GetCurrentProcessId());_wfopen_s(&trace,path,L"w");if(trace)fputs("time,mode,loaded,shots,step_dip,roll,sway,landing_dip,fall_distance,impact_speed,landings,grounded,load_pitch,load_yaw,load_roll,load_x,load_y,load_z\n",trace);}}
  if(trace){fprintf(trace,"%.6f,%u,%d,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",in.time,unsigned(in.mode),in.loaded,pistolRecoil.shots,pistolSway.dip*.65,roll,sway*.55,nativeRifleLanding.dip*.7,nativeRifleLanding.lastDistance,nativeRifleLanding.lastImpact,nativeRifleLanding.landings,unsigned(actorGrounded),pistolWeight.pitch,pistolWeight.yaw,pistolWeight.roll,weight.x,weight.y,weight.z);fflush(trace);}traceTime=in.time;
 }
}
// Shoulder motion changes the arm base, not the gun target. Solve back to
// the saved wrists so the existing weapon layer remains the sole gun response.
weapon_support::State shoulderSupport{};void* shoulderSupportForm=nullptr;Object* shoulderSupportRoot=nullptr;
unsigned shoulderSupportShots=0;int shoulderSupportAmmo=-1;
void applyShoulderSupportPose(const int* indices,Quat heading,const weapon_support::Output& load){
 for(unsigned side=0;side<2;side++){
  const int c=indices[side?17:9],a=indices[side?18:10],b=indices[side?19:11],h=indices[side?20:12];
  const Vec3 pivot=position(nodes[c].node->world),shoulder=position(nodes[a].node->world),elbow=position(nodes[b].node->world),hand=position(nodes[h].node->world);
  const Quat wrist=runtime::rotation(nodes[h].node->world.rotation);
  const double upper=length(elbow-shoulder),lower=length(hand-elbow),drop=side?load.rightShoulderDrop:load.leftShoulderDrop;
  if(upper<.01||lower<.01)continue;
  // Keep this response in the shoulder branches. Rotating the spine would
  // move EC's head/camera even if its orientation were counter-rotated.
  const double bank=(side?-drop:drop)+load.spineRoll*.35;
  double fraction=1.;Quat q{};bool reachable=false;
  for(unsigned attempt=0;attempt<7;attempt++){
   const double pitch=load.spinePitch*fraction,roll=bank*fraction;
   q=heading*Quat{std::cos(pitch*.5),std::sin(pitch*.5),0,0}*Quat{std::cos(roll*.5),0,0,std::sin(roll*.5)}*inverse(heading);
   const Vec3 proposed=pivot+rotate(q,shoulder-pivot);
   const double distance=length(hand-proposed);
   if(distance<(upper+lower)*.995&&distance>std::abs(upper-lower)+.001){reachable=true;break;}
   fraction*=.5;
  }
  if(!reachable)continue;
  transform(c,q);
  const Vec3 moved=position(nodes[a].node->world);
  const auto solution=solveTwoBone({moved,hand,elbow,upper,lower});
  if(solution.status==SolveStatus::invalid){transform(c,inverse(q));continue;}
  aim(a,b,solution.joint-moved);aim(b,h,solution.end-position(nodes[b].node->world));
  transform(h,wrist*inverse(runtime::rotation(nodes[h].node->world.rotation)),hand-position(nodes[h].node->world));
 }
}
const ArmedStride& holsteredRunMotion(bool relaxedFists, unsigned id, double time, Vec3 root) {
    static ArmedStride movement;
    if (!relaxedFists) { movement = {}; return movement; }
    movement.update(id,nullptr,time,root,{},{});
    return movement;
}
void accentFistRun(const int* indices, Quat heading, double time, double weight, Vec3 travel) {
    static FistRunAccent accent;
    if(weight<=.001){accent={};return;}
    const auto pos=[&](int j){return position(nodes[indices[j]].node->world);};
    travel.y=0;
    const double speed=length(travel);
    const double lead=speed>.02 ? dot(pos(7)-pos(15),travel)*(1./speed) : 0.;
    accent.update(session,time,lead);
    const double lean=-.095*weight;
    const auto localTurn=[&](double pitch,double roll){
        return heading * Quat{std::cos(pitch*.5),std::sin(pitch*.5),0,0}
            * Quat{std::cos(roll*.5),0,0,std::sin(roll*.5)} * inverse(heading);
    };
    transform(indices[1],localTurn(lean*.65,0));
    transform(indices[2],localTurn(lean*.35,0));
    for(unsigned side=0;side<2;++side){
        const int arm=side?18:10;
        const Vec3 reach=rotate(inverse(heading),pos(arm+2)-pos(arm));
        const double phase=std::clamp((-reach.z-.12)/.32,-1.,1.);
        const double lift=std::clamp((pos(side?7:15).y-pos(side?15:7).y)/.18,-1.,1.);
        const double pitch=(.24*phase+.06*lift)*weight*accent.gain[side];
        const double roll=(side?1.:-1.)*(.055+.055*phase)*accent.gain[side]*weight;
        transform(indices[arm],localTurn(pitch,roll));
        transform(indices[arm+1],localTurn(.05*lift*weight,0));
    }
}
// Apply after the weapon and look targets so both grips follow one chest rotation.
void applyPlayerArmedStride(const int* indices, double yaw, double time) {
    if (!actorIsPlayer) return;
    static ArmedStride stride;
    if (!actorGrounded || (!weaponFrame.drawn || weaponFrame.aiming ||
        weaponFrame.mode != weapon_motion::Mode::relaxed ||
        !(weapon_motion::gun(weaponFrame.type) || weapon_motion::melee(weaponFrame.type)))) {
        stride = {};
        return;
    }
    const auto pos = [&](int joint) { return position(nodes[indices[joint]].node->world); };
    double bend = 0.;
    unsigned supports = 0;
    for (int hip : {5,13}) {
        if (!(latest.flags & (hip == 5 ? 8u : 16u))) continue;
        const double leg = length(pos(hip)-pos(hip+1)) + length(pos(hip+1)-pos(hip+2));
        if (leg < .1) continue;
        bend += std::clamp(1. - length(pos(hip)-pos(hip+2)) / leg, 0., .5);
        ++supports;
    }
    stride.update(session, weaponFrame.form, time, currentBodyViewPosition, pos(7), pos(15),
        supports ? bend/supports : -1.);
    const Quat heading{std::cos(yaw*.5), 0, -std::sin(yaw*.5), 0};
    if (std::abs(stride.swing) + std::abs(stride.lift) + std::abs(stride.nod) + std::abs(stride.chestY) < .0001) return;

    const double viewGain = actorVisibleFirstPerson ? .45 : 1.;
    const bool pistol = weapon_motion::sidearm(weaponFrame.type) && !nativeLongGun();
    const double twist = (pistol ? .075 : .13) * stride.swing * viewGain;
    const double bank = .045 * stride.lift * viewGain;
    const Quat chest = heading * Quat{std::cos(twist*.5), 0, std::sin(twist*.5), 0}
        * Quat{std::cos(bank*.5), 0, 0, std::sin(bank*.5)} * inverse(heading);
    transform(indices[1], chest, {0,stride.chestY*viewGain,0});
    // Let the neck carry part of the chest turn and nod about its own joint on each step.
    const double pitch = stride.nod * (actorVisibleFirstPerson ? .35 : 1.);
    const Quat nod = heading * Quat{std::cos(pitch*.5), std::sin(pitch*.5), 0, 0} * inverse(heading);
    transform(indices[3], nod * blend(Quat{}, inverse(chest), actorVisibleFirstPerson ? .75 : .50));
    for (int upper : {10,18}) {
        const Vec3 hand = pos(upper+2);
        const Vec3 axis = hand - pos(upper);
        const double reach = length(axis);
        if (reach < .04) continue;
        const double halfAngle = (upper == 10 ? 1. : -1.) * .07 * stride.swing;
        const Vec3 v = axis * (std::sin(halfAngle) / reach);
        const Quat swivel{std::cos(halfAngle), v.x, v.y, v.z};
        transform(indices[upper], swivel);
        // Swivelling about shoulder-to-wrist moves the elbow while preserving grip position.
        transform(indices[upper+2], inverse(swivel), hand - pos(upper+2));
    }
}
void applyWeaponSupport(const int* indices,double yaw,double time){
 weapon_support::Input in{};in.bodyPosition=currentBodyViewPosition;in.heading={std::cos(yaw*.5),0,-std::sin(yaw*.5),0};in.time=time;
 in.weaponType=weaponFrame.type;in.compact=weaponFrame.type==3&&weapon_motion::nativeLongGun(weaponFrame.type,weaponFrame.reloadKind);
 in.aiming=weaponFrame.aiming;in.grounded=actorGrounded;
 in.eligible=weapon_motion::gun(weaponFrame.type)&&weaponFrame.drawn&&(weaponFrame.mode==weapon_motion::Mode::relaxed||weaponFrame.mode==weapon_motion::Mode::aim||weaponFrame.mode==weapon_motion::Mode::fire);
 auto root=count?nodes[0].node:nullptr;in.reset=shoulderSupportForm!=weaponFrame.form||shoulderSupportRoot!=root;
 if(in.reset||!in.eligible){shoulderSupportShots=0;shoulderSupportAmmo=-1;}
 const bool firing=weaponFrame.mode==weapon_motion::Mode::fire||weaponFrame.mode==weapon_motion::Mode::aim;
 if(in.eligible&&firing&&weaponFrame.loaded>=0&&shoulderSupportAmmo>=0&&weaponFrame.loaded<shoulderSupportAmmo)shoulderSupportShots+=unsigned(std::min(4,shoulderSupportAmmo-weaponFrame.loaded));
 shoulderSupportAmmo=weaponFrame.loaded;shoulderSupportForm=weaponFrame.form;shoulderSupportRoot=root;in.shotCount=shoulderSupportShots;
 in.feet={position(nodes[indices[7]].node->world),position(nodes[indices[15]].node->world)};in.feetValid=true;
 const auto output=weapon_support::update(shoulderSupport,in);if(output.active)applyShoulderSupportPose(indices,in.heading,output);
 static FILE* trace=nullptr;static double traced=-1;
 if(developmentCapture&&actorIsPlayer&&logPath[0]&&(time<traced||time-traced>=.05)){
  if(!trace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"weapon-support-%lu.csv",GetCurrentProcessId());_wfopen_s(&trace,path,L"w");if(trace)fputs("time,type,aiming,speed,left_drop,right_drop,fore_aft,roll,shots\n",trace);}}
  if(trace){fprintf(trace,"%.6f,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%u\n",time,in.weaponType,unsigned(in.aiming),output.measuredSpeed,output.leftShoulderDrop,output.rightShoulderDrop,output.spinePitch,output.spineRoll,shoulderSupportShots);fflush(trace);}traced=time;
 }
}
// Native controllers write local transforms. World transforms may still contain
// our previous frame's correction when an aim layer partially updates the tree.
weapon_motion::PartTarget nativeLocalPart(Object* gun,Object* part){
 if(!gun||!part)return {};
 Vec3 p{};Quat q{};Object* current=part;
 for(unsigned depth=0;current&&current!=gun&&depth<48;depth++){
  bool known=false;for(unsigned i=0;i<count;i++)if(nodes[i].node==current){known=true;break;}
  if(!known||!valid(current->local))return {};
  const auto rotation=runtime::rotation(current->local.rotation);
  p=position(current->local)+rotate(rotation,p*current->local.scale);q=rotation*q;
  current=current->parent;
 }
 if(current!=gun||!valid(gun->world))return {};
 return {true,p*gun->world.scale,q};
}
void rebuildLocalChildren(int root){
 // A partially evaluated aim frame can leave the slide geometry stale too.
 // Rebuild its subtree from native locals after placing the slide joint.
 for(unsigned i=0;i<count;i++)if(int(i)!=root&&descendant(i,root)&&nodes[i].parent>=0){
  auto& object=*nodes[i].node;const auto& parent=nodes[nodes[i].parent].node->world;
  if(!valid(object.local)||!valid(parent))continue;
  setPosition(object.world,position(parent)+rotate(runtime::rotation(parent.rotation),position(object.local)*parent.scale));
  object.world.rotation=rotated(object.local.rotation,runtime::rotation(parent.rotation));
  object.world.scale=parent.scale*object.local.scale;
 }
}
weapon_motion::Arm proceduralWalkingArm(const int* indices,int start){
 weapon_motion::Arm arm{};
 arm.shoulder=position(nodes[indices[start]].node->world);
 arm.elbow=position(nodes[indices[start+1]].node->world);
 arm.hand=position(nodes[indices[start+2]].node->world);
 // The complete hand frame already followed canonicalization and arm IK.
 // Rebuilding it from the live native wrist mixes two different reference
 // poses and reintroduces native aim/idle wrist twists into relaxed carry.
 arm.wrist=runtime::rotation(nodes[indices[start+2]].node->world.rotation);
 return arm;
}
void preserveAirSidearmCarry(weapon_motion::Input& input,const int* indices){
 auto& carry=poseTransition.sidearmCarry;
 const bool relaxed=weapon_motion::sidearm(input.type)&&!nativeGunBodyController(true)&&input.mode==weapon_motion::Mode::relaxed;
 if(!relaxed){carry={};return;}
 auto& arm=input.walk[1];
 if(!nativeRifleAirborne&&transitionSource==PoseSource::proceduralGround){
  carry={};carry.root=count?nodes[0].node:nullptr;carry.form=weaponFrame.form;carry.session=session;carry.time=input.time;carry.valid=true;
  for(unsigned i=0;i<3;i++)carry.arm[i]=nodes[indices[18+i]].node;
  carry.relative.elbow=rotate(inverse(input.heading),arm.elbow-arm.shoulder);
  carry.relative.hand=rotate(inverse(input.heading),arm.hand-arm.shoulder);
  carry.relative.wrist=inverse(input.heading)*arm.wrist;return;
 }
 if(!nativeRifleAirborne)return;
 bool match=carry.valid&&count&&carry.root==nodes[0].node&&carry.form==weaponFrame.form&&carry.session==session&&input.time>=carry.time;
 for(unsigned i=0;i<3&&match;i++)match=carry.arm[i]==nodes[indices[18+i]].node;
 // A scaled/replaced limb must not inherit a previous actor's reach.
 match=match&&std::abs(length(carry.relative.elbow)-length(arm.elbow-arm.shoulder))<.005
  &&std::abs(length(carry.relative.hand-carry.relative.elbow)-length(arm.hand-arm.elbow))<.005;
 if(!match){carry={};return;}
 // Store the pre-weight grounded arm, not the previous weighted output:
 // freefall/recoil remain dynamic without accumulating the correction.
 arm.elbow=arm.shoulder+rotate(input.heading,carry.relative.elbow);
 arm.hand=arm.shoulder+rotate(input.heading,carry.relative.hand);
 arm.wrist=input.heading*carry.relative.wrist;
}
Vec3 locomotionTorsoAnatomy(Vec3 captured,unsigned flags){
 // 100STYLE supplies neutral-relative torso/neck directions. A captured
 // gun-ready crouch is animation, not anatomical curvature; multiplying it
 // into every source frame leaves a permanent hunch after holstering/switching.
 // Keep segment length; legacy CMU/native armed routes keep their own basis.
 return flags&128u?Vec3{0,length(captured),0}:captured;
}
bool neutralMeleeTorso(bool walking,bool nativeUpper,unsigned flags){return walking&&!nativeUpper&&(flags&128u)&&(flags&32u);}
Vec3 neutralMeleeShoulder(Vec3 captured,double side){
 // Keep the measured clavicle length and vertical slope, not the transverse
 // offset of whichever weapon happened to be held during calibration.
 return {side*std::sqrt(captured.x*captured.x+captured.z*captured.z),captured.y,0};
}
void alignMeleeChest(const int* indices,const Vec3* desired){
 const auto point=[&](int i){return position(nodes[indices[i]].node->world);};
 // Establish a geometric chest frame before the individual source segment
 // solves. Those later solves retain noncollinear spine/neck articulation.
 Vec3 up=desired[3]-desired[1],currentUp=point(3)-point(1);
 if(length(up)<.001||length(currentUp)<.001)return;up=up*(1/length(up));
 const Quat tilt=swing(currentUp,up);
 Vec3 from=rotate(tilt,point(17)-point(9)),to=desired[17]-desired[9];
 from=from-up*dot(from,up);to=to-up*dot(to,up);
 if(length(from)<.001||length(to)<.001)return;
 const Vec3 cross{from.y*to.z-from.z*to.y,from.z*to.x-from.x*to.z,from.x*to.y-from.y*to.x};
 const double angle=std::atan2(dot(up,cross),dot(from,to)),s=std::sin(angle*.5);
 const Quat head=runtime::rotation(nodes[indices[4]].node->world.rotation);
 transform(indices[1],Quat{std::cos(angle*.5),up.x*s,up.y*s,up.z*s}*tilt);
 // Head orientation already has its independent source/camera ownership.
 transform(indices[4],head*inverse(runtime::rotation(nodes[indices[4]].node->world.rotation)));
}
void applyWeapon(const int* indices,double yaw,double time){
 using namespace weapon_motion;
 // Preserve the actual 10mm slide's gun-local animation. Whole-gun recoil
 // must not be applied a second time as independent slide articulation.
 const PartTarget nativePistolSlide=weaponFrame.type==3&&weaponFrame.reloadKind==0
  ? nativeLocalPart(weaponPartNodes[0],weaponPartNodes[2]) : PartTarget{};
 Input input{};input.grip=weaponGrip;input.heading={std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
 input.mode=weaponFrame.mode;input.type=weaponFrame.type;input.phase=weaponFrame.phase;input.pitch=weaponFrame.pitch;input.time=time;
 input.loaded=weaponFrame.loaded;input.lastShot=weaponFrame.lastShot;input.emptyReload=weaponFrame.emptyReload;
 input.reloadKind=weaponFrame.reloadKind;input.bodyClearance=true;
 input.bodyCenter=(position(nodes[indices[1]].node->world)+position(nodes[indices[3]].node->world))*.5;
 for(unsigned s=0;s<2;s++){
  input.walk[s]=proceduralWalkingArm(indices,s?18:10);
 }
 preserveAirSidearmCarry(input,indices);
 const bool freeArms=input.mode==Mode::none||(input.mode==Mode::relaxed&&sidearm(input.type));
 const bool settled=weaponFilter.settled(time,input.mode);
 const auto handling=weapon_motion::profile(input.type,weaponFrame.reloadKind);
 input.rigidWeapon=input.mode!=Mode::reload;
 if(input.type==6&&(weaponFrame.reloadKind==0||weaponFrame.reloadKind==4)){
  input.shoulderClearance={0,0,-.06};
  // Use the rear portion of the fore-end instead of the far-forward native
  // support socket, leaving reach for stock clearance without raising the gun.
  input.grip.leftFromRight=input.grip.leftFromRight*.80;
 }
 if(input.type==5&&weaponFrame.reloadKind==3){input.shoulderClearance={0,0,-.08};input.grip.leftFromRight=input.grip.leftFromRight*.85;}
 const auto& bank=weaponMotionBank(input.type,weaponFrame.reloadKind);
 if(handling.family==Family::revolver)input.reloadDrop=.20;
 input.hasReloadAnchor=handling.mechanical&&weaponPartReference[1].valid&&(bank.propMask&2);input.reloadAnchor=weaponPartReference[1].fromRight;
 const bool missileLauncher=handling.mechanical&&input.type==9&&weaponFrame.reloadKind==4;
 const bool fatLauncher=handling.mechanical&&input.type==9&&weaponFrame.reloadKind==0;
 const double launchExtension=fatLauncher?fatManCycle.apply(input):0;
 if(!fatLauncher)fatManCycle={};
 const bool plasmaRifle=handling.mechanical&&input.type==6&&weaponFrame.reloadKind==1;
 const bool gatlingLaser=handling.mechanical&&input.type==8&&weaponFrame.reloadKind==2;
 input.leftSupportReload=gatlingLaser;
 const bool authoredCell=gatlingLaser||plasmaRifle||fatLauncher||missileLauncher||handling.mechanical&&input.type==4&&(weaponFrame.reloadKind==5||weaponFrame.reloadKind==7||weaponFrame.reloadKind==8||weaponFrame.reloadKind==9);
 const bool hingedEnergy=plasmaRifle||fatLauncher||missileLauncher||handling.mechanical&&input.type==4&&(weaponFrame.reloadKind==5||weaponFrame.reloadKind==8);
 if(authoredCell){input.reloadDrop=.12;input.rigidWeapon=true;cellMechanism.apply(bank,input,magazineWeight);input.contact=cellMechanism.canceling;}else cellMechanism={};
 if(authoredCell&&weaponFrame.reloadKind==8){input.cellLatchAxis={0,1,0};input.cellLatchAngle=.70926;input.cellLatchShift={-.025,0,-.045};}
 if(missileLauncher){input.cellLatchAxis={0,-1,0};input.cellLatchAngle=1.574;input.cellWithdraw={0,0,-.32};input.cellLower=.18;input.reloadDrop=.08;}
 if(fatLauncher){input.cellLatchAxis={0,0,-1};input.cellLatchAngle=.81556;input.cellWithdraw={0,.05,.18};input.cellLower=.10;input.cellFollowsLatch=false;input.reloadDrop=.26;}
 if(plasmaRifle){input.cellLatchAxis={-1,0,0};input.cellLatchAngle=1.57079632679;input.reloadDrop=.12;}
 if(gatlingLaser){input.supportDuringCancel=cellMechanism.canceling;input.cellWithdraw={-.18,0,0};input.cellLower=.14;}
 const bool magazineMechanics=handling.mechanical&&handling.family!=Family::revolver;
 if(handling.family==Family::revolver&&weaponPartReference[3].valid)input.reloadAnchor=weaponPartReference[3].fromRight;
 if(magazineMechanics)observeMagazineContact(indices,input);
 const bool sniper=handling.mechanical&&input.type==6&&weaponFrame.reloadKind==2;
 if(input.mode!=Mode::reload||input.phase+.1<boltLastPhase)boltDelayedBegin=-1;
 boltLastPhase=input.phase;
 if(sniper)observeBoltContact(indices,input);
 const bool revolver=handling.mechanical&&handling.family==Family::revolver;
 if(revolver)observeLoaderContact(indices,input);
 if(!revolver||input.mode!=Mode::reload)loaderRelease={};
 if(sniper&&input.mode==Mode::reload)input.boltCycleBegin=!boltContact.valid?1:boltDelayedBegin;
 const bool newSession=weaponSession!=session;
 auto target=weaponFilter.apply(targets(bank,input),input,newSession);
 if(!sidearm(input.type))weaponDynamics.apply(target,input,newSession);
 weaponSession=session;
 if(fatLauncher){target.primaryFrame=true;target.primaryPosition=target.hand[1];target.primaryRotation=target.wrist[1];}
 if(freeArms&&settled&&!cellMechanism.canceling){
  if(input.mode==Mode::none){weaponFilter={};return;}
  // Start relaxed carry from the accepted walking arms; secondary motion
  // affects only the gun arm. The free arm stays on the walking controller.
  for(unsigned side=0;side<2;side++){target.hand[side]=input.walk[side].hand;target.wrist[side]=input.walk[side].wrist;target.pole[side]=input.walk[side].elbow;}
 }
 if(sidearm(input.type))applyPistolResponse(target,input,indices,newSession);
 else if(input.mode==Mode::relaxed||input.mode==Mode::aim||input.mode==Mode::fire){for(auto& hand:target.hand)hand.y+=nativeRifleLanding.dip;}
 constrain(target,input);
 bodyClearance(target,input,bank,weaponPartReference[0]);
 const double dt=magazineTime<0||time<magazineTime?0:std::min(.1,time-magazineTime);
 if(time<magazineTime)magazineAcquired=-1;
 const double firstContact=authoredCell&&magazineAcquired>=0?smooth((time-magazineAcquired)/.16):1;
 const double contactEntry=smooth((time-weaponFilter.transitionTime)/.12)*firstContact;
 const double cellContact=input.mode==Mode::reload?smooth((input.phase-bank.magazineDeparture+.08)/.08)*(1-smooth((input.phase-bank.magazineReturn-.02)/.12)):0;
 const double wanted=cellMechanism.canceling?cellMechanism.contact():(magazineMechanics&&magazineContact.valid?(authoredCell?cellContact:sourceContact(bank,input))*contactEntry:0);
 if(magazineTime<0||time<magazineTime)magazineWeight=0;
 magazineWeight+=(wanted-magazineWeight)*(1-std::exp(-dt/.035));magazineTime=time;magazineError=0;
 if(magazineContact.valid&&magazineWeight>.001){
  const auto prop=authoredCell?energyCellPath(bank,input,target,weaponPartReference[0],weaponPartReference[3],weaponPartReference[1]):weapon_motion::part(bank,input,target,weapon_motion::magazine,weaponPartReference[1]);
  if(prop.valid){
   const Vec3 contact=prop.position+rotate(prop.rotation,magazineContact.offset);
   const unsigned loadingSide=leftSupports(input)?1:0;
   target.hand[loadingSide]=target.hand[loadingSide]*(1-magazineWeight)+contact*magazineWeight;
   target.wrist[loadingSide]=blend(target.wrist[loadingSide],prop.rotation*magazineContact.wrist,magazineWeight);
   input.contact=true;constrain(target,input);
  }
 }
 const double boltBegin=input.boltCycleBegin>=0?input.boltCycleBegin:std::clamp(bank.magazineReturn+.04,.68,.80);
 const double boltPhase=boltBegin<1?(input.phase-boltBegin)/(1-boltBegin):-1;
 const double boltWanted=sniper&&boltContact.valid&&input.mode==Mode::reload?smooth((boltPhase+.25)/.25)*(1-smooth((boltPhase-.60)/.30)):0;
 if(dt==0){boltWeight=0;boltVisualStroke=0;boltCancelTime=-1;}
 if(input.mode!=Mode::reload&&boltPreviousMode==Mode::reload){boltCancelTime=time;boltCancelWeight=boltWeight;boltCancelStroke=boltVisualStroke;}
 if(input.mode==Mode::reload)boltCancelTime=-1;
 boltPreviousMode=input.mode;
  const double boltDecay=input.mode==Mode::reload?.020:.080;
 boltWeight+=(boltWanted-boltWeight)*(1-std::exp(-dt/boltDecay));boltError=0;
 if(sniper){
  if(input.mode==Mode::reload||input.mode==Mode::fire)boltVisualStroke=sniperBoltStroke(bank,input);
  else boltVisualStroke*=std::exp(-dt/.080);
  if(boltCancelTime>=0&&input.mode!=Mode::reload){
   const double release=1-smooth((time-boltCancelTime)/.20);
   boltWeight=boltCancelWeight*release;
   if(input.mode!=Mode::fire)boltVisualStroke=boltCancelStroke*release;
  }
  input.boltStrokeOverride=boltVisualStroke;
 }
 if(sniper&&boltWeight>.001){
  target.primaryFrame=true;target.primaryPosition=target.hand[1];target.primaryRotation=target.wrist[1];
  const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);
  const auto lever=slider(gun,weaponPartReference[0],weaponPartReference[2],{-.10*sniperBoltStroke(bank,input),0,0});
  if(lever.valid){
   const Vec3 held=target.primaryPosition+rotate(target.primaryRotation,input.grip.leftFromRight);
   target.hand[0]=target.hand[0]*(1-boltWeight)+held*boltWeight;
   target.wrist[0]=blend(target.wrist[0],target.primaryRotation*inverse(input.grip.wrist[1])*input.grip.wrist[0],boltWeight);
   const Vec3 socket=lever.position+rotate(lever.rotation,boltContact.offset);
   target.hand[1]=target.hand[1]*(1-boltWeight)+socket*boltWeight;
   target.wrist[1]=blend(target.wrist[1],lever.rotation*boltContact.wrist,boltWeight);
   input.contact=true;constrain(target,input);
  }
 }
 loaderWeight=loaderError=0;
 if(revolver&&loaderContact.valid&&input.mode==Mode::reload){
  const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);const bool topBreak=weaponFrame.reloadKind==10;
  const auto opened=hingeAngle(gun,weaponPartReference[0],weaponPartReference[1],topBreak?Vec3{0,-1,0}:Vec3{-1,0,0},(topBreak?.8592987106:1.152475127)*revolverOpening(input));
  const auto path=loaderPath(input,target,opened,weaponPartReference[1],weaponPartReference[3],weaponPartReference[2],loaderContact,topBreak);
  if(path.pose.valid){
   const double ready=smooth((time-loaderContact.time)/.12);loaderWeight=path.control*ready;
   const Vec3 hand=path.pose.position+rotate(path.pose.rotation,loaderContact.offset);
   target.hand[0]=target.hand[0]*(1-ready)+hand*ready;
   target.wrist[0]=blend(target.wrist[0],path.pose.rotation*loaderContact.wrist,ready);
   relaxLoaderWrist(target,input,loaderWeight);
   if(input.grip.palms){
    const Vec3 fingers=rotate(target.wrist[0]*input.grip.wristToPalm[0],{0,1,0});
    const Vec3 aligned=target.hand[0]-fingers*length(input.walk[0].hand-input.walk[0].elbow);
    // A top-break loader is a pinched grasp, not an extended palm.
    // Preserve the relaxed bend plane rather than lifting the elbow above
    // the shoulder merely to straighten the wrist.
    const double palmPoleWeight=loaderWeight*(topBreak?.35:1.);
    target.pole[0]=target.pole[0]*(1-palmPoleWeight)+aligned*palmPoleWeight;
   }
   input.contact=loaderWeight>.001;constrain(target,input);
  }
 }
 if(fatLauncher&&weaponPartReference[2].valid){
  const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);
  const auto handle=slider(gun,weaponPartReference[0],weaponPartReference[2],{0,0,-.223*latchOpen(bank,input)});
  if(handle.valid){
   // The trigger hand stays on the actual handle while the weapon frame is
   // supported independently; its neutral socket is measured on this model.
   const auto& rest=weaponPartReference[2];
   target.hand[1]=handle.position-rotate(handle.rotation*inverse(rest.rotation),rest.fromRight);
   target.wrist[1]=handle.rotation*inverse(rest.rotation)*input.grip.wrist[1];
   input.contact=true;constrain(target,input);
  }
 }
 double error=0;
 for(unsigned s=0;s<2;s++){
  if(s==0&&freeArms&&settled&&!cellMechanism.canceling)continue;
  const int start=s?18:10;const auto& arm=input.walk[s];
  const auto solution=solveTwoBone({arm.shoulder,target.hand[s],target.pole[s],length(arm.elbow-arm.shoulder),length(arm.hand-arm.elbow)});
  if(solution.status==SolveStatus::invalid)continue;
  aimChain(indices[start],indices[start+1],indices[start+2],solution.joint-arm.shoulder,solution.end-solution.joint);
  error=std::max(error,length(position(nodes[indices[start+2]].node->world)-target.hand[s]));
  carryHand(indices[start+2],target.wrist[s]);
 }
 for(unsigned side=0;side<2;side++){
  const int start=side?18:10;
  target.hand[side]=position(nodes[indices[start+2]].node->world);
  target.pole[side]=position(nodes[indices[start+1]].node->world);
  target.wrist[side]=runtime::rotation(nodes[indices[start+2]].node->world.rotation);
 }
 weaponFilter.rememberApplied(target,input);
 applyFingerContact(contactFingers,contactFingerCount,magazineWeight);
 applyFingerContact(boltFingers,boltFingerCount,boltWeight);
 if(revolver){const double releasePhase=weaponFrame.reloadKind==10?.735:.84;applyFingerContact(loaderFingers,loaderFingerCount,loaderVisible?smooth((time-loaderContact.time)/.12)*(1-smooth((input.phase-releasePhase)/.06)):0);}
 int liveWeapon=-1;for(unsigned i=0;i<count;i++)if(nodes[i].node==weaponPartNodes[0]){liveWeapon=int(i);break;}
 if(liveWeapon>=0&&descendant(liveWeapon,indices[20])&&input.mode!=Mode::none){
  // Native gameplay events and visibility remain authoritative. The new
  // recording drives visible mechanical motion in the same frame as the hands.
  target.hand[0]=position(nodes[indices[12]].node->world);
  target.hand[1]=position(nodes[indices[20]].node->world);
  // Parent parts must move first; a side-latch owns its cell subtree.
  unsigned roleOrder[weaponPartCount]={0,1,2,3,4,5,6,7};
  const auto depth=[&](unsigned role){int n=-1;for(unsigned j=0;j<count;j++)if(nodes[j].node==weaponPartNodes[role])n=int(j);unsigned result=0;while(n>=0&&result<count){result++;n=nodes[n].parent;}return result;};
  std::stable_sort(roleOrder,roleOrder+weaponPartCount,[&](unsigned a,unsigned b){return depth(a)<depth(b);});
  for(unsigned role:roleOrder){
   if(role>0&&!handling.mechanical)continue;
   if(handling.family==Family::revolver&&role==3)continue;
   int index=-1;for(unsigned j=0;j<count;j++)if(nodes[j].node==weaponPartNodes[role]){index=int(j);break;}
   if(index<0)continue;auto desired=weapon_motion::part(bank,input,target,weapon_motion::weapon+role,weaponPartReference[role]);
   if(authoredCell&&role==1)desired=energyCellPath(bank,input,target,weaponPartReference[0],weaponPartReference[3],weaponPartReference[1]);
   if(hingedEnergy&&role==3){
    const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);
    desired=energyLatch(bank,input,gun,weaponPartReference[0],weaponPartReference[3]);
   }
   if(missileLauncher&&(role==2||role==4)){
    const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);
    const auto loader=energyLatch(bank,input,gun,weaponPartReference[0],weaponPartReference[3]);
    desired=slider(loader,weaponPartReference[3],weaponPartReference[role],{0,0,(role==2?.14:.073)*latchOpen(bank,input)});
   }
   if(fatLauncher&&(role==2||role>=4)){
    const auto gun=part(bank,input,target,weapon,weaponPartReference[0]);
    // Nested shuttle offsets are cumulative in weapon space; parent-first
    // application then writes each absolute result exactly once.
    const double travel=role==2?-.223:.109*double(role-3);
    desired=slider(gun,weaponPartReference[0],weaponPartReference[role],{0,0,travel*(role==2?latchOpen(bank,input):launchExtension)});
   }
   if(role==1&&handling.family==Family::revolver){
    const auto gun=weapon_motion::part(bank,input,target,weapon_motion::weapon,weaponPartReference[0]);
    const bool topBreak=weaponFrame.reloadKind==10;
    desired=weapon_motion::hingeAngle(gun,weaponPartReference[0],weaponPartReference[1],topBreak?Vec3{0,-1,0}:Vec3{-1,0,0},(topBreak?.8592987106:1.152475127)*revolverOpening(input));
   }
   if(role==2&&revolver&&loaderContact.valid&&input.mode==Mode::reload){
    const Quat rotation=target.wrist[0]*inverse(loaderContact.wrist);
    desired={true,target.hand[0]-rotate(rotation,loaderContact.offset),rotation};
    desired=loaderRelease.apply(desired,time,input.phase,weaponFrame.reloadKind==10?.735:.84);

   }
   if(role==2&&input.type==6&&weaponFrame.reloadKind==2){
    const auto gun=weapon_motion::part(bank,input,target,weapon_motion::weapon,weaponPartReference[0]);
    desired=weapon_motion::slider(gun,weaponPartReference[0],weaponPartReference[2],{-.10*weapon_motion::sniperBoltStroke(bank,input),0,0});
   }
   if((role==2||role==3)&&input.type==5&&weaponFrame.reloadKind==3){
    const auto gun=weapon_motion::part(bank,input,target,weapon_motion::weapon,weaponPartReference[0]);
    // CSLever runs along +X; the chamber cover is fixed geometry on this model.
    const double travel=role==2?.073*weapon_motion::drumBoltStroke(bank,input):0;
    desired=weapon_motion::slider(gun,weaponPartReference[0],weaponPartReference[role],{travel,0,0});
   }
   if(role==3&&input.type==8&&weaponFrame.reloadKind==4){
    const auto gun=weapon_motion::part(bank,input,target,weapon_motion::weapon,weaponPartReference[0]);
    desired=weapon_motion::hinge(bank,input,gun,weaponPartReference[0],weaponPartReference[3],{0,0,1},1.5707963267948966);
   }
   if(role==2&&nativePistolSlide.valid){
    const auto gun=weapon_motion::part(bank,input,target,weapon_motion::weapon,weaponPartReference[0]);
    if(gun.valid)desired={true,gun.position+rotate(gun.rotation,nativePistolSlide.position),gun.rotation*nativePistolSlide.rotation};
   }
   if(!desired.valid)continue;
   transform(index,desired.rotation*inverse(runtime::rotation(nodes[index].node->world.rotation)),desired.position-position(nodes[index].node->world));
   if(role==2&&nativePistolSlide.valid)rebuildLocalChildren(index);
   if(role==2&&revolver&&loaderContact.valid&&!loaderRelease.released){const auto& actual=nodes[index].node->world;loaderError=length(position(nodes[indices[12]].node->world)-(position(actual)+rotate(runtime::rotation(actual.rotation),loaderContact.offset)));}
   if(role==2&&boltContact.valid)boltError=length(position(nodes[indices[20]].node->world)-(desired.position+rotate(desired.rotation,boltContact.offset)));
   if(role==1&&magazineContact.valid)magazineError=length(position(nodes[indices[leftSupports(input)?20:12]].node->world)-(desired.position+rotate(desired.rotation,magazineContact.offset)));
  }
 }
 if(developmentCapture&&actorIsPlayer&&(time-weaponTraceTime>=.032||time<weaponTraceTime)){
  if(!weaponTrace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"weapon-motion-%lu.csv",GetCurrentProcessId());_wfopen_s(&weaponTrace,path,L"w");if(weaponTrace)fputs("time,type,group,mode,phase,pitch,endpoint_error,left_x,left_y,left_z,right_x,right_y,right_z,magazine_weight,magazine_error,bolt_weight,bolt_error,bolt_calibrated,independent_weapon_frame,loader_weight,loader_error,loader_calibrated,loader_released\n",weaponTrace);}}
  if(weaponTrace){fprintf(weaponTrace,"%.6f,%u,%u,%u,%.6f,%.6f,%.6f",time,weaponFrame.type,weaponFrame.group,unsigned(weaponFrame.mode),weaponFrame.phase,weaponFrame.pitch,error);for(int hand:{12,20}){const auto p=position(nodes[indices[hand]].node->world);fprintf(weaponTrace,",%.6f,%.6f,%.6f",p.x,p.y,p.z);}fprintf(weaponTrace,",%.6f,%.6f,%.6f,%.6f,%u,%u,%.6f,%.6f,%u,%u\n",magazineWeight,magazineError,boltWeight,boltError,unsigned(boltContact.valid),unsigned(target.primaryFrame),loaderWeight,loaderError,unsigned(loaderContact.valid),unsigned(loaderRelease.released));fflush(weaponTrace);}weaponTraceTime=time;
 }
}
void traceNpcPose(float time,Vec3 root,float yaw,bool parentComplete=false){
 if(!developmentCapture)return;
 if(deferredImpactParent&&count&&nodes[0].node->parent==deferredImpactParent)return;
 const bool reacting=length(bodyHits.joints[0].value)>.002||length(bodyHits.joints[1].value)>.002;
 if(actorIsPlayer||GetTickCount64()-npcPoseTraceTick<(reacting?33u:500u))return;npcPoseTraceTick=GetTickCount64();
 static FILE* output=nullptr;
 if(!output&&logPath[0]){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"npc-poses-%lu.jsonl",GetCurrentProcessId());_wfopen_s(&output,path,L"w");}}
 if(!output)return;
 fprintf(output,"{\"stage\":\"%s\",\"actor\":%u,\"tick\":%llu,\"time\":%.6f,\"yaw\":%.6f,\"grip\":%s,\"previousLocalMatches\":%u,\"previousLocalCount\":%u,\"bones\":[",parentComplete?"parent_complete":"skeleton",actorFormId,npcPoseTraceTick,time,yaw,weaponGrip.valid?"true":"false",previousNpcLocalMatches,previousNpcLocalCount);
 for(unsigned i=0;i<count;i++){
  const auto p=position(nodes[i].node->world)-root,b=position(nodes[i].base)-root;const auto q=runtime::rotation(nodes[i].node->world.rotation);
  // Names originate from the scene; avoid unescaped strings in diagnostics.
  fprintf(output,"%s{\"id\":%u,\"parent\":%d,\"p\":[%.7f,%.7f,%.7f],\"q\":[%.8f,%.8f,%.8f,%.8f],\"native\":[%.7f,%.7f,%.7f]}",i?",":"",i,nodes[i].parent,p.x,p.y,p.z,q.x,q.y,q.z,q.w,b.x,b.y,b.z);
 }
 fputs("]}\n",output);fflush(output);
}
void setVisibleFirstPerson(bool visible){
 if(actorVisibleFirstPerson!=visible){
  // Body weapon controllers are view-independent. Preserve their ongoing
  // hold/recoil/filter state; only camera-owned head aiming changes authority.
  headAimTime=-1;headAimWeight=0;
 }
 actorVisibleFirstPerson=visible;
}
void after(Object* node,binding::Owner owner){
 transitionSource=PoseSource::unsafe;transitionTime=-1;transitionFinished=false;transitionPlanted[0]=transitionPlanted[1]=false;
 currentBodyViewRoot=static_cast<Object*>(owner.loadedRoot);currentBoundRoot=currentBodyViewRoot;
 bool visibleFirstPerson=false;
#ifdef FPA_WEAPON_GAME_TRIAL
 // EC temporarily sets 5A8 while updating the body. Its own view-selection
 // code (1.4a RVAs 2A26/3197) reads the stable requested-camera byte at 5AA.
 visibleFirstPerson=owner.isPlayer&&player_view::bodyEnabled()&&!read<unsigned char>(owner.actor,0x5AA);
#endif
 setVisibleFirstPerson(visibleFirstPerson);
 DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
 const bool key=foreground==GetCurrentProcessId()&&(GetAsyncKeyState(VK_F8)&0x8000);
 if(owner.isPlayer&&key&&!lastF8){enabled=!enabled;resetPending=true;if(enabled)invalidateCanonical();log(enabled?"F8 enabled":"F8 disabled");}if(owner.isPlayer)lastF8=key;
#ifdef FPA_WEAPON_GAME_TRIAL
 if(owner.isPlayer){movement::setEnabled(enabled&&!faulted);player_view::setEnabled(enabled&&!faulted);}
#endif
 float time=0;bool armed=false;
 if(faulted||!enabled){bodyHits={};headAimTime=-1;reportMode("disabled: F8 or adapter fault");resetPending=true;return;}
 bool lowerOnly=false;
 const bool locomotionEligible=eligible(owner,time,armed,lowerOnly);
 const bool nativeImpactOnly=!locomotionEligible&&hit_response::nativeAction(eligibilityReason);
 if(!locomotionEligible){
  resetPending=true;headAimTime=-1;
  if(!nativeImpactOnly){reportMode(eligibilityReason);bodyHits={};return;}
  auto animation=call<void*>(owner.process,109*4);
  if(!animation){bodyHits={};return;}
  time=read<float>(animation,0xD0);if(!std::isfinite(time)){bodyHits={};return;}
  weaponFrame=inspectWeapon(owner.actor,owner.process,animation);
  nativeRifleAirborne=false;
 }
 if(!collect(node,-1,0)){count=0;resetPending=true;return;}
 int indices[21];for(unsigned i=0;i<21;i++){indices[i]=find(names[i]);if(indices[i]<0){count=0;resetPending=true;return;}}
 // The live attachment is also evidence of a drawn gun. Some process states
 // report WeaponOut false even while the shotgun is attached to the hand.
 const int heldWeapon=find("Weapon");
 reconcileWeaponAttachment(heldWeapon>=0&&descendant(heldWeapon,indices[20]));
 auto at=[&](int i){return position(nodes[indices[i]].node->world);};
 for(int i:{5,13})if(nodes[indices[i+1]].parent!=indices[i]||nodes[indices[i+2]].parent!=indices[i+1]){resetPending=true;return;}
 Vec3 root{read<float>(owner.actor,0x2C)/70.,read<float>(owner.actor,0x34)/70.,-read<float>(owner.actor,0x30)/70.};
 float yaw=read<float>(owner.actor,0x28);if(!finite(root)||!std::isfinite(yaw))return;
 currentBodyViewPosition=root;currentBodyViewYaw=yaw;
 // A same-address skeleton can survive loading another save. A new helper
 // session alone does not invalidate the anatomical frame captured from it.
 if(lastTime>=0&&time<lastTime)invalidateCanonical();
 if(locomotionEligible){transitionSource=nativeRifleAirborne?PoseSource::nativeAir:PoseSource::nativeWait;transitionTime=time;transitionProtectUpper=lowerOnly||armed||weaponFrame.drawn||actorVisibleFirstPerson;}
 if(locomotionEligible&&!nativeRifleAirborne&&!canonicalReady(time,root,yaw,indices)){
  reportMode("native: settling initial skeleton calibration");finishPoseTransition();commitPose();return;
 }
 reportMode(eligibilityReason);
 if(weapon_motion::gun(weaponFrame.type)||weapon_motion::melee(weaponFrame.type))nativeRifleLanding.apply(root.y,actorGrounded,time);
 else nativeRifleLanding={};
const double impactClock=double(GetTickCount64())*.001;
#ifdef FPA_WEAPON_GAME_TRIAL
 bodyHits.update(impactClock);
 fpa::hit_events::Event hit{};
 while(fpa::hit_events::take(owner.actor,read<unsigned>(owner.actor,0xC),hit)){
  if(hit.meleeStrike&&weapon_motion::melee(weaponFrame.type)){
   const auto local=rotate(inverse(Quat{std::cos(yaw*.5),0,-std::sin(yaw*.5),0}),hit.directionWorld);
   pendingMeleeHit=pendingMeleeHit+Vec3{hit.strength,local.x*hit.strength,local.x*hit.strength*.5};
  }else if(!hit.meleeStrike){
   auto region=hit.region;
   if(hit.hasPoint)region=refineImpact(region,hit.pointWorld,indices);
   // Armed distal reactions are transmitted through the connected grip in applyBodyHits.
   const auto local=rotate(inverse(Quat{std::cos(yaw*.5),0,-std::sin(yaw*.5),0}),hit.directionWorld);
   bodyHits.add(region,local,hit.strength,hit.energy,unsigned(hit.serial));
   char message[224];sprintf_s(message,"Impact received: serial=%llu region=%u response=%u energy=%u strength=%.3f direction=(%.3f %.3f %.3f) point=%u",hit.serial,unsigned(hit.region),unsigned(region),unsigned(hit.energy),hit.strength,local.x,local.y,local.z,unsigned(hit.hasPoint));log(message);
  }
 }
#endif
 if(nativeImpactOnly){
  shoulderSupport={};shoulderSupportAmmo=-1;
  applyBodyHits(indices,yaw,impactClock,true);commitPose();traceNpcPose(time,root,yaw);return;
 }
 if(nativeRifleAirborne){
  captureWeaponGrip(indices,yaw,time);
  const bool enteringAir=poseTransition.source!=PoseSource::nativeAir;finishPoseTransition();applyWeaponSupport(indices,yaw,time);
  // Keep the game's airborne body/leg pose. Only the rifle's two-hand frame
  // receives secondary weight; HOLD locomotion resumes on supported ground.
  if(weapon_motion::melee(weaponFrame.type))applyMeleeWeight(indices,yaw,time);
  else if(nativeGunBodyController(true))applyNativeRifle(indices,yaw,time);
  else if(weaponBank.ready&&(weaponGrip.valid||(weapon_motion::sidearm(weaponFrame.type)&&weaponFrame.mode==weapon_motion::Mode::relaxed)))applyWeapon(indices,yaw,time);
  applyWeaponHead(indices,yaw,time);applyBodyHits(indices,yaw,impactClock);commitPose();if(enteringAir)resetPending=true;return;
 }
 if(time!=lastTime){
  if(time<lastTime||time-lastTime>.15f)resetPending=true;
  if(resetPending){session=++nextSession;latest={};received=0;}
  Request request{magic,session,++sequence,(resetPending?1u:0u)|(armed?2u:0u),time,float(root.x),float(root.y),float(root.z),yaw,
    float((length(at(6)-at(5))+length(at(14)-at(13)))*.5),float((length(at(7)-at(6))+length(at(15)-at(14)))*.5),float(length(at(13)-at(5)))};
  sendto(channel,reinterpret_cast<const char*>(&request),sizeof(request),0,reinterpret_cast<sockaddr*>(&endpoint),sizeof(endpoint));
  lastTime=time;resetPending=false;
 }
 for(unsigned attempts=0;attempts<8;attempts++){
  Response candidate{};sockaddr_in sender{};int size=sizeof(sender);
  const int n=recvfrom(channel,reinterpret_cast<char*>(&candidate),sizeof(candidate),0,reinterpret_cast<sockaddr*>(&sender),&size);
  if(n==SOCKET_ERROR)break;
  if(n==sizeof(candidate)&&sender.sin_addr.s_addr==htonl(INADDR_LOOPBACK)&&sender.sin_port==endpoint.sin_port&&candidate.sequence>latest.sequence&&validResponse(candidate,session,sequence,time)){latest=candidate;received=GetTickCount64();}
 }
 captureWeaponGrip(indices,yaw,time);
 // Rifle/heavy reloads and jams need their own contact choreography. Do not
 // mislabel a pistol gesture as those actions while that work is in progress.
 const auto handling=weapon_motion::profile(weaponFrame.type,weaponFrame.reloadKind);
 const bool magazineReload=handling.reload&&weaponFamilyBank(weaponFrame.type,weaponFrame.reloadKind).ready;
 const bool supportedWeaponAction=weaponFrame.mode!=weapon_motion::Mode::jam&&(weaponFrame.mode!=weapon_motion::Mode::reload||magazineReload);
 const bool relaxedPistol=weapon_motion::sidearm(weaponFrame.type)&&weaponFrame.mode==weapon_motion::Mode::relaxed;
 // Camera view never selects a different body weapon controller.
 const bool nativeRifle=nativeGunBodyController(false);
 const bool weaponOverlay=!nativeRifle&&weaponBank.ready&&(weaponGrip.valid||relaxedPistol)&&supportedWeaponAction&&weapon_motion::gun(weaponFrame.type)&&(weaponFrame.mode!=weapon_motion::Mode::none||weaponFilter.valid);
 const bool nativeMelee=weapon_motion::melee(weaponFrame.type)&&(weaponFrame.drawn||weaponFrame.mode==weapon_motion::Mode::equip||weaponFrame.mode==weapon_motion::Mode::holster);
 const bool walkingMelee=weapon_motion::walkingMelee(weaponFrame.type,weaponFrame.drawn,weaponFrame.aiming,weaponFrame.mode);
 const bool nativeUpper=lowerOnly||((armed||nativeRifle||nativeMelee)&&!weaponOverlay&&!walkingMelee);

 const auto* fistMotion=owner.isPlayer ? &holsteredRunMotion(weaponFrame.fistCarry && actorGrounded,session,time,root) : nullptr;
 const double fistRun=fistMotion ? fistMotion->runWeight : 0.;
 const bool gaitUpper=!nativeUpper || fistRun>.001;
 const int route=int(weaponOverlay)|(int(nativeUpper)<<1)|(int(walkingMelee)<<2);
 if(reportedForm!=weaponFrame.form||reportedOverlay!=route){
  char message[448];sprintf_s(message,"Weapon routing: form=%08X type=%u reload=%u overlay=%u grip=%u bank=%u mechanical=%u native_rifle=%u native_upper=%u walking_melee=%u mode=%u group=%u phase=%.4f aiming=%u drawn=%u",weaponFrame.formId,weaponFrame.type,weaponFrame.reloadKind,unsigned(weaponOverlay),unsigned(weaponGrip.valid),unsigned(weaponFamilyBank(weaponFrame.type,weaponFrame.reloadKind).ready),unsigned(handling.mechanical),unsigned(nativeRifle),unsigned(nativeUpper),unsigned(walkingMelee),unsigned(weaponFrame.mode),weaponFrame.group,weaponFrame.phase,unsigned(weaponFrame.aiming),unsigned(weaponFrame.drawn));log(message);
  reportedForm=weaponFrame.form;reportedOverlay=route;
 }
 if(!supportedWeaponAction)weaponFilter={};
 // Keep native motion through cold/restarted sessions. Once this session has
 // supplied a pose, ordinary delayed responses retain the existing behavior.
 if(!helperPoseFresh(GetTickCount64(),received)||!canonicalPoseForResponse(root,yaw,indices[0],nativeUpper)){
  stale++;
  if(GetTickCount64()-lastLog>1000){log(actorIsPlayer?"Waiting for player helper 5182; preserving native pose":"Waiting for NPC helper 5183; preserving native pose");lastLog=GetTickCount64();}
  finishPoseTransition();applyBodyHits(indices,yaw,impactClock);commitPose();return;
 }
 if(GetTickCount64()-received>150)stale++;
 transitionSource=PoseSource::proceduralGround;
 static TurnResponse playerTurn;
 const double lead=owner.isPlayer ? playerTurn.update(session,time,yaw) : 0.;
 const double angle=-(yaw-latest.yaw+lead);Quat turn{std::cos(angle*.5),0,std::sin(angle*.5),0};
 Vec3 desired[21];for(unsigned i=0;i<21;i++)desired[i]=root+rotate(turn,{latest.points[i][0],latest.points[i][1],latest.points[i][2]});
 // Retain the game's foot length when locating the toe sample. A source
 // toe point is only a direction, not a valid Fallout contact position.
 for(int ankle:{7,15}){
  const Vec3 direction=desired[ankle+1]-desired[ankle];const double n=length(direction);
  if(n>.0001)desired[ankle+1]=desired[ankle]+direction*(length(at(ankle+1)-at(ankle))/n);
 }
 Vec3 rawDesired[21];std::copy(std::begin(desired),std::end(desired),rawDesired);
 const bool contactReset=contactSession!=session||time<contactTime;
 const double contactDt=contactReset||contactTime<0?1./60:std::clamp(double(time-contactTime),0.,.1);
 bool planted[2]={bool(latest.flags&8),bool(latest.flags&16)};
 const double legReach[2]={length(at(6)-at(5))+length(at(7)-at(6)),length(at(14)-at(13))+length(at(15)-at(14))};
 contact::apply(worldContacts,desired,planted,legReach,contactDt,contactReset,double((latest.flags>>8)&255u)/255.);
 if(owner.isPlayer){
  playerTurnSteps.update(session,time,root,yaw,actorGrounded&&groundAvailable,(latest.flags>>3)&3u,desired,legReach);
  playerTurnSteps.apply(desired,planted);
 }
 contactTime=time;contactSession=session;
 const double flightLift=double((latest.flags>>16)&255u)/1000.;
 Quat footTargets[2];
 for(int side=0;side<2;side++){
  const int ankle=side?15:7;const Quat facing{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
  const Vec3 neutral=rotate(facing,rest[indices[ankle+1]].position-rest[indices[ankle]].position);
  footTargets[side]=swing(neutral,desired[ankle+1]-desired[ankle])*facing*rest[indices[ankle]].rotation;
 }
 if(groundAvailable){
  for(auto& p:desired)p.y-=flightLift;
  const bool reset=terrainSession!=session||time<terrainTime;
  const double dt=reset||terrainTime<0?1./60:std::min(.1,double(time-terrainTime));
  terrain::Ground ground[2]{};
  if(dt>0){ground[0]=sampleGround(owner.cell,desired[7],desired[8],root,0);ground[1]=sampleGround(owner.cell,desired[15],desired[16],root,1);}
  // Clearance comes from the stock body's weighted foot surface, rotated
  // with the desired native foot, rather than a fixed ankle-height guess.
  for(int side=0;side<2;side++){
   const int ankle=side?15:7;
   const Quat tilt=surfaceTilt(side,dt,reset);
   // Apply slope pitch AND cross-slope roll to the complete foot frame.
   // Compose outside gait articulation so heel/toe motion is slope-relative.
   footTargets[side]=tilt*footTargets[side];
   desired[ankle+1]=desired[ankle]+rotate(tilt,desired[ankle+1]-desired[ankle]);
   const Quat footRotation=footTargets[side];
   double lowest=0;const auto* samples=side?terrain::soleR:terrain::soleL;
   const unsigned n=side?unsigned(std::size(terrain::soleR)):unsigned(std::size(terrain::soleL));
   for(unsigned j=0;j<n;j++)lowest=std::min(lowest,rotate(footRotation,samples[j]).y*nodes[indices[ankle]].node->world.scale);
   ground[side].ankleClearance=-lowest+.005;
   // A crossing foot can enter a patch sampled by the opposite foot.
   // Check every nearby recorded patch against this foot's surface samples.
   for(unsigned j=0;j<n;j++){
    const Vec3 offset=rotate(footRotation,samples[j])*nodes[indices[ankle]].node->world.scale;
    const Vec3 sample=desired[ankle]+offset;
    for(const auto& rays:footRays)for(const auto& ray:rays)if(ray.accepted&&ray.normal.y>.65){
     const double dx=sample.x-ray.point.x,dz=sample.z-ray.point.z;
     if(dx*dx+dz*dz<.045*.045){
      const double surface=ray.point.y-(ray.normal.x*dx+ray.normal.z*dz)/ray.normal.y;
      ground[side].ankleClearance=std::max(ground[side].ankleClearance,surface-offset.y+.005-ground[side].height);
     }
    }
   }
  }
  const double reach[2]={length(at(6)-at(5))+length(at(7)-at(6)),length(at(14)-at(13))+length(at(15)-at(14))};
  terrain::adapt(terrainState,desired,root,ground,planted,reach,dt,reset);
  for(auto& p:desired)p.y+=flightLift;
  terrainTime=time;terrainSession=session;
 }
 contact::applyLift(worldContacts,desired);
 // Unsupported actions retain their native upper body. Supported guns receive
 // HOLD body motion followed by an independent grip-constrained arm layer.
 const Vec3 translation=desired[0]-at(0);if(length(translation)>.7){transitionSource=PoseSource::nativeWait;resetPending=true;applyBodyHits(indices,yaw,impactClock);commitPose();return;}
 translateBodyToPelvis(indices[0],desired[0]);
 const bool neutralMelee=neutralMeleeTorso(walkingMelee,nativeUpper,latest.flags);
 constexpr int upperJoints[]={1,2,3,4,9,10,11,12,17,18,19,20};
 Quat guard[21]{};
 const bool blendingGuard=fistRun>.001 && fistRun<.999;
 if(blendingGuard)for(int j:upperJoints)guard[j]=runtime::rotation(nodes[indices[j]].node->world.rotation);
 if(gaitUpper){
  // Pelvis and Spine are sibling branches in Fallout. Apply pelvis orientation
  // at their shared root, then counter-rotate the spine from the source pose.
  // Rotating only Pelvis shears the skin across the waist between the branches.
  const auto hipTurn=swing(at(13)-at(5),desired[13]-desired[5]);
  transform((latest.flags&32u)?0:indices[0],blendingGuard?blend({},hipTurn,fistRun):hipTurn);
  // LAFAN: rotate the shared branch about the pelvis rather than letting its
  // off-center root pivot translate the torso and produce a sudden chest drop.
  if(latest.flags&64u)translateBodyToPelvis(indices[0],desired[0]);
  if(neutralMelee)alignMeleeChest(indices,desired);
  for(int start:{1,2}){
   if(latest.flags&32u){
    const Quat facing{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
    const Quat delta=swing({0,1,0},desired[start+1]-desired[start]);
    Vec3 anatomy=rest[indices[start+1]].position-rest[indices[start]].position;
    // A captured weapon pose is not a bind pose. Source neutral-relative
    // directions own the torso tilt; only its segment length is anatomical.
    anatomy=locomotionTorsoAnatomy(anatomy,latest.flags);
    aim(indices[start],indices[start+1],rotate(delta,rotate(facing,anatomy)));
   }else aim(indices[start],indices[start+1],desired[start+1]-desired[start]);
  }
  if(latest.flags&32u){
   // Transfer source neck motion relative to neutral; retain Fallout anatomy.
   // Head facing must not inherit the cumulative spine/neck retarget swing.
   const Quat facing{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
   const Quat neckDelta=swing({0,1,0},desired[4]-desired[3]);
   Vec3 neckAnatomy=rest[indices[4]].position-rest[indices[3]].position;
   neckAnatomy=locomotionTorsoAnatomy(neckAnatomy,latest.flags);
   aim(indices[3],indices[4],rotate(neckDelta,rotate(facing,neckAnatomy)));
   const Quat baseHead=facing*rest[indices[4]].rotation;
   const Quat upright=swing(rotate(baseHead,{1,0,0}),{0,1,0})*baseHead;
   const Quat target=neckDelta*upright;
   transform(indices[4],target*inverse(runtime::rotation(nodes[indices[4]].node->world.rotation)));
  }else aim(indices[3],indices[4],desired[4]-desired[3]);
 }
 for(int start:{5,13}){
  const Vec3 hip=at(start),knee=at(start+1),ankle=at(start+2);
  Vec3 pole=desired[start+1];
  if((latest.flags&32u)&&((latest.flags>>8)&255u)){const Quat facing{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};pole=hip+rotate(facing,{start==5?-.12:.12,0,-1});}
  const Quat kneeHeading{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
  const auto solution=actorIsPlayer
   ? solveTwoBone({hip,desired[start+2],pole,length(knee-hip),length(ankle-knee)})
   : kneePlanes[start==5?0:1].solve(hip,desired[start+2],pole,length(knee-hip),length(ankle-knee),kneeHeading,contactDt,contactReset);
  if(solution.status==SolveStatus::invalid)continue;
  aim(indices[start],indices[start+1],solution.joint-hip);
  aim(indices[start+1],indices[start+2],solution.end-at(start+1));
  if(latest.flags&32u){
   // A toe direction alone leaves foot roll unconstrained. Build the complete
   // orientation from Fallout's neutral foot, not inherited leg-IK twist.
   const Quat target=footTargets[start==5?0:1];
   transform(indices[start+2],target*inverse(runtime::rotation(nodes[indices[start+2]].node->world.rotation)));
  }else aim(indices[start+2],indices[start+3],desired[start+3]-desired[start+2]);
  maximumError=std::max(maximumError,length(at(start+2)-desired[start+2]));
 }
 if(gaitUpper)for(int start:{10,18}){
  if(latest.flags&32u){
   // CMU has different clavicle rest geometry. Transfer its small shoulder
   // motion relative to a horizontal reference, preserving Fallout's rest slope.
   const double sign=start==10?-1.:1.;
   const Quat facing{std::cos(yaw*.5),0,-std::sin(yaw*.5),0};
   const Quat shoulderDelta=swing(rotate(facing,{sign,0,0}),desired[start]-desired[start-1]);
   if(latest.flags&128u){
    // 100STYLE encodes an absolute neutral-relative shoulder direction.
    // Aim from captured anatomy so inherited torso lean is not applied twice.
    Vec3 anatomy=rest[indices[start]].position-rest[indices[start-1]].position;
    if(neutralMelee)anatomy=neutralMeleeShoulder(anatomy,sign);
    const Vec3 neutral=rotate(facing,anatomy);
    aim(indices[start-1],indices[start],rotate(shoulderDelta,neutral));
   }else transform(indices[start-1],shoulderDelta);
  }else aim(indices[start-1],indices[start],desired[start]-desired[start-1]);
  aimChain(indices[start],indices[start+1],indices[start+2],desired[start+1]-desired[start],desired[start+2]-desired[start+1]);
 }
 // Both hands follow the same solved shoulders and elbows as holstered locomotion.
 // Capture the targets first: rotating a parent also moves its descendants.
 if(blendingGuard){
  Quat target[21]{};
  for(int j:upperJoints)target[j]=blend(guard[j],runtime::rotation(nodes[indices[j]].node->world.rotation),fistRun);
  for(int j:upperJoints)transform(indices[j],target[j]*inverse(runtime::rotation(nodes[indices[j]].node->world.rotation)));
 }
 transitionPlanted[0]=planted[0];transitionPlanted[1]=planted[1];finishPoseTransition();
 if(!lowerOnly){
  applyWeaponSupport(indices,yaw,time);
  if(walkingMelee)applyWalkingMeleeGrip(indices);
  else if(weapon_motion::melee(weaponFrame.type))applyMeleeWeight(indices,yaw,time);
  else if(nativeRifle)applyNativeRifle(indices,yaw,time);
  else if(weaponOverlay)applyWeapon(indices,yaw,time);
  const bool nativeOneHandAction=weaponFrame.type==1&&nativeMelee&&!walkingMelee;
  applyUpperRelease(indices,nativeRifle||nativeOneHandAction,nativeUpper&&!nativeRifle&&!nativeOneHandAction,time);
  if(fistMotion)accentFistRun(indices,{std::cos(yaw*.5),0,-std::sin(yaw*.5),0},time,fistRun,fistMotion->velocity);
  applyWeaponHead(indices,yaw,time);
  applyPlayerArmedStride(indices,yaw,time);
 }
 applyBodyHits(indices,yaw,impactClock);
 #ifdef FPA_ATTACHMENT_SETTLE_REVIEW
 settleNativeRifleAttachment(time);
 #endif
 bool good=true;for(unsigned i=0;i<count;i++)good=good&&valid(nodes[i].node->world);
 if(!good){for(unsigned i=0;i<count;i++)nodes[i].node->world=nodes[i].base;faulted=true;log("Invalid pose reverted; adapter disabled");}
 commitPose();
 traceContacts(time,root,yaw,indices,rawDesired,desired,armed);
 traceNpcPose(time,root,yaw);
 applied++;
 if(developmentCapture&&actorIsPlayer&&(time-traceTime>=.032f||time<traceTime)){
  if(!trace){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"mesquida-motion-%lu.csv",GetCurrentProcessId());_wfopen_s(&trace,path,L"w");if(trace)fputs("tick,time,sequence,age_ms,root_x,root_y,root_z,yaw,hip_x,hip_y,hip_z,left_knee_x,left_knee_y,left_knee_z,left_foot_x,left_foot_y,left_foot_z,right_knee_x,right_knee_y,right_knee_z,right_foot_x,right_foot_y,right_foot_z\n",trace);}}
  if(trace){fprintf(trace,"%llu,%.6f,%u,%llu,%.6f,%.6f,%.6f,%.6f",GetTickCount64(),time,latest.sequence,GetTickCount64()-received,root.x,root.y,root.z,double(yaw));for(int i:{0,6,7,14,15}){auto p=at(i)-root;fprintf(trace,",%.6f,%.6f,%.6f",p.x,p.y,p.z);}fputc('\n',trace);fflush(trace);}traceTime=time;
 }
 if(GetTickCount64()-lastLog>1000){char text[384];sprintf_s(text,"applied=%u stale=%u pose_age_ms=%llu hip_y=%.4f endpoint_error_peak=%.4f armed=%u ground_hits=%u ground_misses=%u foot_offsets=%.4f/%.4f pelvis_terrain=%.4f",applied,stale,GetTickCount64()-received,desired[0].y-root.y,maximumError,unsigned(armed),terrainHits,terrainMisses,terrainState.offsets[0],terrainState.offsets[1],terrainState.pelvisOffset);log(text);lastLog=GetTickCount64();maximumError=0;}
}
void beforeGuarded(Object* node){__try{
 previousNpcLocalMatches=previousNpcLocalCount=0;
 restore(node);}__except(EXCEPTION_EXECUTE_HANDLER){count=0;faulted=true;log("Restore fault; adapter disabled");}}
void rollbackGuarded(){__try{for(unsigned i=0;i<count;i++){nodes[i].node->world=nodes[i].base;nodes[i].corrected=nodes[i].base;if(nodes[i].localWritten){nodes[i].node->local=nodes[i].baseLocal;nodes[i].localWritten=false;}}refreshCollectedBounds();}__except(EXCEPTION_EXECUTE_HANDLER){count=0;}}
void afterGuarded(Object* node,binding::Owner owner){__try{after(node,owner);if(!transitionFinished){poseTransition={};shoulderSupport={};shoulderSupportAmmo=-1;}}__except(EXCEPTION_EXECUTE_HANDLER){rollbackGuarded();faulted=true;log("Pose fault; restored native pose and disabled adapter");}}
// The hook is serialized by busy. Swap the complete actor context around one
// update, leaving neutral scratch state outside dispatch. Never copy a pose or
// a network response from one actor into another actor's context.
struct ActorContext {
#define FPA_ACTOR_FIELD(name) decltype(name) saved_##name;
#include "mesquida_actor_fields.inc"
#undef FPA_ACTOR_FIELD
 void* actor{};void* root{};void* cell{};unsigned form{};ULONGLONG touched{};
 ActorContext(){
#define FPA_ACTOR_FIELD(name) static_assert(std::is_trivially_copyable_v<decltype(name)>);std::memcpy(&saved_##name,&name,sizeof(name));
#include "mesquida_actor_fields.inc"
#undef FPA_ACTOR_FIELD
 }
 void exchange(){
#define FPA_ACTOR_FIELD(name) std::swap(saved_##name,name);
#include "mesquida_actor_fields.inc"
#undef FPA_ACTOR_FIELD
 }
 ~ActorContext(){if(saved_channel!=INVALID_SOCKET)closesocket(saved_channel);for(auto* f:{saved_weaponTrace,saved_trace,saved_contactTrace})if(f)fclose(f);}
};
std::unordered_map<unsigned,std::unique_ptr<ActorContext>> actorContexts;
SOCKET openActorChannel(){
 SOCKET result=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(result==INVALID_SOCKET)return result;
 sockaddr_in local{};local.sin_family=AF_INET;local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 u_long nonblocking=1;
 if(bind(result,reinterpret_cast<sockaddr*>(&local),sizeof(local))==SOCKET_ERROR||ioctlsocket(result,FIONBIO,&nonblocking)==SOCKET_ERROR){closesocket(result);return INVALID_SOCKET;}
 return result;
}
ActorContext* contextFor(const binding::Owner& owner){
 const auto now=GetTickCount64();
 // Entries contain borrowed pointers. Eviction only frees our state/socket;
 // it never dereferences an unloaded scene object.
 for(auto it=actorContexts.begin();it!=actorContexts.end();){if(now-it->second->touched>30000)it=actorContexts.erase(it);else ++it;}
 auto it=actorContexts.find(owner.formId);
 if(it!=actorContexts.end()&&(it->second->actor!=owner.actor||it->second->root!=owner.loadedRoot)){actorContexts.erase(it);it=actorContexts.end();}
 if(it==actorContexts.end()){
  if(actorContexts.size()>=256)return nullptr;
  auto entry=std::make_unique<ActorContext>();entry->saved_channel=openActorChannel();
  if(entry->saved_channel==INVALID_SOCKET)return nullptr;
  entry->actor=owner.actor;entry->root=owner.loadedRoot;entry->cell=owner.cell;entry->form=owner.formId;
  it=actorContexts.emplace(owner.formId,std::move(entry)).first;
 }
 auto& context=*it->second;
 if(context.cell!=owner.cell){
  // Ordinary exterior cell boundaries do not replace the actor's skeleton.
  // Keep pose ownership, canonical anatomy and the live helper session; only
  // physics-dependent history belongs to the old cell. Discarding the entire
  // context here repeatedly restarted calibration while walking across a grid.
  context.cell=owner.cell;context.saved_terrainState={};context.saved_terrainSession=0;context.saved_terrainTime=-1;
  context.saved_worldContacts={};context.saved_contactSession=0;context.saved_contactTime=-1;
  context.saved_lastGroundedTick=0;context.saved_landingGate={};
  for(auto& rays:context.saved_footRays)for(auto& ray:rays)ray={};
 }
 context.touched=now;return &context;
}
void finishNpcImpact(Object* parent,const binding::Owner& owner){
 if(owner.lifeState||!owner.process){bodyHits={};npcImpactPending=false;return;}
 if(!npcImpactPending||!count||nodes[0].node!=lastSkeleton||nodes[0].node->parent!=parent)return;
 npcImpactPending=false;
 // Attachment events can reparent a gun between the two passes. Do not
 // apply an old descendant map to a newly holstered or detached object.
 for(unsigned i=1;i<count;i++)if(nodes[i].parent<0||nodes[i].node->parent!=nodes[nodes[i].parent].node)return;
 if(++npcLatePasses==1)log("NPC impact stage active after Bip01 parent update");
 int indices[21];for(unsigned i=0;i<21;i++){indices[i]=find(names[i]);if(indices[i]<0)return;}
 const double yaw=read<float>(owner.actor,0x28),now=double(GetTickCount64())*.001;
 if(!std::isfinite(yaw))return;
 const auto chestBefore=runtime::rotation(nodes[indices[1]].node->world.rotation);
 const auto headBefore=position(nodes[indices[4]].node->world);
 applyBodyHits(indices,yaw,now,npcImpactNativeOverlay);
 for(unsigned i=0;i<count;i++)if(!valid(nodes[i].node->world)){rollbackGuarded();faulted=true;return;}
 commitPose();
 static FILE* output=nullptr;
 if(developmentCapture&&logPath[0]&&length(bodyHits.joints[0].value)>.002){
  if(!output){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(slash){swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"npc-impact-final-%lu.csv",GetCurrentProcessId());_wfopen_s(&output,path,L"w");if(output)fputs("tick,actor,events,native_overlay,solver_chest_rad,applied_chest_rad,head_shift_m\n",output);}}
  if(output){const auto delta=runtime::rotation(nodes[indices[1]].node->world.rotation)*inverse(chestBefore);fprintf(output,"%llu,%08X,%u,%u,%.6f,%.6f,%.6f\n",GetTickCount64(),actorFormId,bodyHits.events,unsigned(npcImpactNativeOverlay),length(bodyHits.joints[0].value),2*std::acos(std::clamp(std::abs(delta.w),0.,1.)),length(position(nodes[indices[4]].node->world)-headBefore));fflush(output);}
 }
 const Vec3 root{read<float>(owner.actor,0x2C)/70.,read<float>(owner.actor,0x34)/70.,-read<float>(owner.actor,0x30)/70.};
 traceNpcPose(float(now),root,float(yaw),true);
}
void finishNpcImpactGuarded(Object* parent,const binding::Owner& owner){__try{currentBoundRoot=static_cast<Object*>(owner.loadedRoot);finishNpcImpact(parent,owner);}__except(EXCEPTION_EXECUTE_HANDLER){rollbackGuarded();faulted=true;log("Late NPC impact fault; restored pose and disabled adapter");}}
// The chase prototype uses native animation. Match both its local base ID and
// exact name so the exclusion survives load-order changes without affecting
// unrelated actors whose plugins happen to allocate the same local ID.
bool nativeChaseActor(const binding::Owner& owner){
 __try{
  if(owner.isPlayer||!owner.actor)return false;
  const auto base=*reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(owner.actor)+0x1C);
  if(!base)return false;
  const unsigned id=*reinterpret_cast<unsigned*>(base+0xC)&0xFFFFFF;
  const auto name=*reinterpret_cast<const char**>(base+0xD4);
  return name&&((id==0x800&&!strcmp(name,"Diddy (prototype)"))||(id==0x805&&!strcmp(name,"Diddy (crawler)")));
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
struct ChaseRunBone {Object* node{};Transform native{},posed{};};
struct ChaseRunState {
 void* actor{};Object* root{};Vec3 lastPosition{};double lastTime{},weight{};
 ChaseRunBone bones[256]{};unsigned count{};
} chaseRun;
// This overlay changes only upper-body world transforms after the native pass.
// It never writes root placement, local transforms, scale, or leg animation.
unsigned chaseTree(Object* node,Object** output,unsigned used=0,unsigned depth=0){
 if(!node||used>=256||depth>40)return used;
 output[used++]=node;
 if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return used;
 auto bytes=reinterpret_cast<unsigned char*>(node);
 auto children=*reinterpret_cast<Object***>(bytes+0xA0);
 unsigned size=*reinterpret_cast<unsigned short*>(bytes+0xA6);
 if(size>256||(!children&&size))return used;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)
  used=chaseTree(children[i],output,used,depth+1);
 return used;
}
Quat chaseRunOffset(const char* name,double time,double weight){
 auto armSample=[](double phase){
  double p=std::fmod(phase/chaseRunCycleSeconds,1.);if(p<0)p+=1;
  p*=64;const unsigned i=unsigned(p);const double f=p-i;
  return chaseRunArmSamples[i]*(1-f)+chaseRunArmSamples[(i+1)%64]*f;
 };
 double pitch=0,roll=0;
 if(!strcmp(name,"Bip01 Spine"))pitch=.20;
 else if(!strcmp(name,"Bip01 Spine1")){pitch=.12;roll=.06*std::sin(time*8.5);}
 else if(!strcmp(name,"Bip01 Neck")){pitch=-.12;roll=.10;}
 else if(!strcmp(name,"Bip01 Head")){roll=.10+.045*std::sin(time*17.);}
 else if(!strcmp(name,"Bip01 L Clavicle")){pitch=.10;roll=.10;}
 else if(!strcmp(name,"Bip01 R Clavicle")){pitch=.10;roll=-.10;}
 else if(!strcmp(name,"Bip01 L UpperArm")){pitch=armSample(time);roll=.04;}
 else if(!strcmp(name,"Bip01 R UpperArm")){pitch=armSample(time+chaseRunCycleSeconds*.5);roll=-.04;}
 const double x=pitch*weight*.5,z=roll*weight*.5;
 return normalize(Quat{std::cos(x),std::sin(x),0,0}*Quat{std::cos(z),0,0,std::sin(z)});
}
void chaseRunRestore(Object* node,const binding::Owner& owner){
 if(chaseRun.actor!=owner.actor||chaseRun.root!=node){chaseRun={};chaseRun.actor=owner.actor;chaseRun.root=node;return;}
 Object* live[256]{};unsigned n=chaseTree(node,live);
 for(unsigned i=0;i<n;i++)for(unsigned j=0;j<chaseRun.count;j++)
  if(live[i]==chaseRun.bones[j].node&&!memcmp(&live[i]->world,&chaseRun.bones[j].posed,sizeof(Transform)))
   live[i]->world=chaseRun.bones[j].native;
 chaseRun.count=0;
}
#include "crawler_surface_runtime.hpp"
#include "chase_crawl.hpp"
void chaseRunApply(Object* node,const binding::Owner& owner){
 if(crawlerActor(owner)){chaseCrawlApply(node,owner,GetTickCount64()*.001);return;}
 const auto p=static_cast<unsigned char*>(owner.actor);
 const Vec3 here{*reinterpret_cast<float*>(p+0x2C),*reinterpret_cast<float*>(p+0x30),*reinterpret_cast<float*>(p+0x34)};
 const double now=GetTickCount64()*.001,dt=now-chaseRun.lastTime;
 if(dt>.002){
  double speed=0;if(dt<.3)speed=std::hypot(here.x-chaseRun.lastPosition.x,here.y-chaseRun.lastPosition.y)/dt;
  const double target=owner.lifeState||speed>1000?0:std::clamp((speed-65)/100.,0.,1.);
  chaseRun.weight+=(target-chaseRun.weight)*(1-std::exp(-std::min(dt,.1)*12));
  chaseRun.lastPosition=here;chaseRun.lastTime=now;
 }
 if(owner.lifeState||chaseRun.weight<.001)return;
 Object* live[256]{};unsigned n=chaseTree(node,live);bool changed[256]{};
 for(unsigned i=0;i<n;i++){
  auto& object=*live[i];if(!object.name||!valid(object.world)||!valid(object.local))continue;
  int parent=-1;for(unsigned j=0;j<i;j++)if(live[j]==object.parent){parent=int(j);break;}
  bool own=!strcmp(object.name,"Bip01 Spine")||!strcmp(object.name,"Bip01 Spine1")||!strcmp(object.name,"Bip01 Neck")||!strcmp(object.name,"Bip01 Head")||!strcmp(object.name,"Bip01 L Clavicle")||!strcmp(object.name,"Bip01 R Clavicle")||!strcmp(object.name,"Bip01 L UpperArm")||!strcmp(object.name,"Bip01 R UpperArm");
  if(!own&&(parent<0||!changed[parent]))continue;
  auto& saved=chaseRun.bones[chaseRun.count++];saved.node=&object;saved.native=object.world;
  if(parent>=0&&changed[parent]){
   const auto& pt=object.parent->world;
   setPosition(object.world,position(pt)+rotate(runtime::rotation(pt.rotation),position(object.local)*pt.scale));
   object.world.rotation=rotated(object.local.rotation,runtime::rotation(pt.rotation));
  }
  if(own){
   const auto q=runtime::rotation(object.world.rotation);
   object.world.rotation=rotated(object.world.rotation,q*chaseRunOffset(object.name,now,chaseRun.weight)*inverse(q));
  }
  changed[i]=true;saved.posed=object.world;
 }
}
#include "npc_transition_capture.hpp"
#include "player_start_capture.hpp"
void chaseRunRestoreGuarded(Object* node,const binding::Owner& owner){__try{chaseRunRestore(node,owner);}__except(EXCEPTION_EXECUTE_HANDLER){chaseRun={};}}
void chaseRunApplyGuarded(Object* node,const binding::Owner& owner){__try{chaseRunApply(node,owner);}__except(EXCEPTION_EXECUTE_HANDLER){chaseRun={};}}
void dispatch(int slot,Object* node,UpdateData* data,unsigned flags){
#ifdef FPA_WEAPON_GAME_TRIAL
 if(data&&!data->parallel)fpa::enhanced_camera::install();
#endif
 if(data&&!data->parallel&&node&&node->name&&!strcmp(node->name,"Bip01")&&!deferredImpactParent){
  binding::Owner owner{};
  if(binding::findOwner(node,owner)&&!owner.isPlayer){
   if(nativeChaseActor(owner)){
    if(busy.test_and_set(std::memory_order_acquire)){previous[slot](node,data,flags);return;}
    chaseRunRestoreGuarded(node,owner);previous[slot](node,data,flags);
    chaseRunApplyGuarded(node,owner);busy.clear(std::memory_order_release);return;
   }
   if(busy.test_and_set(std::memory_order_acquire)){previous[slot](node,data,flags);return;}
   busy.clear(std::memory_order_release);
   deferredImpactParent=node;previous[slot](node,data,flags);deferredImpactParent=nullptr;
   if(busy.test_and_set(std::memory_order_acquire))return;
   binding::Owner refreshed{};auto found=actorContexts.find(owner.formId);
   if(binding::findOwner(node,refreshed)&&refreshed.actor==owner.actor&&refreshed.loadedRoot==owner.loadedRoot&&refreshed.cell==owner.cell&&found!=actorContexts.end()){
    auto* context=found->second.get();actorIsPlayer=false;actorFormId=owner.formId;
    context->exchange();finishNpcImpactGuarded(node,refreshed);if(developmentCapture)npc_capture::final(node,refreshed);context->exchange();actorIsPlayer=true;actorFormId=0;
   }
   busy.clear(std::memory_order_release);return;
  }
 }

 if(!data||data->parallel||!node||!node->name||strcmp(node->name,"Bip01 NonAccum")){previous[slot](node,data,flags);return;}
 if(busy.test_and_set(std::memory_order_acquire)){previous[slot](node,data,flags);return;}
 binding::Owner owner{};
#ifdef FPA_WEAPON_GAME_TRIAL
 if(player_view::target(node)){player_view::before(node);previous[slot](node,data,flags);player_view::after(node);}
 else
#endif
 if(binding::findOwner(node,owner)){
  if(nativeChaseActor(owner)){previous[slot](node,data,flags);busy.clear(std::memory_order_release);return;}
  auto* context=contextFor(owner);
  if(context){
   actorIsPlayer=owner.isPlayer;actorFormId=owner.formId;endpoint.sin_port=htons(owner.isPlayer?5182:5183);
   context->exchange();currentBoundRoot=static_cast<Object*>(owner.loadedRoot);
#ifdef FPA_WEAPON_GAME_TRIAL
   if(developmentCapture&&owner.isPlayer)movement::testControlTick();
#endif
   beforeGuarded(node);previous[slot](node,data,flags);
   binding::Owner refreshed{};
   const bool sameOwner=binding::findOwner(node,refreshed)&&refreshed.actor==owner.actor&&refreshed.loadedRoot==owner.loadedRoot&&refreshed.cell==owner.cell;
   if(sameOwner){
#ifdef FPA_WEAPON_GAME_TRIAL
    if(!refreshed.isPlayer)movement::observeNpc(refreshed);
#endif
    if(developmentCapture){npc_capture::native(node,refreshed);player_start_capture::before(node,refreshed);}
    afterGuarded(node,refreshed);
    if(developmentCapture)player_start_capture::after(node,refreshed);
   }
   else {count=0;resetPending=true;}
   if(developmentCapture&&owner.isPlayer){const unsigned flags=(sameOwner?4u:0u)|(enabled?1u:0u)|(faulted?2u:0u);playerPoseDiagnosticState.store((GetTickCount64()<<3)|flags,std::memory_order_release);}
   context->exchange();actorIsPlayer=true;actorFormId=0;
  }else previous[slot](node,data,flags);
 }
 else previous[slot](node,data,flags);
 busy.clear(std::memory_order_release);
}
void __fastcall full(Object* n,void*,UpdateData* d,unsigned f){dispatch(0,n,d,f);}
void __fastcall selected(Object* n,void*,UpdateData* d,unsigned f){dispatch(1,n,d,f);}
void __fastcall rigid(Object* n,void*,UpdateData* d,unsigned f){dispatch(2,n,d,f);}
bool compatible(const FOSEInterface* f){return f&&!f->isEditor&&f->foseVersion>=PACKED_FOSE_VERSION&&f->runtimeVersion==FALLOUT_VERSION_1_7;}
}
extern "C" __declspec(dllexport) bool FOSEPlugin_Query(const FOSEInterface* f,PluginInfo* info) noexcept {if(!info)return false;info->infoVersion=PluginInfo::kInfoVersion;info->name="FalloutMesquida";info->version=1;return compatible(f);}
#ifndef FPA_DISTRIBUTION
extern "C" __declspec(dllexport) void __cdecl FPA_GetPlayerPoseDiagnostic(unsigned* flags,unsigned long long* tick) noexcept {
 const auto state=playerPoseDiagnosticState.load(std::memory_order_acquire);
 if(flags)*flags=unsigned(state&7u);
 if(tick)*tick=state>>3;
}
#endif
extern "C" __declspec(dllexport) bool FOSEPlugin_Load(const FOSEInterface* f) noexcept {
 if(!compatible(f))return false;
 if(!GetEnvironmentVariableW(L"LOCALAPPDATA",logPath,MAX_PATH)||wcslen(logPath)>MAX_PATH-80)return false;
 wcscat_s(logPath,L"\\FalloutProceduralAnimation");CreateDirectoryW(logPath,nullptr);wcscat_s(logPath,L"\\mesquida-runtime.log");
 auto host=GetModuleHandleW(L"Fallout3.exe");if(reinterpret_cast<std::uintptr_t>(host)!=0x400000)return false;
 auto base=reinterpret_cast<unsigned char*>(host);auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
 if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
 if(GetModuleHandleW(L"FalloutProceduralAnimation.dll")){log("Rejected: disable the old animation DLL to avoid two pose writers");return false;}
 wchar_t bankPath[MAX_PATH]{};
 if(GetModuleFileNameW(nullptr,bankPath,MAX_PATH)){auto slash=wcsrchr(bankPath,L'\\');if(slash&&size_t(slash-bankPath)<MAX_PATH-80){wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-bankPath),L"Data\\FOSE\\Plugins\\mesquida-runtime\\weapon-motion.bin");weaponBank.load(bankPath);}}
 if(GetModuleFileNameW(nullptr,bankPath,MAX_PATH)){auto slash=wcsrchr(bankPath,L'\\');if(slash&&size_t(slash-bankPath)<MAX_PATH-80){wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-bankPath),L"Data\\FOSE\\Plugins\\mesquida-runtime\\pistol-motion.bin");weapon_motion::Bank candidate;if(candidate.load(bankPath))weaponBank=std::move(candidate);}}
 if(GetModuleFileNameW(nullptr,bankPath,MAX_PATH)){auto slash=wcsrchr(bankPath,L'\\');if(slash&&size_t(slash-bankPath)<MAX_PATH-80){wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-bankPath),L"Data\\FOSE\\Plugins\\mesquida-runtime\\rifle-motion.bin");rifleBank.load(bankPath);}}
 auto loadFamily=[&](const wchar_t* file,weapon_motion::Bank& bank){
  wchar_t path[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,path,MAX_PATH))return;
  auto slash=wcsrchr(path,L'\\');if(!slash||size_t(slash-path)>MAX_PATH-100)return;
  swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"Data\\FOSE\\Plugins\\mesquida-runtime\\%s",file);bank.load(path);
 };
 loadFamily(L"revolver-speedloader-motion.bin",revolverBank);loadFamily(L"sniper-motion.bin",sniperBank);loadFamily(L"heavy-leftload-motion.bin",heavyBank);loadFamily(L"energy-rifle-motion.bin",energyRifleBank);loadFamily(L"heavy-motion.bin",heavyRightBank);
 log(weaponBank.ready?"Licensed weapon bank loaded; grip-constrained overlay available":"Weapon bank absent; accepted HOLD behavior unchanged");
#ifdef FPA_WEAPON_GAME_TRIAL
 weapon_motion::reviewMechanics=true;
 if(developmentCapture)log("LOCAL WEAPON PLAYTEST: experimental preview families enabled");

#endif
 groundAvailable=world_ground_query::configure();log(groundAvailable?"Terrain: static world rays enabled for feet and pelvis":"Terrain: world rays unavailable; flat procedural gait retained");
 auto table=reinterpret_cast<void**>(0xE213CC);
 for(unsigned i=0;i<3;i++){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(table[41+i],&m,sizeof(m))||m.AllocationBase!=host){log("Rejected: scene hook already owned by another plugin");return false;}}
 WSADATA wsa{};if(WSAStartup(MAKEWORD(2,2),&wsa))return false;
 endpoint.sin_family=AF_INET;endpoint.sin_addr.s_addr=htonl(INADDR_LOOPBACK);endpoint.sin_port=htons(5182);
 nextSession=GetCurrentProcessId()^GetTickCount();
 void* hooks[]={reinterpret_cast<void*>(&full),reinterpret_cast<void*>(&selected),reinterpret_cast<void*>(&rigid)};
 DWORD old;if(!VirtualProtect(table+41,12,PAGE_READWRITE,&old))return false;
 for(unsigned i=0;i<3;i++){previous[i]=reinterpret_cast<Pass>(table[41+i]);table[41+i]=hooks[i];}
 DWORD unused;VirtualProtect(table+41,12,old,&unused);
#ifdef FPA_WEAPON_GAME_TRIAL
 log(movement::install()?"Player classic ground movement enabled":"Player movement hook unavailable");
 first_person::configure();
 log(player_view::configure()?"First-person velocity camera configured":"First-person camera unavailable");
 hit_events::setMeleeEnabled(true);
 log(hit_events::install()?"Bullet, beam and melee delivered-hit reactions enabled":"Melee hit hook unavailable; movement inertia remains enabled");
#endif
 surfaceConfigure(f);
 log("Installed Mesquida human adapter (player 5182, NPC 5183); waiting for local helper; F8 toggles");startupComplete=true;return true;
}
