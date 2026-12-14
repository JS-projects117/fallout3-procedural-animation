#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <share.h>
#include "native_idle.hpp"
#include "development_capture.hpp"
#include "game_test_control.hpp"
#include "game_test_menu.hpp"
#include "game_test_input.hpp"
#include "selector_diagnostics.hpp"
#include "npc_landing_cache.hpp"
#include "actor_binding.hpp"
#include "movement_runtime.hpp"
#include "movement_filter.hpp"
#include "npc_sprint.hpp"
#include "air_momentum.hpp"
#include "classic_motion.hpp"
#include "landing_gate.hpp"
#include "landing_selector.hpp"
#ifdef FPA_WEAPON_GAME_TRIAL
#include "world_ground_query.hpp"
#include "landing_support.hpp"
#endif

namespace fpa::movement {
namespace {
constexpr std::uintptr_t playerAddress=0x107A104;
constexpr std::uintptr_t playerTable=0xE18114;
constexpr std::uintptr_t actorMoveAddress=0x709320;
constexpr std::uintptr_t inputCaller=0x7E8C8E;
constexpr double unitsPerMetre=70.;
struct Point { float x,y,z; };
using Move=std::uint32_t(__thiscall*)(void*,float,Point*,std::uint32_t);
Move original{};
std::atomic<bool> requestedEnabled{true}, resetRequested{true};
bool configured=true, faulted=false;
bool firstPersonEnabled=true;
bool excludedGroups[256]{};
double acceleration=10.,braking=18.;
bool sprintEnabled=false;double sprintSpeed=5.8;unsigned sprintKey=VK_LSHIFT;
bool classicEnabled=false;double classicAcceleration=10.,classicFriction=6.,classicStopSpeed=1.3;
Vec3 velocity{}, previousPosition{};
AirMomentum airMomentum{};
MotionObservation motionObservation{};LandingMomentum landingMomentum{};
Vec3 trustedCommand{};bool haveTrustedCommand{};
unsigned diagnosticGroup{},diagnosticController{};
std::uintptr_t previousController{};
bool initialized{};
std::uintptr_t previousCell{},previousRoot{};
DWORD updateThread{};
unsigned long long previousTick{}, reportTick{};
Telemetry state{};
#ifndef FPA_DISTRIBUTION
game_test::Control testControl{};game_test::Runner testDirectionRunner{};
bool testTickActive{};
unsigned nativeTestStage{},nativeTestFaultStage{},nativeTestException{};std::uintptr_t nativeTestExceptionAddress{};
unsigned nativeTestRegisters[9]{},nativeTestStack[32]{};SIZE_T nativeTestStackBytes{};std::uintptr_t nativeTestAccess{},nativeTestBadAddress{};
unsigned nativeTestNavmesh{},nativeTestNavmeshForm{},nativeTestNavmeshInfo{},nativeTestNavmeshCount{};bool nativeTestNavmeshCaptured{};
bool readFaultWord(std::uintptr_t address,unsigned& value){SIZE_T bytes{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),&value,sizeof(value),&bytes)&&bytes==sizeof(value);}
int captureTestFault(EXCEPTION_POINTERS* e){
 nativeTestFaultStage=nativeTestStage;
 nativeTestNavmeshCaptured=false;nativeTestNavmesh=0;nativeTestNavmeshForm=0;nativeTestNavmeshInfo=0;nativeTestNavmeshCount=0;
 if(e&&e->ExceptionRecord){nativeTestException=e->ExceptionRecord->ExceptionCode;nativeTestExceptionAddress=reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress);if(e->ExceptionRecord->NumberParameters>=2){nativeTestAccess=e->ExceptionRecord->ExceptionInformation[0];nativeTestBadAddress=e->ExceptionRecord->ExceptionInformation[1];}}
 if(e&&e->ContextRecord){auto c=e->ContextRecord;nativeTestRegisters[0]=c->Eax;nativeTestRegisters[1]=c->Ecx;nativeTestRegisters[2]=c->Edx;nativeTestRegisters[3]=c->Esi;nativeTestRegisters[4]=c->Edi;nativeTestRegisters[5]=c->Ebp;nativeTestRegisters[6]=c->Esp;nativeTestRegisters[7]=c->Eip;nativeTestRegisters[8]=c->Ebx;ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(c->Esp),nativeTestStack,sizeof(nativeTestStack),&nativeTestStackBytes);}
 // Exact verified 5E890B caller: its nearby NavMesh array is at fault ESP+5C,
 // count at +60, and EDI is the current index. Read only; never repair engine state.
 if(e&&e->ContextRecord&&nativeTestExceptionAddress==0x5E4D08&&nativeTestStackBytes>=0x64&&nativeTestStack[8]==0x5E890B){
  auto c=e->ContextRecord;const unsigned array=nativeTestStack[0x5C/4];nativeTestNavmeshCount=nativeTestStack[0x60/4];
  if(array&&c->Edi<nativeTestNavmeshCount&&c->Edi<0x100000&&readFaultWord(std::uintptr_t(array)+c->Edi*4,nativeTestNavmesh)&&nativeTestNavmesh){
   nativeTestNavmeshCaptured=readFaultWord(std::uintptr_t(nativeTestNavmesh)+0x0C,nativeTestNavmeshForm)&&readFaultWord(std::uintptr_t(nativeTestNavmesh)+0x104,nativeTestNavmeshInfo);
  }
 }
 return EXCEPTION_EXECUTE_HANDLER;
}
// The protocol owns timing; queries read the bounded direction directly.
void dispatchTestDirection(const char*) {}
bool testInputSample(game_test::input::Sample& sample) noexcept {
 if(!testControl.enabled||!testControl.active||GetCurrentThreadId()!=updateThread)return false;
 testControlTick();
 if(!testControl.active)return false;
 sample.direction=testControl.operation==game_test::Operation::forward?0:testControl.operation==game_test::Operation::backward?1:testControl.operation==game_test::Operation::left?2:3;
 sample.started=testControl.started;sample.deadline=testControl.until;return true;
}

// The main-loop call exists before player scene creation and runs on the game
// thread. Patch only its exact original CALL, never overwrite another hook.
void __fastcall testMainLoop(void* loop,void*) {
 reinterpret_cast<void(__thiscall*)(void*)>(0x6EDBE0)(loop);
 testControlTick();
}
bool installTestMainLoop(){
 constexpr std::uintptr_t site=0x6EEC86;
 const unsigned char expected[]={0xE8,0x55,0xEF,0xFF,0xFF};
 const unsigned char target[]={0x51,0x56,0x8B,0x35,0xA0,0xB2,0xD9,0x00};
 if(memcmp(reinterpret_cast<void*>(site),expected,sizeof(expected))||memcmp(reinterpret_cast<void*>(0x6EDBE0),target,sizeof(target)))return false;
 unsigned char patch[5]{0xE8};const auto displacement=std::int32_t(reinterpret_cast<std::uintptr_t>(&testMainLoop)-(site+5));memcpy(patch+1,&displacement,4);
 DWORD old{};if(!VirtualProtect(reinterpret_cast<void*>(site),5,PAGE_EXECUTE_READWRITE,&old))return false;
 memcpy(reinterpret_cast<void*>(site),patch,5);DWORD unused{};VirtualProtect(reinterpret_cast<void*>(site),5,old,&unused);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),5);return true;
}
bool nativeTestLoadCompatible(){
 // Native LoadGame command 524160 calls this manager entry directly. Avoid
 // keeping a temporary Script form alive while the save rebuilds forms.
 const unsigned char expected[]={0x81,0xEC,0x10,0x02,0x00,0x00,0xA1,0x70,0xAB,0x06,0x01,0x33,0xC4};
 return !memcmp(reinterpret_cast<void*>(0x6D5750),expected,sizeof(expected));
}
bool loadTestSave(){
 if(!nativeTestLoadCompatible())return false;
 auto manager=*reinterpret_cast<void**>(0x10799FC);if(!manager)return false;
 nativeTestStage=9;
 const bool loaded=reinterpret_cast<bool(__thiscall*)(void*,const char*,int,bool,bool)>(0x6D5750)(manager,"FPA_TestCheckpoint",-1,false,true);
 nativeTestStage=10;return loaded;
}

