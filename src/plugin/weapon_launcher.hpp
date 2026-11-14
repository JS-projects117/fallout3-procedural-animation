#pragma once
#include "weapon_overlay.hpp"
namespace fpa::weapon_motion {
// Original launch/re-cocking state; does not create projectiles or change ammo.
struct FatManCycle {
 bool valid{},spent{};Mode mode{Mode::none};double time{},phase{},extension{},returningAt{-1},returningFrom{};
 double apply(const Input& input){
  double dt=input.time-time;
  if(!valid||dt<0||dt>.2){*this={};valid=true;mode=input.mode;spent=input.loaded>=0?input.loaded==0:input.mode==Mode::reload&&input.emptyReload;extension=spent?1:0;dt=0;}
  const bool newReload=input.mode==Mode::reload&&mode!=Mode::reload;
  if(newReload&&input.emptyReload)spent=true;
  if(input.loaded>=0&&input.mode!=Mode::fire&&input.mode!=Mode::reload)spent=input.loaded==0;
  double wanted=spent?1:0;
  if(input.mode==Mode::fire){
   // Native attack's Hit event is at about one tenth of the action phase.
   wanted=smooth((input.phase-.10)/.15);
   if(input.phase>=.10)spent=true;
  }else if(input.mode==Mode::reload){
   const double recock=smooth((input.phase-.78)/.15);
   wanted=(spent?1:0)*(1-recock);
   if(input.phase>=.93&&(input.loaded>0||input.loaded<0))spent=false;
  }
  if(input.mode!=Mode::reload&&mode==Mode::reload&&spent){returningAt=input.time;returningFrom=extension;}
  if(newReload||input.mode==Mode::fire||!spent)returningAt=-1;
  if(returningAt>=0){
   const double age=input.time-returningAt;
   extension=returningFrom+(1-returningFrom)*smooth(age/.30);
   if(age>=.30)returningAt=-1;
  }else extension+=(wanted-extension)*(1-std::exp(-dt/.025));
  if(returningAt<0&&std::abs(extension-wanted)<1e-5)extension=wanted;
  time=input.time;phase=input.phase;mode=input.mode;return extension;
 }
};
}
