#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include "movement_runtime.hpp"
#include "movement_filter.hpp"
#include "classic_motion.hpp"

namespace fpa::movement {
namespace {
constexpr std::uintptr_t playerAddress=0x107A104;
constexpr std::uintptr_t playerTable=0xE18114;
constexpr std::uintptr_t actorMoveAddress=0x709320;
constexpr std::uintptr_t inputCaller=0x7E8C8E;
constexpr double unitsPerMetre=70.;
struct Point { float x,y,z; };
using Move=std::uint32_t(__thiscall*)(void*,float,Point*,std::uint32_t);
Move original{};
std::atomic<bool> requestedEnabled{true}, resetRequested{true};
bool configured=true, faulted=false;
bool firstPersonEnabled=true;
bool excludedGroups[256]{};
double acceleration=10.,braking=18.;
bool sprintEnabled=false;double sprintSpeed=5.8;unsigned sprintKey=VK_LSHIFT;
bool classicEnabled=false;double classicAcceleration=10.,classicFriction=6.,classicStopSpeed=1.3;
Vec3 velocity{}, previousPosition{};
bool initialized{};
std::uintptr_t previousCell{},previousRoot{};
DWORD updateThread{};
unsigned long long previousTick{}, reportTick{};
Telemetry state{};
wchar_t logPath[MAX_PATH]{};

template<class T> T read(const void* p,unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p)+offset);
}
template<class T> T call(void* p,unsigned offset) {
    return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);
}
void report(const char* message) {
    FILE* f=nullptr;
    if(_wfopen_s(&f,logPath,L"a")||!f)return;
    fprintf(f,"tick=%llu pid=%lu %s\n",GetTickCount64(),GetCurrentProcessId(),message);
    fclose(f);
}
bool jumpEnabled=false;double jumpHeightMetres=.55,jumpGravity=9.81;
void* jumpController{};float savedGravity=1,lastGravity=1;unsigned long long jumpTraceTick{};
// Fallout 1.7.0.3: launch setter converts game units to Havok units by this
// constant; the native jumping state computes sqrt(2 * |worldGravity| * height).
constexpr double havokPerMetre=70.*.1428767293691635;
void tuneJump(void* actor) {
 if(actor!=*reinterpret_cast<void**>(playerAddress)||!actor)return;
 if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))return;
 auto process=read<void*>(actor,0x60);if(!process)return;
 auto controller=call<void*>(process,0x288);if(!controller)return;
 if(controller!=jumpController){jumpController=controller;savedGravity=read<float>(controller,0x3D8);lastGravity=savedGravity;}
 const bool eligible=jumpEnabled&&configured&&requestedEnabled.load()&&!faulted&&!read<unsigned>(actor,0xFC)&&!read<unsigned char>(actor,0x140)&&!read<unsigned char>(actor,0x141)&&!call<unsigned>(actor,0x214)&&!call<unsigned>(process,0x408);
 auto& gravity=*reinterpret_cast<float*>(static_cast<unsigned char*>(controller)+0x3D8);
 if(!eligible){if(gravity==lastGravity)gravity=savedGravity;return;}
 auto world=call<void*>(controller,0x98);if(!world)return;
 const double gx=read<float>(world,0x10),gy=read<float>(world,0x14),gz=read<float>(world,0x18);
 const double magnitude=std::hypot(gx,gy,gz);
 if(!std::isfinite(magnitude)||magnitude<1||magnitude>10000||!std::isfinite(gravity)||gravity<=0||gravity>20)return;
 if(gravity!=lastGravity)savedGravity=gravity;
 const double multiplier=jumpGravity*havokPerMetre/magnitude;
 if(multiplier<.05||multiplier>20)return;
 gravity=lastGravity=float(multiplier);
 // Only override a native queued jump; never generate an extra jump from a held key.
 if(read<unsigned>(controller,0x350)==1)*reinterpret_cast<float*>(static_cast<unsigned char*>(controller)+0x3CC)=float(jumpHeightMetres*havokPerMetre);
 const auto now=GetTickCount64();if(now-jumpTraceTick>100){
  char message[256];sprintf_s(message,"jump state=%u request=%u height=%.3fm gravity=%.3fm/s2 multiplier=%.4f z=%.4fm",read<unsigned>(controller,0x270),read<unsigned>(controller,0x350),read<float>(controller,0x3CC)/havokPerMetre,jumpGravity,gravity,read<float>(actor,0x34)/unitsPerMetre);report(message);jumpTraceTick=now;
 }
}
void guardedJump(void* actor) noexcept {__try{tuneJump(actor);}__except(EXCEPTION_EXECUTE_HANDLER){jumpEnabled=false;report("Jump tuning disabled after controller fault");}}
float launchHeight(void* controller,float originalHeight) noexcept {
 __try{
  auto player=*reinterpret_cast<void**>(playerAddress);auto process=player?read<void*>(player,0x60):nullptr;
  if(jumpEnabled&&configured&&requestedEnabled.load()&&!faulted&&process&&call<void*>(process,0x288)==controller&&!read<unsigned char>(player,0x140)&&!read<unsigned char>(player,0x141)){
   tuneJump(player);return float(jumpHeightMetres*unitsPerMetre);
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){jumpEnabled=false;}
 return originalHeight;
}
void __fastcall jumpLaunch(void* controller,void*,float height){
 reinterpret_cast<void(__thiscall*)(void*,float)>(0x8E9260)(controller,launchHeight(controller,height));
}



void clear() {velocity={};initialized=false;previousCell=previousRoot=0;previousTick=0;}
bool bypass(const char* reason) {
    clear();state.active=false;state.valid=false;state.desiredVelocity={};state.outputVelocity={};state.reason=reason;++state.bypassed;
    return false;
}
bool stockLocomotion(unsigned group) {
    return group==0||(group>=3&&group<=10)||group==15||group==16;
}

bool filter(void* actor,const Point& input,Point& output) {
    ++state.calls;
    if(resetRequested.exchange(false,std::memory_order_relaxed))clear();
    state.enabled=configured&&requestedEnabled.load(std::memory_order_relaxed)&&!faulted;
    if(!state.enabled)return bypass("disabled");
    auto p=*reinterpret_cast<unsigned char**>(playerAddress);
    if(actor!=p||!p||read<unsigned>(p,0xC)!=0x14)return bypass("not player");
    if((!firstPersonEnabled&&!read<unsigned char>(p,0x5A8))||read<unsigned char>(p,0x5AB))return bypass("disabled first person or forced camera");
    if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<unsigned*>(0x108D0A0))return bypass("menu or VATS");
    if(read<unsigned>(p,0xFC)||read<unsigned char>(p,0x140)||read<unsigned char>(p,0x141))return bypass("dead or swimming");
    auto proc=read<void*>(p,0x60);
    if(!proc)return bypass("no process");
    if(call<unsigned>(p,0x214)||call<unsigned>(proc,0x408))return bypass("furniture or knockdown");
    // A drawn, carried weapon does not prohibit locomotion smoothing. Aiming
    // and active attack/reload/equip sequences still retain native movement.
    if(call<bool>(proc,0x400))return bypass("aiming");
    auto cc=call<void*>(proc,0x288);
    // Do not reinterpret airborne root motion as desired ground velocity. The
    // native controller remains authoritative for launch, air control and gravity.
    if(!cc||read<unsigned>(cc,0x270)!=0)return bypass("native airborne movement");
    auto animation=read<unsigned char>(p,0x5A8)?call<void*>(proc,109*4):read<void*>(p,0x5EC);
    if(!animation||read<void*>(animation,0x124)||read<void*>(animation,0x128))return bypass("scripted or missing animation");
    unsigned baseGroup=read<unsigned short>(animation,0x4C)&255;
    unsigned movementGroup=read<unsigned short>(animation,0x4E)&255;
    auto movementSequence=read<void*>(animation,0xE4);
    // Slot zero is the base/idle sequence. Directional movement lives in slot
    // one and can remain active while slot zero still reports Idle.
    bool directional=movementGroup>=3&&movementGroup<=10;
    directional=directional||movementGroup==15||movementGroup==16;
    unsigned primaryGroup=movementSequence&&read<unsigned>(movementSequence,0x44)!=0&&directional?movementGroup:baseGroup;
    if(excludedGroups[primaryGroup])return bypass("excluded locomotion group");
    if(!stockLocomotion(primaryGroup))return bypass("unclassified locomotion");
    for(unsigned slot=0;slot<8;++slot) {
        auto sequence=read<void*>(animation,0xE0+4*slot);
        // Native ResetSlot leaves pointers present with sequence state zero.
        // They are cached/inactive and must not veto subsequent locomotion.
        if(!sequence||read<unsigned>(sequence,0x44)==0)continue;
        unsigned group=read<unsigned short>(animation,0x4C+2*slot)&255;
        if(excludedGroups[group])return bypass("excluded active animation group");
        if(!stockLocomotion(group)&&(group<17||group>22)&&!(slot==2&&group>=171&&group<=173))return bypass("upper-body action");
    }
    auto mover=read<void*>(p,0x184);
    if(!mover||read<std::uintptr_t>(mover,0)!=0xE1EE04)return bypass("unknown mover");
    unsigned flags=read<unsigned>(mover,0x94);
    if(flags&~0x77Fu)return bypass("unsupported movement flags");
    auto cell=read<std::uintptr_t>(p,0x3C);
    auto loaded=read<void*>(p,0x5C);
    auto root=loaded?read<std::uintptr_t>(loaded,0x14):0;
    if(!cell||!root)return bypass("unloaded actor");
    double dt=*reinterpret_cast<float*>(0x1090BAC), yaw=read<float>(p,0x28);
    if(!std::isfinite(dt)||dt<=0||dt>.1||!std::isfinite(yaw)
        ||!std::isfinite(input.x)||!std::isfinite(input.y)||!std::isfinite(input.z))return bypass("invalid or paused input");
    Vec3 position={read<float>(p,0x2C)/unitsPerMetre,read<float>(p,0x34)/unitsPerMetre,-read<float>(p,0x30)/unitsPerMetre};
    if(!finite(position))return bypass("invalid actor position");
    auto now=GetTickCount64();
    if(initialized&&(cell!=previousCell||root!=previousRoot||now-previousTick>300||length(position-previousPosition)>1.5))clear();
    double c=std::cos(yaw),s=std::sin(yaw);
    double localRight=input.x/(unitsPerMetre*dt),localForward=input.y/(unitsPerMetre*dt);
    Vec3 target={localRight*c+localForward*s,0,localRight*s-localForward*c};
    // Keyboard turn-in-place animations contain translational root motion even
    // after directional input is released. Treat only keyboard no-input as stop;
    // preserve analog vectors, for which flags alone are not a complete intent.
    if((flags&0x40)&&!(flags&15))target={};
    if(length(target)>15)return bypass("non-locomotion displacement");
    DWORD foregroundProcess=0;GetWindowThreadProcessId(GetForegroundWindow(),&foregroundProcess);
    const bool held=sprintEnabled&&foregroundProcess==GetCurrentProcessId()&&(GetAsyncKeyState(int(sprintKey))&0x8000);
    target=sprintTarget(target,{s,0,-c},held,(flags&0x400)!=0,sprintSpeed);
    state.desiredVelocity=target;
    if(!initialized){velocity=classicEnabled?Vec3{}:target;initialized=true;}
    const bool slowing=length(target)<length(velocity)||dot(target,velocity)<0;
    // A straight segment in velocity space cannot exceed the largest endpoint
    // speed, so diagonals and reversals never create an extra speed boost.
    velocity=classicEnabled?classic_motion::velocity(velocity,target,dt,classicAcceleration,classicFriction,classicStopSpeed):limitVelocityChange(velocity,target,dt,acceleration,braking);
    if(length(target)<.001&&length(velocity)<.015)velocity={};
    double worldY=-velocity.z;
    output=input;
    output.x=float((velocity.x*c-worldY*s)*unitsPerMetre*dt);
    output.y=float((velocity.x*s+worldY*c)*unitsPerMetre*dt);
    // Vertical root motion is bit-for-bit preserved, including jump launches.
    state.outputVelocity=velocity;state.valid=true;state.active=length(target-velocity)>.001;
    state.reason=state.active?(slowing?"braking/turning":"accelerating"):"tracking input";
    if(state.active)++state.corrected;
    previousPosition=position;previousCell=cell;previousRoot=root;previousTick=now;
    return true;
}
bool guardedFilter(void* actor,const Point& input,Point& output) noexcept {
    __try {return filter(actor,input,output);}
    __except(EXCEPTION_EXECUTE_HANDLER) {
        faulted=true;bypass("adapter fault");report("Movement smoothing disabled after adapter fault; native movement retained");return false;
    }
}
std::uint32_t __fastcall hook(void* actor,void*,float time,Point* input,std::uint32_t flags) {
    // _ReturnAddress must be evaluated in this ABI entrypoint, not a helper.
    if(_ReturnAddress()!=reinterpret_cast<void*>(inputCaller)||!input)return original(actor,time,input,flags);
    DWORD thread=GetCurrentThreadId();
    if(!updateThread)updateThread=thread;
    if(thread!=updateThread)return original(actor,time,input,flags);
    guardedJump(actor);
    Point adjusted{};
    bool changed=guardedFilter(actor,*input,adjusted);
    auto now=GetTickCount64();
    if(now-reportTick>5000) {
        char line[384];sprintf_s(line,"calls=%llu adjusted=%llu bypassed=%llu state=%s desired=(%.3f %.3f) filtered=(%.3f %.3f) m/s",
            state.calls,state.corrected,state.bypassed,state.reason,state.desiredVelocity.x,state.desiredVelocity.z,state.outputVelocity.x,state.outputVelocity.z);
        report(line);reportTick=now;
    }
    // Actor::Move consumes this vector synchronously. Its other inputs, vertical
    // component, return value, collision response and actor facing are unchanged.
    return original(actor,time,changed?&adjusted:input,flags);
}
bool readRate(const wchar_t* ini,const wchar_t* key,double fallback,double& result) {
    wchar_t text[64]{},defaultText[32]{};swprintf_s(defaultText,L"%.1f",fallback);
    GetPrivateProfileStringW(L"Movement",key,defaultText,text,64,ini);
    wchar_t* end=nullptr;result=wcstod(text,&end);
    while(end&&(*end==L' '||*end==L'\t'))++end;
    return end&&end!=text&&!*end&&std::isfinite(result)&&result>=5&&result<=120;
}
bool readExclusions(const wchar_t* ini) {
    wchar_t list[1024]{};
    DWORD size=GetPrivateProfileStringW(L"Profile",L"ExcludeGroups",L"",list,1024,ini);
    if(size>=1023)return false;
    wchar_t* cursor=list;
    while(*cursor) {
        wchar_t* end=nullptr;
        long group=wcstol(cursor,&end,10);
        if(end==cursor||group<0||group>255)return false;
        while(*end==L' '||*end==L'\t')++end;
        if(*end&&*end!=L',')return false;
        excludedGroups[group]=true;
        if(!*end)break;
        cursor=end+1;
        if(!*cursor)return false;
    }
    return true;
}
}

