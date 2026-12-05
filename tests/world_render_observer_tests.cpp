#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/pose_capture.cpp"
#include <cassert>
namespace fpa::binding {bool findOwner(void*,Owner&) noexcept{return false;}}
namespace {
Object* __fastcall asGeometry(Object* node,void*){return node;}
Object* __fastcall noNode(Object*,void*){return nullptr;}
Object* testRoot{};
MenuState syntheticState(){MenuState s{};s.body=copyMenuNode(testRoot);return s;}
unsigned setupCalls{};const void* seenFrustum{};
void __fastcall setup(void*,void*,const void* frustum){++setupCalls;seenFrustum=frustum;}
}
int main(){
 assert(requestedFirstPerson(0)==-1&&requestedFirstPerson(1)==-1);unsigned char player[0x5AE]{};assert(requestedFirstPerson(reinterpret_cast<std::uintptr_t>(player))==1);player[0x5AB]=1;assert(requestedFirstPerson(reinterpret_cast<std::uintptr_t>(player))==0);
 alignas(4) unsigned char bytes[0xC0]{},data[0x20]{};auto node=reinterpret_cast<Object*>(bytes);void* vtable[7]{};vtable[3]=reinterpret_cast<void*>(&noNode);vtable[6]=reinterpret_cast<void*>(&asGeometry);node->vtable=vtable;node->name="WeaponRifle";
 node->local.rotation=node->world.rotation={{{1,0,0},{0,1,0},{0,0,1}}};*reinterpret_cast<unsigned*>(bytes+0x30)=0x80000;node->local.scale=1;node->world.scale=2;node->world.p[0]=10;
 float model[]={1,2,3,4},stored[]={12,4,6,8};memcpy(data+0x10,model,sizeof(model));*reinterpret_cast<void**>(bytes+0xB8)=data;*reinterpret_cast<void**>(bytes+0x20)=stored;
 assert(supportedGeometryTable(0xE22D8C)&&supportedGeometryTable(0xE2260C)&&!supportedGeometryTable(0xE213CC));const auto g=copyGeometry(node);assert(g.expected.valid&&g.expected.radius==8&&g.expected.center[0]==12&&g.expected.center[1]==4&&g.stored.valid);
 *reinterpret_cast<unsigned*>(bytes+0x30)|=0x2000;assert(copyGeometry(node).fixedPolicy&&!copyGeometry(node).expected.valid);*reinterpret_cast<unsigned*>(bytes+0x30)=0x80000;
 *reinterpret_cast<std::uintptr_t*>(bytes+0xBC)=1;const auto skinned=copyGeometry(node);assert(skinned.skin&&!skinned.model.valid&&!skinned.expected.valid);
 node->name="Unrelated";GeometryList unrelated{};collectGeometry(node,unrelated);assert(!unrelated.count);
 GeometryList invalid{};collectGeometry(reinterpret_cast<Object*>(1),invalid);assert(invalid.fault);
 originalWorldSetup=reinterpret_cast<SetupFrustum>(&setup);menuOwner=GetCurrentThreadId();worldLast=0;const auto before=worldFaults;
 observeWorldSetup(reinterpret_cast<void*>(1),nullptr,data);assert(setupCalls==1&&seenFrustum==data&&worldFaults==before+1);
 node->vtable=reinterpret_cast<void**>(0xE22D8C);node->name="WeaponRifle";*reinterpret_cast<std::uintptr_t*>(bytes+0xBC)=0;testRoot=node;menuStateProvider=&syntheticState;
 alignas(4) unsigned char camera[0x120]{},culler[0x90]{};auto cameraNode=reinterpret_cast<Object*>(camera);cameraNode->name="WorldRoot Camera";cameraNode->local=node->local;cameraNode->world=node->world;
 *reinterpret_cast<Object**>(culler+0xC)=cameraNode;assert(!tmpfile_s(&worldOutput)&&worldOutput);worldLast=0;observeWorldSetup(culler,nullptr,data);assert(setupCalls==2&&worldSamples==1);
 fflush(worldOutput);rewind(worldOutput);char json[16000]{};fread(json,1,sizeof(json)-1,worldOutput);assert(strstr(json,"world_camera_ready_before_cull")&&strstr(json,"WeaponRifle")&&strstr(json,"expectedBound")&&strstr(json,"ancestors"));fclose(worldOutput);worldOutput=nullptr;
 puts("Final world observer preserves setup on observation fault; rigid bounds composed, skinned unknown, unrelated geometry excluded");
}