#endif
wchar_t logPath[MAX_PATH]{};

template<class T> T read(const void* p,unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p)+offset);
}
template<class T> T call(void* p,unsigned offset) {
    return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);
}
void report(const char* message) {
    if(!developmentCapture&&state.installed&&!faulted)return;
    FILE* f=nullptr;
    if(_wfopen_s(&f,logPath,L"a")||!f)return;
    fprintf(f,"tick=%llu pid=%lu %s\n",GetTickCount64(),GetCurrentProcessId(),message);
    fclose(f);
}
bool jumpEnabled=false;double jumpHeightMetres=.55,jumpGravity=9.81;
void* jumpController{};float savedGravity=1,lastGravity=1;unsigned long long jumpTraceTick{};
// Fallout 1.7.0.3: launch setter converts game units to Havok units by this
// constant; the native jumping state computes sqrt(2 * |worldGravity| * height).
constexpr double havokPerMetre=70.*.1428767293691635;
void tuneJump(void* actor) {
 if(actor!=*reinterpret_cast<void**>(playerAddress)||!actor)return;
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))return;
 auto process=read<void*>(actor,0x60);if(!process)return;
 auto controller=call<void*>(process,0x288);if(!controller)return;
 if(controller!=jumpController){jumpController=controller;savedGravity=read<float>(controller,0x3D8);lastGravity=savedGravity;}
 const bool eligible=jumpEnabled&&configured&&requestedEnabled.load()&&!faulted&&!read<unsigned>(actor,0xFC)&&!read<unsigned char>(actor,0x140)&&!read<unsigned char>(actor,0x141)&&!call<unsigned>(actor,0x214)&&!call<unsigned>(process,0x408);
 auto& gravity=*reinterpret_cast<float*>(static_cast<unsigned char*>(controller)+0x3D8);
 if(!eligible){if(gravity==lastGravity)gravity=savedGravity;return;}
 auto world=call<void*>(controller,0x98);if(!world)return;
 const double gx=read<float>(world,0x10),gy=read<float>(world,0x14),gz=read<float>(world,0x18);
 const double magnitude=std::hypot(gx,gy,gz);
 if(!std::isfinite(magnitude)||magnitude<1||magnitude>10000||!std::isfinite(gravity)||gravity<=0||gravity>20)return;
 if(gravity!=lastGravity)savedGravity=gravity;
 const double multiplier=jumpGravity*havokPerMetre/magnitude;
 if(multiplier<.05||multiplier>20)return;
 gravity=lastGravity=float(multiplier);
 // Only override a native queued jump; never generate an extra jump from a held key.
 if(read<unsigned>(controller,0x350)==1)*reinterpret_cast<float*>(static_cast<unsigned char*>(controller)+0x3CC)=float(jumpHeightMetres*havokPerMetre);
 const auto now=GetTickCount64();if(now-jumpTraceTick>100){
  char message[256];sprintf_s(message,"jump state=%u request=%u height=%.3fm gravity=%.3fm/s2 multiplier=%.4f z=%.4fm",read<unsigned>(controller,0x270),read<unsigned>(controller,0x350),read<float>(controller,0x3CC)/havokPerMetre,jumpGravity,gravity,read<float>(actor,0x34)/unitsPerMetre);report(message);jumpTraceTick=now;
 }
}
void guardedJump(void* actor) noexcept {__try{tuneJump(actor);}__except(EXCEPTION_EXECUTE_HANDLER){jumpEnabled=false;report("Jump tuning disabled after controller fault");}}
float launchHeight(void* controller,float originalHeight) noexcept {
 __try{
  auto player=*reinterpret_cast<void**>(playerAddress);auto process=player?read<void*>(player,0x60):nullptr;
  if(jumpEnabled&&configured&&requestedEnabled.load()&&!faulted&&process&&call<void*>(process,0x288)==controller&&!read<unsigned char>(player,0x140)&&!read<unsigned char>(player,0x141)){
   tuneJump(player);return float(jumpHeightMetres*unitsPerMetre);
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){jumpEnabled=false;}
 return originalHeight;
}
void __fastcall jumpLaunch(void* controller,void*,float height){
 reinterpret_cast<void(__thiscall*)(void*,float)>(0x8E9260)(controller,launchHeight(controller,height));
}




#ifdef FPA_WEAPON_GAME_TRIAL
LandingGate movementGround{};
bool supportedMovement{},groundObserved{};
void* groundCell{};void* groundController{};
unsigned bypassedLandingSelections{},bypassedNpcSelections{};
LandingOwnerHistory npcLandingHistory{};DWORD landingThread{};
std::atomic<unsigned> landingHistoryEpoch{1};unsigned observedLandingEpoch{};
NpcLandingCache npcWorkerCache{};
SelectorDiagnostics selectorDiagnostics{};ULONGLONG selectorDiagnosticTick{};
unsigned long long landingSelectionLog{};
void updateGround(void* actor) {
 supportedMovement=false;
 if(!actor||actor!=*reinterpret_cast<void**>(playerAddress)||!configured||!requestedEnabled.load()||faulted)return;
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0)) {movementGround={};groundObserved=false;return;}
 auto proc=read<void*>(actor,0x60);auto cell=read<void*>(actor,0x3C);
 auto cc=proc?call<void*>(proc,0x288):nullptr;
 if(!cc||!cell||read<unsigned>(actor,0xFC)||read<unsigned char>(actor,0x141)||call<unsigned>(actor,0x214)||call<unsigned>(proc,0x408)){movementGround={};groundObserved=false;return;}
 if(cell!=groundCell||cc!=groundController){movementGround={};groundObserved=false;groundCell=cell;groundController=cc;}
 const unsigned controller=read<unsigned>(cc,0x270);
 bool nearbySupport=controller==0;
 double supportHeight=std::numeric_limits<double>::quiet_NaN();
 if(controller==2){
  const float x=read<float>(actor,0x2C),y=read<float>(actor,0x30),z=read<float>(actor,0x34);
  const auto support=nearbyLandingSupport(cell,x,y,z);
  nearbySupport=support.found;supportHeight=support.height;
 }
 const bool priorFlight=movementGround.flight;
 supportedMovement=movementGround.update(GetTickCount64()*.001,read<float>(actor,0x34)/unitsPerMetre,controller,nearbySupport,supportHeight);
 if(controller==0)groundObserved=true;
 if(priorFlight!=movementGround.flight){char line[160];sprintf_s(line,"ground flight=%u controller=%u nearby=%u air_s=%.3f",unsigned(movementGround.flight),controller,unsigned(nearbySupport),movementGround.airTime);report(line);}
}
void guardedGround(void* actor) noexcept {__try{updateGround(actor);}__except(EXCEPTION_EXECUTE_HANDLER){supportedMovement=false;groundObserved=false;movementGround={};}}
// Only called by Actor::selectAnimation at 0x72038A. The native getter
// 0x919EF0 is exactly mov eax,[ecx+0x10]; ret. Preserve that read and every
// unsupported caller's result; do not edit controller, animation or action data.
void selectorEvent(SelectorEvent event,void* actor=nullptr,void* context=nullptr) noexcept {selectorDiagnostics.record(event,GetCurrentThreadId(),reinterpret_cast<std::uintptr_t>(actor),reinterpret_cast<std::uintptr_t>(context));}
void drainSelectorDiagnostics(){
 const auto now=GetTickCount64();if(now-selectorDiagnosticTick<1000)return;selectorDiagnosticTick=now;
 const char* names[]={"entry","player_entry","npc_entry","foreign_thread","foreign_player","foreign_npc","null_actor","no_process","no_controller","controller_mismatch","actor_type","base_type","no_root","no_cell","no_history","player_dispatch","npc_dispatch","idle_unknown","exception","publisher_main","publisher_foreign","publisher_invalid","cache_allowed","cache_missing","cache_expired","cache_state","cache_denied","cache_jump","cache_epoch"};
 char summary[1800]{};int used=sprintf_s(summary,"selector_entries owner_thread=%lu drain_thread=%lu",landingThread,GetCurrentThreadId());
 for(unsigned i=0;i<unsigned(SelectorEvent::count)&&used>0;i++){auto& counter=selectorDiagnostics.counters[i];const auto calls=counter.calls.load(std::memory_order_relaxed);const int added=sprintf_s(summary+used,sizeof(summary)-used," %s=%u@%u",names[i],calls,counter.thread.load(std::memory_order_relaxed));if(added<0)break;used+=added;}
 report(summary);
 // Last-value fields are independent atomic hints, not a coherent event tuple.
 for(auto event:{SelectorEvent::foreignNpc,SelectorEvent::controllerMismatch,SelectorEvent::exception}){auto& c=selectorDiagnostics.counters[unsigned(event)];if(!c.calls.load(std::memory_order_relaxed))continue;char detail[192];sprintf_s(detail,"selector_last event=%s thread=%u actor=%08X context=%08X",names[unsigned(event)],c.thread.load(std::memory_order_relaxed),unsigned(c.actor.load(std::memory_order_relaxed)),unsigned(c.context.load(std::memory_order_relaxed)));report(detail);}
}
struct NpcLandingPolicy {const char* reason{};bool observe{},jumpEvidence{},landingPose{};native_idle::Snapshot idle{};};
NpcLandingPolicy npcLandingPolicy(void* actor,void* proc,void* anim){
 NpcLandingPolicy out{};
 if(!configured||!requestedEnabled.load()||faulted){out.reason="disabled";return out;}
 if(!anim){out.reason="missing_animation";return out;}
 if(read<unsigned>(actor,0xFC)){out.reason="dead";return out;}
 if(read<unsigned char>(actor,0x140)||read<unsigned char>(actor,0x141)){out.reason="water";return out;}
 if(call<unsigned>(actor,0x214)){out.reason="sitting";return out;}
 if(call<unsigned>(proc,0x408)){out.reason="knocked";return out;}
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0)){out.reason="menu_vats";return out;}
 out.idle=native_idle::read(anim);
 auto move=read<void*>(anim,0xE4);const unsigned moveGroup=read<unsigned short>(anim,0x4E)&255;
 const bool directional=move&&read<unsigned>(move,0x44)&&npcLandingMotionLayer(moveGroup);
 auto special=read<void*>(anim,0xFC);
 const bool concurrentIdle=native_idle::concurrentLocomotion(out.idle,directional,reinterpret_cast<std::uintptr_t>(special),read<unsigned short>(anim,0x5A)&255,special?read<unsigned>(special,0x44):0);
 if(native_idle::blocking(out.idle)&&!concurrentIdle){out.reason="native_idle";if(out.idle.other120||out.idle.other124)selectorEvent(SelectorEvent::idleUnknown,actor);return out;}

 unsigned weaponType=0,configuredGrip=255;auto entry=call<void*>(proc,0x148);auto form=entry?read<void*>(entry,8):nullptr;
 if(form&&read<unsigned char>(form,4)==0x28){weaponType=read<unsigned char>(form,0xF4);configuredGrip=read<unsigned char>(form,0x101);}
 bool jumpClip=false;
 for(unsigned slot=0;slot<8;slot++){
  auto clip=read<void*>(anim,0xE0+4*slot);if(!clip||!read<unsigned>(clip,0x44))continue;
  const unsigned group=read<unsigned short>(anim,0x4C+slot*2)&255;
  if(excludedGroups[group]){out.reason="excluded_group";return out;}
  if(slot<2&&group==168){jumpClip=true;out.jumpEvidence=true;continue;}
  if(slot<2&&landingOrFallClip(group))out.landingPose=true;
  if(!npcLandingLayerAllowed(slot,group,directional,weaponType,configuredGrip,false)){out.reason="action_layer";return out;}
 }
 out.observe=true;out.reason=jumpClip?"jump_clip":nullptr;return out;
}
struct NpcSelectorDiagnostic {std::uintptr_t actor{};unsigned form{},calls{},suppressed{};ULONGLONG last{},touched{};const char* reason{};};
NpcSelectorDiagnostic npcSelectorDiagnostics[64]{};FILE* npcSelectorOutput{};unsigned npcSelectorFaults{};
void traceNpcSelector(void* actor,void* anim,void* cc,unsigned nativeState,unsigned result,const NpcLandingPolicy& policy,const LandingOwnerHistory::Entry* entry,const LandingSupport& support,bool queued){
 if(!developmentCapture)return;
 const auto now=GetTickCount64();const unsigned form=read<unsigned>(actor,0xC);NpcSelectorDiagnostic* selected=nullptr;
 for(auto& item:npcSelectorDiagnostics)if(item.actor==reinterpret_cast<std::uintptr_t>(actor)&&item.form==form){selected=&item;break;}
 if(!selected){selected=&npcSelectorDiagnostics[0];for(auto& item:npcSelectorDiagnostics)if(item.touched<selected->touched)selected=&item;*selected={};selected->actor=reinterpret_cast<std::uintptr_t>(actor);selected->form=form;}
 ++selected->calls;if(result!=nativeState)++selected->suppressed;selected->touched=now;
 const char* reason=policy.reason?policy.reason:result!=nativeState?"suppressed":queued?"queued_jump":!entry||!entry->groundObserved?"unobserved_ground":entry->gate.flight?"real_flight":!entry->continuous?"cold_history":!support.found?"no_support":!entry->supported?"landing_grace":"native_state";
 if(now-selected->last<100||(selected->reason==reason&&now-selected->last<1000))return;
 selected->last=now;selected->reason=reason;
 unsigned groups[8]{},states[8]{};for(unsigned slot=0;slot<8;slot++){auto clip=anim?read<void*>(anim,0xE0+4*slot):nullptr;groups[slot]=anim?read<unsigned short>(anim,0x4C+slot*2)&255:255;states[slot]=clip?read<unsigned>(clip,0x44):0;}
 if(!npcSelectorOutput){wchar_t path[MAX_PATH]{};wcscpy_s(path,logPath);auto slash=wcsrchr(path,L'\\');if(!slash)return;swprintf_s(slash+1,MAX_PATH-size_t(slash+1-path),L"npc-landing-selector-%lu.jsonl",GetCurrentProcessId());npcSelectorOutput=_wfsopen(path,L"w",_SH_DENYNO);if(!npcSelectorOutput)return;}
 fprintf(npcSelectorOutput,"{\"tick\":%llu,\"stage\":\"main_support_decision\",\"actor\":%u,\"controller\":%u,\"state\":%u,\"result\":%u,\"reason\":\"%s\",\"observe\":%s,\"queuedJump\":%s,\"nearby\":%s,\"groundObserved\":%s,\"flight\":%s,\"supported\":%s,\"calls\":%u,\"allowedDecisions\":%u,\"idlePointers\":[%u,%u,%u,%u,%u],\"groups\":[",now,form,unsigned(reinterpret_cast<std::uintptr_t>(cc)),nativeState,result,reason,policy.observe?"true":"false",queued?"true":"false",support.found?"true":"false",entry&&entry->groundObserved?"true":"false",entry&&entry->gate.flight?"true":"false",entry&&entry->supported?"true":"false",selected->calls,selected->suppressed,unsigned(policy.idle.active),unsigned(policy.idle.pending),unsigned(policy.idle.other120),unsigned(policy.idle.other124),unsigned(policy.idle.history));
 for(unsigned slot=0;slot<8;slot++)fprintf(npcSelectorOutput,"%s[%u,%u]",slot?",":"",groups[slot],states[slot]);
 fprintf(npcSelectorOutput,"],\"idleState\":%u,\"idleSequence\":%u,\"workerSuppressions\":%u,\"faults\":%u}\n",policy.idle.state,unsigned(policy.idle.sequence),npcWorkerCache.overridesFor(reinterpret_cast<std::uintptr_t>(actor),reinterpret_cast<std::uintptr_t>(cc),landingHistoryEpoch.load(std::memory_order_relaxed)),npcSelectorFaults);fflush(npcSelectorOutput);
}
void guardedTraceNpcSelector(void* actor,void* anim,void* cc,unsigned nativeState,unsigned result,const NpcLandingPolicy& policy,const LandingOwnerHistory::Entry* entry,const LandingSupport& support,bool queued) noexcept {
 __try{traceNpcSelector(actor,anim,cc,nativeState,result,policy,entry,support,queued);}__except(EXCEPTION_EXECUTE_HANDLER){++npcSelectorFaults;}
}
unsigned npcLandingSelector(void* context,void* actor,void* proc,void* cc,unsigned nativeState){
 const auto actorKey=reinterpret_cast<std::uintptr_t>(actor);
 auto base=read<void*>(actor,0x1C),loaded=read<void*>(actor,0x5C);
 auto root=loaded?read<void*>(loaded,0x14):nullptr;auto cell=read<void*>(actor,0x3C);
 if(read<unsigned char>(actor,4)!=0x3B){selectorEvent(SelectorEvent::actorType,actor,context);npcWorkerCache.revoke(actorKey);npcLandingHistory.invalidate(actorKey);return nativeState;}
 if(!base||read<unsigned char>(base,4)!=0x2A){selectorEvent(SelectorEvent::baseType,actor,context);npcWorkerCache.revoke(actorKey);npcLandingHistory.invalidate(actorKey);return nativeState;}
 if(!root||!cell){selectorEvent(!root?SelectorEvent::noRoot:SelectorEvent::noCell,actor,context);npcWorkerCache.revoke(actorKey);npcLandingHistory.invalidate(actorKey);return nativeState;}
 auto anim=call<void*>(proc,109*4);const auto policy=npcLandingPolicy(actor,proc,anim);const bool allowed=policy.observe&&!policy.reason;
 const auto now=GetTickCount64();const bool queued=read<unsigned>(cc,0x350)==1;
 const NpcLandingDecision identity{actorKey,reinterpret_cast<std::uintptr_t>(cc),reinterpret_cast<std::uintptr_t>(root),reinterpret_cast<std::uintptr_t>(cell),read<unsigned>(actor,0xC),landingHistoryEpoch.load(std::memory_order_relaxed),unsigned(now),nativeState,false};
 const bool workerJump=npcWorkerCache.takeJump(identity);
 const float x=read<float>(actor,0x2C),y=read<float>(actor,0x30),z=read<float>(actor,0x34);
 LandingSupport support{};support.found=nativeState==0;
 if(policy.observe&&nativeState==2&&!queued)support=nearbyLandingSupport(cell,x,y,z);
 const LandingOwnerSample input{actorKey,reinterpret_cast<std::uintptr_t>(cc),reinterpret_cast<std::uintptr_t>(root),reinterpret_cast<std::uintptr_t>(cell),read<unsigned>(actor,0xC),now*.001,x/unitsPerMetre,y/unitsPerMetre,z/unitsPerMetre,support.height,nativeState,policy.observe,support.found,queued||policy.jumpEvidence||workerJump,policy.landingPose};
 auto entry=npcLandingHistory.observe(input);if(!entry){npcWorkerCache.revoke(actorKey);selectorEvent(SelectorEvent::noHistory,actor,context);return nativeState;}
 const auto result=landingSelectorResult(context,cc,nativeState,allowed,entry->groundObserved,entry->supported,entry->gate.flight,queued);
 auto decision=identity;decision.allow=result!=nativeState;npcWorkerCache.publish(decision);
 if(result!=nativeState)++bypassedNpcSelections;
 guardedTraceNpcSelector(actor,anim,cc,nativeState,result,policy,entry,support,queued);
 return result;
}
unsigned __fastcall landingSelector(void* context,void* actor) noexcept {
 const unsigned nativeState=read<unsigned>(context,0x10);
 __try {
  auto livePlayer=*reinterpret_cast<void**>(playerAddress);
  if(!selectorDiagnostics.enter(GetCurrentThreadId(),landingThread,reinterpret_cast<std::uintptr_t>(actor),reinterpret_cast<std::uintptr_t>(livePlayer),reinterpret_cast<std::uintptr_t>(context))){
   if(!actor||actor==livePlayer||GetCurrentThreadId()==landingThread)return nativeState;
   // Read the native state plus bounded queued-request field from the borrowed controller.
   // No actor/process/scene dereference, physics call, FILE or plain cache write.
   const bool queued=read<unsigned>(context,0xF0)==1;
   const auto outcome=npcWorkerCache.query(reinterpret_cast<std::uintptr_t>(actor),context,unsigned(GetTickCount64()),landingHistoryEpoch.load(std::memory_order_relaxed),nativeState,queued,requestedEnabled.load(std::memory_order_relaxed));
   const auto event=outcome==LandingCacheResult::allowed?SelectorEvent::cacheAllowed:outcome==LandingCacheResult::expired?SelectorEvent::cacheExpired:outcome==LandingCacheResult::state?SelectorEvent::cacheState:outcome==LandingCacheResult::jump?SelectorEvent::cacheJump:outcome==LandingCacheResult::epoch?SelectorEvent::cacheEpoch:outcome==LandingCacheResult::denied?SelectorEvent::cacheDenied:SelectorEvent::cacheMissing;
   selectorEvent(event,actor,context);return outcome==LandingCacheResult::allowed?skipLandingSelection:nativeState;
  }
  if(actor==livePlayer)drainSelectorDiagnostics();
  const auto epoch=landingHistoryEpoch.load(std::memory_order_relaxed);if(epoch!=observedLandingEpoch){npcLandingHistory={};observedLandingEpoch=epoch;}
  auto proc=read<void*>(actor,0x60);if(!proc){selectorEvent(SelectorEvent::noProcess,actor,context);return nativeState;}
  auto cc=call<void*>(proc,0x288);
  if(!cc){selectorEvent(SelectorEvent::noController,actor,context);return nativeState;}
  if(reinterpret_cast<std::uintptr_t>(context)!=reinterpret_cast<std::uintptr_t>(cc)+0x260){selectorEvent(SelectorEvent::controllerMismatch,actor,context);return nativeState;}
  if(actor!=livePlayer){selectorEvent(SelectorEvent::npcDispatch,actor,context);return npcLandingSelector(context,actor,proc,cc,nativeState);}
  selectorEvent(SelectorEvent::playerDispatch,actor,context);
  guardedGround(actor);
  const unsigned result=landingSelectorResult(context,cc,nativeState,
      configured&&requestedEnabled.load()&&!faulted,groundObserved,supportedMovement,
      movementGround.flight,read<unsigned>(cc,0x350)==1);
  if(result!=nativeState){
   ++bypassedLandingSelections;const auto now=GetTickCount64();
   if(now-landingSelectionLog>=1000){char line[160];sprintf_s(line,"supported locomotion selection native_state=%u bypasses=%u; no landing clip started",nativeState,bypassedLandingSelections);report(line);landingSelectionLog=now;}
  }
  return result;
 }__except(EXCEPTION_EXECUTE_HANDLER){selectorEvent(SelectorEvent::exception,actor,context);if(GetCurrentThreadId()==landingThread){npcLandingHistory.invalidate(reinterpret_cast<std::uintptr_t>(actor));npcWorkerCache.revoke(reinterpret_cast<std::uintptr_t>(actor));}return nativeState;}
}
// Verified callsite retains Actor this in ESI; EDX is a volatile fastcall arg.
__declspec(naked) void landingSelectorThunk(){__asm {mov edx,esi} __asm {jmp landingSelector}}
bool writeBranch(std::uintptr_t address,void* function,unsigned char opcode){
 auto site=reinterpret_cast<unsigned char*>(address);DWORD old{};
 if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old))return false;
 const std::int32_t offset=std::int32_t(reinterpret_cast<std::uintptr_t>(function)-(address+5));site[0]=opcode;memcpy(site+1,&offset,4);
 FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused;VirtualProtect(site,5,old,&unused);return true;
}
// AI path update produces a fresh displacement before the game's movement and collision pass.
void __fastcall updateNpcRun(void* mover, void*) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x7DDEE0)(mover);
    if (!configured || !requestedEnabled.load(std::memory_order_relaxed)) return;
    __try {
        auto actor = read<void*>(mover, 0x28);
        if (!actor || actor == *reinterpret_cast<void**>(playerAddress) || read<unsigned char>(actor, 4) != 0x3B) return;
        auto base = read<void*>(actor, 0x1C);
        if (!base || read<unsigned char>(base, 4) != 0x2A) return;
        const auto form = read<unsigned>(actor, 0xC);
        static thread_local npc_sprint::Run runs[256]{};
        auto& run = runs[(form ^ (form >> 8)) & 255];
        const auto flags = read<unsigned>(mover, 0x3C);
        auto proc = read<void*>(actor, 0x60);
        const auto nativeDelta = read<Point>(mover, 0x10);
        bool eligible = proc && read<unsigned char>(mover, 0x77) && !read<unsigned>(actor, 0xFC)
            && !read<unsigned char>(actor, 0x140) && !read<unsigned char>(actor, 0x141)
            && npc_sprint::forwardRun(flags) && std::isfinite(nativeDelta.z)
            && std::isfinite(nativeDelta.x) && std::isfinite(nativeDelta.y)
            && std::hypot(nativeDelta.x, nativeDelta.y) > .001f;
        if (eligible) {
            auto controller = call<void*>(proc, 0x288);
            auto anim = call<void*>(proc, 109 * 4);
            auto clip = anim ? read<void*>(anim, 0xE4) : nullptr;
            eligible = controller && !read<unsigned>(controller, 0x270) && read<unsigned>(controller, 0x350) != 1
                && clip && read<unsigned>(clip, 0x44) && (read<unsigned short>(anim, 0x4E) & 255) == 7
                && !call<bool>(proc, 0x400);
            if (eligible) {
                const auto action = npcLandingPolicy(actor, proc, anim);
                eligible = action.observe && !action.reason && !action.landingPose;
            }
        }
        const float gain = run.scale(reinterpret_cast<std::uintptr_t>(actor), form, GetTickCount64(), eligible);
        if (gain > 1.f) {
            auto delta = reinterpret_cast<Point*>(static_cast<unsigned char*>(mover) + 0x10);
            delta->x = nativeDelta.x * gain;
            delta->y = nativeDelta.y * gain;
#ifndef FPA_DISTRIBUTION
            if (testControl.enabled && gain >= 1.44f && !run.reported) {
                run.reported = true;
                char line[112];
                sprintf_s(line, "Human NPC sprint actor=%08X native_delta=%.3f scaled_delta=%.3f",
                    form, std::hypot(nativeDelta.x, nativeDelta.y), std::hypot(delta->x, delta->y));
                report(line);
            }
#endif
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}

void installNpcSprint() {
    const unsigned char expected[] = {0xE8, 0x20, 0xCF, 0xFF, 0xFF};
    constexpr std::uintptr_t site = 0x7E0FBB;
    if (!memcmp(reinterpret_cast<void*>(site), expected, sizeof(expected))
        && writeBranch(site, reinterpret_cast<void*>(&updateNpcRun), 0xE8))
        report("Human NPC sustained forward sprint installed");
    else report("NPC sprint unavailable: AI movement call differs or could not be installed");
}

void installLandingGuard(){
 // Verified Fallout 1.7.0.3 caller: lea ecx,[ebp+260]; call919EF0;
 // sub eax,0/1/1; cases0/1/2 handle land/fall, default ->720474.
 const unsigned char selector[]={0x8D,0x8D,0x60,0x02,0x00,0x00,0xE8,0x61,0x9B,0x1F,0x00,
     0x83,0xE8,0x00,0x74,0x56,0x83,0xE8,0x01,0x74,0x44,0x83,0xE8,0x01,0x0F,0x85,0xD2,0x00,0x00,0x00};
 const unsigned char actorEntry[]={0x83,0xEC,0x58,0x53,0x55,0x56,0x8B,0xF1};
 const unsigned char controllerReload[]={0x8B,0x6C,0x24,0x4C};
 const unsigned char getter[]={0x8B,0x41,0x10,0xC3};
 if(memcmp(reinterpret_cast<void*>(0x71F3C0),actorEntry,sizeof(actorEntry))||memcmp(reinterpret_cast<void*>(0x720362),controllerReload,sizeof(controllerReload))||memcmp(reinterpret_cast<void*>(0x720384),selector,sizeof(selector))
    ||memcmp(reinterpret_cast<void*>(0x919EF0),getter,sizeof(getter))){
  report("Supported locomotion selector not installed: native caller/getter signature differs");return;
 }
 if(!world_ground_query::configure()){report("Supported locomotion selector not installed: ground query unavailable");return;}
 landingThread=GetCurrentThreadId();
 if(writeBranch(0x72038A,reinterpret_cast<void*>(&landingSelectorThunk),0xE8))
  report("Supported locomotion selector installed: verified actor-owned query result; landing/fall clip dispatch bypassed before side effects; physics unchanged");
}

#endif

void clear() {airMomentum.reset();motionObservation.reset();landingMomentum.reset();trustedCommand={};haveTrustedCommand=false;previousController=0;velocity={};initialized=false;previousCell=previousRoot=0;previousTick=0;}
bool bypass(const char* reason) {
    if(airMomentum.active||landingMomentum.remaining>0){char line[224];sprintf_s(line,"Horizontal continuity bypass reason=%s group=%u controller=%u",reason,diagnosticGroup,diagnosticController);report(line);}
    clear();state.active=false;state.valid=false;state.desiredVelocity={};state.outputVelocity={};state.reason=reason;++state.bypassed;
    return false;
}
bool stockLocomotion(unsigned group) {
    return group==0||(group>=3&&group<=10)||group==15||group==16;
}

bool filter(void* actor,const Point& input,Point& output,float moveTime) {
    ++state.calls;
    if(resetRequested.exchange(false,std::memory_order_relaxed))clear();
    state.enabled=configured&&requestedEnabled.load(std::memory_order_relaxed)&&!faulted;
    if(!state.enabled)return bypass("disabled");
    auto p=*reinterpret_cast<unsigned char**>(playerAddress);
    if(actor!=p||!p||read<unsigned>(p,0xC)!=0x14)return bypass("not player");
    if((!firstPersonEnabled&&!read<unsigned char>(p,0x5A8))||read<unsigned char>(p,0x5AB))return bypass("disabled first person or forced camera");
    if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))return bypass("menu or VATS");
    if(read<unsigned>(p,0xFC)||read<unsigned char>(p,0x140)||read<unsigned char>(p,0x141))return bypass("dead or swimming");
    auto proc=read<void*>(p,0x60);
    if(!proc)return bypass("no process");
    if(call<unsigned>(p,0x214)||call<unsigned>(proc,0x408))return bypass("furniture or knockdown");
    // A drawn, carried weapon does not prohibit locomotion smoothing. Aiming
    // and active attack/reload/equip sequences still retain native movement.
    bool nativeAction=call<bool>(proc,0x400);
    auto cc=call<void*>(proc,0x288);
    // Airborne horizontal carry is supplied through the same native Move input.
    // The native controller still integrates vertical launch/gravity/collision.
    if(!cc)return bypass("missing ground controller");