bool install() noexcept {
    if(state.installed)return true;
    auto module=GetModuleHandleW(nullptr);
    if(module!=GetModuleHandleW(L"Fallout3.exe")||reinterpret_cast<std::uintptr_t>(module)!=0x400000)return false;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<unsigned char*>(module)+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",logPath,MAX_PATH);
    if(!n||n>=MAX_PATH-80)return false;
    wcscat_s(logPath,L"\\FalloutProceduralAnimation");CreateDirectoryW(logPath,nullptr);wcscat_s(logPath,L"\\movement-runtime.log");
    wchar_t ini[MAX_PATH]{};
    if(!GetModuleFileNameW(nullptr,ini,MAX_PATH))return false;
    auto slash=wcsrchr(ini,L'\\');if(!slash)return false;
    wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-ini),L"Data\\FOSE\\Plugins\\FalloutProceduralAnimation.ini");
    if(GetPrivateProfileIntW(L"Profile",L"Version",1,ini)!=1||!readExclusions(ini)) {
        report("Invalid Profile version or ExcludeGroups; movement smoothing not installed");return false;
    }
    unsigned on=GetPrivateProfileIntW(L"Movement",L"Enabled",1,ini);
    if(on>1||!readRate(ini,L"Acceleration",10.,acceleration)||!readRate(ini,L"Braking",18.,braking)) {
        report("Invalid Movement profile; Enabled must be 0/1 and rates 5..120 m/s^2");return false;
    }
    configured=on!=0;
