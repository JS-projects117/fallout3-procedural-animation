#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/plugin/ground_query_detail.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
namespace query=fpa::ground_query::detail;
struct Collidable {unsigned fields[8]{};};
unsigned scope{},forwarded{};
void* forwardedArgument{};
int originalResult{};
void check(bool ok,const char* message) {
    if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}
}
void* __cdecl original(void* argument) {
    ++forwarded;forwardedArgument=argument;return &originalResult;
}
struct Call {
    unsigned expectedDepth{};
    float* start{};
    float* end{};
    void* contact{};
    bool result{};
};
bool __cdecl ordinaryCast(void* context,float* start,float* end,void* contact) {
    auto& call=*static_cast<Call*>(context);
    check(scope==call.expectedDepth,"query observes active scope");
    check(start==call.start&&end==call.end&&contact==call.contact,"query arguments forwarded exactly");
    end[1]=7;*static_cast<unsigned*>(contact)=42;
    return call.result;
}
bool __cdecl nestedCast(void* context,float* start,float* end,void* contact) {
    check(scope==1,"outer scope active");
    auto& call=*static_cast<Call*>(context);call.expectedDepth=2;
    bool result=query::scopedCast(scope,ordinaryCast,context,start,end,contact);
    check(scope==1,"inner call restores outer scope");return result;
}
bool __cdecl cppFailure(void*,float*,float*,void*) {throw 17;}
constexpr DWORD testException=0xE042F001;
bool __cdecl sehFailure(void*,float*,float*,void*) {
    RaiseException(testException,0,0,nullptr);return false;
}
bool catchesPropagatedSEH() {
    __try {query::scopedCast(scope,sehFailure,nullptr,nullptr,nullptr,nullptr);}
    __except(GetExceptionCode()==testException?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
    return false;
}
}
int main() {
    alignas(void*) unsigned char context[4]{},wrapper[12]{},phantom[24]{},world[0x70]{},shape[4]{},collisionInput[8]{};
    auto link=[](void* object,unsigned offset,void* value){std::memcpy(static_cast<unsigned char*>(object)+offset,&value,sizeof(value));};
    check(!query::attachedWorld(nullptr),"null camera context unavailable");
    check(!query::attachedWorld(context),"missing native wrapper unavailable");
    link(context,0,wrapper);check(!query::attachedWorld(context),"missing phantom unavailable");
    link(wrapper,8,phantom);check(!query::attachedWorld(context),"detached phantom unavailable");
    link(phantom,8,world);check(!query::attachedWorld(context),"missing world collision input unavailable");
    link(world,0x6C,collisionInput);check(!query::attachedWorld(context),"missing phantom shape unavailable");
    link(phantom,0x10,shape);check(query::attachedWorld(context),"attached complete native query chain available");
    link(phantom,8,nullptr);check(!query::attachedWorld(context),"console-style detach rejected despite retained phantom and shape");
    link(phantom,8,world);check(query::attachedWorld(context),"reattachment resumes query eligibility");
    // Exercise every native layer, including upper filter-info bits: only the
    // low seven layer bits participate in the static support decision.
    for(unsigned layer=0;layer<128;++layer) {
        Collidable collider{};collider.fields[7]=0xABCD0000|layer;
        forwarded=0;
        check(query::filteredLookup(&collider,0,original)==&originalResult,"unscoped native query forwarded");
        check(forwarded==1&&forwardedArgument==&collider,"original receives exact collidable");
        forwarded=0;
        void* result=query::filteredLookup(&collider,1,original);
        bool allowed=layer==1||layer==13||layer==17;
        check(allowed?(result==&originalResult&&forwarded==1):(result==nullptr&&forwarded==0),"scoped static allowlist exact");
    }
    forwarded=0;
    check(query::filteredLookup(nullptr,1,original)==&originalResult&&forwarded==1&&forwardedArgument==nullptr,"null input preserves original semantics");
    float start[3]{},end[3]{};unsigned contact{};
    Call call{1,start,end,&contact,true};
    check(query::scopedCast(scope,ordinaryCast,&call,start,end,&contact),"true result propagated");
    check(scope==0&&end[1]==7&&contact==42,"scope cleared and output mutations retained");
    call.result=false;
    check(!query::scopedCast(scope,nestedCast,&call,start,end,&contact)&&scope==0,"nested false result and scope restored");
    scope=3;
    bool caught=false;
    try {query::scopedCast(scope,cppFailure,nullptr,nullptr,nullptr,nullptr);}
    catch(int value){caught=value==17;}
    check(caught&&scope==3,"C++ exception propagates with exact prior scope restored");
    check(catchesPropagatedSEH()&&scope==3,"native SEH propagates with exact prior scope restored");
    std::puts("Ground query: scoped filtering, forwarding, nesting and exception cleanup passed");
}
