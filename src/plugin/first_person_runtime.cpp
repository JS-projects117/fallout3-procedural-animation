#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "first_person_runtime.hpp"
#include "development_capture.hpp"
#include "probe_math.hpp"
#include "weapon_overlay.hpp"
#include "fpa/locomotion.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace fpa::first_person {
namespace {
using probe::Matrix;
struct Transform { Matrix rotation;float position[3];float scale; };
struct Object {
    void** vtable;unsigned refs;const char* name;char pad0[12];
    Object* parent;void* collision;char pad1[20];Transform local,world;
};
static_assert(sizeof(Object)==0x9C);
constexpr unsigned capacity=256;
constexpr double units=70.,maxAngle=.0174532925199433,maxShift=.005;
struct Saved {Object* object{};Transform base{},corrected{};int parent{-1};};
Saved saved[capacity]{};
unsigned count{};
std::uintptr_t generation{},ownerGeneration{},passNode{};
std::atomic<bool> enabled{true},resetRequested{false};
bool configured=true,ready=false,faulted=false,haveMotion=false;
bool excluded[256]{};
VecSpring angles{},translation{};
weapon_motion::NativeRifleSway carry{};
Vec3 previousPosition{},previousVelocity{};
double previousYaw{},previousPitch{};
float previousTime{-1};
unsigned long long calls{},corrections{},errors{},lastReport{};
const char* reason="waiting for first person";
wchar_t logPath[MAX_PATH]{};

template<class T> T read(const void* p,unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p)+offset);
}
template<class T> T call(void* p,unsigned offset) {
    return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);
}
unsigned char* player() {return *reinterpret_cast<unsigned char**>(0x107A104);}
Object* firstRoot() {
    auto p=player();return p&&read<unsigned>(p,0xC)==0x14?read<Object*>(p,0x5F0):nullptr;
}
Vec3 position(const Transform& t) {return {t.position[0]/units,t.position[2]/units,-t.position[1]/units};}
void setPosition(Transform& t,Vec3 p) {t.position[0]=float(p.x*units);t.position[1]=float(-p.z*units);t.position[2]=float(p.y*units);}
Matrix rotated(Matrix m,Quat q) {
    for(int column=0;column<3;++column) {
        Vec3 v=rotate(q,{m.m[0][column],m.m[2][column],-m.m[1][column]});
        m.m[0][column]=float(v.x);m.m[1][column]=float(-v.z);m.m[2][column]=float(v.y);
    }
    return m;
}
Vec3 bounded(Vec3 v,double bound) {double n=length(v);return n>bound?v*(bound/n):v;}
void report(const char* message) {
    FILE* f=nullptr;if(!*logPath||_wfopen_s(&f,logPath,L"a")||!f)return;
    fprintf(f,"tick=%llu pid=%lu %s\n",GetTickCount64(),GetCurrentProcessId(),message);fclose(f);
}
void resetMotion() {angles={};translation={};carry={};haveMotion=false;previousVelocity={};previousTime=-1;}
bool owned(Object* object,Object* root) {
    for(unsigned depth=0;object&&depth<64;++depth,object=object->parent)if(object==root)return true;
    return false;
}
bool named(Object* object,const char* name) {return object&&object->name&&strcmp(object->name,name)==0;}
bool containsNonAccum(Object* object,unsigned depth,unsigned& visited) {
    if(!object||depth>48||++visited>capacity)return false;
    if(named(object,"Bip01 NonAccum"))return true;
    if(!call<Object*>(object,12))return false;
    auto n=read<unsigned short>(object,0xA6);auto children=read<Object**>(object,0xA0);
    if(n>capacity||(!children&&n))return false;
    for(unsigned j=0;j<n;++j)if(children[j]&&children[j]->parent==object&&containsNonAccum(children[j],depth+1,visited))return true;
    return false;
}
bool collect(Object* object,int parent,unsigned depth) {
    if(!object||depth>48||count>=capacity)return false;
    for(unsigned j=0;j<count;++j)if(saved[j].object==object)return false;
    if(!probe::validRotation(object->world.rotation)||!finite(position(object->world))
        ||!std::isfinite(object->world.scale)||object->world.scale<=0)return false;
    unsigned index=count++;saved[index]={object,object->world,object->world,parent};
    if(!call<Object*>(object,12))return true;
    auto n=read<unsigned short>(object,0xA6);auto children=read<Object**>(object,0xA0);
    if(n>capacity||(!children&&n))return false;
    for(unsigned j=0;j<n;++j)if(children[j]&&(children[j]->parent!=object||!collect(children[j],int(index),depth+1)))return false;
    return true;
}
void restoreTree(Object* object,unsigned depth,unsigned& visited) {
    if(!object||depth>48||++visited>capacity)return;
    for(unsigned j=0;j<count;++j)if(saved[j].object==object) {
        if(memcmp(&object->world,&saved[j].corrected,sizeof(Transform))==0)object->world=saved[j].base;
        break;
    }
    if(!call<Object*>(object,12))return;
    auto n=read<unsigned short>(object,0xA6);auto children=read<Object**>(object,0xA0);
    if(n>capacity||(!children&&n))return;
    for(unsigned j=0;j<n;++j)if(children[j]&&children[j]->parent==object)restoreTree(children[j],depth+1,visited);
}
int find(const char* name) {
    for(unsigned j=0;j<count;++j)if(named(saved[j].object,name))return int(j);
    return -1;
}
bool below(unsigned index,int ancestor) {
    if(ancestor<0)return false;
    for(int j=int(index);j>=0;j=saved[j].parent)if(j==ancestor)return true;
    return false;
}
bool allowedGroup(unsigned id) {
    // Sway is a rigid overlay of the complete current arms/weapon assembly;
    // firing/reloading/equipping articulation remains authored underneath it.
    return id==0||(id>=3&&id<=10)||(id>=15&&id<=163)
        ||(id>=168&&id<=173)||(id>=174&&id<=177)||(id>=179&&id<=182);
}
bool eligible(float& animationTime) {
    if(!configured||!enabled.load(std::memory_order_relaxed)||faulted){reason="disabled";return false;}
    auto p=player();
    if(!p||read<unsigned>(p,0xC)!=0x14||!read<void*>(p,0x3C)){reason="no player world";return false;}
    if(read<unsigned char>(p,0x5A8)||read<unsigned char>(p,0x5AA)||read<unsigned char>(p,0x5AB)){reason="not chosen first person";return false;}
    if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0)){reason="menu or VATS";return false;}
    if(read<unsigned>(p,0xFC)||read<unsigned char>(p,0x140)||read<unsigned char>(p,0x141)){reason="dead or swimming";return false;}
    auto process=read<void*>(p,0x60);
    if(!process||call<unsigned>(p,0x214)||call<unsigned>(process,0x408)){reason="furniture or knockdown";return false;}
    if(call<bool>(process,0x400)){reason="aiming";return false;}
    auto animation=read<void*>(p,0x5EC);
    if(!animation||read<void*>(animation,0x124)||read<void*>(animation,0x128)){reason="missing or scripted animation";return false;}
    for(unsigned slot=0;slot<8;++slot) {
        auto sequence=read<void*>(animation,0xE0+slot*4);
        if(!sequence||read<unsigned>(sequence,0x44)==0)continue;
        unsigned group=read<unsigned short>(animation,0x4C+slot*2)&255;
        if(excluded[group]||!allowedGroup(group)||((group>=171&&group<=173)&&slot!=2)){reason="unsupported or excluded action";return false;}
    }
    animationTime=read<float>(animation,0xD0);
    if(!std::isfinite(animationTime)){reason="invalid animation time";return false;}
    reason="active";return true;
}
void apply(Object* object,bool gunMotion,double phase,double amplitude,double headBob) {
    ++calls;
    if(resetRequested.exchange(false,std::memory_order_relaxed))resetMotion();
    float time=-1;
    if(!eligible(time)){resetMotion();return;}
    double responseRate=1.;
    if(gunMotion) {
        auto process=read<void*>(player(),0x60);
        auto entry=call<void*>(process,0x148);
        auto form=entry?read<void*>(entry,8):nullptr;
        auto ui=*reinterpret_cast<void**>(0x1075B24);
        if(!form||read<unsigned char>(form,4)!=0x28||!weapon_motion::gun(read<unsigned char>(form,0xF4))
            ||!call<bool>(process,0x450)||(ui&&read<unsigned char>(ui,0x4BC))) {
            resetMotion();reason="no active gun";return;
        }
        // FOSE 1.2: TESObjectWEAP::weight at 0x8C, TESWeightForm::weight at +4.
        const double weight=read<float>(form,0x90);
        if(std::isfinite(weight))responseRate=1./(1.+.14*std::clamp((weight-2.)/18.,0.,1.));
    }
    if(!collect(object,-1,0)){count=0;resetMotion();reason="unsupported first-person graph";return;}
    int left=find("Bip01 L Clavicle"),right=find("Bip01 R Clavicle"),weapon=find("Weapon");
    if(left<0)left=find("Bip01 L UpperArm");
    if(right<0)right=find("Bip01 R UpperArm");
    int pivotNode=find("Camera1st");if(pivotNode<0)pivotNode=find("Bip01 Head");
    if(left<0||right<0||pivotNode<0){resetMotion();reason="unsupported arms or camera pivot";return;}
    // The first-person skeleton owns the camera. It must NEVER inherit sway.
    if(below(unsigned(pivotNode),left)||below(unsigned(pivotNode),right)||below(unsigned(pivotNode),weapon)) {
        resetMotion();reason="camera inside arm attachment";return;
    }
    auto p=player();
    double dt=*reinterpret_cast<float*>(0x1090BAC),yaw=read<float>(p,0x28),pitch=read<float>(p,0x20);
    Vec3 current={read<float>(p,0x2C)/units,read<float>(p,0x34)/units,-read<float>(p,0x30)/units};
    if(!std::isfinite(dt)||dt<=0||dt>.1||!std::isfinite(yaw)||!std::isfinite(pitch)||!finite(current)) {
        resetMotion();reason="invalid or paused motion";return;
    }
    bool advance=time!=previousTime;
    if(!haveMotion||time-previousTime>.2||time<previousTime||length(current-previousPosition)>1.5) {
        resetMotion();previousPosition=current;previousYaw=yaw;previousPitch=pitch;previousTime=time;haveMotion=true;advance=false;
    }
    const double angleLimit=gunMotion?.09:maxAngle,shiftLimit=gunMotion?.044:maxShift;
    if(advance) {
        dt=std::clamp(double(time-previousTime),.00001,.1);
        Vec3 velocity=(current-previousPosition)*(1/dt);
        Vec3 acceleration=bounded((velocity-previousVelocity)*(1/dt),30.);
        double yawRate=std::remainder(yaw-previousYaw,6.283185307179586)/dt;
        double pitchRate=std::remainder(pitch-previousPitch,6.283185307179586)/dt;
        Vec3 turnTarget{pitchRate*.008,yawRate*.008,0};
        if(gunMotion) {
            // Map measured angular velocity to lag without abruptly flattening fast turns.
            const double turnSpeed=std::hypot(pitchRate,yawRate);
            const double lag=angleLimit*std::tanh(.036*turnSpeed/angleLimit);
            turnTarget=turnSpeed>0?Vec3{pitchRate,yawRate,0}*(lag/turnSpeed):Vec3{};
        }
        // Positive game pitch looks down. Lag lifts the muzzle about the right axis.
        spring(angles,bounded(turnTarget,angleLimit),22.*responseRate,dt);
        Vec3 target=acceleration*(gunMotion?-.0007:-.0003);
        if(gunMotion) {
            const Vec3 right{std::cos(yaw),0,std::sin(yaw)},forward{std::sin(yaw),0,-std::cos(yaw)};
            carry.amount=std::min(amplitude,1.35);
            carry.stepResponse(std::sin(phase),weapon_motion::Mode::relaxed,dt*responseRate);
            target.y*=.18;
            const double lateral=std::clamp(dot(velocity,right)/5.8,-1.,1.);
            const double fore=std::clamp(dot(velocity,forward)/5.8,-1.,1.);
            target=target-right*(.009*lateral)-forward*(.006*fore);
            target=target+right*(-.037*std::tanh(yawRate*.011/.037))
                +forward*(.006*std::cos(2*phase)*amplitude);
        }
        spring(translation,bounded(target,shiftLimit),18.*responseRate,dt);
        previousPosition=current;previousVelocity=velocity;previousYaw=yaw;previousPitch=pitch;previousTime=time;
    }
    Vec3 rightAxis={std::cos(yaw),0,std::sin(yaw)};
    Vec3 rotationVectorWorld=bounded(rightAxis*angles.value.x+Vec3{0,angles.value.y,0},angleLimit);
    Quat rotation=rotationExp(rotationVectorWorld);Vec3 shift=bounded(translation.value,shiftLimit);
    Vec3 pivot=position(saved[pivotNode].base);
    if(gunMotion) {
        const Vec3 forward{std::sin(yaw),0,-std::cos(yaw)};
        const Vec3 up{0,1,0};
        // The supporting hand carries the mass. The muzzle banks around the
        // grip while both hands and all attachments retain their relative pose.
        if(weapon>=0)pivot=position(saved[weapon].base);
        rotation=rotation*rotationExp(up*(-.8*carry.position)+forward*(1.35*carry.position));
        shift=shift+rightAxis*carry.position+up*(.86*headBob+.12*carry.dip);
    }
    // Stage and validate every output before committing any live transform.
    for(unsigned j=0;j<count;++j) {
        if(!below(j,left)&&!below(j,right)&&!below(j,weapon))continue;
        auto& output=saved[j].corrected;
        setPosition(output,pivot+rotate(rotation,position(saved[j].base)-pivot)+shift);
        output.rotation=rotated(saved[j].base.rotation,rotation);
        if(!finite(position(output))||!probe::validRotation(output.rotation)){resetMotion();reason="invalid sway reverted";return;}
    }
    for(unsigned j=0;j<count;++j)if(below(j,left)||below(j,right)||below(j,weapon))saved[j].object->world=saved[j].corrected;
    if(length(rotationVectorWorld)>.00001||length(shift)>.00001)++corrections;
}
void heartbeat() {
    auto now=GetTickCount64();if(now-lastReport<5000)return;
    char line[320];sprintf_s(line,"calls=%llu corrections=%llu errors=%llu nodes=%u state=%s angle_deg=(%.3f %.3f) shift_cm=%.3f camera=unchanged",
        calls,corrections,errors,count,reason,angles.value.x*57.295779513,angles.value.y*57.295779513,length(translation.value)*100);
    report(line);lastReport=now;
}
}