#ifdef FPA_WEAPON_GAME_TRIAL
    wchar_t motionIni[MAX_PATH]{};wcscpy_s(motionIni,ini);auto motionSlash=wcsrchr(motionIni,L'\\');
    wcscpy_s(motionSlash+1,MAX_PATH-size_t(motionSlash+1-motionIni),L"FalloutMesquidaMotion.ini");
    configured=GetPrivateProfileIntW(L"Movement",L"Enabled",1,motionIni)!=0;classicEnabled=true;
    auto rate=[&](const wchar_t* key,const wchar_t* fallback,double low,double high){wchar_t value[40]{};GetPrivateProfileStringW(L"Movement",key,fallback,value,40,motionIni);const double result=wcstod(value,nullptr);return std::isfinite(result)?std::clamp(result,low,high):low;};
    classicAcceleration=rate(L"Acceleration",L"10",1.,40.);classicFriction=rate(L"Friction",L"6",1.,20.);classicStopSpeed=rate(L"StopSpeed",L"1.3",.1,5.);
    sprintEnabled=GetPrivateProfileIntW(L"Sprint",L"Enabled",0,motionIni)!=0;
    sprintKey=GetPrivateProfileIntW(L"Sprint",L"KeyVK",VK_LSHIFT,motionIni);if(sprintKey<1||sprintKey>254)sprintEnabled=false;
    wchar_t sprintValue[40]{};GetPrivateProfileStringW(L"Sprint",L"SpeedMetersPerSecond",L"5.8",sprintValue,40,motionIni);const double parsedSprint=wcstod(sprintValue,nullptr);sprintSpeed=std::isfinite(parsedSprint)?std::clamp(parsedSprint,3.,9.):5.8;
    if(sprintEnabled)report("Temporary sprint enabled: hold configured key while moving forward; no AP cost in trial");
    jumpEnabled=GetPrivateProfileIntW(L"Jump",L"Enabled",1,motionIni)!=0;
    auto jumpRate=[&](const wchar_t* key,const wchar_t* fallback,double low,double high){wchar_t value[40]{};GetPrivateProfileStringW(L"Jump",key,fallback,value,40,motionIni);wchar_t* end=nullptr;const double result=wcstod(value,&end);return end!=value&&!*end&&std::isfinite(result)?std::clamp(result,low,high):wcstod(fallback,nullptr);};
    jumpHeightMetres=jumpRate(L"HeightMeters",L"0.55",.2,1.2);jumpGravity=jumpRate(L"Gravity",L"9.81",5.,20.);
    const unsigned char gravitySignature[]={0xD9,0x86,0xD8,0x03,0x00,0x00};
    const unsigned char heightSignature[]={0xD9,0x99,0xCC,0x03,0x00,0x00};
    if(memcmp(reinterpret_cast<void*>(0x96BA7C),gravitySignature,sizeof(gravitySignature))||memcmp(reinterpret_cast<void*>(0x8E9274),heightSignature,sizeof(heightSignature))){jumpEnabled=false;report("Jump tuning rejected: controller signatures differ");}
    if(jumpEnabled)report("Player jump tuning: native request/contacts; Earth-gravity controller and configurable jump height");
