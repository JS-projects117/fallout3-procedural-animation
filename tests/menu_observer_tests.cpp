#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/pose_capture.cpp"
#include <cassert>
namespace fpa::binding {bool findOwner(void*,Owner&) noexcept{return false;}}
namespace {
MenuState emptyWithMenu(){MenuState s{};s.readMask=127;s.menus[0x3EB-1001]=1;return s;}
MenuState brokenProvider(){RaiseException(0xE0000001,0,0,nullptr);return {};}
unsigned nativeCullCalls{};Object* seenCamera{};Object* seenScene{};void* seenCuller{};
void __cdecl fakeCull(Object* c,Object* s,void* p){++nativeCullCalls;seenCamera=c;seenScene=s;seenCuller=p;}
Object* __fastcall leaf(Object*,void*){return nullptr;}
}
int main(){
 wchar_t tempDirectory[MAX_PATH]{},tempPath[MAX_PATH]{};
 assert(GetTempPathW(MAX_PATH,tempDirectory)&&GetTempFileNameW(tempDirectory,L"fpa",0,tempPath));
 FILE* sharedWriter=openSharedDiagnostic(tempPath);assert(sharedWriter);
 const char record[]="{\"shared\":true}\n";assert(fputs(record,sharedWriter)>=0&&fflush(sharedWriter)==0);
 HANDLE liveReader=CreateFileW(tempPath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 assert(liveReader!=INVALID_HANDLE_VALUE);char readBack[64]{};DWORD readBytes{};
 assert(ReadFile(liveReader,readBack,sizeof(readBack)-1,&readBytes,nullptr)&&readBytes>0&&strstr(readBack,"\"shared\":true"));
 assert(CloseHandle(liveReader));assert(fclose(sharedWriter)==0);assert(DeleteFileW(tempPath));

 MenuState controls{};controls.readMask=127;readMenuControls(controls,nullptr);assert(controls.readMask==127);
 alignas(4) unsigned char playerBytes[0x5E0]{};*reinterpret_cast<unsigned*>(playerBytes+0x5DC)=0x34770004;
 readMenuControls(controls,playerBytes);assert(controls.readMask==255&&controls.disabledControlFlags==4);
 controls.readMask=127;const auto previousFaults=menuCounts.faults;readMenuControls(controls,reinterpret_cast<void*>(1));assert(controls.readMask==127&&menuCounts.faults==previousFaults+1);
 *reinterpret_cast<unsigned*>(playerBytes+0x5DC)=0x34770002;readMenuControls(controls,playerBytes);assert(controls.readMask==255&&controls.disabledControlFlags==2);menuCounts={};

 assert(!tmpfile_s(&menuOutput)&&menuOutput);menuOwner=GetCurrentThreadId();menuStarted=true;
 failed=true;ecFailed=true;frames=9000;menuStateProvider=&emptyWithMenu;menuLast[0]=0;
 menuHeartbeat(nullptr,0,0,0);assert(menuCounts.ticks==1&&menuCounts.missingBody==1&&menuCounts.missingFirst==1);
 fflush(menuOutput);rewind(menuOutput);char text[16000]{};fread(text,1,sizeof(text)-1,menuOutput);
 assert(strstr(text,"\"stage\":\"timer_state\"")&&strstr(text,"\"menuIds\":[1003]")&&strstr(text,"\"uiStateByte\":0")&&strstr(text,"\"body\":null"));
 fseek(menuOutput,0,SEEK_END);menuStateProvider=&brokenProvider;menuLast[0]=0;menuHeartbeat(nullptr,0,0,0);assert(menuCounts.faults==1&&menuCounts.ticks==2&&menuCounts.missingBody==1);
 menuStateProvider=&emptyWithMenu;menuLast[0]=0;menuHeartbeat(nullptr,0,0,0);assert(menuCounts.ticks==3); // faults never disable heartbeat
 originalMenuCull=&fakeCull;menuStateProvider=&brokenProvider;menuLast[1]=0;void* culler=reinterpret_cast<void*>(123);
 observeWorldCull(nullptr,nullptr,culler);assert(nativeCullCalls==1&&seenCuller==culler&&menuCounts.worldCalls==1);
 menuLast[2]=0;observeMenuCull(nullptr,nullptr,culler);assert(nativeCullCalls==2&&menuCounts.menuCalls==1);
 Object screen{};void* table[4]{};table[3]=reinterpret_cast<void*>(&leaf);screen.vtable=table;screen.name="pipboyscreen";screen.local.scale=screen.world.scale=1;
 screen.local.rotation=screen.world.rotation={{{1,0,0},{0,1,0},{0,0,1}}};MenuTree tree{};copyMenuTree(&screen,tree);assert(tree.count==1&&!tree.fault&&!strcmp(tree.nodes[0].name,"pipboyscreen"));
 MenuTree bad{};copyMenuTree(reinterpret_cast<Object*>(1),bad);assert(bad.fault);MenuTree next{};copyMenuTree(&screen,next);assert(next.count==1&&!next.fault);
 alignas(4) unsigned char camera[0x120]{};float frustum[]={-1,1,1,-1,5,1000},viewport[]={0,1,1,0};memcpy(camera+0xDC,frustum,sizeof(frustum));memcpy(camera+0x100,viewport,sizeof(viewport));
 const auto projection=copyProjection(reinterpret_cast<Object*>(camera));assert(projection.valid&&projection.frustum[4]==5&&projection.viewport[1]==1);
 fclose(menuOutput);menuOutput=nullptr;
 puts("Independent menu timer survives missing roots, UI-byte-zero menus, pose limit and faults; cull callbacks preserved exactly once");
}
