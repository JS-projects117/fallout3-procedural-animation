#include "../src/plugin/landing_selector.hpp"
#include "../src/plugin/landing_gate.hpp"
#include "../src/plugin/native_idle.hpp"
#include "../src/plugin/selector_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
struct FakeController {std::array<unsigned char,0x400> data{};};
unsigned raw(const void* context){unsigned result{};std::memcpy(&result,static_cast<const unsigned char*>(context)+0x10,4);return result;}
void state(FakeController& controller,unsigned value){std::memcpy(controller.data.data()+0x270,&value,4);}
// Native selector branch observed at 0x72038F. The default path reaches
// ordinary directional selection without setting landing action 12 or calling
// the landing side-effect routine. Test a stale falling clip too.
struct Selection {unsigned group{7};unsigned action{unsigned(-1)},landEvents{};};
Selection nativeSelection(unsigned query,bool priorFall){
 Selection result{};
 if(query==0&&priorFall){result.group=179;result.action=12;++result.landEvents;}
 else if(query==1||query==2)result.group=174;
 return result;
}
int main(){
 fpa::SelectorDiagnostics diagnostic;check(!diagnostic.enter(2,1,1,2,3),"foreign thread returns before actor dereference");check(diagnostic.counters[unsigned(fpa::SelectorEvent::foreignNpc)].calls==1,"foreign NPC counted");check(!diagnostic.enter(2,1,2,2,3),"foreign player fallback counted");check(!diagnostic.enter(1,1,0,2,3),"null actor fallback counted");check(diagnostic.enter(1,1,2,2,3),"main player can drain counters");check(diagnostic.counters[unsigned(fpa::SelectorEvent::entry)].calls==4,"all preguard hook calls counted");


 fpa::native_idle::Snapshot concurrentIdle{};concurrentIdle.valid=true;concurrentIdle.active=1;concurrentIdle.hasSequence=true;concurrentIdle.sequence=123;concurrentIdle.state=2;
 check(fpa::native_idle::blocking(concurrentIdle),"concurrent special idle still owns the pose");
 check(fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,2,1),"exact active special idle can coexist with lower locomotion selection");
 check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,false,123,2,1),"stationary fullbody idle remains excluded");
 check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,124,2,1),"stale idle sequence cannot authorize terrain selection");
 check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,142,1)&&!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,2,0),"action and inactive special sequence remain excluded");
 for(unsigned group : {3u,4u,5u,6u,7u,8u,9u,10u,15u,16u})
  check(fpa::native_idle::movingUnderIdle(false,true,group,true,concurrentIdle,123,2,1),"NPC walks, runs and turns keep procedural legs under matching idle");
 for(unsigned group : {0u,1u,2u,11u,14u,17u,168u,170u})
  check(!fpa::native_idle::movingUnderIdle(false,true,group,true,concurrentIdle,123,2,1),"unrelated lower groups remain native");
 check(!fpa::native_idle::movingUnderIdle(true,true,7,true,concurrentIdle,123,2,1)
    && !fpa::native_idle::movingUnderIdle(false,false,7,true,concurrentIdle,123,2,1)
    && !fpa::native_idle::movingUnderIdle(false,true,3,false,concurrentIdle,123,2,1)
    && !fpa::native_idle::movingUnderIdle(false,true,7,true,concurrentIdle,124,2,1),"player, airborne, inactive movement and other idle remain excluded");
 concurrentIdle.pending=5;check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,2,1),"pending idle transition remains excluded");concurrentIdle.pending=0;
 concurrentIdle.other120=6;check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,2,1),"unknown idle channel remains excluded");concurrentIdle.other120=0;
 concurrentIdle.state=1;check(!fpa::native_idle::concurrentLocomotion(concurrentIdle,true,123,2,1),"unconfirmed idle lifecycle remains excluded");
 FakeController player{},npc{};void* context=player.data.data()+0x260;
 for(unsigned value:{0u,1u,2u,3u,11u}){
  state(player,value);auto before=player.data;
  unsigned selected=fpa::landingSelectorResult(context,&player,raw(context),true,true,true,false,false);
  check(selected==((value==0||value==2)?3:value),"only native grounded/falling selection can be skipped");
  check(player.data==before,"controller bytes never changed");
  check(fpa::landingSelectorResult(npc.data.data()+0x260,&player,value,true,true,true,false,false)==value,"NPC context unchanged");
  check(fpa::landingSelectorResult(context,&player,value,false,true,true,false,false)==value,"disabled/menu policy unchanged");
  check(fpa::landingSelectorResult(context,&player,value,true,false,true,false,false)==value,"unobserved ground unchanged");
  check(fpa::landingSelectorResult(context,&player,value,true,true,false,false,false)==value,"unsupported floor unchanged");
  check(fpa::landingSelectorResult(context,&player,value,true,true,true,true,false)==value,"real flight unchanged");
  check(fpa::landingSelectorResult(context,&player,value,true,true,true,false,true)==value,"queued real jump unchanged");
 }
 for(int hz:{30,60,120}){
  fpa::LandingGate gate;gate.update(0,10,0,true,9.9);
  for(int frame=1;frame<=hz*3;++frame){
   double t=double(frame)/hz,height=10-.7*t;unsigned physical=frame%3?2u:0u;state(player,physical);
   bool supported=gate.update(t,height,physical,true,height-.1);
   auto query=fpa::landingSelectorResult(context,&player,raw(context),true,true,supported,gate.flight,false);
   auto chosen=nativeSelection(query,true);
   check(chosen.group==7&&chosen.action==unsigned(-1)&&chosen.landEvents==0,"supported decline never starts or restarts landing; walk/run survives");
  }
 }
 fpa::LandingGate jump; jump.update(0,10,0,true,9.9);
 jump.update(.01,10.01,1,true,9.9);jump.update(.10,10.3,2,false);jump.update(.19,10.1,2,false);
 bool supported=jump.update(.20,10,0,true,9.9);
 unsigned result=fpa::landingSelectorResult(context,&player,0,true,true,supported,jump.flight,false);
 check(nativeSelection(result,true).landEvents==1,"real landing retains native clip, action and side effects during grace");
 check(!fpa::landingSelectorResult(nullptr,nullptr,0,true,true,true,false,false),"null ownership never grants override");
 check(fpa::npcLandingLayerAllowed(7,2,true,0,255,false),"moving NPC residual upper idle admitted");
 check(!fpa::npcLandingLayerAllowed(0,2,true,0,255,false)&&!fpa::npcLandingLayerAllowed(7,2,false,0,255,false),"fullbody or nonmoving special idle remains native");
 check(fpa::npcLandingLayerAllowed(6,173,true,5,173,false)&&!fpa::npcLandingLayerAllowed(6,172,true,5,173,false),"only weapon-configured passive grip admitted");
 check(!fpa::npcLandingLayerAllowed(1,168,true,5,173,false)&&!fpa::npcLandingLayerAllowed(4,142,true,5,173,false)&&!fpa::npcLandingLayerAllowed(1,3,true,5,173,true),"jump reload and excluded groups preserve native selection");
 // Each NPC owns independent copied history, including unknown-ground seeding.
 fpa::LandingOwnerHistory history;
 const auto controller=reinterpret_cast<std::uintptr_t>(&npc);
 fpa::LandingOwnerSample sample{100,controller,200,300,400,0,0,0,10,9.9,0,true,true,false};
 auto entry=history.observe(sample);check(entry&&!entry->supported,"first ground observation seeds but preserves unknown landing");
 check(!history.observe(sample)->supported,"duplicate timestamp cannot warm unknown ground");
 sample.time=.016;entry=history.observe(sample);check(entry->supported&&entry->groundObserved,"second continuous ground sample admits supported selection");
 for(unsigned frame=2;frame<100;frame++){
  sample.time=frame*.016;sample.state=frame%3?2:0;sample.z=10+frame*.008;sample.supportHeight=sample.z-.12;
  entry=history.observe(sample);const auto query=fpa::landingSelectorResult(npc.data.data()+0x260,&npc,sample.state,true,entry->groundObserved,entry->supported,entry->gate.flight,false);
  check(query==3,"NPC uphill supported state alternation never starts tripping");
 }
 auto second=sample;second.actor=101;second.form=401;second.state=2;check(!history.observe(second)->groundObserved,"another NPC cannot inherit grounded history");
 sample.time+=.016;sample.queuedJump=true;sample.state=0;entry=history.observe(sample);check(entry->gate.flight&&!entry->supported,"queued jump preserved before state1");
 sample.time+=.016;sample.state=1;sample.queuedJump=false;sample.z+=.1;entry=history.observe(sample);check(entry->gate.flight,"real NPC launch remains flight");
 sample.time+=.016;sample.state=2;sample.z+=.1;entry=history.observe(sample);check(entry->gate.flight&&!entry->supported,"nearby plane cannot erase actual jump");
 sample.time+=.016;sample.state=0;entry=history.observe(sample);check(!entry->supported,"real NPC landing grace preserves native side effects");
 sample.time+=1;entry=history.observe(sample);check(!entry->supported,"long sample gap cannot suppress unknown landing");
 sample.time+=.016;sample.eligible=false;entry=history.observe(sample);check(!entry->groundObserved,"scripted/dead/swim policy clears history");
 sample.time+=.016;sample.eligible=true;sample.state=2;entry=history.observe(sample);check(!entry->groundObserved,"unsafe exit requires observed ground again");
 sample.time+=.016;sample.state=0;history.observe(sample);for(unsigned i=0;i<32;i++){sample.time+=.016;history.observe(sample);}
 check(history.observe(sample)->supported,"safe ground reacquired after unknown-air landing grace");
 sample.time+=.016;sample.root++;sample.state=2;check(!history.observe(sample)->groundObserved,"skeleton replacement invalidates history");
 sample.state=0;sample.time+=.016;history.observe(sample);sample.time+=.016;sample.x+=3;check(!history.observe(sample)->supported,"teleport seed preserves unknown landing");
 sample.time-=1;check(!history.observe(sample)->supported,"clock rewind resets history");
 auto invalid=sample;invalid.x=std::numeric_limits<double>::quiet_NaN();check(!history.observe(invalid),"invalid coordinate fails closed");check(!history.observe(sample)->supported,"invalid sample clears previous support");
 history.invalidate(sample.actor);check(!history.observe(sample)->supported,"explicit invalidation seeds native behavior");
 for(unsigned i=0;i<100;i++){auto other=sample;other.actor=1000+i;other.form=2000+i;other.time=10+i*.01;history.observe(other);}
 sample.time=12;sample.state=2;check(!history.observe(sample)->groundObserved,"bounded eviction never reuses another actor's support");
 // Native118/11C idle ownership differs from the shifted SDK labels. Replay
 // history at128 must not veto walking after a completed idle has been recorded.
 std::array<unsigned char,0x130> animation{};std::uint32_t replay=0x12345678;std::memcpy(animation.data()+0x128,&replay,4);
 auto idle=fpa::native_idle::read(animation.data());check(idle.history==replay&&!fpa::native_idle::blocking(idle),"replay list128 is not a queued script");
 std::uint32_t pending=1;std::memcpy(animation.data()+0x11C,&pending,4);check(fpa::native_idle::blocking(fpa::native_idle::read(animation.data())),"actual queued11C preserves native idle");
 idle={};idle.valid=true;idle.active=1;idle.state=3;idle.hasSequence=true;check(!fpa::native_idle::blocking(idle),"native finished active idle is no longer blocking");
 idle.state=2;check(fpa::native_idle::blocking(idle),"active scripted idle remains authoritative");idle.state=3;idle.hasSequence=false;check(fpa::native_idle::blocking(idle),"unfinished active idle preserves native ownership");
 idle.active=0;idle.other120=1;check(fpa::native_idle::blocking(idle),"unclassified120 idle channel remains protected");idle.other120=0;idle.other124=1;check(fpa::native_idle::blocking(idle),"unclassified124 idle channel remains protected");
 check(fpa::npcLandingLayerAllowed(7,2,fpa::npcLandingMotionLayer(174),0,255,false),"passive upper idle cannot self-lock supported fall recovery");
 check(fpa::npcLandingLayerAllowed(1,174,false,0,255,false)&&fpa::npcLandingLayerAllowed(0,179,false,0,255,false),"known fall landing layers do not destroy physical support history");
 check(!fpa::npcLandingLayerAllowed(7,174,false,0,255,false)&&!fpa::npcLandingLayerAllowed(1,178,false,0,255,false),"unrelated slots and PipBoy remain excluded");
 fpa::LandingOwnerHistory jumpHistory;auto authored=sample;authored.time=0;authored.state=0;authored.queuedJump=false;authored.landingPose=false;authored.x=0;authored.z=10;
 jumpHistory.observe(authored);authored.time=.016;jumpHistory.observe(authored);authored.time=.032;authored.queuedJump=true;entry=jumpHistory.observe(authored);check(entry->gate.flight&&!entry->supported,"authored jump start keeps flight evidence");
 authored.time=.048;authored.queuedJump=false;authored.landingPose=true;entry=jumpHistory.observe(authored);check(!entry->supported,"landing after missed controller1 retains native grace");
 fpa::LandingOwnerHistory unknown;authored.time=0;authored.state=2;entry=unknown.observe(authored);check(entry->gate.flight&&!entry->supported,"cold airborne history is conservatively real flight");authored.time=.016;authored.state=0;entry=unknown.observe(authored);check(!entry->supported,"unknown-air first landing not suppressed");
 fpa::LandingOwnerHistory coldLanding;authored.time=0;entry=coldLanding.observe(authored);authored.time=.016;entry=coldLanding.observe(authored);check(!entry->supported,"cold active landing preserves grace beyond first tick");
 std::puts("Landing selector: native fallback, owned controller immutability, downhill and real-jump regressions passed");
}
