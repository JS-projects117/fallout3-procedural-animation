#pragma once
#include <atomic>
#include <cstdint>
namespace fpa {
enum class SelectorEvent:unsigned {entry,playerEntry,npcEntry,foreignThread,foreignPlayer,foreignNpc,nullActor,noProcess,noController,controllerMismatch,actorType,baseType,noRoot,noCell,noHistory,playerDispatch,npcDispatch,idleUnknown,exception,publisherMain,publisherForeign,publisherInvalid,cacheAllowed,cacheMissing,cacheExpired,cacheState,cacheDenied,cacheJump,cacheEpoch,count};
struct SelectorDiagnostics {
 struct Counter {std::atomic<unsigned> calls{0},thread{0};std::atomic<std::uintptr_t> actor{0},context{0};};
 Counter counters[unsigned(SelectorEvent::count)];
 void record(SelectorEvent event,unsigned thread,std::uintptr_t actor=0,std::uintptr_t context=0) noexcept {
  auto& c=counters[unsigned(event)];c.thread.store(thread,std::memory_order_relaxed);c.actor.store(actor,std::memory_order_relaxed);c.context.store(context,std::memory_order_relaxed);c.calls.fetch_add(1,std::memory_order_relaxed);
 }
 // This path uses pointer equality only, never actor/controller dereferences.
 bool enter(unsigned thread,unsigned owner,std::uintptr_t actor,std::uintptr_t player,std::uintptr_t context) noexcept {
  record(SelectorEvent::entry,thread,actor,context);record(actor&&actor==player?SelectorEvent::playerEntry:SelectorEvent::npcEntry,thread,actor,context);
  if(thread!=owner){record(SelectorEvent::foreignThread,thread,actor,context);record(actor&&actor==player?SelectorEvent::foreignPlayer:SelectorEvent::foreignNpc,thread,actor,context);return false;}
  if(!actor){record(SelectorEvent::nullActor,thread,actor,context);return false;}return true;
 }
};
}
