#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/npc_landing_cache.hpp"
#include <cassert>
#include <thread>
#include <cstdio>
using namespace fpa;
int main(){
 NpcLandingCache cache;NpcLandingDecision decision{0x1000,0x2000,0x3000,0x4000,20,7,100,0,true};auto context=reinterpret_cast<void*>(0x2260);
 cache.publish(decision);assert(cache.query(0x1000,context,100,7,0,false,true)==LandingCacheResult::allowed);
 NpcLandingDecision captured;unsigned capturedVersion{};assert(NpcLandingCache::snapshot(cache.slots[0],captured,&capturedVersion)&&captured.allow);
 cache.takeJump(decision);assert(NpcLandingCache::finalPermit(cache.slots[0],capturedVersion)==LandingCacheResult::denied); // cached old allow cannot survive revocation
 cache.publish(decision);assert(NpcLandingCache::finalPermit(cache.slots[0],capturedVersion)==LandingCacheResult::concurrent); // replacement/new decision requires new snapshot
 assert(cache.query(0x1001,context,100,7,0,false,true)==LandingCacheResult::missing);
 assert(cache.query(0x1000,reinterpret_cast<void*>(0x3260),100,7,0,false,true)==LandingCacheResult::missing);
 assert(cache.query(0x1000,context,176,7,0,false,true)==LandingCacheResult::expired);
 assert(cache.query(0x1000,context,100,8,0,false,true)==LandingCacheResult::epoch);
 assert(cache.query(0x1000,context,100,7,2,false,true)==LandingCacheResult::state);
 assert(cache.query(0x1000,context,100,7,0,false,false)==LandingCacheResult::denied);
 assert(cache.query(0x1000,context,101,7,0,true,true)==LandingCacheResult::jump);
 assert(cache.query(0x1000,context,102,7,0,false,true)==LandingCacheResult::jump); // queued flag already cleared
 assert(cache.takeJump(decision));assert(cache.query(0x1000,context,102,7,0,false,true)==LandingCacheResult::denied); // consume revokes old permit
 decision.allow=false;cache.publish(decision);assert(cache.query(0x1000,context,103,7,0,false,true)==LandingCacheResult::denied);
 decision.allow=true;cache.publish(decision);assert(cache.query(0x1000,context,103,7,1,false,true)==LandingCacheResult::jump);
 // A main republish cannot erase a launch arriving between consume and publish.
 cache.publish(decision);assert(cache.query(0x1000,context,104,7,0,false,true)==LandingCacheResult::jump);
 cache.takeJump(decision);decision.tick=0xFFFFFFF0u;cache.publish(decision);assert(cache.query(0x1000,context,10,7,0,false,true)==LandingCacheResult::allowed);
 cache.revoke(decision.actor);assert(cache.query(0x1000,context,10,7,0,false,true)==LandingCacheResult::denied);
 // Every payload field is atomic. Concurrent readers must either reject a
 // publication in progress or observe one complete identity/state tuple.
 NpcLandingCache concurrent;NpcLandingDecision a{1,0x2000,3,4,5,1,100,0,true},b{1,0x5000,6,7,8,2,200,2,false};concurrent.publish(a);
 std::atomic<bool> mixed{false};
 std::thread writer([&]{for(unsigned i=0;i<20000;i++)concurrent.publish(i&1?a:b);});
 std::thread reader([&]{for(unsigned i=0;i<40000;i++){NpcLandingDecision value;if(NpcLandingCache::snapshot(concurrent.slots[0],value)){
  const bool isA=value.actor==a.actor&&value.controller==a.controller&&value.root==a.root&&value.cell==a.cell&&value.form==a.form&&value.epoch==a.epoch&&value.tick==a.tick&&value.state==a.state&&value.allow;
  const bool isB=value.actor==b.actor&&value.controller==b.controller&&value.root==b.root&&value.cell==b.cell&&value.form==b.form&&value.epoch==b.epoch&&value.tick==b.tick&&value.state==b.state&&!value.allow;
  if(!isA&&!isB)mixed.store(true);
 }const auto wrong=concurrent.query(1,reinterpret_cast<void*>(0x5260),200,1,2,false,true);if(wrong==LandingCacheResult::allowed)mixed.store(true);}});
 writer.join();reader.join();assert(!mixed.load());
 NpcLandingCache launches;launches.publish(a);std::thread publisher([&]{for(unsigned i=0;i<20000;i++)launches.publish(a);});
 assert(launches.query(1,context,100,1,0,true,true)==LandingCacheResult::jump);publisher.join();assert(launches.query(1,context,100,1,0,false,true)==LandingCacheResult::jump);
 puts("NPC worker cache: exact ownership/state/age/epoch, jump latch, revoked consumption and bounded concurrent publication passed");
}
