#pragma once
// Read-only onset diagnostics, independent of the bounded full-pose recording.
namespace player_start_capture {
struct State {
 bool configured{},enabled{},initialized{},pending{};unsigned rows{},episode{};
 unsigned long long last{},until{},written{};double idle{},speed{};
 std::uintptr_t root{};Vec3 previous{};npc_capture::Snapshot native{};
 FILE* file{};
};
State state{};
void configure(){
 auto& s=state;if(s.configured)return;s.configured=true;
 wchar_t path[MAX_PATH]{};const auto size=GetModuleFileNameW(nullptr,path,MAX_PATH);if(!size||size>=MAX_PATH)return;
 auto slash=wcsrchr(path,L'\\');if(!slash)return;
 if(wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-path),L"Data\\FOSE\\Plugins\\FalloutMesquidaMotion.ini"))return;
 s.enabled=GetPrivateProfileIntW(L"Diagnostics",L"StartupCapture",0,path)!=0;
}
void beforeImpl(Object* branch,const binding::Owner& owner){
 if(!owner.isPlayer)return;configure();auto& s=state;s.pending=false;
 if(!s.enabled||s.rows>=20000)return;
 const auto now=GetTickCount64();if(s.last&&now-s.last<16)return;
 const Vec3 root{read<float>(owner.actor,0x2C)/70.,read<float>(owner.actor,0x34)/70.,-read<float>(owner.actor,0x30)/70.};
 if(!finite(root))return;
 const auto identity=reinterpret_cast<std::uintptr_t>(owner.loadedRoot);
 const double dt=double(now-s.last)*.001;
 if(!s.initialized||identity!=s.root||dt>.25||length(root-s.previous)>1.5){s.initialized=true;s.idle=0;s.until=0;s.speed=0;}
 else {
  const auto delta=root-s.previous;s.speed=std::hypot(delta.x,delta.z)/dt;
  if(s.speed<.2)s.idle=std::min(.5,s.idle+dt);
  else if(s.speed<=.6)s.idle=std::max(0.,s.idle-dt);
  if(s.speed>.6){if(s.idle>=.3){s.until=now+2500;++s.episode;}s.idle=0;}
 }
 s.last=now;s.previous=root;s.root=identity;
 if(now>s.until||!s.until||now-s.written<30)return;
 s.pending=npc_capture::snapshot(branch,owner,s.native);
}
void afterImpl(Object* branch,const binding::Owner& owner){
 if(!owner.isPlayer||!state.pending)return;auto& s=state;s.pending=false;
 npc_capture::Snapshot final{};if(!npc_capture::snapshot(branch,owner,final))return;
 if(!s.file){wchar_t path[MAX_PATH]{};const auto size=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);if(!size||size>=MAX_PATH)return;
  const auto end=wcslen(path);if(swprintf_s(path+end,MAX_PATH-end,L"\\FalloutProceduralAnimation\\player-start-%lu.jsonl",GetCurrentProcessId())<0)return;
  s.file=_wfsopen(path,L"w",_SH_DENYNO);if(!s.file)return;}
 auto anim=owner.process?call<void*>(owner.process,109*4):nullptr;
 fprintf(s.file,"{\"tick\":%llu,\"episode\":%u,\"speed\":%.5f,\"source\":%u,\"reason\":\"%s\",\"session\":%u,\"requested\":%u,\"received\":%u,\"ageMs\":%llu,\"actorTime\":%.6f,\"helperTime\":%.6f,\"nativeFeet\":[",final.tick,s.episode,s.speed,unsigned(transitionSource),previousMode,session,sequence,latest.sequence,received?final.tick-received:0,anim?read<float>(anim,0xD0):0,latest.time);
 for(int k=0;k<2;k++){const auto p=s.native.joints[k?15:7].p;fprintf(s.file,"%s[%.6f,%.6f,%.6f]",k?",":"",p.x,p.y,p.z);}
 fprintf(s.file,"],\"finalFeet\":[");
 for(int k=0;k<2;k++){const auto p=final.joints[k?15:7].p;fprintf(s.file,"%s[%.6f,%.6f,%.6f]",k?",":"",p.x,p.y,p.z);}
 fprintf(s.file,"],\"helperFeet\":[");
 for(int k=0;k<2;k++){const auto p=latest.points[k?15:7];fprintf(s.file,"%s[%.6f,%.6f,%.6f]",k?",":"",p[0],p[1],p[2]);}
 fprintf(s.file,"],\"yaw\":%.6f,\"helperYaw\":%.6f,\"helperFlags\":%u}\n",final.yaw,latest.yaw,latest.flags);fflush(s.file);++s.rows;s.written=final.tick;
}
void before(Object* branch,const binding::Owner& owner){__try{beforeImpl(branch,owner);}__except(EXCEPTION_EXECUTE_HANDLER){state.enabled=false;}}
void after(Object* branch,const binding::Owner& owner){__try{afterImpl(branch,owner);}__except(EXCEPTION_EXECUTE_HANDLER){state.enabled=false;}}
}
