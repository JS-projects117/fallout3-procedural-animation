#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <cerrno>
#include <cwchar>
namespace fpa::game_test {
enum class Operation {status,stop,load,notice,forward,backward,left,right};
struct Command {std::uint64_t id{};Operation op{};double speed{},duration{};};
inline bool parse(const char* text,Command& out){
 if(!text||std::strlen(text)>255)return false;
 char version[8]{},id[24]{},op[24]{},extra[2]{};double speed{},duration{};
 if(sscanf_s(text,"%7s %23s %23s %lf %lf %1s",version,unsigned(sizeof(version)),id,unsigned(sizeof(id)),op,unsigned(sizeof(op)),&speed,&duration,extra,unsigned(sizeof(extra)))!=5||strcmp(version,"v1"))return false;
 for(const char* p=id;*p;p++)if(*p<'0'||*p>'9')return false;
 char* end=nullptr;errno=0;const auto number=_strtoui64(id,&end,10);
 if(errno||!number||!end||*end||!std::isfinite(speed)||!std::isfinite(duration)||speed<0||speed>5.8||duration<0||duration>5)return false;
 Operation operation{};
 if(!strcmp(op,"status"))operation=Operation::status;else if(!strcmp(op,"stop"))operation=Operation::stop;
 else if(!strcmp(op,"load_test_save"))operation=Operation::load;
 else if(!strcmp(op,"ack_test_notice"))operation=Operation::notice;
 else if(!strcmp(op,"move_forward"))operation=Operation::forward;else if(!strcmp(op,"move_backward"))operation=Operation::backward;
 else if(!strcmp(op,"move_left"))operation=Operation::left;else if(!strcmp(op,"move_right"))operation=Operation::right;else return false;
 if((operation==Operation::notice||operation==Operation::load||operation==Operation::status||operation==Operation::stop)&&(speed!=0||duration!=0))return false;
 if(operation!=Operation::status&&operation!=Operation::stop&&operation!=Operation::load&&operation!=Operation::notice&&duration<=0)return false;
 out={number,operation,speed,duration};return true;
}
using Runner=void(*)(const char*);
using Loader=bool(*)();
struct Control {
 bool enabled{},active{},loading{};std::uint64_t loadUntil{};const char* phase{"unknown"};std::uint64_t id{},lastId{},started{},until{},poll{},published{},pulsed{};Operation operation{};
 std::uint64_t inputQueries{},syntheticQueries{},lastSyntheticTick{};
 const char* status{"idle"};const char* reason{"ready"};wchar_t directory[MAX_PATH]{};
 void configure(const wchar_t* ini){
  enabled=GetPrivateProfileIntW(L"Diagnostics",L"TestControl",0,ini)==1;if(!enabled)return;
  const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",directory,MAX_PATH);if(!n||n>=MAX_PATH-80){enabled=false;return;}
  wcscat_s(directory,L"\\FalloutProceduralAnimation");CreateDirectoryW(directory,nullptr);
  const auto end=wcslen(directory);swprintf_s(directory+end,MAX_PATH-end,L"\\control-%lu",GetCurrentProcessId());CreateDirectoryW(directory,nullptr);
  // Never replay commands left by a previous process that reused this PID.
  wchar_t command[MAX_PATH]{};swprintf_s(command,L"%s\\command.txt",directory);DeleteFileW(command);
 }
 void write(std::uint64_t now,Runner runner,Loader loader=nullptr){
  wchar_t path[MAX_PATH]{},temp[MAX_PATH]{};swprintf_s(path,L"%s\\status.json",directory);swprintf_s(temp,L"%s\\status.tmp",directory);
  FILE* f=nullptr;if(_wfopen_s(&f,temp,L"w")||!f)return;
  fprintf(f,"{\"version\":1,\"pid\":%lu,\"id\":%llu,\"status\":\"%s\",\"reason\":\"%s\",\"tick\":%llu,\"active\":%s,\"capabilities\":[\"status\",\"stop\",\"ack_test_notice\"%s%s],\"phase\":\"%s\",\"speed_mode\":\"native\",\"max_duration\":5,\"input_queries\":%llu,\"synthetic_queries\":%llu,\"last_synthetic_tick\":%llu}\n",GetCurrentProcessId(),id,status,reason,now,active?"true":"false",runner?",\"move_forward\",\"move_backward\",\"move_left\",\"move_right\"":"",loader?",\"load_test_save\"":"",phase,inputQueries,syntheticQueries,lastSyntheticTick);
  fclose(f);MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);published=now;
 }
 void tick(std::uint64_t now,bool safe,const char* unsafeReason,Runner runner,bool mainMenu=false,Loader loader=nullptr,Loader notice=nullptr){
  if(!enabled)return;
  if(loading&&(!strcmp(phase,"in_game")||now>=loadUntil)){loading=false;status=now>=loadUntil?"failed":"completed";reason=now>=loadUntil?"load_timeout":"test_save_loaded";write(now,runner,loader);}
  if(loading)safe=false;
  if(active&&(!safe||!runner||now>=until)){active=false;status=now>=until?"completed":"stopped";reason=now>=until?"duration_elapsed":unsafeReason;write(now,runner,loader);}
  if(now-poll>=50){poll=now;
   wchar_t path[MAX_PATH]{};swprintf_s(path,L"%s\\command.txt",directory);
   FILE* f=nullptr;if(!_wfopen_s(&f,path,L"rb")&&f){
    char text[257]{};const auto count=fread(text,1,256,f);fclose(f);
    WIN32_FILE_ATTRIBUTE_DATA data{};const bool attributes=GetFileAttributesExW(path,GetFileExInfoStandard,&data)!=0;DeleteFileW(path);
    FILETIME current{};GetSystemTimeAsFileTime(&current);ULARGE_INTEGER clock{},stamp{};clock.LowPart=current.dwLowDateTime;clock.HighPart=current.dwHighDateTime;stamp.LowPart=data.ftLastWriteTime.dwLowDateTime;stamp.HighPart=data.ftLastWriteTime.dwHighDateTime;
    Command command{};const bool parsed=count<256&&parse(text,command);
    if(parsed){id=command.id;if(command.id<=lastId){status="rejected";reason="replayed_id";}
     else {lastId=command.id;
      if(command.op==Operation::stop){active=false;status="stopped";reason="requested";}
      else if(command.op==Operation::status){status=loading?"loading":active?"running":"idle";reason=loading?"waiting_for_test_save":safe?"ready":unsafeReason;}
      else if(!attributes||clock.QuadPart<stamp.QuadPart||clock.QuadPart-stamp.QuadPart>20000000){status="rejected";reason="stale_command";}
      else if(command.op==Operation::notice){
       active=false;
       const bool accepted=!loading&&notice&&notice();
       status=accepted?"completed":"rejected";reason=accepted?"test_notice_acknowledged":"no_allowed_test_notice";
      }
      else if(command.op==Operation::load){
       if(!mainMenu||loading||!loader){status="rejected";reason=loading?"already_loading":!mainMenu?"load_requires_main_menu":"no_load_interface";}
       else {active=false;loading=loader();loadUntil=now+60000;status=loading?"loading":"failed";reason=loading?"test_save_requested":"load_dispatch_failed";phase=loading?"loading":phase;}
      }
      else if(command.speed!=0){status="rejected";reason="unsupported_speed_use_zero_for_native";}
      else if(!safe||!runner){status="rejected";reason=runner?unsafeReason:"no_script_interface";}
      else {active=true;operation=command.op;started=now;until=now+std::uint64_t(command.duration*1000);status="running";reason="native_direction_override";}
     }
    }else {status="rejected";reason="invalid_command";}
    write(now,runner,loader);
   }
  }
  if(active&&safe&&runner&&now!=pulsed){
   const char* command=operation==Operation::forward?"forward":operation==Operation::backward?"backward":operation==Operation::left?"left":"right";
   runner(command);pulsed=now;
  }
  if(now-published>=250)write(now,runner,loader);
 }
};
}
