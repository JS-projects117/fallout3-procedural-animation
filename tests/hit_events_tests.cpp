#include "../src/plugin/hit_events.cpp"
#include <cstdio>
#include <cstdlib>
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"%s\n",message);std::exit(1);}}
__declspec(naked) void testResume(){__asm { lea esp,[esp+4]
ret }}
alignas(16) unsigned char beforeFx[512]{},afterFx[512]{};
unsigned preservedBx{},preservedCx{},preservedDx{},deliveredSource{},afterFlags{};
void runHook(void* actor,void* hit) {
    using namespace fpa::hit_events;
    resumeAddress=reinterpret_cast<std::uintptr_t>(&testResume);
    __asm {
        push ebx
        push esi
        push edi
        mov esi,actor
        mov edi,hit
        mov ebx,12345678h
        mov ecx,23456789h
        mov edx,3456789Ah
        fld1
        fxsave beforeFx
        cmp ebx,ebx
        call deliveryHook
        pushfd
        pop afterFlags
        mov preservedBx,ebx
        mov preservedCx,ecx
        mov preservedDx,edx
        mov deliveredSource,eax
        fxsave afterFx
        fstp st(0)
        pop edi
        pop esi
        pop ebx
    }
}
int main(){
 using namespace fpa::hit_events;
 auto actor=reinterpret_cast<void*>(0x1234);Event event{};
 auto now=GetTickCount64();
 queue[0]={0x1234,0x14,{fpa::impact::Region::head,{0,0,1},.5,false,2,now}};
 queue[1]={0x1234,0x14,{fpa::impact::Region::torso,{1,0,0},.5,false,1,now}};
 check(!take(actor,0x15,event),"form ID mismatch must not consume");
 check(take(actor,0x14,event)&&event.serial==1,"ordered by native hit serial");
 check(take(actor,0x14,event)&&event.serial==2,"second fresh event survives");
 check(!take(actor,0x14,event),"no stale event replay");
 queue[0]={0x1234,0x14,{fpa::impact::Region::head,{0,0,1},.5,false,3,now-251}};
 check(!take(actor,0x14,event)&&stats.expired==1,"offscreen/menu events expire");
 queue[0]={0x1234,0x14,{fpa::impact::Region::head,{0,0,1},.5,false,4,now}};
 setEnabled(false);check(!take(actor,0x14,event),"disable flushes pending events");setEnabled(true);
 fpa::impact::Region part{};
 check(region(7,part)&&part==fpa::impact::Region::leftLeg,"verified stock left leg");
 check(region(10,part)&&part==fpa::impact::Region::rightLeg,"verified stock right leg");
 check(region(14,part),"hand or weapon hit receives connected reaction");
 for(unsigned i=0;i<=14;i++)check(region(i,part),"all engine body locations covered");
 check(!region(99,part),"unknown limb rejected");
 alignas(16) unsigned char actorBytes[0x200]{},sourceBytes[0x100]{},baseBytes[0x20]{},weaponBytes[0x200]{},projectileBytes[4]{},hitBytes[0x64]{};
 auto pointer=[](unsigned char* bytes,unsigned offset,void* value){std::memcpy(bytes+offset,&value,4);};
 auto word=[](unsigned char* bytes,unsigned offset,unsigned value){std::memcpy(bytes+offset,&value,4);};
 auto scalar=[](unsigned char* bytes,unsigned offset,float value){std::memcpy(bytes+offset,&value,4);};
 actorBytes[4]=0x3B;baseBytes[4]=0x2A;pointer(actorBytes,0x1C,baseBytes);word(actorBytes,0xC,0x14);
 pointer(hitBytes,0,sourceBytes);pointer(hitBytes,4,actorBytes);pointer(hitBytes,8,projectileBytes);pointer(hitBytes,0x30,weaponBytes);
 word(projectileBytes,0,unsigned(missileTable));weaponBytes[0xF4]=3;word(hitBytes,0x10,3);scalar(hitBytes,0x14,25);scalar(hitBytes,0x38,100);scalar(actorBytes,0x2C,100);
 Pending pending{};check(capture(actorBytes,hitBytes,0,pending),"genuine HitData accepted without fictitious argument damage");
 check(pending.event.region==fpa::impact::Region::leftArm&&pending.event.directionWorld.x>.999,"copied bullet geometry and region");
 word(projectileBytes,0,0xE1BF7C);check(!capture(actorBytes,hitBytes,0,pending),"grenade projectile excluded");word(projectileBytes,0,unsigned(missileTable));
 word(projectileBytes,0,unsigned(beamTable));weaponBytes[0xF4]=7;
 check(capture(actorBytes,hitBytes,0,pending)&&pending.event.energy,"laser beam human hit accepted");
 weaponBytes[0xF4]=4;word(projectileBytes,0,unsigned(missileTable));
 check(capture(actorBytes,hitBytes,0,pending)&&pending.event.energy,"energy pistol projectile accepted");
 weaponBytes[0xF4]=9;check(!capture(actorBytes,hitBytes,0,pending),"explosive launcher remains native");
 weaponBytes[0xF4]=3;runHook(actorBytes,hitBytes);
 check(preservedBx==0x12345678&&preservedCx==0x23456789&&preservedDx==0x3456789A,"inline hook preserves general registers");
 check(deliveredSource==reinterpret_cast<unsigned>(sourceBytes),"displaced mov eax source replayed");
 check((afterFlags&0x40)!=0,"inline hook preserves native flags");
 check(!std::memcmp(beforeFx,afterFx,512),"inline hook preserves x87 and SSE context");
 check(take(actorBytes,0x14,event),"inline delivery hook publishes one copied event");
 std::puts("Hit event queue ordering, identity, expiry and no replay passed");
}