#ifdef FPA_WEAPON_GAME_TRIAL
    const bool supportedGap=supportedMovement&&groundObserved;
#else
    const bool supportedGap=false;
#endif
    const unsigned controllerState=read<unsigned>(cc,0x270);diagnosticController=controllerState;
    const auto phase=momentumPhase(controllerState,supportedGap,read<unsigned>(cc,0x350));
    if(phase==MomentumPhase::unsupported)return bypass("unsupported controller movement");
    const bool airborne=phase==MomentumPhase::airborne;
    const bool queuedLaunch=phase==MomentumPhase::queued;
    const bool airAnimation=allowAirAnimation(supportedGap,airborne,queuedLaunch,airMomentum.active,landingMomentum.remaining);
    auto animation=read<unsigned char>(p,0x5A8)?call<void*>(proc,109*4):read<void*>(p,0x5EC);
    if(!animation||native_idle::blocking(native_idle::read(animation)))return bypass("scripted or missing animation");
    unsigned baseGroup=read<unsigned short>(animation,0x4C)&255;
    unsigned movementGroup=read<unsigned short>(animation,0x4E)&255;
    auto movementSequence=read<void*>(animation,0xE4);
    // Slot zero is the base/idle sequence. Directional movement lives in slot
    // one and can remain active while slot zero still reports Idle.
    auto airClip=[](unsigned group){return group==168||landingOrFallClip(group);};
    bool directional=movementGroup>=3&&movementGroup<=10;
    directional=directional||movementGroup==15||movementGroup==16||(airAnimation&&airClip(movementGroup));
    unsigned primaryGroup=movementSequence&&read<unsigned>(movementSequence,0x44)!=0&&directional?movementGroup:baseGroup;
    diagnosticGroup=primaryGroup;
    if(excludedGroups[primaryGroup])return bypass("excluded locomotion group");
    if(primaryGroup>=23&&primaryGroup<=163)nativeAction=true;
    if(!stockLocomotion(primaryGroup)&&!(primaryGroup>=23&&primaryGroup<=163)&&!(airAnimation&&airClip(primaryGroup)))return bypass("unclassified locomotion");
    for(unsigned slot=0;slot<8;++slot) {
        auto sequence=read<void*>(animation,0xE0+4*slot);
        // Native ResetSlot leaves pointers present with sequence state zero.
        // They are cached/inactive and must not veto subsequent locomotion.
        if(!sequence||read<unsigned>(sequence,0x44)==0)continue;
        unsigned group=read<unsigned short>(animation,0x4C+2*slot)&255;
        if(excludedGroups[group])return bypass("excluded active animation group");
        if(airAnimation&&airClip(group))continue;
        if(group>=23&&group<=163){nativeAction=true;continue;}
        if(!stockLocomotion(group)&&(group<17||group>22)&&!(slot==2&&group>=171&&group<=173))return bypass("upper-body action");
    }
    auto mover=read<void*>(p,0x184);
    if(!mover||read<std::uintptr_t>(mover,0)!=0xE1EE04)return bypass("unknown mover");
    unsigned flags=read<unsigned>(mover,0x94);
    if(flags&~0x77Fu)return bypass("unsupported movement flags");
    auto cell=read<std::uintptr_t>(p,0x3C);
    auto loaded=read<void*>(p,0x5C);
    auto root=loaded?read<std::uintptr_t>(loaded,0x14):0;
    if(!cell||!root)return bypass("unloaded actor");
    double dt=moveTime, yaw=read<float>(p,0x28);
    if(!std::isfinite(dt)||dt<=0||dt>.1||!std::isfinite(yaw)
        ||!std::isfinite(input.x)||!std::isfinite(input.y)||!std::isfinite(input.z))return bypass("invalid or paused input");
    Vec3 position={read<float>(p,0x2C)/unitsPerMetre,read<float>(p,0x34)/unitsPerMetre,-read<float>(p,0x30)/unitsPerMetre};
    if(!finite(position))return bypass("invalid actor position");
    auto now=GetTickCount64();
    if(initialized&&(root!=previousRoot||reinterpret_cast<std::uintptr_t>(cc)!=previousController||now-previousTick>300||length(position-previousPosition)>1.5))clear();
    motionObservation.sample(position,dt);
    const bool haveMeasurement=motionObservation.valid;
    Vec3 achieved=motionObservation.velocity;
    const Vec3 takeoff=boundedTakeoff(achieved,trustedCommand,haveTrustedCommand&&!nativeAction);
    double c=std::cos(yaw),s=std::sin(yaw);
    double localRight=input.x/(unitsPerMetre*dt),localForward=input.y/(unitsPerMetre*dt);
    Vec3 target={localRight*c+localForward*s,0,localRight*s-localForward*c};
    if(airborne) {
        Vec3 carry{};const bool starting=!airMomentum.active;
        if(!airMomentum.airborne(achieved,.08,carry,motionObservation.fresh))return bypass("airborne without grounded takeoff sample");
        if(starting){char line[192];sprintf_s(line,"Horizontal takeoff carry=(%.3f,%.3f) speed=%.3f m/s",carry.x,carry.z,length(carry));report(line);}
        output=input;double worldY=-carry.z;
        output.x=float((carry.x*c-worldY*s)*unitsPerMetre*dt);
        output.y=float((carry.x*s+worldY*c)*unitsPerMetre*dt);
        velocity=carry;state.desiredVelocity=carry;state.outputVelocity=carry;
        state.valid=true;state.active=true;state.reason="retaining horizontal takeoff velocity";++state.corrected;
        previousPosition=position;previousCell=cell;previousRoot=root;previousController=reinterpret_cast<std::uintptr_t>(cc);previousTick=now;
        return true;
    }
    const bool justLanded=airMomentum.active;
    if(justLanded){velocity=airMomentum.carried;landingMomentum.begin(velocity);}
    if(queuedLaunch)airMomentum.prepareLaunch(takeoff,haveMeasurement);
    else airMomentum.grounded(takeoff,haveMeasurement);
    if(justLanded){char line[192];sprintf_s(line,"Horizontal landing achieved=(%.3f,%.3f) speed=%.3f m/s; bounded landing continuity started",achieved.x,achieved.z,length(achieved));report(line);}
    if((nativeAction&&landingMomentum.remaining<=0)||queuedLaunch){
        // Keep grounded native aiming/action displacement while retaining a
        // recent, identity-checked takeoff sample. Do not clear on launch pose.
        initialized=true;if(!queuedLaunch){velocity=takeoff;haveTrustedCommand=false;}
        previousPosition=position;previousCell=cell;previousRoot=root;
        previousController=reinterpret_cast<std::uintptr_t>(cc);previousTick=now;
        state.active=false;state.valid=false;state.reason=queuedLaunch?"native queued launch":"native aiming/action movement";
        ++state.bypassed;return false;
    }
    // Keyboard turn-in-place animations contain translational root motion even
    // after directional input is released. Treat only keyboard no-input as stop;
    // preserve analog vectors, for which flags alone are not a complete intent.
    if((flags&0x40)&&!(flags&15))target={};
    if(length(target)>15)return bypass("non-locomotion displacement");
    DWORD foregroundProcess=0;GetWindowThreadProcessId(GetForegroundWindow(),&foregroundProcess);
    const bool held=sprintEnabled&&foregroundProcess==GetCurrentProcessId()&&(GetAsyncKeyState(int(sprintKey))&0x8000);
    target=sprintTarget(target,{s,0,-c},held,(flags&0x400)!=0,sprintSpeed);
    velocity=reconcileContact(velocity,achieved,motionObservation.fresh);
    if(landingMomentum.remaining>0)landingMomentum.carry=reconcileContact(landingMomentum.carry,achieved,motionObservation.fresh);
    target=landingMomentum.target(target,(flags&15)!=0,dt);
    state.desiredVelocity=target;
    if(!initialized){velocity=classicEnabled?Vec3{}:target;initialized=true;}
    const bool slowing=length(target)<length(velocity)||dot(target,velocity)<0;
    // A straight segment in velocity space cannot exceed the largest endpoint
    // speed, so diagonals and reversals never create an extra speed boost.
    velocity=classicEnabled?classic_motion::velocity(velocity,target,dt,classicAcceleration,classicFriction,classicStopSpeed):limitVelocityChange(velocity,target,dt,acceleration,braking);
    if(length(target)<.001&&length(velocity)<.015)velocity={};
    double worldY=-velocity.z;
    output=input;
    output.x=float((velocity.x*c-worldY*s)*unitsPerMetre*dt);
    output.y=float((velocity.x*s+worldY*c)*unitsPerMetre*dt);
    // Vertical root motion is bit-for-bit preserved, including jump launches.
    state.outputVelocity=velocity;state.valid=true;state.active=length(target-velocity)>.001;
    state.reason=state.active?(slowing?"braking/turning":"accelerating"):"tracking input";
    if(state.active)++state.corrected;
    trustedCommand=velocity;haveTrustedCommand=true;
    previousPosition=position;previousCell=cell;previousRoot=root;previousController=reinterpret_cast<std::uintptr_t>(cc);previousTick=now;
    return true;
}
bool guardedFilter(void* actor,const Point& input,Point& output,float moveTime) noexcept {
    __try {return filter(actor,input,output,moveTime);}
    __except(EXCEPTION_EXECUTE_HANDLER) {
        faulted=true;bypass("adapter fault");report("Movement smoothing disabled after adapter fault; native movement retained");return false;
    }
}
std::uint32_t __fastcall hook(void* actor,void*,float time,Point* input,std::uint32_t flags) {
    // _ReturnAddress must be evaluated in this ABI entrypoint, not a helper.
    if(_ReturnAddress()!=reinterpret_cast<void*>(inputCaller)||!input)return original(actor,time,input,flags);
    DWORD thread=GetCurrentThreadId();
    if(!updateThread)updateThread=thread;
    if(thread!=updateThread)return original(actor,time,input,flags);
    testControlTick();
    guardedJump(actor);
#ifdef FPA_WEAPON_GAME_TRIAL
    guardedGround(actor);
#endif
    Point adjusted{};
    bool changed=guardedFilter(actor,*input,adjusted,time);
    auto now=GetTickCount64();
    if(now-reportTick>5000) {
        char line[384];sprintf_s(line,"calls=%llu adjusted=%llu bypassed=%llu state=%s desired=(%.3f %.3f) filtered=(%.3f %.3f) m/s",
            state.calls,state.corrected,state.bypassed,state.reason,state.desiredVelocity.x,state.desiredVelocity.z,state.outputVelocity.x,state.outputVelocity.z);
        report(line);reportTick=now;
    }
    // Actor::Move consumes this vector synchronously. Its other inputs, vertical
    // component, return value, collision response and actor facing are unchanged.
    return original(actor,time,changed?&adjusted:input,flags);
}
bool readRate(const wchar_t* ini,const wchar_t* key,double fallback,double& result) {
    wchar_t text[64]{},defaultText[32]{};swprintf_s(defaultText,L"%.1f",fallback);
    GetPrivateProfileStringW(L"Movement",key,defaultText,text,64,ini);
    wchar_t* end=nullptr;result=wcstod(text,&end);
    while(end&&(*end==L' '||*end==L'\t'))++end;
    return end&&end!=text&&!*end&&std::isfinite(result)&&result>=5&&result<=120;
}
bool readExclusions(const wchar_t* ini) {
    wchar_t list[1024]{};
    DWORD size=GetPrivateProfileStringW(L"Profile",L"ExcludeGroups",L"",list,1024,ini);
    if(size>=1023)return false;
    wchar_t* cursor=list;
    while(*cursor) {
        wchar_t* end=nullptr;
        long group=wcstol(cursor,&end,10);
        if(end==cursor||group<0||group>255)return false;
        while(*end==L' '||*end==L'\t')++end;
        if(*end&&*end!=L',')return false;
        excludedGroups[group]=true;
        if(!*end)break;
        cursor=end+1;
        if(!*cursor)return false;
    }
    return true;
}
}

