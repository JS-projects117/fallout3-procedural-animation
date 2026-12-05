#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/enhanced_camera_runtime.cpp"
#include <cassert>
namespace {unsigned originalCalls{},referenceCalls{};void __cdecl fakeEc(fpa::enhanced_camera::Object*){++originalCalls;}void fakeReference(){++referenceCalls;}}
int main(){using namespace fpa;using namespace fpa::enhanced_camera;
 installationThread=0;retryTick=0;assert(installationDue(123,100));
 assert(!installationDue(123,200));assert(installationDue(123,350));
 assert(!installationDue(124,1000)); // worker cannot install or consume main retry interval
 assert(installationDue(123,1000));installationThread=0;retryTick=0;
 alignas(4) unsigned char playerBytes[0x600]{};*reinterpret_cast<unsigned*>(playerBytes+0xC)=0x14;
 assert(requestedFirstPerson(playerBytes));playerBytes[0x5A8]=1;
 assert(requestedFirstPerson(playerBytes)); // temporary EC BODY pass must retain requested FP camera
 playerBytes[0x5AA]=1;assert(!requestedFirstPerson(playerBytes));playerBytes[0x5AA]=0;
 playerBytes[0x5AB]=1;assert(!requestedFirstPerson(playerBytes));playerBytes[0x5AB]=0;
 playerBytes[0x5AD]=1;assert(!requestedFirstPerson(playerBytes));
 classic_motion::CameraPose parent{{10,20,30},normalize({.7071067811865476,0,.7071067811865476,0}),2};
 classic_motion::CameraPose local{{1,2,3},{},.5};
 auto expected=classic_motion::cameraPose(parent,local);
 assert(length(expected.position-(parent.position+rotate(parent.rotation,local.position*2)))<1e-10);
 assert(expected.scale==1);assert(length(rotate(expected.rotation,{0,0,1})-Vec3{1,0,0})<1e-10);
 // Deliberately no stale camera.world used by the captured formula.
 original=&fakeEc;weaponReferenceCapture=&fakeReference;failed=true;
 cameraHook(nullptr);assert(originalCalls==1&&referenceCalls==1);
 puts("EC requested-view gate tolerates temporary BODY state; exact parent/local camera composition passed");
}
