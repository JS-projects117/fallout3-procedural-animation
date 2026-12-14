#pragma once
#include <cstdint>
#include <cstring>
namespace fpa::native_idle {
// Fallout3 1.7.0.3, NOT the shifted community SDK layout. 45E180 reads
// pending11C then active118; 463650 advances them and appends replay history
// to the linked list at128. Other idle channels120/124 remain conservative.
struct Snapshot {std::uintptr_t active{},pending{},other120{},other124{},history{};unsigned state{};bool hasSequence{},valid{};std::uintptr_t sequence{};};
inline Snapshot read(const void* animation){
 Snapshot out{};if(!animation)return out;auto bytes=static_cast<const unsigned char*>(animation);
 std::memcpy(&out.active,bytes+0x118,4);std::memcpy(&out.pending,bytes+0x11C,4);
 std::memcpy(&out.other120,bytes+0x120,4);std::memcpy(&out.other124,bytes+0x124,4);std::memcpy(&out.history,bytes+0x128,4);
 if(out.active){auto active=reinterpret_cast<const unsigned char*>(out.active);std::memcpy(&out.state,active+8,4);std::uint32_t sequence{};std::memcpy(&sequence,active+0x18,4);out.sequence=sequence;out.hasSequence=sequence!=0;}
 out.valid=true;return out;
}
inline bool blocking(const Snapshot& idle){return !idle.valid||idle.pending||idle.other120||idle.other124||(idle.active&&!(idle.hasSequence&&idle.state==3));}
// 45DDD0 installs sequence+18 and changes lifecycle1 to2. An installed
// special-idle sequence can coexist with directional locomotion.
// This grants only terrain selection permission; it never grants pose ownership.
inline bool concurrentLocomotion(const Snapshot& idle,bool directional,std::uintptr_t specialSequence,unsigned specialGroup,unsigned specialState){
 return idle.valid&&idle.active&&idle.hasSequence&&idle.sequence&&idle.state==2
  &&!idle.pending&&!idle.other120&&!idle.other124&&directional
  &&idle.sequence==specialSequence&&specialGroup==2&&specialState!=0;
}
// A confirmed directional walk, run or turn owns the lower-body slot even while a
// special idle plays upstairs. All other action and layer checks still apply.
inline bool movingUnderIdle(bool player, bool grounded, unsigned moveGroup, bool moveActive,
    const Snapshot& idle, std::uintptr_t special, unsigned group, unsigned state) {
    const bool locomotion = (moveGroup >= 3 && moveGroup <= 10) || moveGroup == 15 || moveGroup == 16;
    return !player && grounded && locomotion
        && concurrentLocomotion(idle, moveActive, special, group, state);
}
}