void observeNpc(const binding::Owner& owner) noexcept {
#ifdef FPA_WEAPON_GAME_TRIAL
 if(GetCurrentThreadId()!=landingThread){selectorEvent(SelectorEvent::publisherForeign,owner.actor);return;}
 selectorEvent(SelectorEvent::publisherMain,owner.actor);
 __try{
  const auto actor=owner.actor;const auto key=reinterpret_cast<std::uintptr_t>(actor);
  if(!actor||owner.isPlayer||actor==*reinterpret_cast<void**>(playerAddress)){npcWorkerCache.revoke(key);return;}
  const auto epoch=landingHistoryEpoch.load(std::memory_order_relaxed);if(epoch!=observedLandingEpoch){npcLandingHistory={};observedLandingEpoch=epoch;}
  const auto proc=read<void*>(actor,0x60),loaded=read<void*>(actor,0x5C);const auto root=loaded?read<void*>(loaded,0x14):nullptr;
  if(!proc||proc!=owner.process||root!=owner.loadedRoot||read<void*>(actor,0x3C)!=owner.cell||read<unsigned>(actor,0xC)!=owner.formId){selectorEvent(SelectorEvent::publisherInvalid,actor);npcWorkerCache.revoke(key);npcLandingHistory.invalidate(key);return;}
  const auto cc=call<void*>(proc,0x288);if(!cc){selectorEvent(SelectorEvent::noController,actor);npcWorkerCache.revoke(key);npcLandingHistory.invalidate(key);return;}
  npcLandingSelector(static_cast<unsigned char*>(cc)+0x260,actor,proc,cc,read<unsigned>(cc,0x270));
 }__except(EXCEPTION_EXECUTE_HANDLER){selectorEvent(SelectorEvent::exception,owner.actor);npcWorkerCache.revoke(reinterpret_cast<std::uintptr_t>(owner.actor));npcLandingHistory.invalidate(reinterpret_cast<std::uintptr_t>(owner.actor));}
#else
 (void)owner;
#endif
}

