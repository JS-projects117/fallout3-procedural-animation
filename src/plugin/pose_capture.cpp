// Read-only final-pose observer. Chains AFTER the installed FPA DLL; does not
// rebuild it, write skeleton transforms, or alter its locomotion calculations.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include "actor_binding.hpp"
#include "rotation_bridge.hpp"
using UInt32=std::uint32_t;
#include "fose/PluginAPI.h"
#include "fose_common/fose_version.h"
namespace {
using namespace fpa;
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
 if(!visibilityOutput){wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\visibility-%lu.jsonl",directory,GetCurrentProcessId());_wfopen_s(&visibilityOutput,path,L"w");if(!visibilityOutput)return;}
 fprintf(visibilityOutput,"{\"tick\":%llu,\"stage\":\"skeleton_update\",\"thirdPerson\":%u,\"body\":[",now,unsigned(p[0x5A8]));
 unsigned visited=0;bool comma=false;visibilityTree(static_cast<Object*>(owner.loadedRoot),-1,0,visited,comma);
 fputs("],\"firstPersonTree\":[",visibilityOutput);visited=0;comma=false;visibilityTree(*reinterpret_cast<Object**>(p+0x5F0),-1,0,visited,comma);
 fputs("]}\n",visibilityOutput);fflush(visibilityOutput);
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
    log("Installed read-only final-pose observer after existing FPA hooks");return true;
}
