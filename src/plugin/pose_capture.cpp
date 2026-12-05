// Read-only final-pose observer. Chains AFTER the installed FPA DLL; does not
// rebuild it, write skeleton transforms, or alter its locomotion calculations.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <share.h>
#include <cstring>
#include <atomic>
#include "actor_binding.hpp"
#include "rotation_bridge.hpp"
#include "camera_pose.hpp"
using UInt32=std::uint32_t;
#include "fose/PluginAPI.h"
#include "fose_common/fose_version.h"
namespace {
using namespace fpa;
FILE* openSharedDiagnostic(const wchar_t* path){return _wfsopen(path,L"w",_SH_DENYNO);}
struct Transform {probe::Matrix rotation;float p[3],scale;};
struct Object {void** vtable;unsigned refs;const char* name;char a[12];Object* parent;void* collision;char b[20];Transform local,world;};
static_assert(sizeof(Object)==0x9C);
struct UpdateData {float time;bool controllers,parallel;char pad[6];};
using Pass=void(__thiscall*)(Object*,UpdateData*,unsigned);
Pass previous[3]{};std::atomic_flag busy=ATOMIC_FLAG_INIT;
FILE* output=nullptr;wchar_t directory[MAX_PATH]{};
bool failed=false;unsigned frames=0;float lastTime=-1;void* lastRoot=nullptr;
struct Bone {Object* node;int parent;};Bone nodes[256]{};unsigned count=0;
void log(const char* message) {
    wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\pose-capture.log",directory);
    FILE* f=nullptr;if(!_wfopen_s(&f,path,L"a")&&f){fprintf(f,"pid=%lu %s\n",GetCurrentProcessId(),message);fclose(f);}
}
bool collect(Object* node,int parent,unsigned depth) {
    if(!node||count>=256||depth>48)return false;
    for(unsigned i=0;i<count;i++)if(nodes[i].node==node)return false;
    const unsigned index=count++;nodes[index]={node,parent};
    // NiObject::GetAsNiNode, as in the existing validated adapter.
    if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return true;
    auto bytes=reinterpret_cast<unsigned char*>(node);
    auto children=*reinterpret_cast<Object***>(bytes+0xA0);
    unsigned size=*reinterpret_cast<unsigned short*>(bytes+0xA6);
    if(size>256||(!children&&size))return false;
    for(unsigned j=0;j<size;j++)if(children[j]&&children[j]->parent==node)
        if(!collect(children[j],int(index),depth+1))return false;
    return true;
}
void quoted(FILE* f,const char* text) {
    fputc('"',f);
    if(text)for(unsigned i=0;text[i]&&i<160;i++) {
        unsigned char c=static_cast<unsigned char>(text[i]);
        if(c=='"'||c=='\\'){fputc('\\',f);fputc(c,f);}
        else if(c<32||c>=127)fprintf(f,"\\u%04x",unsigned(c));else fputc(c,f);
    }
    fputc('"',f);
}
void writeTransform(FILE* f,const Transform& t,Vec3 origin) {
    auto q=runtime::rotation(t.rotation);
    fprintf(f,"{\"p\":[%.7f,%.7f,%.7f],\"q\":[%.8f,%.8f,%.8f,%.8f],\"s\":%.7f}",
        t.p[0]/70.-origin.x,t.p[2]/70.-origin.y,-t.p[1]/70.-origin.z,q.x,q.y,q.z,q.w,t.scale);
}
bool validTransform(const Transform& t) {
    return probe::validRotation(t.rotation)&&std::isfinite(t.scale)&&t.scale>0
        &&std::isfinite(t.p[0])&&std::isfinite(t.p[1])&&std::isfinite(t.p[2]);
}
// Read-only visibility samples include zero-scale and culled nodes that the
// pose exporter intentionally excludes. Sample stage is after skeleton update,
// not proof of the final renderer's cull decisions.
FILE* visibilityOutput=nullptr;ULONGLONG visibilityTick=0;
void visibilityTree(Object* node,int parent,unsigned depth,unsigned& visited,bool& comma){
 if(!node||depth>48||visited>=1024)return;
 const unsigned id=visited++;if(comma)fputc(',',visibilityOutput);comma=true;
 const auto flags=*reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(node)+0x30);
 fprintf(visibilityOutput,"{\"id\":%u,\"parent\":%d,\"name\":",id,parent);quoted(visibilityOutput,node->name);
 fprintf(visibilityOutput,",\"flags\":%u,\"localScale\":%.7g,\"worldScale\":%.7g,\"position\":[%.7g,%.7g,%.7g]}",flags,node->local.scale,node->world.scale,node->world.p[0],node->world.p[1],node->world.p[2]);
 if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return;
 auto bytes=reinterpret_cast<unsigned char*>(node);auto children=*reinterpret_cast<Object***>(bytes+0xA0);const auto size=*reinterpret_cast<unsigned short*>(bytes+0xA6);
 if(size>1024||(!children&&size))return;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)visibilityTree(children[i],int(id),depth+1,visited,comma);
}
void visibilitySample(const binding::Owner& owner){
 const auto now=GetTickCount64();if(now-visibilityTick<250)return;visibilityTick=now;
 auto p=static_cast<unsigned char*>(owner.actor);
 if(!visibilityOutput){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\visibility-%lu.jsonl",directory,GetCurrentProcessId());visibilityOutput=openSharedDiagnostic(path);if(!visibilityOutput)return;}
 // Enhanced Camera temporarily changes bThirdPerson during scene work. Keep
 // the neighboring camera state separately rather than interpreting every
 // thirdPerson=1 sample as a player-selected third-person view.
 const auto ui=*reinterpret_cast<unsigned char**>(0x1075B24);
 const bool menu=reinterpret_cast<bool(__cdecl*)()>(0x619160)();
 auto proc=owner.process;
 const bool aiming=proc&&reinterpret_cast<bool(__thiscall*)(void*)>((*reinterpret_cast<void***>(proc))[0x400/4])(proc);
 const bool drawn=proc&&reinterpret_cast<bool(__thiscall*)(void*)>((*reinterpret_cast<void***>(proc))[0x450/4])(proc);
 fprintf(visibilityOutput,"{\"tick\":%llu,\"stage\":\"skeleton_update\",\"thirdPerson\":%u,\"cameraStateRaw\":[%u,%u,%u,%u],\"menuMode\":%s,\"pipboyTransition\":%u,\"aiming\":%s,\"weaponDrawn\":%s,\"body\":[",now,unsigned(p[0x5A8]),unsigned(p[0x5A9]),unsigned(p[0x5AA]),unsigned(p[0x5AB]),unsigned(p[0x5AD]),menu?"true":"false",ui?unsigned(ui[0x4BC]):0,aiming?"true":"false",drawn?"true":"false");
 unsigned visited=0;bool comma=false;visibilityTree(static_cast<Object*>(owner.loadedRoot),-1,0,visited,comma);
 fputs("],\"firstPersonTree\":[",visibilityOutput);visited=0;comma=false;visibilityTree(*reinterpret_cast<Object**>(p+0x5F0),-1,0,visited,comma);
 fputs("]}\n",visibilityOutput);fflush(visibilityOutput);
}
// Diagnostic EC 1.4a observer: EC's camera callback has already decided root
// visibility here. This remains BEFORE native camera world update/render cull.
using EcCamera=void(__cdecl*)(Object*);
EcCamera originalEcCamera{};unsigned char* ecBase{};
FILE* ecOutput{};ULONGLONG ecTick{};bool ecFailed{};
void ecNode(FILE* f,Object* node,bool inheritedHidden){
 if(!node){fputs("null",f);return;}
 const unsigned flags=*reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(node)+0x30);
 fputs("{\"name\":",f);quoted(f,node->name);
 fprintf(f,",\"flags\":%u,\"ancestorHidden\":%s,\"local\":",flags,inheritedHidden?"true":"false");
 if(validTransform(node->local))writeTransform(f,node->local,{});else fputs("null",f);
 fputs(",\"world\":",f);if(validTransform(node->world))writeTransform(f,node->world,{});else fputs("null",f);fputc('}',f);
}
void ecTree(Object* node,unsigned depth,unsigned& visited,bool hidden,bool& comma){
 if(!node||depth>48||++visited>768)return;
 const char* n=node->name;
 const bool selected=depth==0||(n&&(!strcmp(n,"Weapon")||!strcmp(n,"Camera1st")||!strcmp(n,"Camera3rd")||!strcmp(n,"Bip01 Head")||!strcmp(n,"Bip01 L Clavicle")||!strcmp(n,"Bip01 R Clavicle")||strstr(n,"Pip")||strstr(n,"pip")||strstr(n,"Screen")));
 if(selected){if(comma)fputc(',',ecOutput);comma=true;ecNode(ecOutput,node,hidden);}
 hidden=hidden||((*reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(node)+0x30)&1)!=0);
 if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return;
 auto bytes=reinterpret_cast<unsigned char*>(node);auto children=*reinterpret_cast<Object***>(bytes+0xA0);const unsigned size=*reinterpret_cast<unsigned short*>(bytes+0xA6);
 if(size>768||(!children&&size))return;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)ecTree(children[i],depth+1,visited,hidden,comma);
}
// Native 61A9A0 selects UI+174 for visible PipBoy menu IDs, otherwise
// UI+16C. Resolve copied pointers only; do not invoke a getter/renderer.
unsigned pipboyManagerOffset(const unsigned char* ui,const unsigned char* menuVisible){
 if(!ui||!menuVisible||!ui[0])return 0x16C;
 const unsigned ids[]={0x3EB,0x3EA,0x40B,0x3FF};
 for(unsigned id:ids)if(menuVisible[id-1001])return 0x174;
 return 0x16C;
}
struct PipboyScene {Object* menuRoot{};Object* worldRoot{};Object* camera{};};
PipboyScene pipboyScene(const void* manager){
 if(!manager)return {};
 auto bytes=static_cast<const unsigned char*>(manager);
 return {*reinterpret_cast<Object* const*>(bytes+4),*reinterpret_cast<Object* const*>(bytes+8),*reinterpret_cast<Object* const*>(bytes+0x24)};
}
void pipboySample(const unsigned char* ui){
 if(!ui||!ui[0x4BC]){fputs("null",ecOutput);return;}
 const auto offset=pipboyManagerOffset(ui,reinterpret_cast<const unsigned char*>(0x11797C4));
 const auto manager=*reinterpret_cast<void* const*>(ui+offset);const auto scene=pipboyScene(manager);
 fprintf(ecOutput,"{\"managerAddress\":%u,\"uiPointerOffset\":%u,\"camera\":",unsigned(reinterpret_cast<std::uintptr_t>(manager)),offset);
 ecNode(ecOutput,scene.camera,false);fputs(",\"cameraParent\":",ecOutput);ecNode(ecOutput,scene.camera?scene.camera->parent:nullptr,false);
 fputs(",\"menuRoot\":",ecOutput);ecNode(ecOutput,scene.menuRoot,false);
 fputs(",\"worldRoot\":",ecOutput);ecNode(ecOutput,scene.worldRoot,false);
 fputs(",\"worldTree\":[",ecOutput);unsigned visited=0;bool comma=false;ecTree(scene.worldRoot,0,visited,false,comma);fputs("]}",ecOutput);
}
Object* sceneCamera(const void* scene,Object* node){
 if(!scene||!node)return nullptr;
 auto camera=*reinterpret_cast<Object* const*>(static_cast<const unsigned char*>(scene)+0xAC);
 return camera&&camera->parent==node?camera:nullptr;
}
bool composedCamera(Object* node,Object* camera,classic_motion::CameraPose& out){
 if(!node||!camera||camera->parent!=node||!validTransform(node->local)||!validTransform(camera->local))return false;
 const auto pose=[](const Transform& t){return classic_motion::CameraPose{{t.p[0]/70.,t.p[2]/70.,-t.p[1]/70.},runtime::rotation(t.rotation),t.scale};};
 classic_motion::CameraPose parent{};
 if(node->parent){if(!validTransform(node->parent->world))return false;parent=pose(node->parent->world);}
 out=classic_motion::cameraPose(classic_motion::cameraPose(parent,pose(node->local)),pose(camera->local));return true;
}
void actualCameraSample(Object* node){
 auto scene=*reinterpret_cast<void**>(0x107A224);auto camera=sceneCamera(scene,node);
 fputs(",\"actualCamera\":",ecOutput);ecNode(ecOutput,camera,false);
 fputs(",\"actualCameraPose\":",ecOutput);classic_motion::CameraPose pose{};
 if(!composedCamera(node,camera,pose)){fputs("null",ecOutput);return;}
 fprintf(ecOutput,"{\"p\":[%.7f,%.7f,%.7f],\"q\":[%.8f,%.8f,%.8f,%.8f],\"s\":%.7f}",pose.position.x,pose.position.y,pose.position.z,pose.rotation.x,pose.rotation.y,pose.rotation.z,pose.rotation.w,pose.scale);
}
void ecSample(Object* camera){
 const auto now=GetTickCount64();if(ecFailed||now-ecTick<100)return;ecTick=now;
 auto player=*reinterpret_cast<unsigned char**>(0x107A104);if(!player)return;
 auto ui=*reinterpret_cast<unsigned char**>(0x1075B24);
 using GetRoot=Object*(__thiscall*)(void*,bool);
 auto getRoot=reinterpret_cast<GetRoot>(0x76FF40);
 auto body=getRoot(player,false),first=getRoot(player,true);
 if(!body||!first)return;
 if(!ecOutput){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\ec-camera-%lu.jsonl",directory,GetCurrentProcessId());ecOutput=openSharedDiagnostic(path);if(!ecOutput)return;}
 fprintf(ecOutput,"{\"tick\":%llu,\"stage\":\"after_ec_culling_before_camera_world_update\",\"thirdPerson\":%u,\"cameraStateRaw\":[%u,%u,%u,%u],\"pipboyTransition\":%u,\"ecTPArms\":%u,\"ecAimFallback\":%u,\"ecDialogue\":%u,\"cameraArgument\":",now,unsigned(player[0x5A8]),unsigned(player[0x5A9]),unsigned(player[0x5AA]),unsigned(player[0x5AB]),unsigned(player[0x5AD]),ui?unsigned(ui[0x4BC]):0,*reinterpret_cast<unsigned*>(ecBase+0x1FB24),*reinterpret_cast<unsigned*>(ecBase+0x1FB60),*reinterpret_cast<unsigned*>(ecBase+0x1FB5C));
 ecNode(ecOutput,camera,false);fputs(",\"cameraParent\":",ecOutput);ecNode(ecOutput,camera?camera->parent:nullptr,false);actualCameraSample(camera);fputs(",\"body\":[",ecOutput);
 unsigned visited=0;bool comma=false;ecTree(body,0,visited,false,comma);
 fputs("],\"firstPersonTree\":[",ecOutput);visited=0;comma=false;ecTree(first,0,visited,false,comma);
 fputs("],\"pipboyManager\":",ecOutput);pipboySample(ui);fputs("}\n",ecOutput);fflush(ecOutput);
}
void __cdecl observeEcCamera(Object* camera){
 // Original cdecl callback exactly once, with its original camera argument.
 originalEcCamera(camera);
 __try{ecSample(camera);}__except(EXCEPTION_EXECUTE_HANDLER){ecFailed=true;log("EC observation disabled after invalid scene access; native callback preserved");}
}
void __cdecl observeProductionEcCamera(void* camera){
 __try{ecSample(static_cast<Object*>(camera));}__except(EXCEPTION_EXECUTE_HANDLER){ecFailed=true;}
}
bool installEcObserver(){
 auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(L"FOSE_EnhancedCamera.dll"));if(!base)return false;
 auto main=GetModuleHandleW(L"FalloutMesquida.dll");if(!main)main=GetModuleHandleW(L"FalloutProceduralAnimation.dll");
 using Subscribe=void(__cdecl*)(void(__cdecl*)(void*));
 auto subscribe=main?reinterpret_cast<Subscribe>(GetProcAddress(main,"FPA_SetEnhancedCameraObserver")):nullptr;
 if(subscribe){ecBase=base;subscribe(&observeProductionEcCamera);log("Subscribed read-only EC observer to production camera callback; no competing hook");return true;}

 auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0||dos->e_lfanew>4096)return false;
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
 if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x537699CF||nt->OptionalHeader.SizeOfImage!=0x24000)return false;
 // Full wrapper signature; its two absolute pointer operands are relocated.
 const unsigned char prefix[]={0x60,0x51,0xE8,0x59,0xFA,0xFF,0xFF,0x83,0xC4,0x04,0x61,0xFF,0x15};
 const unsigned char prologue[]={0x55,0x8B,0xEC,0x83,0xEC,0x60,0xA1,0x04,0xA1,0x07,0x01,0x0F,0xB6,0x88,0xA8,0x05,0,0,0x53,0x8B};
 if(memcmp(base+0x2F10,prefix,sizeof(prefix))||memcmp(base+0x2970,prologue,sizeof(prologue))||base[0x2F21]!=0xFF||base[0x2F22]!=0x25
  ||*reinterpret_cast<void**>(base+0x2F1D)!=base+0x17D74||*reinterpret_cast<void**>(base+0x2F23)!=base+0x17D70
  ||*reinterpret_cast<unsigned*>(base+0x17D74)!=0x8264C0||*reinterpret_cast<unsigned*>(base+0x17D70)!=0x77E53D)return false;
 auto site=base+0x2F12;DWORD old{};if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old))return false;
 ecBase=base;originalEcCamera=reinterpret_cast<EcCamera>(base+0x2970);
 const auto relative=std::int32_t(reinterpret_cast<std::uintptr_t>(&observeEcCamera)-reinterpret_cast<std::uintptr_t>(site+5));
 memcpy(site+1,&relative,4);FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused{};VirtualProtect(site,5,old,&unused);
 log("Installed verified EC 1.4a post-culling observer; no visibility or transform writes");return true;
}
// Independent menu heartbeat and exact pre-cull observations. They do not
// depend on skeleton callbacks, EC, player roots, or the pose sample limit.
struct MenuNode {std::uintptr_t address{},vtable{},parentAddress{};bool fault{},ancestorHidden{};unsigned flags{};char name[96]{};Transform local{},world{};};
struct MenuState {std::uintptr_t ui{},player{},manager{};unsigned uiState{},uiStateByte{},managerOffset{},readMask{},disabledControlFlags{};bool uiEnabled{};unsigned char menus[60]{};MenuNode body{},first{},camera{},menuRoot{},worldRoot{},firstScreen{},bodyScreen{};};
struct MenuCounters {unsigned long long ticks{},faults{},missingUI{},missingPlayer{},missingBody{},missingFirst{},worldCalls{},menuCalls{};} menuCounts{};
FILE* menuOutput{};DWORD menuOwner{};UINT_PTR menuTimer{};ULONGLONG menuLast[3]{};bool menuStarted{};
MenuNode copyMenuNode(Object* node){
 MenuNode out{};out.address=reinterpret_cast<std::uintptr_t>(node);if(!node)return out;
 __try {out.parentAddress=reinterpret_cast<std::uintptr_t>(node->parent);out.vtable=reinterpret_cast<std::uintptr_t>(node->vtable);out.flags=*reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(node)+0x30);out.local=node->local;out.world=node->world;
  if(node->name)for(unsigned i=0;i<sizeof(out.name)-1&&node->name[i];i++)out.name[i]=node->name[i];
  auto parent=node->parent;for(unsigned depth=0;parent&&depth<64;depth++,parent=parent->parent)out.ancestorHidden=out.ancestorHidden||((*reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(parent)+0x30)&1)!=0);}
 __except(EXCEPTION_EXECUTE_HANDLER){out.fault=true;++menuCounts.faults;}
 return out;
}
// Installed 1.7 executable 784165/780C29 reads/writes BYTE +5DC; Pipboy mask4.
// The older SDK's UInt32 declaration includes unrelated adjacent bytes.
// A missing player is unknown, not an assertion that controls are enabled.
void readMenuControls(MenuState& state,const void* player) noexcept {
 if(!player)return;
 __try{state.disabledControlFlags=static_cast<const unsigned char*>(player)[0x5DC];state.readMask|=128;}
 __except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
}
MenuState readMenuState(){
 MenuState out{};unsigned char* ui{};unsigned char* player{};
 __try{memcpy(out.menus,reinterpret_cast<void*>(0x11797C4),sizeof(out.menus));out.readMask|=16;}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 __try{ui=*reinterpret_cast<unsigned char**>(0x1075B24);out.ui=reinterpret_cast<std::uintptr_t>(ui);if(ui){out.uiEnabled=ui[0]!=0;out.uiState=*reinterpret_cast<unsigned*>(ui+0x4BC);out.uiStateByte=ui[0x4BC];}out.readMask|=1;}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 __try{player=*reinterpret_cast<unsigned char**>(0x107A104);out.player=reinterpret_cast<std::uintptr_t>(player);out.readMask|=2;}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 readMenuControls(out,player);
 // A malformed menu manager must not prevent independent actor-root reads.
 __try{if(out.readMask&2){if(player){auto loaded=*reinterpret_cast<unsigned char**>(player+0x5C);out.body=copyMenuNode(loaded?*reinterpret_cast<Object**>(loaded+0x14):nullptr);}out.readMask|=4;}}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 __try{if(out.readMask&2){if(player)out.first=copyMenuNode(*reinterpret_cast<Object**>(player+0x5F0));out.readMask|=8;}}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 __try{if(ui){out.managerOffset=pipboyManagerOffset(ui,out.menus);out.manager=*reinterpret_cast<std::uintptr_t*>(ui+out.managerOffset);
  const auto scene=pipboyScene(reinterpret_cast<void*>(out.manager));out.camera=copyMenuNode(scene.camera);out.menuRoot=copyMenuNode(scene.menuRoot);out.worldRoot=copyMenuNode(scene.worldRoot);}out.readMask|=32;}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 // 699230 stores FP/body screen PARENT refs (found node+18) at D8/DC.
 __try{if(ui){auto pip=*reinterpret_cast<unsigned char**>(ui+0x174);if(pip){out.firstScreen=copyMenuNode(*reinterpret_cast<Object**>(pip+0xD8));out.bodyScreen=copyMenuNode(*reinterpret_cast<Object**>(pip+0xDC));}}out.readMask|=64;}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 return out;
}
MenuState (*menuStateProvider)()=readMenuState;
void writeMenuNode(FILE* f,const MenuNode& n){
 if(!n.address){fputs("null",f);return;}
 fprintf(f,"{\"address\":%u,\"vtable\":%u,\"fault\":%s,\"flags\":%u,\"name\":",unsigned(n.address),unsigned(n.vtable),n.fault?"true":"false",n.flags);quoted(f,n.name);
 fprintf(f,",\"parentAddress\":%u,\"ancestorHidden\":%s",unsigned(n.parentAddress),n.ancestorHidden?"true":"false");
 fputs(",\"local\":",f);if(!n.fault&&validTransform(n.local))writeTransform(f,n.local,{});else fputs("null",f);
 fputs(",\"world\":",f);if(!n.fault&&validTransform(n.world))writeTransform(f,n.world,{});else fputs("null",f);fputc('}',f);
}
struct MenuTree {MenuNode nodes[64]{};unsigned count{},visited{};bool fault{},truncated{};};
void copyMenuTreeInner(Object* node,unsigned depth,MenuTree& out){
 if(!node)return;if(depth>48||out.visited++>=512){out.truncated=true;return;}
 const auto record=copyMenuNode(node);if(record.fault){out.fault=true;return;}
 const bool selected=depth==0||strstr(record.name,"Pip")||strstr(record.name,"pip")||strstr(record.name,"Screen")||strstr(record.name,"screen")||strstr(record.name,"Bip01 L")||!strcmp(record.name,"Arms");
 if(selected){if(out.count<64)out.nodes[out.count++]=record;else out.truncated=true;}
 if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return;
 auto bytes=reinterpret_cast<unsigned char*>(node);auto children=*reinterpret_cast<Object***>(bytes+0xA0);unsigned size=*reinterpret_cast<unsigned short*>(bytes+0xA6);
 if(size>512||(!children&&size)){out.fault=true;return;}
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==node)copyMenuTreeInner(children[i],depth+1,out);
}
void copyMenuTree(Object* node,MenuTree& out){__try{copyMenuTreeInner(node,0,out);}__except(EXCEPTION_EXECUTE_HANDLER){out.fault=true;++menuCounts.faults;}}
struct CameraProjection {float frustum[6]{},viewport[4]{};unsigned ortho{};bool valid{};};
CameraProjection copyProjection(Object* camera){CameraProjection out{};if(!camera)return out;
 __try {auto p=reinterpret_cast<unsigned char*>(camera);memcpy(out.frustum,p+0xDC,sizeof(out.frustum));memcpy(out.viewport,p+0x100,sizeof(out.viewport));out.ortho=p[0xF4];out.valid=out.ortho<=1;for(float v:out.frustum)out.valid=out.valid&&std::isfinite(v);for(float v:out.viewport)out.valid=out.valid&&std::isfinite(v);}
 __except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}return out;
}
void menuSample(unsigned stage,Object* camera=nullptr,Object* scene=nullptr){
 const auto now=GetTickCount64();if(stage>2||now-menuLast[stage]<100)return;menuLast[stage]=now;
 MenuState state{};__try{state=menuStateProvider();}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;}
 ++menuCounts.ticks;if((state.readMask&1)&&!state.ui)++menuCounts.missingUI;if((state.readMask&2)&&!state.player)++menuCounts.missingPlayer;if((state.readMask&4)&&!state.body.address)++menuCounts.missingBody;if((state.readMask&8)&&!state.first.address)++menuCounts.missingFirst;
 const auto renderCamera=copyMenuNode(camera),renderScene=copyMenuNode(scene);const auto projection=copyProjection(camera);MenuTree tree{};if(stage)copyMenuTree(scene,tree);
 if(!menuOutput){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\menu-observer-%lu.jsonl",directory,GetCurrentProcessId());menuOutput=openSharedDiagnostic(path);if(!menuOutput)return;}
 const char* stages[]={"timer_state","render_world_before_cull","render_menu_before_cull"};
 fprintf(menuOutput,"{\"tick\":%llu,\"stage\":\"%s\",\"ui\":%u,\"player\":%u,\"uiEnabled\":%s,\"uiStateWord\":%u,\"uiStateByte\":%u,\"menuIds\":[",now,stages[stage],unsigned(state.ui),unsigned(state.player),state.uiEnabled?"true":"false",state.uiState,state.uiStateByte);
 bool comma=false;for(unsigned j=0;j<60;j++)if(state.menus[j]){fprintf(menuOutput,"%s%u",comma?",":"",1001+j);comma=true;}
 fprintf(menuOutput,"],\"manager\":%u,\"managerOffset\":%u,\"readMask\":%u,\"body\":",unsigned(state.manager),state.managerOffset,state.readMask);writeMenuNode(menuOutput,state.body);
 fputs(",\"disabledControlFlags\":",menuOutput);if(state.readMask&128)fprintf(menuOutput,"%u",state.disabledControlFlags);else fputs("null",menuOutput);
 fputs(",\"pipboyControlDisabled\":",menuOutput);fputs((state.readMask&128)?((state.disabledControlFlags&4)?"true":"false"):"null",menuOutput);
 fputs(",\"firstPerson\":",menuOutput);writeMenuNode(menuOutput,state.first);fputs(",\"managerCamera\":",menuOutput);writeMenuNode(menuOutput,state.camera);
 fputs(",\"managerMenuRoot\":",menuOutput);writeMenuNode(menuOutput,state.menuRoot);fputs(",\"managerWorldRoot\":",menuOutput);writeMenuNode(menuOutput,state.worldRoot);
 fputs(",\"firstPersonScreenParent\":",menuOutput);writeMenuNode(menuOutput,state.firstScreen);fputs(",\"bodyScreenParent\":",menuOutput);writeMenuNode(menuOutput,state.bodyScreen);
 fputs(",\"renderCamera\":",menuOutput);writeMenuNode(menuOutput,renderCamera);fputs(",\"renderScene\":",menuOutput);writeMenuNode(menuOutput,renderScene);
 fprintf(menuOutput,",\"sceneTreeFault\":%s,\"sceneTreeTruncated\":%s,\"sceneTree\":[",tree.fault?"true":"false",tree.truncated?"true":"false");for(unsigned i=0;i<tree.count;i++){if(i)fputc(',',menuOutput);writeMenuNode(menuOutput,tree.nodes[i]);}fputs("]",menuOutput);
 fputs(",\"projection\":",menuOutput);
 if(projection.valid)fprintf(menuOutput,"{\"frustum\":[%.7g,%.7g,%.7g,%.7g,%.7g,%.7g],\"ortho\":%u,\"viewport\":[%.7g,%.7g,%.7g,%.7g]}",projection.frustum[0],projection.frustum[1],projection.frustum[2],projection.frustum[3],projection.frustum[4],projection.frustum[5],projection.ortho,projection.viewport[0],projection.viewport[1],projection.viewport[2],projection.viewport[3]);else fputs("null",menuOutput);
 fprintf(menuOutput,",\"counts\":{\"samples\":%llu,\"faults\":%llu,\"missingUI\":%llu,\"missingPlayer\":%llu,\"missingBody\":%llu,\"missingFirst\":%llu,\"worldCalls\":%llu,\"menuCalls\":%llu}}\n",menuCounts.ticks,menuCounts.faults,menuCounts.missingUI,menuCounts.missingPlayer,menuCounts.missingBody,menuCounts.missingFirst,menuCounts.worldCalls,menuCounts.menuCalls);fflush(menuOutput);
}
void guardedMenuSample(unsigned stage,Object* camera=nullptr,Object* scene=nullptr) noexcept{
 __try{menuSample(stage,camera,scene);}__except(EXCEPTION_EXECUTE_HANDLER){++menuCounts.faults;log("Menu sample fault; independent observation remains enabled");}
}
void CALLBACK menuHeartbeat(HWND,UINT,UINT_PTR,DWORD){
 if(GetCurrentThreadId()!=menuOwner)return;
 if(!menuStarted){menuStarted=true;log("Independent main-thread menu timer fired");}
 guardedMenuSample(0);
}
using Cull=void(__cdecl*)(Object*,Object*,void*);
Cull originalMenuCull=reinterpret_cast<Cull>(0xAEF280);
void __cdecl observeWorldCull(Object* camera,Object* scene,void* culler){if(GetCurrentThreadId()==menuOwner){++menuCounts.worldCalls;guardedMenuSample(1,camera,scene);}originalMenuCull(camera,scene,culler);}
void __cdecl observeMenuCull(Object* camera,Object* scene,void* culler){if(GetCurrentThreadId()==menuOwner){++menuCounts.menuCalls;guardedMenuSample(2,camera,scene);}originalMenuCull(camera,scene,culler);}
bool installMenuObservation(){
 const unsigned char world[]={0xE8,0x5D,0x79,0x40,0x00},menu[]={0xE8,0xEC,0x77,0x40,0x00};
 if(memcmp(reinterpret_cast<void*>(0x6E791E),world,5)||memcmp(reinterpret_cast<void*>(0x6E7A8F),menu,5)){log("PipBoy render observer rejected: original callsites differ");return false;}
 const std::uintptr_t sites[]={0x6E791E,0x6E7A8F};void* callbacks[]={reinterpret_cast<void*>(&observeWorldCull),reinterpret_cast<void*>(&observeMenuCull)};
 DWORD old[2]{};if(!VirtualProtect(reinterpret_cast<void*>(sites[0]),5,PAGE_EXECUTE_READWRITE,&old[0]))return false;
 if(!VirtualProtect(reinterpret_cast<void*>(sites[1]),5,PAGE_EXECUTE_READWRITE,&old[1])){DWORD unused{};VirtualProtect(reinterpret_cast<void*>(sites[0]),5,old[0],&unused);log("PipBoy observer preflight failed; both callsites left unchanged");return false;}
 for(unsigned i=0;i<2;i++){const auto rel=std::int32_t(reinterpret_cast<std::uintptr_t>(callbacks[i])-(sites[i]+5));memcpy(reinterpret_cast<void*>(sites[i]+1),&rel,4);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(sites[i]),5);}
 // Both calls share a code page: restore the second protection first.
 for(int i=1;i>=0;i--){DWORD unused{};VirtualProtect(reinterpret_cast<void*>(sites[i]),5,old[i],&unused);}
 log("Installed read-only PipBoy world/menu pre-cull observations; original culler retained");return true;
}

