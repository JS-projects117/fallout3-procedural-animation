#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/pose_capture.cpp"
#include <cassert>
namespace fpa::binding {bool findOwner(void*,Owner&) noexcept{return false;}}
namespace {unsigned ecCalls{};void __cdecl fakeCamera(Object* n){++ecCalls;n->world.p[0]=7;}}
int main(){
 Object node{};node.name="Camera1st";node.local.scale=0;node.world.scale=0;
 *reinterpret_cast<unsigned*>(reinterpret_cast<unsigned char*>(&node)+0x30)=1;
 const Object before=node;FILE* file{};assert(!tmpfile_s(&file)&&file);
 ecNode(file,&node,true);fflush(file);rewind(file);char data[1024]{};fread(data,1,sizeof(data)-1,file);fclose(file);
 assert(strstr(data,"\"flags\":1")&&strstr(data,"\"ancestorHidden\":true")&&strstr(data,"\"world\":null"));
 assert(!memcmp(&before,&node,sizeof(node)));
 originalEcCamera=&fakeCamera;ecFailed=true;observeEcCamera(&node);
 assert(ecCalls==1&&node.world.p[0]==7&&node.local.scale==0);
 observeProductionEcCamera(&node);assert(ecCalls==1); // subscription never repeats original callback
 alignas(4) unsigned char ui[0x4C0]{};unsigned char menus[60]{};
 assert(pipboyManagerOffset(nullptr,menus)==0x16C);ui[0]=1;
 assert(pipboyManagerOffset(ui,menus)==0x16C);menus[0x3EB-1001]=1;
 assert(pipboyManagerOffset(ui,menus)==0x174);ui[0]=0;assert(pipboyManagerOffset(ui,menus)==0x16C);
 const auto empty=pipboyScene(nullptr);assert(!empty.camera&&!empty.menuRoot&&!empty.worldRoot);
 alignas(4) unsigned char manager[0x28]{};*reinterpret_cast<Object**>(manager+4)=&node;*reinterpret_cast<Object**>(manager+0x24)=&node;
 const auto known=pipboyScene(manager);assert(known.menuRoot==&node&&known.camera==&node&&!known.worldRoot);
 Object cameraNode{},renderCamera{};cameraNode.local.rotation={{{1,0,0},{0,1,0},{0,0,1}}};cameraNode.local.scale=1;
 renderCamera.parent=&cameraNode;renderCamera.local.rotation={{{0,0,1},{1,0,0},{0,1,0}}};renderCamera.local.scale=1;
 alignas(4) unsigned char scene[0xB0]{};*reinterpret_cast<Object**>(scene+0xAC)=&renderCamera;
 assert(sceneCamera(scene,&cameraNode)==&renderCamera);assert(!sceneCamera(nullptr,&cameraNode));assert(!sceneCamera(scene,&node));
 classic_motion::CameraPose actual{};assert(composedCamera(&cameraNode,&renderCamera,actual));
 assert(length(rotate(actual.rotation,{1,0,0})-Vec3{0,0,-1})<1e-8); // actual NiCamera forward equals parent's -Z
 assert(length(rotate(actual.rotation,{0,0,-1})-Vec3{0,1,0})<1e-8); // actual NiCamera up equals parent's +Y
 assert(length(rotate(actual.rotation,{0,1,0})-Vec3{1,0,0})<1e-8); // actual NiCamera right equals parent's +X
 puts("EC observer preserves original callback exactly once, hidden transforms and subscription ownership");
}
