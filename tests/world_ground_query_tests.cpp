#ifdef NDEBUG
#undef NDEBUG
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/plugin/world_ground_query_detail.hpp"
#include <cassert>
#include <cstring>
#include <limits>
#include <iostream>
using namespace fpa::world_ground_query;
using namespace fpa::world_ground_query::detail;
struct Body {void* shape{};unsigned key{};void* motion{};Body* parent{};unsigned pad[3]{};unsigned filter{};};
static int calls;static void* received;
static void __fastcall record(Collector* c,void*,void* body,void*) {++calls;received=body;c->earlyOut=.25f;}
static Status answer(void* p) {++calls;return *static_cast<Status*>(p);}
static Status fail(void*) {throw 7;}
static Status nativeFail(void*) {RaiseException(0xE0427001,0,0,nullptr);return Status::hit;}
static bool catchesNative(void* lock,Status* status) {
 __try {lockedCast(lock,nullptr,nativeFail,status);}
 __except(GetExceptionCode()==0xE0427001?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
 return false;
}
struct Contention {CRITICAL_SECTION lock;HANDLE acquired,released;};
static DWORD WINAPI hold(void* p) {
 auto& c=*static_cast<Contention*>(p);EnterCriticalSection(&c.lock);
 SetEvent(c.acquired);WaitForSingleObject(c.released,5000);LeaveCriticalSection(&c.lock);return 0;
}
int main() {
 Status status=Status::hit;Hit untouched{};untouched.point[0]=123;
 assert(!cast(nullptr,nullptr,nullptr,untouched,&status)&&status==Status::unavailable&&untouched.point[0]==123);
 Contention contention{};InitializeCriticalSection(&contention.lock);
 for(Status expected:{Status::hit,Status::miss,Status::unavailable}) {
  calls=0;status=Status::busy;
  bool ok=lockedCast(&contention.lock,&expected,answer,&status);
  assert(ok==(expected==Status::hit)&&status==expected&&calls==1);
  assert(contention.lock.RecursionCount==0);
 }
 contention.acquired=CreateEvent(nullptr,TRUE,FALSE,nullptr);contention.released=CreateEvent(nullptr,TRUE,FALSE,nullptr);
 HANDLE thread=CreateThread(nullptr,0,hold,&contention,0,nullptr);assert(thread);
 assert(WaitForSingleObject(contention.acquired,5000)==WAIT_OBJECT_0);
 Status expected=Status::hit;calls=0;
 assert(!lockedCast(&contention.lock,&expected,answer,&status)&&status==Status::busy&&calls==0);
 SetEvent(contention.released);assert(WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);
 CloseHandle(thread);CloseHandle(contention.acquired);CloseHandle(contention.released);
 EnterCriticalSection(&contention.lock);
 assert(lockedCast(&contention.lock,&expected,answer,nullptr)&&contention.lock.RecursionCount==1);
 try {lockedCast(&contention.lock,nullptr,fail,&status);assert(false);}catch(int value){assert(value==7);}
 assert(status==Status::unavailable&&contention.lock.RecursionCount==1);
 assert(catchesNative(&contention.lock,&status)&&status==Status::unavailable&&contention.lock.RecursionCount==1);
 LeaveCriticalSection(&contention.lock);DeleteCriticalSection(&contention.lock);
 Collector c;reset(c,nullptr);assert(c.fraction==1&&c.earlyOut==1&&!c.root);
 Body root,child;child.parent=&root;float hit[8]{};
 for(unsigned layer=0;layer<128;++layer) {
  root.filter=layer|0xABCD0000;calls=0;reset(c,nullptr);
  addStatic(c,&child,hit,reinterpret_cast<Add>(&record));
  bool accepted=layer==1||layer==13||layer==17;
  assert(calls==(accepted?1:0));assert(c.earlyOut==(accepted?.25f:1));
  if(accepted)assert(received==&child);
 }
 child.parent=&child;calls=0;addStatic(c,&child,hit,reinterpret_cast<Add>(&record));assert(!calls);
 root.filter=1;reset(c,nullptr);c.root=&root;c.fraction=.25f;c.normal[2]=1;
 float from[]={20,30,100},to[]={20,30,0};Hit out;
 assert(unpack(c,from,to,out));assert(out.point[2]==75&&out.normal[2]==1&&out.layer==1);
 assert(out.supportId==reinterpret_cast<std::uintptr_t>(&root));
 c.fraction=std::numeric_limits<float>::quiet_NaN();assert(!unpack(c,from,to,out));assert(out.point[2]==75);
 c.fraction=.25f;c.normal[2]=0;assert(!unpack(c,from,to,out));
 c.normal[2]=1;root.filter=8;assert(!unpack(c,from,to,out));
 std::cout<<"world ground query tests passed\n";
}