bool install() noexcept {
    if(state.installed)return true;
    auto module=GetModuleHandleW(nullptr);
    if(module!=GetModuleHandleW(L"Fallout3.exe")||reinterpret_cast<std::uintptr_t>(module)!=0x400000)return false;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<unsigned char*>(module)+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",logPath,MAX_PATH);
    if(!n||n>=MAX_PATH-80)return false;
    wcscat_s(logPath,L"\\FalloutProceduralAnimation");CreateDirectoryW(logPath,nullptr);wcscat_s(logPath,L"\\movement-runtime.log");
    wchar_t ini[MAX_PATH]{};
    if(!GetModuleFileNameW(nullptr,ini,MAX_PATH))return false;
    auto slash=wcsrchr(ini,L'\\');if(!slash)return false;
    wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-ini),L"Data\\FOSE\\Plugins\\FalloutProceduralAnimation.ini");
    if(GetPrivateProfileIntW(L"Profile",L"Version",1,ini)!=1||!readExclusions(ini)) {
        report("Invalid Profile version or ExcludeGroups; movement smoothing not installed");return false;
    }
    unsigned on=GetPrivateProfileIntW(L"Movement",L"Enabled",1,ini);
    if(on>1||!readRate(ini,L"Acceleration",10.,acceleration)||!readRate(ini,L"Braking",18.,braking)) {
        report("Invalid Movement profile; Enabled must be 0/1 and rates 5..120 m/s^2");return false;
    }
    configured=on!=0;
