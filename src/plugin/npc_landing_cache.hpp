#pragma once
#include <atomic>
#include <array>
#include <cstdint>
namespace fpa {
struct NpcLandingDecision {
 std::uintptr_t actor{},controller{},root{},cell{};unsigned form{},epoch{},tick{},state{};bool allow{};
};
enum class LandingCacheResult {missing,concurrent,expired,epoch,state,denied,jump,allowed};
// Single main-thread publisher; bounded lock-free worker lookup. ALL payload
// fields are atomic and sequentially consistent. The version check rejects a
// concurrent publication; no plain-payload seqlock data race or spinning exists.
struct NpcLandingCache {
 struct Slot {
  std::atomic<unsigned> version{0},form{0},epoch{0},tick{0},state{0},allow{0},jump{0},overrides{0};
  std::atomic<std::uintptr_t> actor{0},controller{0},root{0},cell{0};
 };
 std::array<Slot,64> slots{};unsigned next{}; // next is publisher-only
 static bool snapshot(const Slot& slot,NpcLandingDecision& out,unsigned* token=nullptr){
  const unsigned before=slot.version.load();if(before&1)return false;
  out={slot.actor.load(),slot.controller.load(),slot.root.load(),slot.cell.load(),slot.form.load(),slot.epoch.load(),slot.tick.load(),slot.state.load(),slot.allow.load()!=0};
  if(before!=slot.version.load())return false;if(token)*token=before;return true;
 }
 static LandingCacheResult finalPermit(const Slot& slot,unsigned version){
  if(slot.jump.load())return LandingCacheResult::jump;
  if(slot.version.load()!=version)return LandingCacheResult::concurrent;
  if(!slot.allow.load())return LandingCacheResult::denied;
  if(slot.version.load()!=version)return LandingCacheResult::concurrent;
  return LandingCacheResult::allowed;
 }
 void publish(const NpcLandingDecision& input){
  Slot* found=nullptr;for(auto& slot:slots)if(slot.actor.load()==input.actor){found=&slot;break;}
  if(!found){for(auto& slot:slots)if(!slot.actor.load()){found=&slot;break;}}
  if(!found)found=&slots[next++%slots.size()];
  const bool same=found->actor.load()==input.actor&&found->controller.load()==input.controller&&found->root.load()==input.root&&found->cell.load()==input.cell&&found->form.load()==input.form&&found->epoch.load()==input.epoch;
  found->version.fetch_add(1);if(!same){found->jump.store(0);found->overrides.store(0);}
  found->actor.store(input.actor);found->controller.store(input.controller);found->root.store(input.root);found->cell.store(input.cell);found->form.store(input.form);found->epoch.store(input.epoch);found->tick.store(input.tick);found->state.store(input.state);found->allow.store(input.allow?1:0);found->version.fetch_add(1);
 }
 unsigned overridesFor(std::uintptr_t actor,std::uintptr_t controller,unsigned epoch)const{for(const auto& slot:slots)if(slot.actor.load()==actor&&slot.controller.load()==controller&&slot.epoch.load()==epoch)return slot.overrides.load();return 0;}
 void revoke(std::uintptr_t actor){for(auto& slot:slots)if(slot.actor.load()==actor)slot.allow.store(0);}
 bool takeJump(const NpcLandingDecision& owner){
  for(auto& slot:slots){NpcLandingDecision current;if(slot.actor.load()!=owner.actor||!snapshot(slot,current))continue;
   if(current.controller==owner.controller&&current.root==owner.root&&current.cell==owner.cell&&current.form==owner.form&&current.epoch==owner.epoch){slot.allow.store(0);return slot.jump.exchange(0)!=0;}
  }return false;
 }
 LandingCacheResult query(std::uintptr_t actor,const void* context,unsigned now,unsigned epoch,unsigned nativeState,bool queued,bool enabled){
  const auto address=reinterpret_cast<std::uintptr_t>(context);if(!actor||address<0x260||!enabled)return LandingCacheResult::denied;
  const auto controller=address-0x260;
  for(auto& slot:slots){if(slot.actor.load()!=actor)continue;
   // Launch evidence only revokes permission. It may be recorded during a
   // publication without reading a potentially mixed positive decision.
   if(queued||nativeState==1){if(slot.controller.load()==controller&&slot.epoch.load()==epoch)slot.jump.store(1);return LandingCacheResult::jump;}
   NpcLandingDecision value;unsigned version{};if(!snapshot(slot,value,&version))return LandingCacheResult::concurrent;
   if(value.actor!=actor||value.controller!=controller||!value.root||!value.cell||!value.form)return LandingCacheResult::missing;
   if(value.epoch!=epoch)return LandingCacheResult::epoch;
   if(slot.jump.load())return LandingCacheResult::jump;
   if(unsigned(now-value.tick)>75)return LandingCacheResult::expired;
   if(nativeState!=value.state)return LandingCacheResult::state;
   if(value.allow&&(nativeState==0||nativeState==2)){
    const auto current=finalPermit(slot,version);if(current!=LandingCacheResult::allowed)return current;
    slot.overrides.fetch_add(1);return LandingCacheResult::allowed;
   }return LandingCacheResult::denied;
  }return LandingCacheResult::missing;
 }
};
static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<std::uintptr_t>::is_always_lock_free,"worker cache requires lock-free native atomics");
}
