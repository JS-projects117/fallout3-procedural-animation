#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "hit_events.hpp"
namespace fpa::hit_events {
namespace {
constexpr std::uintptr_t nativeAddress=0x71CA90,missileTable=0xE1C4BC,beamTable=0xE195FC;
std::uintptr_t resumeAddress=0x71CA97;
std::atomic<bool> enabled{true};
std::atomic<bool> meleeEnabled{false};
SRWLOCK lock=SRWLOCK_INIT;
struct Pending {std::uintptr_t actor{};std::uint32_t formId{};Event event{};};
Pending queue[128]{};
Telemetry stats{};
std::uint64_t nextSerial{};
template<class T>T read(const void* p,unsigned offset){return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p)+offset);}
Vec3 vector(const void* p,unsigned offset){return {read<float>(p,offset),read<float>(p,offset+8),-read<float>(p,offset+4)};}
bool region(unsigned limb,impact::Region& result) {
    // Verified PlayerBodyPartData 0000001C and DefaultBodyPartData 0000001D
    // BPND part IDs in Fallout3.esm; unknown/mod-specific limbs bypass.
    switch(limb){case 0:case 14:result=impact::Region::torso;break;case 1:case 2:case 13:result=impact::Region::head;break;
    case 3:case 4:result=impact::Region::leftArm;break;case 5:case 6:result=impact::Region::rightArm;break;
    case 7:case 8:case 9:result=impact::Region::leftLeg;break;case 10:case 11:case 12:result=impact::Region::rightLeg;break;default:return false;}return true;
}
bool reject(unsigned reason){AcquireSRWLockExclusive(&lock);++stats.rejected[reason];ReleaseSRWLockExclusive(&lock);return false;}
bool capture(void* actor,void* hit,float argumentDamage,Pending& pending) {
    if(!hit||read<void*>(hit,4)!=actor)return reject(0);
    const unsigned actorType=read<unsigned char>(actor,4);
    if((actorType!=0x3B&&actorType!=0x3C)||read<unsigned>(actor,0xFC))return reject(0);
    auto base=read<void*>(actor,0x1C);if(!base)return reject(1);
    auto weapon=read<void*>(hit,0x30),projectile=read<void*>(hit,8),source=read<void*>(hit,0);
    if(meleeEnabled.load(std::memory_order_relaxed)&&weapon&&source&&source!=actor&&read<unsigned char>(weapon,4)==0x28){
        const unsigned kind=read<unsigned char>(weapon,0xF4);
        if((kind==1||kind==2)&&read<unsigned char>(source,4)==0x3B&&read<void*>(source,0x1C)&&read<unsigned char>(read<void*>(source,0x1C),4)==0x2A){
            const float damage=read<float>(hit,0x14);
            if(!std::isfinite(damage)||damage<0)return reject(5);
            Vec3 direction=vector(source,0x2C)-vector(actor,0x2C);const double distance=length(direction);
            if(!finite(direction)||distance<1||distance>1e7)return reject(7);
            pending.actor=reinterpret_cast<std::uintptr_t>(source);pending.formId=read<unsigned>(source,0xC);
            pending.event.region=impact::Region::rightArm;pending.event.meleeStrike=true;
            pending.event.directionWorld=direction*(1/distance);pending.event.strength=std::clamp(.3+double(damage)/70.,.3,1.);
            pending.event.timestampMs=GetTickCount64();return true;
        }
    }
    if(actorType!=0x3B||read<unsigned char>(base,4)!=0x2A)return reject(1); // Human victims only; creatures retain native reactions.
    if(!weapon||!projectile||!source||source==actor){AcquireSRWLockExclusive(&lock);stats.lastMissingMask=(!weapon?1u:0u)|(!projectile?2u:0u)|(!source?4u:0u)|(source==actor?8u:0u);ReleaseSRWLockExclusive(&lock);return reject(2);}
    // Primary MissileProjectile and BeamProjectile vtables verified from installed
    // executable RTTI (F709B8/F6F140). No projectile subclass fields are read.
    auto table=read<std::uintptr_t>(projectile,0);unsigned kind=read<unsigned char>(weapon,0xF4),limb=read<unsigned>(hit,0x10);
    float hitDamage=read<float>(hit,0x14);
    AcquireSRWLockExclusive(&lock);stats.lastProjectileTable=unsigned(table);stats.lastWeaponKind=kind;stats.lastLimb=limb;stats.lastDamage=hitDamage;stats.lastArgumentDamage=argumentDamage;ReleaseSRWLockExclusive(&lock);
    if(table!=missileTable&&table!=beamTable)return reject(3);
    if(kind<3||kind>8)return reject(4);
    pending.event.energy=table==beamTable||kind==4||kind==7;
    // The delivery point now supplies genuine HitData after construction.
    float damage=hitDamage;
    if(!std::isfinite(damage)||damage<=0)return reject(5);
    if(!region(limb,pending.event.region))return reject(6);
    // Native HitData::kImpactAngle semantics have not been established. Do not
    // interpret those Euler/normal fields as velocity. Use the copied geometric
    // source-to-impact estimate instead; no pointer survives the callback.
    // Compare actor origins to avoid inventing upward momentum from shooter feet
    // to a chest hit. This is a source-direction estimate, not projectile velocity.
    Vec3 direction=vector(actor,0x2C)-vector(source,0x2C);
    double magnitude=length(direction);if(!finite(direction)||magnitude<1||magnitude>1e7)return reject(7);
    pending.actor=reinterpret_cast<std::uintptr_t>(actor);pending.formId=read<unsigned>(actor,0xC);
    pending.event.directionWorld=direction*(1/magnitude);
    pending.event.strength=std::clamp(.2+double(damage)/100.,.2,1.);
    const Vec3 point=vector(hit,0x38),origin=vector(actor,0x2C);
    pending.event.hasPoint=finite(point)&&length(point)>1e-5&&length(point-origin)<210.;
    if(pending.event.hasPoint)pending.event.pointWorld=point*(1./70.);
    pending.event.timestampMs=GetTickCount64();return true;
}
bool guardedCapture(void* actor,void* hit,float damage,Pending& pending) noexcept {
    __try{return capture(actor,hit,damage,pending);}__except(EXCEPTION_EXECUTE_HANDLER){AcquireSRWLockExclusive(&lock);++stats.faults;ReleaseSRWLockExclusive(&lock);return false;}
}
void __stdcall delivered(void* actor,void* hit) noexcept {
    Pending pending{};
    AcquireSRWLockExclusive(&lock);++stats.calls;ReleaseSRWLockExclusive(&lock);
    if(!enabled.load(std::memory_order_relaxed)||!guardedCapture(actor,hit,0,pending))return;
    auto now=GetTickCount64();AcquireSRWLockExclusive(&lock);
    if(!enabled.load(std::memory_order_relaxed)){ReleaseSRWLockExclusive(&lock);return;}
    unsigned available=128;
    for(unsigned i=0;i<128;++i){if(queue[i].actor&&now-queue[i].event.timestampMs>250){queue[i]={};++stats.expired;}if(!queue[i].actor&&available==128)available=i;}
    if(available<128){pending.event.serial=++nextSerial;queue[available]=pending;++stats.queued;}else ++stats.dropped;
    ReleaseSRWLockExclusive(&lock);
}
// Actual Actor::deliverHitData, AFTER the pending-hit deferral branch and
// process SetLastHitData. ESI=target actor, EDI=live HitData. This function's
// first argument is verified by callers constructing 0x64-byte records and
// releasing their refcount at +0x60 after delivery (e.g. 0x7CE948).
// Do not confuse this with vslot 0x468 / 0x6FE160, whose first argument is
// a reference with a vtable, despite an incorrect HitData declaration upstream.
__declspec(naked) void deliveryHook() {
    __asm {
        pushfd
        pushad
        sub esp, 528
        lea eax, [esp+15]
        and eax, 0FFFFFFF0h
        fxsave [eax]
        fninit
        push edi
        push esi
        call delivered
        lea eax, [esp+15]
        and eax, 0FFFFFFF0h
        fxrstor [eax]
        add esp, 528
        popad
        popfd
        mov eax, [edi]
        push 80h
        jmp dword ptr [resumeAddress]
    }
}

}
bool install() noexcept {
    if(stats.installed)return true;
    auto module=GetModuleHandleW(nullptr);if(module!=GetModuleHandleW(L"Fallout3.exe")||reinterpret_cast<std::uintptr_t>(module)!=0x400000)return false;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<unsigned char*>(module)+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.TimeDateStamp!=0x4A40F18B||nt->OptionalHeader.SizeOfImage!=0xF6C000)return false;
    const unsigned char signature[]={0x8B,0x07,0x68,0x80,0x00,0x00,0x00};
    const unsigned char context[]={0x8B,0x01,0x8B,0x90,0x68,0x07,0x00,0x00,0x57,0xFF,0xD2};
    const unsigned char ending[]={0xC2,0x04,0x00};
    if(memcmp(reinterpret_cast<void*>(nativeAddress),signature,sizeof(signature))
       ||memcmp(reinterpret_cast<void*>(0x71CA85),context,sizeof(context))
       ||memcmp(reinterpret_cast<void*>(0x71DEBF),ending,sizeof(ending)))return false;
    unsigned char patch[7]={0xE9,0,0,0,0,0x90,0x90};
    auto relative=std::int32_t(reinterpret_cast<std::uintptr_t>(&deliveryHook)-(nativeAddress+5));
    memcpy(patch+1,&relative,4);
    DWORD old{};auto site=reinterpret_cast<void*>(nativeAddress);
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,patch,sizeof(patch));FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
    DWORD unused;VirtualProtect(site,sizeof(patch),old,&unused);
    stats.installed=true;return true;
}
void setEnabled(bool value) noexcept {
    if(enabled.exchange(value,std::memory_order_relaxed)!=value){AcquireSRWLockExclusive(&lock);for(auto& pending:queue)pending={};ReleaseSRWLockExclusive(&lock);}
}
void setMeleeEnabled(bool value) noexcept {meleeEnabled.store(value,std::memory_order_relaxed);}
bool take(void* actor,std::uint32_t formId,Event& event) noexcept {
    bool found=false;auto now=GetTickCount64();AcquireSRWLockExclusive(&lock);
    unsigned selected=128;std::uint64_t serial=~std::uint64_t{};
    for(unsigned i=0;i<128;++i) {
        auto& pending=queue[i];if(!pending.actor)continue;
        if(now-pending.event.timestampMs>250){pending={};++stats.expired;continue;}
        if(pending.actor==reinterpret_cast<std::uintptr_t>(actor)&&pending.formId==formId&&pending.event.serial<serial){selected=i;serial=pending.event.serial;}
    }
    if(selected<128){event=queue[selected].event;queue[selected]={};++stats.consumed;found=true;}
    ReleaseSRWLockExclusive(&lock);return found;
}
Telemetry telemetry() noexcept {AcquireSRWLockShared(&lock);auto result=stats;ReleaseSRWLockShared(&lock);return result;}
}