#ifdef FPA_WEAPON_GAME_TRIAL
    wchar_t motionIni[MAX_PATH]{};wcscpy_s(motionIni,ini);auto motionSlash=wcsrchr(motionIni,L'\\');
    wcscpy_s(motionSlash+1,MAX_PATH-size_t(motionSlash+1-motionIni),L"FalloutMesquidaMotion.ini");
#ifndef FPA_DISTRIBUTION
    testControl.configure(motionIni);
    if(testControl.enabled){const bool inputReady=game_test::input::install(testInputSample);testDirectionRunner=inputReady?dispatchTestDirection:nullptr;report(inputReady?"Game-only native movement query hook installed":"Game-only movement query unavailable: unsupported code or existing patch");}
    if(testControl.enabled)report(installTestMainLoop()?"Game-only main-menu control hook installed":"Game-only main-menu hook unavailable: existing patch or unsupported code");
#endif
    configured=GetPrivateProfileIntW(L"Movement",L"Enabled",1,motionIni)!=0;classicEnabled=true;
    auto rate=[&](const wchar_t* key,const wchar_t* fallback,double low,double high){wchar_t value[40]{};GetPrivateProfileStringW(L"Movement",key,fallback,value,40,motionIni);const double result=wcstod(value,nullptr);return std::isfinite(result)?std::clamp(result,low,high):low;};
    classicAcceleration=rate(L"Acceleration",L"10",1.,40.);classicFriction=rate(L"Friction",L"6",1.,20.);classicStopSpeed=rate(L"StopSpeed",L"1.3",.1,5.);
    sprintEnabled=GetPrivateProfileIntW(L"Sprint",L"Enabled",0,motionIni)!=0;
    sprintKey=GetPrivateProfileIntW(L"Sprint",L"KeyVK",VK_LSHIFT,motionIni);if(sprintKey<1||sprintKey>254)sprintEnabled=false;
    wchar_t sprintValue[40]{};GetPrivateProfileStringW(L"Sprint",L"SpeedMetersPerSecond",L"5.8",sprintValue,40,motionIni);const double parsedSprint=wcstod(sprintValue,nullptr);sprintSpeed=std::isfinite(parsedSprint)?std::clamp(parsedSprint,3.,9.):5.8;
    if(sprintEnabled)report("Forward sprint enabled");
    jumpEnabled=GetPrivateProfileIntW(L"Jump",L"Enabled",1,motionIni)!=0;
    auto jumpRate=[&](const wchar_t* key,const wchar_t* fallback,double low,double high){wchar_t value[40]{};GetPrivateProfileStringW(L"Jump",key,fallback,value,40,motionIni);wchar_t* end=nullptr;const double result=wcstod(value,&end);return end!=value&&!*end&&std::isfinite(result)?std::clamp(result,low,high):wcstod(fallback,nullptr);};
    jumpHeightMetres=jumpRate(L"HeightMeters",L"0.55",.2,1.2);jumpGravity=jumpRate(L"Gravity",L"9.81",5.,20.);
    const unsigned char gravitySignature[]={0xD9,0x86,0xD8,0x03,0x00,0x00};
    const unsigned char heightSignature[]={0xD9,0x99,0xCC,0x03,0x00,0x00};
    if(memcmp(reinterpret_cast<void*>(0x96BA7C),gravitySignature,sizeof(gravitySignature))||memcmp(reinterpret_cast<void*>(0x8E9274),heightSignature,sizeof(heightSignature))){jumpEnabled=false;report("Jump tuning rejected: controller signatures differ");}
    if(jumpEnabled)report("Player jump tuning: native request/contacts; Earth-gravity controller and configurable jump height");
