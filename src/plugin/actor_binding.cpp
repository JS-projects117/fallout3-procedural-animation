#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>
#include "actor_binding.hpp"

namespace fpa::binding {
namespace {
template<class T> T read(const void* p,unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p)+offset);
}
bool resolve(void* object,Owner& result) {
    if(!object)return false;
    // Native resolver follows parent links without a depth bound. Validate the
    // live ancestry first, bounding malformed/cyclic graphs before entering it.
    void* ancestors[64]{};
    unsigned count=0;
    for(void* node=object;node;node=read<void*>(node,0x18)) {
        if(count==64)return false;
        for(unsigned j=0;j<count;++j)if(ancestors[j]==node)return false;
        ancestors[count++]=node;
    }
    // Verified 1.7.0.3: cdecl scene object -> owner reference. It understands
    // ancestor-owned nodes, attached ammunition, and the separate player arms.
    const unsigned char signature[]={0x8B,0x0D,0x04,0xA1,0x07,0x01,0x53,0x56};
    if(std::memcmp(reinterpret_cast<const void*>(0x4E7B90),signature,sizeof(signature)))return false;
    using Resolve=void*(__cdecl*)(void*);
    void* actor=reinterpret_cast<Resolve>(0x4E7B90)(object);
    // ACHR references backed by NPC_ forms only. Creature actors, furniture,
    // weapon objects and arbitrary references cannot enter the humanoid path.
    if(!actor||read<unsigned char>(actor,4)!=0x3B)return false;
    void* base=read<void*>(actor,0x1C);
    if(!base||read<unsigned char>(base,4)!=0x2A)return false;
    void* loaded=read<void*>(actor,0x5C);
    void* root=loaded?read<void*>(loaded,0x14):nullptr;
    void* cell=read<void*>(actor,0x3C);
    if(!root||!cell)return false;
    bool currentRoot=false;
    for(unsigned j=0;j<count;++j)if(ancestors[j]==root){currentRoot=true;break;}
    // Native mapping also recognizes the first-person root at player+0x5F0.
    // Only the standard loaded root is accepted here, excluding that arm tree.
    if(!currentRoot)return false;
    result.actor=actor;
    result.loadedRoot=root;
    result.cell=cell;
    result.process=read<void*>(actor,0x60);
    result.formId=read<std::uint32_t>(actor,0x0C);
    result.lifeState=read<std::uint32_t>(actor,0xFC);
    result.isPlayer=actor==*reinterpret_cast<void**>(0x107A104);
    return true;
}
}
bool findOwner(void* sceneObject,Owner& result) noexcept {
    result={};
    __try {return resolve(sceneObject,result);}
    __except(EXCEPTION_EXECUTE_HANDLER){result={};return false;}
}
}
