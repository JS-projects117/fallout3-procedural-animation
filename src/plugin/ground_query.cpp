#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "ground_query.hpp"
#include "ground_query_detail.hpp"
#include "collision_layers.hpp"

namespace fpa::ground_query {
namespace detail {
bool attachedWorld(const void* context) {
    if(!context)return false;
    auto pointer=[](const void* object,unsigned offset) {
        return *reinterpret_cast<void* const*>(static_cast<const unsigned char*>(object)+offset);
    };
    void* wrapper=pointer(context,0);
    if(!wrapper)return false;
    void* phantom=pointer(wrapper,8);
    if(!phantom)return false;
    void* world=pointer(phantom,8);
    // Native 0x99EC0F/0x99EC12 immediately reads phantom->world->collisionInput.
    // Console/view changes may detach the camera phantom while retaining it.
    // A retained shape is also required by the following native virtual call.
    return world&&pointer(world,0x6C)&&pointer(phantom,0x10);
}
void* filteredLookup(void* collidable,unsigned scope,Lookup original) {
    if(scope&&collidable) {
        // The native loop has already read this exact field before invoking us.
        unsigned layer=*reinterpret_cast<const unsigned*>(static_cast<const unsigned char*>(collidable)+0x1C)&127;
        if(!runtime::staticSupportLayer(layer))return nullptr;
    }
    return original(collidable);
}
bool scopedCast(unsigned& scope,Cast query,void* context,float* start,float* end,void* contact) {
    const unsigned previous=scope;
    scope=previous+1;
    bool result=false;
    __try {result=query(context,start,end,contact);}
    __finally {scope=previous;}
    return result;
}
}
namespace {
constexpr std::uintptr_t queryAddress=0x568BE0;
constexpr std::uintptr_t lookupCall=0x568D6B;
constexpr std::uintptr_t lookupAddress=0x8F1BF0;
using Lookup=void*(__cdecl*)(void*);
using Query=bool(__thiscall*)(void*,float*,float*,void*);
bool installed{};
// POD TLS has no constructors, allocations or retained engine object identity.
__declspec(thread) unsigned activeQuery{};

void* __cdecl lookup(void* collidable) {
    return detail::filteredLookup(collidable,activeQuery,reinterpret_cast<Lookup>(lookupAddress));
}
bool __cdecl nativeCast(void* context,float* start,float* end,void* contact) {
    return reinterpret_cast<Query>(queryAddress)(context,start,end,contact);
}
bool attachedSafely(const void* context) noexcept {
    // Only inspect pointers here. No native query or engine lock is enclosed.
    __try {return detail::attachedWorld(context);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool installChecked() {
    const unsigned char querySignature[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x6A,0xFF};
    if(std::memcmp(reinterpret_cast<const void*>(queryAddress),querySignature,sizeof(querySignature)))return false;
    auto call=reinterpret_cast<unsigned char*>(lookupCall);
    if(call[0]!=0xE8)return false;
    std::int32_t displacement{};std::memcpy(&displacement,call+1,sizeof(displacement));
    auto target=lookupCall+5+displacement;
    if(installed)return target==reinterpret_cast<std::uintptr_t>(&lookup);
    if(target!=lookupAddress)return false;
    // Verify the following native null check/continue structure too. Native
    // layer17 bypasses lookup and remains permitted; layers1/13 use real lookup.
    const unsigned char following[]={0x83,0xC4,0x04,0x83,0xFE,0x11,0x74,0x12,0x85,0xC0,0x74,0x06};
    if(std::memcmp(call+5,following,sizeof(following)))return false;
    DWORD previous{};
    if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&previous))return false;
    const auto relative=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&lookup)-(lookupCall+5));
    std::memcpy(call+1,&relative,sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(),call,5);
    DWORD unused{};VirtualProtect(call,5,previous,&unused);
    installed=true;return true;
}
}
bool install() noexcept {
    // Installation happens before scene updates. This guard never encloses a
    // physics query or an acquired engine lock.
    __try {return installChecked();}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool cast(void* context,float* start,float* end,void* contact) {
    if(!installed||!context||!start||!end||!contact)return false;
    if(!attachedSafely(context))return false;
    return detail::scopedCast(activeQuery,nativeCast,context,start,end,contact);
}
}