#endif
    unsigned firstPerson=GetPrivateProfileIntW(L"Locomotion",L"FirstPerson",1,ini);
    if(firstPerson>1){report("Invalid Locomotion FirstPerson flag; expected 0 or 1");return false;}
    firstPersonEnabled=firstPerson!=0;
    auto slot=reinterpret_cast<void**>(playerTable+0x250);
    const unsigned char signature[]={0x83,0xEC,0x18,0x53,0x56,0x8B,0xF1};
    const unsigned char callSignature[]={0xFF,0xD2};
    if(*slot!=reinterpret_cast<void*>(actorMoveAddress)
        ||memcmp(reinterpret_cast<void*>(actorMoveAddress),signature,sizeof(signature))
        ||memcmp(reinterpret_cast<void*>(inputCaller-2),callSignature,sizeof(callSignature))) {
        report("Movement hook rejected: unsupported code or another player-movement hook");return false;
    }
    DWORD old=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return false;
    original=reinterpret_cast<Move>(*slot);*slot=reinterpret_cast<void*>(&hook);
    DWORD unused=0;VirtualProtect(slot,sizeof(void*),old,&unused);
    if(jumpEnabled){
        auto site=reinterpret_cast<unsigned char*>(0x766907);const std::int32_t expected=std::int32_t(0x8E9260-(0x766907+5));
        if(site[0]==0xE8&&!memcmp(site+1,&expected,4)){
            DWORD protect;if(VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect)){
                const std::int32_t relative=std::int32_t(reinterpret_cast<std::uintptr_t>(&jumpLaunch)-(0x766907+5));memcpy(site+1,&relative,4);
                FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused;VirtualProtect(site,5,protect,&unused);
                report("Player native jump launch hook installed; NPC height unchanged");
            }else jumpEnabled=false;
        }else {jumpEnabled=false;report("Jump launch hook rejected: another patch or unsupported code");}
    }
    #ifdef FPA_WEAPON_GAME_TRIAL
    installLandingGuard();
    if (GetPrivateProfileIntW(L"Sprint", L"NpcEnabled", 1, motionIni)) installNpcSprint();
