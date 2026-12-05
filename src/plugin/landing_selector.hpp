#pragma once
#include <cstdint>
#include <array>
#include <cmath>
#include "landing_gate.hpp"
namespace fpa {
// This is the return of one animation-selector call, not a controller state.
// At 0x72038F, cases 0/1/2 select landing/fall; default skips that selection
// and lets the native directional locomotion path choose its normal group.
constexpr unsigned skipLandingSelection=3;
inline unsigned landingSelectorResult(const void* context,const void* ownedController,
    unsigned nativeState,bool enabled,bool groundObserved,bool supported,
    bool realFlight,bool queuedJump) noexcept {
    const bool ownedContext=ownedController&&context&&
        reinterpret_cast<std::uintptr_t>(context)==reinterpret_cast<std::uintptr_t>(ownedController)+0x260;
    if(ownedContext&&enabled&&groundObserved&&supported&&!realFlight&&!queuedJump
        &&(nativeState==0||nativeState==2))return skipLandingSelection;
    return nativeState;
}
inline bool npcLandingMotionLayer(unsigned group){return (group>=3&&group<=10)||group==15||group==16||group==168||landingOrFallClip(group);}
inline bool npcLandingLayerAllowed(unsigned slot,unsigned group,bool directional,unsigned weaponType,unsigned configuredGrip,bool excluded){
 if(excluded)return false;
 // Only the native locomotion slots may retain a fall/landing layer while
 // physical support history determines whether a genuine flight occurred.
 if(slot<2&&landingOrFallClip(group))return true;
 if(directional&&slot>=2&&(group==1||group==2))return true;
 if(group==0||(group>=3&&group<=10)||group==15||group==16||(group>=17&&group<=22))return true;
 return weaponType>=3&&weaponType<=9&&group>=171&&group<=173&&group==configuredGrip;
}
// Bounded copied history. No retained engine pointer is dereferenced here.
struct LandingOwnerSample {
 std::uintptr_t actor{},controller{},root{},cell{};unsigned form{};
 double time{},x{},y{},z{},supportHeight{};unsigned state{};
 bool eligible{},nearby{},queuedJump{},landingPose{};
};
struct LandingOwnerHistory {
 struct Entry {LandingOwnerSample sample{};LandingGate gate{};bool used{},groundObserved{},supported{},continuous{};};
 std::array<Entry,64> entries{};
 void invalidate(std::uintptr_t actor){for(auto& e:entries)if(e.used&&e.sample.actor==actor)e={};}
 Entry* observe(const LandingOwnerSample& input){
  if(!input.actor||!input.controller||!input.root||!input.cell||!input.form||!std::isfinite(input.time)||!std::isfinite(input.x)||!std::isfinite(input.y)||!std::isfinite(input.z)){invalidate(input.actor);return nullptr;}
  Entry* selected=nullptr;
  for(auto& e:entries)if(e.used&&e.sample.actor==input.actor){selected=&e;break;}
  if(!selected){for(auto& e:entries)if(!e.used){selected=&e;break;}}
  if(!selected){selected=&entries[0];for(auto& e:entries)if(e.sample.time<selected->sample.time)selected=&e;}
  auto& e=*selected;
  const double delta=input.time-e.sample.time;
  const double dx=input.x-e.sample.x,dy=input.y-e.sample.y,dz=input.z-e.sample.z;
  const bool reset=!e.used||!e.sample.eligible||!input.eligible||e.sample.actor!=input.actor||e.sample.form!=input.form||e.sample.controller!=input.controller||e.sample.root!=input.root||e.sample.cell!=input.cell||delta<0||delta>.2||dx*dx+dy*dy+dz*dz>2.25;
  if(reset)e={};e.used=true;e.sample=input;
  if(!input.eligible)return &e;
  if(!reset&&delta>0)e.continuous=true;
  // A cold actor already airborne has unknown takeoff history. Preserve its
  // first landing, and preserve authored jump evidence even if state1 is missed.
  if(input.state!=0&&!e.groundObserved)e.gate.flight=true;
  if(input.state==0&&((reset&&input.landingPose)||e.gate.flight))e.gate.landingUntil=input.time+.45;
  const bool priorGround=e.groundObserved;
  e.supported=e.gate.update(input.time,input.z,input.state,input.nearby,input.supportHeight)&&e.continuous&&priorGround;
  if(input.state!=0&&!priorGround){e.gate.flight=true;e.supported=false;}
  if(reset&&input.state==0&&input.landingPose){e.gate.landingUntil=input.time+.45;e.supported=false;}
  if(input.queuedJump){e.gate.flight=true;e.supported=false;}
  if(input.state==0)e.groundObserved=true;
  return &e;
 }
};

}
