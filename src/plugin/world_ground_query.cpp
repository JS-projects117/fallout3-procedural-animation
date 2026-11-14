#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstring>
#include "world_ground_query_detail.hpp"
#include "collision_layers.hpp"
namespace fpa::world_ground_query {
namespace {
void* pointer(const void* p,unsigned offset) {return *reinterpret_cast<void* const*>(static_cast<const unsigned char*>(p)+offset);}
unsigned layer(void* p) {return *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(p)+0x1C)&127;}
bool ready{};
}
namespace detail {
bool lockedCast(void* criticalSection,void* context,Work work,Status* status) {
    if(status)*status=Status::unavailable;
    if(!criticalSection||!work)return false;
    auto lock=static_cast<CRITICAL_SECTION*>(criticalSection);
    if(!TryEnterCriticalSection(lock)){if(status)*status=Status::busy;return false;}
    Status result=Status::unavailable;
    __try {result=work(context);}
    __finally {LeaveCriticalSection(lock);}
    if(status)*status=result;
    return result==Status::hit;
}
void reset(Collector& c,void** table) {
    c={};c.vtable=table;c.earlyOut=1;c.fraction=1;
    for(auto& key:c.keys)key=0xFFFFFFFF;
}
void addStatic(Collector& c,void* body,void* hit,Add original) {
    if(!body||!hit)return;
    void* leaf=body;
    // Nested collection shapes supply hkCdBody parents; only the root is an
    // hkpCollidable with a collision filter. Bound malformed parent chains.
    for(unsigned depth=0;depth<64;++depth) {
        void* parent=pointer(body,0xC);
        if(!parent) {if(runtime::staticSupportLayer(layer(body)))original(&c,leaf,hit);return;}
        body=parent;
    }
}
bool unpack(const Collector& c,const float* start,const float* end,Hit& result) {
    if(!c.root||!std::isfinite(c.fraction)||c.fraction<0||c.fraction>=1)return false;
    const unsigned hitLayer=layer(c.root);
    if(!runtime::staticSupportLayer(hitLayer))return false;
    float length=0;
    for(unsigned k=0;k<3;++k) {if(!std::isfinite(c.normal[k]))return false;length+=c.normal[k]*c.normal[k];}
    if(length<0.5f||length>1.5f)return false;
    Hit hit{};hit.layer=hitLayer;hit.supportId=reinterpret_cast<std::uintptr_t>(c.root);
    const float inverse=1/std::sqrt(length);
    for(unsigned k=0;k<3;++k) {hit.point[k]=start[k]+(end[k]-start[k])*c.fraction;hit.normal[k]=c.normal[k]*inverse;}
    result=hit;return true;
}
}
namespace {
void __fastcall add(detail::Collector* c,void*,void* body,void* hit) {
    detail::addStatic(*c,body,hit,reinterpret_cast<detail::Add>(0x924050));
}
void* __fastcall destroy(detail::Collector* c,void*,unsigned) {return c;}
void* table[]={reinterpret_cast<void*>(&add),reinterpret_cast<void*>(&destroy)};
void* resolve(void* cell) {
    if(!cell)return nullptr;
    const bool interior=(*reinterpret_cast<unsigned char*>(static_cast<unsigned char*>(cell)+0x24)&1)!=0;
    using ExtraWorld=void*(__thiscall*)(void*);
    void* wrapper=interior?reinterpret_cast<ExtraWorld>(0x410F00)(static_cast<unsigned char*>(cell)+0x28):*reinterpret_cast<void**>(0x1071564);
    return wrapper?pointer(wrapper,8):nullptr;
}
void* resolveSafely(void* cell) noexcept {
    __try {void* world=resolve(cell);return world&&pointer(world,0x54)&&pointer(world,0x70)&&pointer(world,0xAC)?world:nullptr;}
    __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
bool checked() {
    const unsigned char ray[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x83,0xEC,0x50};
    const unsigned char lock[]={0x8B,0x89,0xAC,0,0,0,0xE9};
    const unsigned char unlock[]={0x8B,0x81,0xAC,0,0,0,0x83,0xC9,0xFF,0x50};
    const unsigned char extra[]={0x51,0x53,0x56,0x57,0x33,0xDB,0x6A,1};
    return !std::memcmp(reinterpret_cast<void*>(0x902510),ray,sizeof(ray))&&!std::memcmp(reinterpret_cast<void*>(0x9037A0),lock,sizeof(lock))&&!std::memcmp(reinterpret_cast<void*>(0x902580),unlock,sizeof(unlock))&&!std::memcmp(reinterpret_cast<void*>(0x410F00),extra,sizeof(extra))&&*reinterpret_cast<std::uintptr_t*>(0xDE73AC)==0x924050;
}
struct QueryContext {void* world;detail::Input* input;detail::Collector* collector;const float* start;const float* end;Hit* output;};
Status queryLocked(void* opaque) {
    auto& q=*static_cast<QueryContext*>(opaque);
    if(!pointer(q.world,0x54)||!pointer(q.world,0x70))return Status::unavailable;
    using Query=void(__thiscall*)(void*,detail::Input*,detail::Collector*);
    reinterpret_cast<Query>(0x902510)(q.world,q.input,q.collector);
    return detail::unpack(*q.collector,q.start,q.end,*q.output)?Status::hit:Status::miss;
}
}
bool configure() noexcept {
    __try {ready=checked();return ready;}
    __except(EXCEPTION_EXECUTE_HANDLER){ready=false;return false;}
}
bool cast(void* cell,const float* start,const float* end,Hit& result,Status* status) {
    if(status)*status=Status::unavailable;
    if(!ready||!start||!end)return false;
    detail::Input input{};
    // Exact native game-to-Havok conversion used at 0x568C60; it is ~1/7,
    // not the game-to-metres scale used by our portable animation solver.
    const double scale=*reinterpret_cast<const double*>(0xDBE7C0);
    for(unsigned k=0;k<3;++k) {
        if(!std::isfinite(start[k])||!std::isfinite(end[k]))return false;
        input.start[k]=static_cast<float>(start[k]*scale);input.end[k]=static_cast<float>(end[k]*scale);
    }
    input.shapeFilter=1; // Native filterInfo=0 respects disabled shapes; collector narrows to static.
    detail::Collector collector;detail::reset(collector,table);
    void* world=resolveSafely(cell);if(!world)return false;
    auto lock=static_cast<CRITICAL_SECTION*>(pointer(world,0xAC));
    QueryContext query{world,&input,&collector,start,end,&result};
    return detail::lockedCast(lock,&query,queryLocked,status);
}
}