bool configure() noexcept {
    auto module=GetModuleHandleW(nullptr);
    if(module!=GetModuleHandleW(L"Fallout3.exe")||reinterpret_cast<std::uintptr_t>(module)!=0x400000)return false;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<unsigned char*>(module)+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
    DWORD length=GetEnvironmentVariableW(L"LOCALAPPDATA",logPath,MAX_PATH);if(!length||length>=MAX_PATH-80)return false;
    wcscat_s(logPath,L"\\FalloutProceduralAnimation");CreateDirectoryW(logPath,nullptr);wcscat_s(logPath,L"\\first-person-runtime.log");
    wchar_t ini[MAX_PATH]{};GetModuleFileNameW(nullptr,ini,MAX_PATH);auto slash=wcsrchr(ini,L'\\');if(!slash)return false;
    wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-ini),L"Data\\FOSE\\Plugins\\FalloutProceduralAnimation.ini");
    unsigned value=GetPrivateProfileIntW(L"Locomotion",L"FirstPerson",1,ini);
    if(value>1||GetPrivateProfileIntW(L"Profile",L"Version",1,ini)!=1){report("Invalid first-person profile");return false;}
    configured=value!=0;
    wchar_t list[1024]{};if(GetPrivateProfileStringW(L"Profile",L"ExcludeGroups",L"",list,1024,ini)>=1023)return false;
    for(wchar_t* cursor=list;*cursor;) {
        wchar_t* end=nullptr;long group=wcstol(cursor,&end,10);
        if(end==cursor||group<0||group>255)return false;
        while(*end==L' '||*end==L'\t')++end;
        if(*end&&*end!=L',')return false;
        excluded[group]=true;cursor=*end?end+1:end;
    }
    ready=true;
    report(configured?"First-person assembly sway configured; camera/local poses unchanged, no physics or hook writes":"First-person assembly sway disabled by profile");
    return true;
}
bool target(void* node) noexcept {
    if(!ready)return false;
    __try {
        auto object=static_cast<Object*>(node);
        if(!object||(!named(object,"Bip01 NonAccum")&&!named(object,"Bip01")))return false;
        auto root=firstRoot();if(!root||!owned(object,root))return false;
        if(named(object,"Bip01 NonAccum"))return true;
        unsigned visited=0;return !containsNonAccum(root,0,visited);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void before(void* node) noexcept {
    if(!ready)return;
    __try {
        auto object=static_cast<Object*>(node);auto root=firstRoot();
        if(!root||!owned(object,root)){count=0;passNode=0;resetMotion();return;}
        if(generation!=reinterpret_cast<std::uintptr_t>(object)||ownerGeneration!=reinterpret_cast<std::uintptr_t>(root)) {
            count=0;resetMotion();generation=reinterpret_cast<std::uintptr_t>(object);ownerGeneration=reinterpret_cast<std::uintptr_t>(root);
        } else {unsigned visited=0;restoreTree(object,0,visited);count=0;}
        passNode=reinterpret_cast<std::uintptr_t>(object);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        ++errors;faulted=true;count=0;passNode=0;resetMotion();report("First-person sway disabled after restoration error");
    }
}
void after(void* node,bool gunMotion,double phase,double amplitude,double headBob) noexcept {
    if(!ready||passNode!=reinterpret_cast<std::uintptr_t>(node))return;
    __try {
        auto root=firstRoot();
        if(!root||reinterpret_cast<std::uintptr_t>(root)!=ownerGeneration||!owned(static_cast<Object*>(node),root)) {
            count=0;passNode=0;resetMotion();reason="first-person graph rebuilt during update";return;
        }
        apply(static_cast<Object*>(node),gunMotion,phase,amplitude,headBob);if(developmentCapture)heartbeat();
    }
    __except(EXCEPTION_EXECUTE_HANDLER){++errors;faulted=true;resetMotion();report("First-person sway disabled after adapter error");}
}
void setEnabled(bool value) noexcept {
    if(enabled.exchange(value,std::memory_order_relaxed)!=value)resetRequested.store(true,std::memory_order_relaxed);
}
}
