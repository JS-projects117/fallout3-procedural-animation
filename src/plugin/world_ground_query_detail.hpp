#pragma once
#include "world_ground_query.hpp"
#include <cstddef>
namespace fpa::world_ground_query::detail {
struct alignas(16) Input {float start[4];float end[4];unsigned char shapeFilter;unsigned char pad[3];unsigned filterInfo;unsigned reserved[2];};
struct alignas(16) Collector {
    void** vtable;float earlyOut;unsigned pad[2];float normal[4];float fraction;
    unsigned extra[3];unsigned keys[8];unsigned padding[4];void* root;unsigned tail[3];
};
static_assert(sizeof(Input)==0x30&&offsetof(Input,filterInfo)==0x24);
static_assert(sizeof(Collector)==0x70&&offsetof(Collector,root)==0x60);
using Add=void(__thiscall*)(Collector*,void*,void*);
void reset(Collector& collector,void** vtable);
void addStatic(Collector& collector,void* body,void* hit,Add original);
bool unpack(const Collector& collector,const float* start,const float* end,Hit& result);
using Work=Status(*)(void*);
// Real lock/exit policy, isolated from native addresses for contention tests.
bool lockedCast(void* criticalSection,void* context,Work work,Status* status);
}
