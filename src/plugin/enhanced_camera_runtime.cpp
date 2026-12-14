#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <atomic>
#include "enhanced_camera_runtime.hpp"
#include "rotation_bridge.hpp"
#include "camera_pose.hpp"
#include "development_capture.hpp"
namespace fpa::enhanced_camera {namespace {
struct Transform {probe::Matrix rotation;float p[3],scale;};
struct Object {void** vtable;unsigned refs;const char* name;char a[12];Object* parent;void* collision;char b[20];Transform local,world;};
static_assert(sizeof(Object)==0x9C);
using Callback=void(__cdecl*)(Object*);
std::atomic<DWORD> cameraThread{0},installationThread{0};
Callback original{},observer{};void(*weaponReferenceCapture)(){};CameraFrame frame{};bool installed{},failed{};unsigned long long retryTick{};
void log(const char* text){wchar_t path[MAX_PATH]{};if(!GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH)||wcslen(path)>MAX_PATH-80)return;wcscat_s(path,L"\\FalloutProceduralAnimation\\enhanced-camera-runtime.log");FILE* f{};if(!_wfopen_s(&f,path,L"a")&&f){fprintf(f,"pid=%lu tick=%llu %s\n",GetCurrentProcessId(),GetTickCount64(),text);fclose(f);}}
Vec3 point(const Transform& t){return {t.p[0]/70.,t.p[2]/70.,-t.p[1]/70.};}
bool valid(const Transform& t){return probe::validRotation(t.rotation)&&finite(point(t))&&std::isfinite(t.scale)&&t.scale>.0001&&t.scale<100;}
Object* root(void* p,bool first){return reinterpret_cast<Object*(__thiscall*)(void*,bool)>(0x76FF40)(p,first);}
bool requestedFirstPerson(const unsigned char* p){
 // EC temporarily sets actual5A8 during BODY refresh; requested5AA remains stable.
 return p&&*reinterpret_cast<const unsigned*>(p+0xC)==0x14&&!p[0x5AA]&&!p[0x5AB]&&!p[0x5AD];
}
bool eligible(unsigned char* p){
 if(!requestedFirstPerson(p))return false;
 auto ui=*reinterpret_cast<unsigned char**>(0x1075B24);
 return ui&&!ui[0x4BC]&&!reinterpret_cast<bool(__cdecl*)()>(0x619160)()&&!*reinterpret_cast<unsigned*>(0x108D0A0);
}
void capture(Object* camera){
 frame.valid=false;if(failed)return;auto p=*reinterpret_cast<unsigned char**>(0x107A104);if(!eligible(p)||!camera||!valid(camera->local))return;
 auto body=root(p,false),first=root(p,true);if(!body||!first||!valid(body->world))return;
 classic_motion::CameraPose parent{};
 if(camera->parent){if(!valid(camera->parent->world))return;parent={point(camera->parent->world),runtime::rotation(camera->parent->world.rotation),camera->parent->world.scale};}
 const auto view=classic_motion::cameraPose(parent,{point(camera->local),runtime::rotation(camera->local.rotation),camera->local.scale});
 CameraFrame next{};next.position=view.position;next.rotation=view.rotation;next.scale=view.scale;next.tick=GetTickCount64();
 next.player=p;next.bodyRoot=body;next.firstPersonRoot=first;next.bodyPosition=point(body->world);next.bodyRotation=runtime::rotation(body->world.rotation);next.bodyScale=body->world.scale;
 next.actorPosition={*reinterpret_cast<float*>(p+0x2C)/70.,*reinterpret_cast<float*>(p+0x34)/70.,-*reinterpret_cast<float*>(p+0x30)/70.};next.actorYaw=*reinterpret_cast<float*>(p+0x28);
 next.valid=finite(next.actorPosition)&&std::isfinite(next.actorYaw)&&finite(next.position);frame=next;
}
void __cdecl cameraHook(Object* camera){
 original(camera); // native EC callback exactly once, same cdecl argument
 const DWORD thread=GetCurrentThreadId();DWORD unset=0;cameraThread.compare_exchange_strong(unset,thread);
 if(cameraThread.load()!=thread)return;
 // Capture the completed native FP hierarchy after EC, before publishing its
 // matching active-camera frame. This is separate from optional diagnostics.
 if(weaponReferenceCapture){__try{weaponReferenceCapture();}__except(EXCEPTION_EXECUTE_HANDLER){weaponReferenceCapture=nullptr;log("Weapon reference subscriber disabled after invalid scene access");}}
 __try{capture(camera);}__except(EXCEPTION_EXECUTE_HANDLER){frame.valid=false;failed=true;log("Capture disabled after invalid scene access; EC callback retained");}
 // Optional diagnostic subscriber receives only an observation opportunity.
 if(developmentCapture&&observer){__try{observer(camera);}__except(EXCEPTION_EXECUTE_HANDLER){observer=nullptr;}}
}
bool installationDue(DWORD thread,unsigned long long now){
 DWORD unset=0;installationThread.compare_exchange_strong(unset,thread);
 if(installationThread.load()!=thread)return false;
 if(retryTick&&now-retryTick<250)return false;retryTick=now;return true;
}
bool installChecked(){
 if(installed)return true;if(failed)return false;
 if(!installationDue(GetCurrentThreadId(),GetTickCount64()))return false;
 auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(L"FOSE_EnhancedCamera.dll"));if(!base)return false;
 auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0||dos->e_lfanew>4096)return false;
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
 if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x537699CF||nt->OptionalHeader.SizeOfImage!=0x24000)return false;
 const unsigned char prefix[]={0x60,0x51,0xE8,0x59,0xFA,0xFF,0xFF,0x83,0xC4,0x04,0x61,0xFF,0x15};
 const unsigned char prologue[]={0x55,0x8B,0xEC,0x83,0xEC,0x60,0xA1,0x04,0xA1,0x07,0x01,0x0F,0xB6,0x88,0xA8,0x05,0,0,0x53,0x8B};
 if(memcmp(base+0x2F10,prefix,sizeof(prefix))||memcmp(base+0x2970,prologue,sizeof(prologue))||base[0x2F21]!=0xFF||base[0x2F22]!=0x25
  ||*reinterpret_cast<void**>(base+0x2F1D)!=base+0x17D74||*reinterpret_cast<void**>(base+0x2F23)!=base+0x17D70
  ||*reinterpret_cast<unsigned*>(base+0x17D74)!=0x8264C0||*reinterpret_cast<unsigned*>(base+0x17D70)!=0x77E53D)return false;
 auto site=base+0x2F12;DWORD old{};if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old))return false;
 original=reinterpret_cast<Callback>(base+0x2970);
 const auto relative=std::int32_t(reinterpret_cast<std::uintptr_t>(&cameraHook)-reinterpret_cast<std::uintptr_t>(site+5));
 memcpy(site+1,&relative,4);FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused{};VirtualProtect(site,5,old,&unused);
 installed=true;log("Verified EC 1.4a final camera capture installed; no camera or visibility writes");return true;
}
}
void setWeaponReferenceCapture(void(*callback)()) noexcept{weaponReferenceCapture=callback;install();}
bool install() noexcept{__try{return installChecked();}__except(EXCEPTION_EXECUTE_HANDLER){failed=true;return false;}}
bool latestView(CameraFrame& out) noexcept{
 out={};if(!installed)install();
 if(cameraThread.load()!=GetCurrentThreadId())return false;
 __try{
  auto p=*reinterpret_cast<unsigned char**>(0x107A104);const auto now=GetTickCount64();
  if(failed||!frame.valid||now<frame.tick||now-frame.tick>100||!eligible(p)||p!=frame.player||root(p,false)!=frame.bodyRoot||root(p,true)!=frame.firstPersonRoot)return false;
  out=frame;return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void setObserver(Callback callback) noexcept{observer=callback;install();}
}
#ifndef FPA_DISTRIBUTION
// Observer uses this export rather than installing a competing EC call patch.
extern "C" __declspec(dllexport) void __cdecl FPA_SetEnhancedCameraObserver(void(__cdecl* callback)(void*)) noexcept {
 fpa::enhanced_camera::setObserver(reinterpret_cast<fpa::enhanced_camera::Callback>(callback));
}
#endif