#endif
    unsigned firstPerson=GetPrivateProfileIntW(L"Locomotion",L"FirstPerson",1,ini);
    if(firstPerson>1){report("Invalid Locomotion FirstPerson flag; expected 0 or 1");return false;}
    firstPersonEnabled=firstPerson!=0;
    auto slot=reinterpret_cast<void**>(playerTable+0x250);
    const unsigned char signature[]={0x83,0xEC,0x18,0x53,0x56,0x8B,0xF1};
    const unsigned char callSignature[]={0xFF,0xD2};
    if(*slot!=reinterpret_cast<void*>(actorMoveAddress)
        ||memcmp(reinterpret_cast<void*>(actorMoveAddress),signature,sizeof(signature))
        ||memcmp(reinterpret_cast<void*>(inputCaller-2),callSignature,sizeof(callSignature))) {
        report("Movement hook rejected: unsupported code or another player-movement hook");return false;
    }
    DWORD old=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return false;
    original=reinterpret_cast<Move>(*slot);*slot=reinterpret_cast<void*>(&hook);
    DWORD unused=0;VirtualProtect(slot,sizeof(void*),old,&unused);
    if(jumpEnabled){
        auto site=reinterpret_cast<unsigned char*>(0x766907);const std::int32_t expected=std::int32_t(0x8E9260-(0x766907+5));
        if(site[0]==0xE8&&!memcmp(site+1,&expected,4)){
            DWORD protect;if(VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect)){
                const std::int32_t relative=std::int32_t(reinterpret_cast<std::uintptr_t>(&jumpLaunch)-(0x766907+5));memcpy(site+1,&relative,4);
                FlushInstructionCache(GetCurrentProcess(),site,5);DWORD unused;VirtualProtect(site,5,protect,&unused);
                report("Player native jump launch hook installed; NPC height unchanged");
            }else jumpEnabled=false;
        }else {jumpEnabled=false;report("Jump launch hook rejected: another patch or unsupported code");}
    }
    state.installed=true;state.enabled=configured;state.reason="waiting for player movement";
    char line[192];sprintf_s(line,"Installed player-only movement filter; enabled=%d acceleration=%.1f braking=%.1f m/s^2; native vertical/airborne movement preserved",configured,acceleration,braking);report(line);
    if(classicEnabled)report("Classic ground response active: directional acceleration and friction; native collision, jumping and air movement retained");
    return true;
}
void setEnabled(bool enabled) noexcept {
    if(requestedEnabled.exchange(enabled,std::memory_order_relaxed)!=enabled) {
        resetRequested.store(true,std::memory_order_relaxed);
        state.active=false;state.valid=false;
    }
    state.enabled=configured&&enabled&&!faulted;
}
void reset() noexcept {resetRequested.store(true,std::memory_order_relaxed);state.active=false;state.valid=false;}
Telemetry telemetry() noexcept {return state;}
}