// Main world render: common camera/frustum setup before either culling path.
struct BoundSample {float center[3]{},radius{};bool valid{};};
struct GeometrySample {MenuNode node{};BoundSample model{},stored{},expected{};std::uintptr_t skin{};bool fixedPolicy{};};
struct AncestorBound {MenuNode node{};BoundSample stored{};};
struct GeometryList {AncestorBound ancestors[48]{};unsigned ancestorCount{};GeometrySample items[64]{};unsigned count{},visited{};bool fault{},truncated{};};
BoundSample readBound(const void* address){BoundSample b{};if(address){memcpy(b.center,address,12);memcpy(&b.radius,static_cast<const char*>(address)+12,4);b.valid=std::isfinite(b.radius)&&b.radius>=0;for(float v:b.center)b.valid=b.valid&&std::isfinite(v);}return b;}
GeometrySample copyGeometry(Object* node){
 GeometrySample out{};out.node=copyMenuNode(node);if(out.node.fault)return out;
 auto bytes=reinterpret_cast<unsigned char*>(node);out.skin=*reinterpret_cast<std::uintptr_t*>(bytes+0xBC);
 out.stored=readBound(*reinterpret_cast<void**>(bytes+0x20));
 auto data=*reinterpret_cast<unsigned char**>(bytes+0xB8);
 out.fixedPolicy=(out.node.flags&0x2000)!=0||(out.node.flags&0x80000)==0;
 if(data&&!out.skin&&!out.fixedPolicy){out.model=readBound(data+0x10);if(out.model.valid&&validTransform(node->world)){out.expected.valid=true;out.expected.radius=std::abs(node->world.scale)*out.model.radius;
  for(unsigned row=0;row<3;row++){out.expected.center[row]=node->world.p[row];for(unsigned col=0;col<3;col++)out.expected.center[row]+=node->world.rotation.m[row][col]*out.model.center[col]*node->world.scale;}}}
 return out;
}
bool supportedGeometryTable(std::uintptr_t table){return table==0xE22D8C||table==0xE2260C;}
void collectGeometryInner(Object* node,bool selected,unsigned depth,GeometryList& list){
 if(!node)return;if(depth>48||list.visited++>=512){list.truncated=true;return;}
 const auto copy=copyMenuNode(node);if(copy.fault){list.fault=true;return;}
 selected=selected||strstr(copy.name,"Weapon")||strstr(copy.name,"weapon")||strstr(copy.name,"Pip")||strstr(copy.name,"pip");
 // Exact installed 1.7.0.3 NiTriShape/NiTriStrips RTTI vtables; unknown types never read B8/BC.
 if(supportedGeometryTable(copy.vtable)){if(selected){if(list.count<64)list.items[list.count++]=copyGeometry(node);else list.truncated=true;
  for(auto parent=node->parent;parent;parent=parent->parent){bool seen=false;for(unsigned i=0;i<list.ancestorCount;i++)seen=seen||list.ancestors[i].node.address==reinterpret_cast<std::uintptr_t>(parent);if(seen)break;
   if(list.ancestorCount>=48){list.truncated=true;break;}auto& ancestor=list.ancestors[list.ancestorCount++];ancestor.node=copyMenuNode(parent);if(ancestor.node.fault){list.fault=true;break;}ancestor.stored=readBound(*reinterpret_cast<void**>(reinterpret_cast<unsigned char*>(parent)+0x20));}
 }return;}
 if(!reinterpret_cast<Object*(__thiscall*)(Object*)>(node->vtable[3])(node))return;
 auto p=reinterpret_cast<unsigned char*>(node);auto children=*reinterpret_cast<Object***>(p+0xA0);unsigned childCount=*reinterpret_cast<unsigned short*>(p+0xA6);
 if(childCount>512||(!children&&childCount)){list.fault=true;return;}
 for(unsigned i=0;i<childCount;i++)if(children[i]&&children[i]->parent==node)collectGeometryInner(children[i],selected,depth+1,list);
}
void collectGeometry(Object* root,GeometryList& list){__try{collectGeometryInner(root,false,0,list);}__except(EXCEPTION_EXECUTE_HANDLER){list.fault=true;}}
void writeBound(FILE* file,const BoundSample& b){if(!b.valid){fputs("null",file);return;}fprintf(file,"{\"p\":[%.8g,%.8g,%.8g],\"r\":%.8g}",b.center[0]/70.,b.center[2]/70.,-b.center[1]/70.,b.radius/70.);}
int requestedFirstPerson(std::uintptr_t actor) noexcept {if(!actor)return -1;__try{auto p=reinterpret_cast<unsigned char*>(actor);return p[0x5AA]==0&&p[0x5AB]==0&&p[0x5AD]==0;}__except(EXCEPTION_EXECUTE_HANDLER){return -1;}}
FILE* worldOutput{};ULONGLONG worldLast{},renderLast{},renderInterval{};unsigned long long worldSamples{},worldFaults{};
void worldRenderSample(void* culler){
 const auto now=GetTickCount64();if(now-worldLast<200)return;const auto interval=worldLast?now-worldLast:0;worldLast=now;
 auto camera=*reinterpret_cast<Object**>(static_cast<unsigned char*>(culler)+0xC);const auto cameraNode=copyMenuNode(camera);const auto projection=copyProjection(camera);
 float planes[6][4]{};memcpy(planes,static_cast<unsigned char*>(culler)+0x2C,sizeof(planes));const auto activePlanes=*reinterpret_cast<unsigned*>(static_cast<unsigned char*>(culler)+0x8C);
 const auto state=menuStateProvider();const auto view=requestedFirstPerson(state.player);GeometryList body{},first{};collectGeometry(reinterpret_cast<Object*>(state.body.address),body);collectGeometry(reinterpret_cast<Object*>(state.first.address),first);
 using PoseState=void(__cdecl*)(unsigned*,unsigned long long*);auto module=GetModuleHandleW(L"FalloutProceduralAnimation.dll");if(!module)module=GetModuleHandleW(L"FalloutMesquida.dll");
 auto poseState=module?reinterpret_cast<PoseState>(GetProcAddress(module,"FPA_GetPlayerPoseDiagnostic")):nullptr;unsigned flags{};unsigned long long poseTick{};if(poseState)poseState(&flags,&poseTick);bool known=poseState&&poseTick&&(flags&4)&&now>=poseTick&&now-poseTick<=100;
 if(!worldOutput){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\world-render-%lu.jsonl",directory,GetCurrentProcessId());worldOutput=openSharedDiagnostic(path);if(!worldOutput)return;}
 fprintf(worldOutput,"{\"tick\":%llu,\"stage\":\"world_camera_ready_before_cull\",\"intervalMs\":%llu,\"samples\":%llu,\"faults\":%llu,\"poseStateKnown\":%s,\"poseFlags\":%u,\"poseTick\":%llu,\"camera\":",now,interval,++worldSamples,worldFaults,known?"true":"false",flags,poseTick);writeMenuNode(worldOutput,cameraNode);
 fprintf(worldOutput,",\"planeConvention\":\"dot_normal_position_minus_constant_inside\",\"nearPlaneIndex\":0,\"activePlaneMask\":%u,\"planes\":[",activePlanes);for(unsigned i=0;i<6;i++){if(i)fputc(',',worldOutput);bool finite=true;for(float v:planes[i])finite=finite&&std::isfinite(v);if(finite)fprintf(worldOutput,"[%.8g,%.8g,%.8g,%.8g]",planes[i][0],planes[i][2],-planes[i][1],planes[i][3]/70.);else fputs("null",worldOutput);}fputc(']',worldOutput);
 fprintf(worldOutput,",\"frameIntervalMs\":%llu,\"requestedFirstPerson\":%s",renderInterval,view<0?"null":view?"true":"false");
 fputs(",\"frustum\":",worldOutput);if(projection.valid)fprintf(worldOutput,"[%.8g,%.8g,%.8g,%.8g,%.8g,%.8g]",projection.frustum[0],projection.frustum[1],projection.frustum[2],projection.frustum[3],projection.frustum[4],projection.frustum[5]);else fputs("null",worldOutput);
 fprintf(worldOutput,",\"ortho\":%u,\"boundUnits\":\"core_meters\",\"projectionUnits\":\"engine_units\",\"owners\":[",projection.ortho);
 const GeometryList* lists[]={&body,&first};for(unsigned owner=0;owner<2;owner++){if(owner)fputc(',',worldOutput);const auto& list=*lists[owner];fprintf(worldOutput,"{\"view\":\"%s\",\"root\":%u,\"fault\":%s,\"truncated\":%s,\"geometry\":[",owner?"first":"body",unsigned(owner?state.first.address:state.body.address),list.fault?"true":"false",list.truncated?"true":"false");
  for(unsigned i=0;i<list.count;i++){if(i)fputc(',',worldOutput);const auto& g=list.items[i];fputs("{\"node\":",worldOutput);writeMenuNode(worldOutput,g.node);fprintf(worldOutput,",\"classification\":\"%s\",\"skin\":%u,\"modelBound\":",g.skin?"skinned_unknown":g.fixedPolicy?"fixed_policy_unknown":"rigid",unsigned(g.skin));writeBound(worldOutput,g.model);fputs(",\"storedBound\":",worldOutput);writeBound(worldOutput,g.stored);fputs(",\"expectedBound\":",worldOutput);writeBound(worldOutput,g.expected);fputc('}',worldOutput);}fputs("],\"ancestors\":[",worldOutput);for(unsigned a=0;a<list.ancestorCount;a++){if(a)fputc(',',worldOutput);fputs("{\"node\":",worldOutput);writeMenuNode(worldOutput,list.ancestors[a].node);fputs(",\"storedBound\":",worldOutput);writeBound(worldOutput,list.ancestors[a].stored);fputc('}',worldOutput);}fputs("]}",worldOutput);}
 fputs("]}\n",worldOutput);fflush(worldOutput);
}
using SetupFrustum=void(__thiscall*)(void*,const void*);
SetupFrustum originalWorldSetup=reinterpret_cast<SetupFrustum>(0x8338B0);
void __fastcall observeWorldSetup(void* culler,void*,const void* frustum){
 originalWorldSetup(culler,frustum);
 __try{if(GetCurrentThreadId()==menuOwner){const auto now=GetTickCount64();renderInterval=renderLast?now-renderLast:0;renderLast=now;worldRenderSample(culler);}}__except(EXCEPTION_EXECUTE_HANDLER){++worldFaults;}
}
bool installWorldObservation(){
 const unsigned char expected[]={0x89,0x5D,0x0C,0xE8,0x93,0x81,0x14,0x00,0x8B,0xBF,0x88,0x00,0x00,0x00};
 if(memcmp(reinterpret_cast<void*>(0x6EB715),expected,sizeof(expected))){log("World render observer rejected: camera setup signature differs");return false;}
 DWORD old{};auto site=reinterpret_cast<unsigned char*>(0x6EB718);if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old))return false;
 const auto rel=std::int32_t(reinterpret_cast<std::uintptr_t>(&observeWorldSetup)-0x6EB71D);memcpy(site+1,&rel,4);FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused{};VirtualProtect(site,5,old,&unused);log("Installed read-only final world camera/frustum observer");return true;
}
void capture(Object* node) {
    if(failed||frames>=9000||!node->name||strcmp(node->name,"Bip01 NonAccum"))return;
    binding::Owner owner{};if(!binding::findOwner(node,owner)||!owner.isPlayer||!owner.process)return;
    visibilitySample(owner);
    auto actor=static_cast<unsigned char*>(owner.actor);
    using GetAnim=void*(__thiscall*)(void*);
    auto anim=static_cast<unsigned char*>(reinterpret_cast<GetAnim>((*reinterpret_cast<void***>(owner.process))[109])(owner.process));
    if(!anim)return;float time=*reinterpret_cast<float*>(anim+0xD0);
    if(!std::isfinite(time))return;
    bool newSegment=lastRoot!=owner.loadedRoot||time<lastTime;
    if(!newSegment&&lastTime>=0&&time-lastTime<.032f)return;
    count=0;if(!collect(node,-1,0))return;
    for(unsigned i=0;i<count;i++)if(!validTransform(nodes[i].node->world)||!validTransform(nodes[i].node->local))return;
    Vec3 root{*reinterpret_cast<float*>(actor+0x2C)/70.,*reinterpret_cast<float*>(actor+0x34)/70.,-*reinterpret_cast<float*>(actor+0x30)/70.};
    float yaw=*reinterpret_cast<float*>(actor+0x28);
    if(!finite(root)||!std::isfinite(yaw))return;
    if(!output){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\full-pose-%lu.jsonl",directory,GetCurrentProcessId());
        if(_wfopen_s(&output,path,L"w")){failed=true;log("Cannot create capture file");return;}
        setvbuf(output,nullptr,_IOFBF,262144);log("Recording final player skeleton; maximum 9000 samples at about 30 Hz");}
    fprintf(output,"{\"schema\":1,\"pid\":%lu,\"frame\":%u,\"tick\":%llu,\"time\":%.6f,\"segmentStart\":%s,\"root\":[%.7f,%.7f,%.7f],\"yaw\":%.7f,\"bones\":[",
        GetCurrentProcessId(),frames,GetTickCount64(),time,newSegment?"true":"false",root.x,root.y,root.z,yaw);
    for(unsigned i=0;i<count;i++) {
        auto b=nodes[i];if(i)fputc(',',output);
        fprintf(output,"{\"id\":%u,\"parent\":%d,\"name\":",i,b.parent);quoted(output,b.node->name);
        fputs(",\"world\":",output);writeTransform(output,b.node->world,root);
        fputs(",\"local\":",output);writeTransform(output,b.node->local,{});fputc('}',output);
    }
    fputs("]}\n",output);fflush(output);
    lastTime=time;lastRoot=owner.loadedRoot;++frames;
    if(frames==9000){fclose(output);output=nullptr;log("Capture complete: sample limit reached");}
}
void guardedCapture(Object* node) noexcept {
    __try {capture(node);} __except(EXCEPTION_EXECUTE_HANDLER){failed=true;log("Capture stopped after invalid scene access; animation left unchanged");}
}
void dispatch(int slot,Object* node,UpdateData* data,unsigned flags) {
    // Always call the installed runtime first, exactly once, including recursive passes.
    previous[slot](node,data,flags);
    if(!data||data->parallel||busy.test_and_set(std::memory_order_acquire))return;
    guardedCapture(node);busy.clear(std::memory_order_release);
}
void __fastcall full(Object* n,void*,UpdateData* d,unsigned f){dispatch(0,n,d,f);}
void __fastcall selected(Object* n,void*,UpdateData* d,unsigned f){dispatch(1,n,d,f);}
void __fastcall rigid(Object* n,void*,UpdateData* d,unsigned f){dispatch(2,n,d,f);}
bool compatible(const FOSEInterface* f){return f&&!f->isEditor&&f->foseVersion>=PACKED_FOSE_VERSION&&f->runtimeVersion==FALLOUT_VERSION_1_7;}
}
extern "C" __declspec(dllexport) bool FOSEPlugin_Query(const FOSEInterface* f,PluginInfo* info) noexcept {
    if(!info)return false;info->infoVersion=PluginInfo::kInfoVersion;info->name="FalloutPoseCapture";info->version=1;return compatible(f);
}
extern "C" __declspec(dllexport) bool FOSEPlugin_Load(const FOSEInterface* f) noexcept {
    if(!compatible(f))return false;
    if(!GetEnvironmentVariableW(L"LOCALAPPDATA",directory,MAX_PATH)||wcslen(directory)>MAX_PATH-80)return false;
    wcscat_s(directory,L"\\FalloutProceduralAnimation");CreateDirectoryW(directory,nullptr);
    auto host=GetModuleHandleW(L"Fallout3.exe");if(reinterpret_cast<std::uintptr_t>(host)!=0x400000)return false;
    auto base=reinterpret_cast<unsigned char*>(host);auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
    auto runtime=GetModuleHandleW(L"FalloutMesquida.dll");
    if(!runtime)runtime=GetModuleHandleW(L"FalloutProceduralAnimation.dll");
    if(!runtime){log("Rejected: installed animation DLL must load first");return false;}
    auto table=reinterpret_cast<void**>(0xE213CC);
    for(unsigned i=0;i<3;i++) {
        MEMORY_BASIC_INFORMATION m{};
        if(!VirtualQuery(table[41+i],&m,sizeof(m))||m.AllocationBase!=runtime){log("Rejected: observer must load after the FPA scene hooks");return false;}
    }
    void* hooks[]={reinterpret_cast<void*>(&full),reinterpret_cast<void*>(&selected),reinterpret_cast<void*>(&rigid)};
    DWORD old;if(!VirtualProtect(table+41,12,PAGE_READWRITE,&old))return false;
    for(unsigned i=0;i<3;i++){previous[i]=reinterpret_cast<Pass>(table[41+i]);table[41+i]=hooks[i];}
    DWORD unused;VirtualProtect(table+41,12,old,&unused);
    log("Installed read-only final-pose observer after existing FPA hooks");
    __try{if(!installEcObserver())log("EC observation not installed: module/version/signature differs");}
    __except(EXCEPTION_EXECUTE_HANDLER){log("EC observation not installed: invalid module access");}
    __try{installWorldObservation();installMenuObservation();}__except(EXCEPTION_EXECUTE_HANDLER){log("PipBoy render observer install fault; no renderer calls attempted");}
    menuOwner=GetCurrentThreadId();menuTimer=SetTimer(nullptr,0,100,menuHeartbeat);
    log(menuTimer?"Independent main-thread menu timer registered":"Menu timer registration failed");
    return true;
}
