#include "../src/plugin/game_test_control.hpp"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
void check(bool good){if(!good)std::exit(1);}
unsigned loads=0;bool load(){++loads;return true;}
unsigned notices=0;bool notice(){++notices;return true;}
unsigned pulses=0;void pulse(const char* command){check(!strcmp(command,"forward"));++pulses;}
int main(){using namespace fpa::game_test;Command c{};
 check(parse("v1 123 move_forward 0 2",c)&&c.op==Operation::forward&&c.id==123&&c.duration==2);
 for(const char* bad:{"v2 1 status 0 0","v1 1 quit 0 0","v1 1 move_left 0 6","v1 1 move_left 0 0","v1 1 move_left nan 1","v1 18446744073709551616 stop 0 0","v1 1 stop 0 0 extra"})check(!parse(bad,c));
 check(parse("v1 999 stop 0 0",c)&&c.op==Operation::stop);
 Control control{};control.enabled=true;wchar_t temp[MAX_PATH]{};check(GetTempPathW(MAX_PATH,temp)>0);
 swprintf_s(control.directory,L"%sfpa-control-test-%lu-%llu",temp,GetCurrentProcessId(),GetTickCount64());check(CreateDirectoryW(control.directory,nullptr)!=0);
 wchar_t file[MAX_PATH]{};swprintf_s(file,L"%s\\command.txt",control.directory);
 auto submit=[&](const char* text){FILE* f=nullptr;check(!_wfopen_s(&f,file,L"w")&&f);fputs(text,f);fclose(f);};
 submit("v1 100 move_forward 0 1");control.tick(100,true,"ready",pulse);check(control.active&&pulses==1);
 control.tick(1100,true,"ready",pulse);check(!control.active&&pulses==1);
 submit("v1 101 move_forward 0 1");control.tick(1200,false,"menu",pulse);check(!control.active&&pulses==1);
 submit("v1 102 move_forward 0 1");control.tick(1300,true,"ready",nullptr);check(!control.active&&pulses==1);
 submit("v1 103 move_forward 0 1");control.tick(1400,true,"ready",pulse);check(control.active&&pulses==2);
 submit("v1 104 stop 0 0");control.tick(1500,true,"ready",pulse);check(!control.active&&pulses==2);
 submit("v1 103 move_forward 0 1");control.tick(1600,true,"ready",pulse);check(!control.active&&pulses==2);

 submit("v1 105 load_test_save 0 0");control.phase="in_game";control.tick(1700,true,"ready",pulse,false,load);check(!control.loading&&loads==0);
 submit("v1 106 load_test_save 0 0");control.phase="main_menu";control.tick(1800,false,"main_menu",pulse,true,load);check(control.loading&&loads==1&&pulses==2);
 submit("v1 107 load_test_save 0 0");control.tick(1900,false,"main_menu",pulse,true,load);check(control.loading&&loads==1);
 control.phase="in_game";control.tick(2000,true,"ready",pulse,false,load);check(!control.loading&&!strcmp(control.reason,"test_save_loaded"));
 submit("v1 108 ack_test_notice 0 0");control.tick(2100,false,"menu",pulse,false,load);check(!strcmp(control.status,"rejected")&&notices==0);
 submit("v1 109 ack_test_notice 0 0");control.tick(2200,false,"menu",pulse,false,load,notice);check(!strcmp(control.status,"completed")&&notices==1&&!control.active);
 submit("v1 109 ack_test_notice 0 0");control.tick(2300,false,"menu",pulse,false,load,notice);check(notices==1&&!strcmp(control.reason,"replayed_id"));
 check(!parse("v1 110 ack_test_notice 0 1",c));
 swprintf_s(file,L"%s\\status.json",control.directory);DeleteFileW(file);swprintf_s(file,L"%s\\status.tmp",control.directory);DeleteFileW(file);check(RemoveDirectoryW(control.directory)!=0);
 std::puts("Bounded game-only protocol checks passed");}
