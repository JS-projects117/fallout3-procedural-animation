#pragma once
#include <cmath>
namespace fpa {
// Only yield to jump/landing animation after a real launch or sustained
// unsupported fall. Short supported stair gaps stay with procedural walking.
struct LandingGate {
 double last{-1},airTime{},startHeight{},landingUntil{};bool flight{},wasAir{};
 bool update(double time,double height,unsigned state,bool nearby){
  if(!std::isfinite(time)||!std::isfinite(height)){*this={};return false;}
  const double dt=last<0?0:time-last;
  if(last<0||dt<0||dt>.2){*this={};last=time;startHeight=height;flight=state==1;wasAir=state!=0;return state==0;}
  last=time;
  if(state==1)flight=true;
  if(state!=0){
   if(!wasAir){startHeight=height;airTime=0;}
   airTime+=dt;
   if(!nearby&&(airTime>.16||startHeight-height>.28))flight=true;
   wasAir=true;
  }else{
   if(wasAir&&flight)landingUntil=time+.45;
   wasAir=false;flight=false;airTime=0;startHeight=height;
  }
  return state<=2&&!flight&&time>=landingUntil&&(state==0||nearby);
 }
};
inline bool landingOrFallClip(unsigned group){return group==169||group==170||(group>=174&&group<=177)||(group>=179&&group<=182);}
}
