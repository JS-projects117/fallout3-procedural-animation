#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include "player_view_runtime.hpp"
#include "development_capture.hpp"
#include "classic_motion.hpp"
#ifdef FPA_WEAPON_GAME_TRIAL
#include "first_person_runtime.hpp"
#endif
#include "camera_pose.hpp"
#include "rotation_bridge.hpp"
namespace fpa::player_view {namespace {
struct Transform {probe::Matrix rotation;float p[3],scale;};
struct Object {void** vtable;unsigned refs;const char* name;char a[12];Object* parent;void* collision;char b[20];Transform local,world;};
static_assert(sizeof(Object)==0x9C);
template<class T>T read(void* p,unsigned offset){return *reinterpret_cast<T*>(static_cast<char*>(p)+offset);}
template<class T>T call(void* p,unsigned offset){return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);}
Object* previousCamera{};Transform baseWorld{};
bool visibleBody=true,externalHeadCamera=false;
bool configured=true,enabled=true,faulted=false,initialized=false;
double lastTime=-1,bobMetres=.012,rollRadians=.0218166,sideMetres=.005;
Vec3 previousPosition{};classic_motion::View view{};
void* player(){return *reinterpret_cast<void**>(0x107A104);}
Vec3 position(const Transform& t){return {t.p[0]/70.,t.p[2]/70.,-t.p[1]/70.};}
void setPosition(Transform& t,Vec3 p){t.p[0]=float(p.x*70);t.p[1]=float(-p.z*70);t.p[2]=float(p.y*70);}
probe::Matrix rotated(probe::Matrix m,Quat q){for(int c=0;c<3;c++){auto v=rotate(q,{m.m[0][c],m.m[2][c],-m.m[1][c]});m.m[0][c]=float(v.x);m.m[1][c]=float(-v.z);m.m[2][c]=float(v.y);}return m;}
bool nativeWorld(Object* object,Transform& out){
 if(!object||!object->parent)return false;
 const auto& parent=object->parent->world;const auto& local=object->local;
 if(!probe::validRotation(parent.rotation)||!probe::validRotation(local.rotation)||!finite(position(parent))||!finite(position(local))||!std::isfinite(parent.scale)||!std::isfinite(local.scale)||parent.scale<=0||local.scale<=0)return false;
 const auto native=classic_motion::cameraPose({position(parent),runtime::rotation(parent.rotation),parent.scale},{position(local),runtime::rotation(local.rotation),local.scale});
 out=local;setPosition(out,native.position);out.rotation=rotated(local.rotation,runtime::rotation(parent.rotation));out.scale=float(native.scale);return true;
}
bool applyCamera(Object* object,Vec3 offset,Quat delta){
 Transform native{};if(!nativeWorld(object,native)||!finite(offset))return false;
 baseWorld=native;object->world=native;
 setPosition(object->world,position(native)+offset);object->world.rotation=rotated(native.rotation,delta);
 previousCamera=object;return true;
}
bool owned(Object* n,Object* root){for(unsigned i=0;n&&i<64;i++,n=n->parent)if(n==root)return true;return false;}
Object* camera(Object* n,unsigned depth,unsigned& visited){
 if(!n||depth>48||++visited>256)return nullptr;
 if(n->name&&!strcmp(n->name,"Camera1st"))return n;
 if(!call<Object*>(n,12))return nullptr;
 auto size=read<unsigned short>(n,0xA6);auto children=read<Object**>(n,0xA0);if(size>256||(!children&&size))return nullptr;
 for(unsigned i=0;i<size;i++)if(children[i]&&children[i]->parent==n)if(auto found=camera(children[i],depth+1,visited))return found;
 return nullptr;
}
void reset(){view={};initialized=false;lastTime=-1;}
bool allowed(void* p){
 if(!configured||!enabled||faulted||!p||read<unsigned>(p,0xC)!=0x14||!read<void*>(p,0x3C))return false;
 if(read<unsigned char>(p,0x5A8)||read<unsigned char>(p,0x5AA)||read<unsigned char>(p,0x5AB)||read<unsigned>(p,0xFC))return false;
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))return false;
 auto proc=read<void*>(p,0x60);return proc&&!call<unsigned>(p,0x214)&&!call<unsigned>(proc,0x408)&&!read<unsigned char>(p,0x141);
}
double setting(const wchar_t* ini,const wchar_t* name,const wchar_t* fallback,double maximum){wchar_t text[40]{};GetPrivateProfileStringW(L"View",name,fallback,text,40,ini);const double value=wcstod(text,nullptr);return std::isfinite(value)?std::clamp(value,0.,maximum):0.;}
}
bool configure() noexcept {
 wchar_t ini[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,ini,MAX_PATH))return false;auto slash=wcsrchr(ini,L'\\');if(!slash)return false;
 wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-ini),L"Data\\FOSE\\Plugins\\FalloutMesquidaMotion.ini");
 wchar_t enhancedIni[MAX_PATH]{};wcscpy_s(enhancedIni,ini);auto enhancedSlash=wcsrchr(enhancedIni,L'\\');
 wcscpy_s(enhancedSlash+1,MAX_PATH-size_t(enhancedSlash+1-enhancedIni),L"FOSE_EnhancedCamera.ini");
 externalHeadCamera=GetPrivateProfileIntW(L"Main",L"bEnableHeadBob",0,enhancedIni)!=0;
 visibleBody=GetPrivateProfileIntW(L"View",L"VisibleBody",1,ini)!=0;
 configured=GetPrivateProfileIntW(L"View",L"Enabled",1,ini)!=0;
 bobMetres=setting(ini,L"BobCentimeters",L"1.2",3)*.01;rollRadians=setting(ini,L"RollDegrees",L"1.25",3)*.0174532925199433;sideMetres=setting(ini,L"SwayCentimeters",L"0.5",2)*.01;return true;
}
bool bodyEnabled() noexcept {return visibleBody&&enabled&&!faulted&&GetModuleHandleW(L"FOSE_EnhancedCamera.dll")!=nullptr;}
// EC remains the camera owner when the animation adapter is toggled off.
// Do not reconstruct Camera1st from native locals during that handoff.
bool externalCameraOwnsView(bool moduleLoaded) noexcept {return externalHeadCamera&&moduleLoaded;}
bool target(void* node) noexcept {__try {auto p=player();if(!p)return false;auto root=read<Object*>(p,0x5F0);return root&&owned(static_cast<Object*>(node),root);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
void before(void* node) noexcept {__try {
 // Enhanced Camera owns the final head-relative transform. Reconstructing it
 // from Camera1st's native parent/local pose would overwrite that placement.
 if(externalCameraOwnsView(GetModuleHandleW(L"FOSE_EnhancedCamera.dll")!=nullptr)){previousCamera=nullptr;reset();return;}
 if(!configured||!enabled||faulted){previousCamera=nullptr;reset();return;}
 #ifdef FPA_WEAPON_GAME_TRIAL
 first_person::before(node);
#endif
 unsigned visited=0;auto c=camera(static_cast<Object*>(node),0,visited);
 if(c&&c==previousCamera){Transform native{};if(nativeWorld(c,native))c->world=native;}
 else reset();previousCamera=nullptr;
 }__except(EXCEPTION_EXECUTE_HANDLER){faulted=true;reset();}}
void after(void* node) noexcept {__try {
 if(externalCameraOwnsView(GetModuleHandleW(L"FOSE_EnhancedCamera.dll")!=nullptr)){previousCamera=nullptr;reset();return;}
 auto p=player();if(!allowed(p)){reset();return;}
 unsigned visited=0;auto c=camera(static_cast<Object*>(node),0,visited);if(!c||!c->parent)return;
 auto anim=read<void*>(p,0x5EC);if(!anim)return;const double time=read<float>(anim,0xD0),dt=*reinterpret_cast<float*>(0x1090BAC);
 const Vec3 pos{read<float>(p,0x2C)/70.,read<float>(p,0x34)/70.,-read<float>(p,0x30)/70.};const double yaw=read<float>(p,0x28);
 if(!finite(pos)||!std::isfinite(time)||!std::isfinite(yaw)||!std::isfinite(dt)||dt<=0||dt>.1){reset();return;}
 auto proc=read<void*>(p,0x60);auto cc=call<void*>(proc,0x288);const bool grounded=cc&&read<unsigned>(cc,0x270)==0;
 if(!initialized||time<lastTime||time-lastTime>.2||length(pos-previousPosition)>1.5){reset();previousPosition=pos;initialized=true;}
 else if(time!=lastTime){const double elapsed=std::clamp(time-lastTime,.00001,.1);view.update((pos-previousPosition)*(1/elapsed),yaw,elapsed,grounded,call<bool>(proc,0x400),bobMetres,rollRadians,sideMetres);previousPosition=pos;}
 lastTime=time;
 const Vec3 forward{std::sin(yaw),0,-std::cos(yaw)},right{std::cos(yaw),0,std::sin(yaw)};
 const Vec3 offset=right*view.side+Vec3{0,view.bob,0}+forward*view.shift;
 const double pitch=read<float>(p,0x20);if(!std::isfinite(pitch)){reset();return;}
 const Vec3 look{forward.x*std::cos(pitch),-std::sin(pitch),forward.z*std::cos(pitch)};
 const double sine=std::sin(view.roll*.5);const Quat roll{std::cos(view.roll*.5),look.x*sine,look.y*sine,look.z*sine};if(!applyCamera(c,offset,roll)){reset();return;}
 // Native local position/rotation/scale remain untouched. A later pass
 // receives a fresh native base, rather than our accumulated correction.
 previousCamera=c;
#ifdef FPA_WEAPON_GAME_TRIAL
 first_person::after(node,true,view.phase,view.amplitude,view.bob);
#endif
 static FILE* trace=nullptr;static double traceTime=-1;
 if(developmentCapture&&(time<traceTime||time-traceTime>.1)){
  if(!trace){wchar_t path[MAX_PATH]{};if(GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH)&&wcslen(path)<MAX_PATH-80){wchar_t suffix[90]{};swprintf_s(suffix,L"\\FalloutProceduralAnimation\\player-view-%lu.csv",GetCurrentProcessId());wcscat_s(path,suffix);_wfopen_s(&trace,path,L"w");if(trace)fputs("time,bob_m,side_m,roll_rad,acceleration_shift_m,grounded,applied_shift_m,applied_roll_rad\n",trace);}}
  if(trace){const auto actual=runtime::rotation(c->world.rotation)*inverse(runtime::rotation(baseWorld.rotation));const double angle=2*std::acos(std::clamp(std::abs(actual.w),0.,1.));fprintf(trace,"%.6f,%.7f,%.7f,%.7f,%.7f,%u,%.7f,%.7f\n",time,view.bob,view.side,view.roll,view.shift,unsigned(grounded),length(position(c->world)-position(baseWorld)),angle);fflush(trace);}traceTime=time;
 }
 }__except(EXCEPTION_EXECUTE_HANDLER){faulted=true;reset();}}
void setEnabled(bool value) noexcept {enabled=value;if(!value)reset();}
}