#endif
    state.installed=true;state.enabled=configured;state.reason="waiting for player movement";
    char line[192];sprintf_s(line,"Installed player-only movement filter; enabled=%d acceleration=%.1f braking=%.1f m/s^2; native vertical movement preserved; horizontal takeoff momentum retained",configured,acceleration,braking);report(line);
    if(classicEnabled)report("Classic ground response active: directional acceleration and friction; native collision, jumping and air movement retained");
    return true;
}
void setEnabled(bool enabled) noexcept {
    if(requestedEnabled.exchange(enabled,std::memory_order_relaxed)!=enabled) {
#ifdef FPA_WEAPON_GAME_TRIAL
        landingHistoryEpoch.fetch_add(1,std::memory_order_relaxed);
#endif
        resetRequested.store(true,std::memory_order_relaxed);
        state.active=false;state.valid=false;
    }
    state.enabled=configured&&enabled&&!faulted;
}
void reset() noexcept {
#ifdef FPA_WEAPON_GAME_TRIAL
landingHistoryEpoch.fetch_add(1,std::memory_order_relaxed);
#endif
resetRequested.store(true,std::memory_order_relaxed);state.active=false;state.valid=false;}
void testControlTick() noexcept {
#ifndef FPA_DISTRIBUTION
 if(!testControl.enabled||testTickActive)return;
 const auto thread=GetCurrentThreadId();if(!updateThread)updateThread=thread;if(thread!=updateThread)return;
 testTickActive=true;
 __try {
  auto player=*reinterpret_cast<void**>(playerAddress);bool safe=false;const char* reason="unloaded";
  auto loaded=player?read<void*>(player,0x5C):nullptr;
  const bool bodyLoaded=loaded&&read<void*>(loaded,0x14);
  const bool mainMenu=*reinterpret_cast<unsigned char*>(0x11797C4+(1013-1001))!=0&&!bodyLoaded&&*reinterpret_cast<void**>(0x10770AC);
  testControl.phase=bodyLoaded?"in_game":testControl.loading?"loading":mainMenu?"main_menu":"unloaded";
  if(mainMenu)reason="main_menu";
  if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))reason="menu_or_vats";
  else if(player&&read<void*>(player,0x60)&&read<void*>(player,0x5C)&&read<void*>(player,0x3C)){
   auto proc=read<void*>(player,0x60);auto anim=call<void*>(proc,109*4);
   if(read<unsigned>(player,0xFC))reason="dead";
   else if(call<unsigned>(player,0x214)||call<unsigned>(proc,0x408))reason="native_action";
   else if(!anim||native_idle::blocking(native_idle::read(anim)))reason="native_idle";
   else {safe=true;reason="ready";}
  }
  testControl.inputQueries=game_test::input::queryCount;testControl.syntheticQueries=game_test::input::syntheticCount;testControl.lastSyntheticTick=game_test::input::lastSyntheticTick;
  testControl.tick(GetTickCount64(),safe,reason,testDirectionRunner,mainMenu,nativeTestLoadCompatible()?loadTestSave:nullptr,game_test_menu::acknowledgeKnownNotice);

 }__except(captureTestFault(GetExceptionInformation())){char detail[192];sprintf_s(detail,"Game test fault: stage=%u exception=%08X address=%08X",nativeTestFaultStage,nativeTestException,unsigned(nativeTestExceptionAddress));report(detail);char registers[300];sprintf_s(registers,"Game test exception context: access=%u bad=%08X eax=%08X ecx=%08X edx=%08X esi=%08X edi=%08X ebp=%08X esp=%08X eip=%08X ebx=%08X",unsigned(nativeTestAccess),unsigned(nativeTestBadAddress),nativeTestRegisters[0],nativeTestRegisters[1],nativeTestRegisters[2],nativeTestRegisters[3],nativeTestRegisters[4],nativeTestRegisters[5],nativeTestRegisters[6],nativeTestRegisters[7],nativeTestRegisters[8]);report(registers);if(nativeTestNavmeshCaptured){char meshLine[180];sprintf_s(meshLine,"Game test navmesh: pointer=%08X form=%08X info=%08X count=%u index=%u",nativeTestNavmesh,nativeTestNavmeshForm,nativeTestNavmeshInfo,nativeTestNavmeshCount,nativeTestRegisters[4]);report(meshLine);}for(unsigned i=0;i<nativeTestStackBytes/sizeof(unsigned);i+=4){char stackLine[128];sprintf_s(stackLine,"Game test stack +%02X: %08X %08X %08X %08X",i*4,nativeTestStack[i],nativeTestStack[i+1],nativeTestStack[i+2],nativeTestStack[i+3]);report(stackLine);}testControl.active=false;testDirectionRunner=nullptr;testControl.status="failed";testControl.reason="native_test_fault";testControl.write(GetTickCount64(),nullptr);testControl.enabled=false;}
 testTickActive=false;
#endif
}
Telemetry telemetry() noexcept {return state;}
}
