#pragma once
#include <cmath>
#include <limits>
namespace fpa {
// Only yield to jump/landing animation after a real launch or sustained
// unsupported fall. Short supported stair gaps stay with procedural walking.
struct LandingGate {
 double last{-1},airTime{},startHeight{},landingUntil{},previousHeight{},previousSupport{};
 bool flight{},wasAir{},haveSupport{};
 bool update(double time,double height,unsigned state,bool nearby,
     double supportHeight=std::numeric_limits<double>::quiet_NaN()){
  if(!std::isfinite(time)||!std::isfinite(height)){*this={};return false;}
  const double dt=last<0?0:time-last;
  const bool measuredSupport=nearby&&std::isfinite(supportHeight);
  if(last<0||dt<0||dt>.2){*this={};last=time;startHeight=previousHeight=height;flight=state==1;wasAir=state!=0;haveSupport=measuredSupport;previousSupport=supportHeight;return state==0;}
  last=time;
  if(state==1)flight=true;
  if(state!=0){
   if(!wasAir){startHeight=previousHeight;airTime=0;}
   // Only consecutive missing support is airborne evidence. Counting time
   // already spent following a slope makes one missed ray look like a fall.
   airTime=nearby?0:airTime+dt;
   // Ground-following descent is not fall distance. Only credit consecutive
   // measured samples whose terrain descent follows the actor. A cliff's
   // abrupt lower plane, a lost ray, or a stationary floor cannot erase a fall.
   if(measuredSupport&&haveSupport&&!flight){
    const double terrainDescent=previousSupport-supportHeight;
    const double actorDescent=previousHeight-height;
    if(terrainDescent>0&&terrainDescent<=.28&&terrainDescent<=std::fmax(0.,actorDescent)+.03)
     startHeight-=terrainDescent;
   }
   // Nearby ground is not sufficient to classify a real short drop as a
   // walking step. A fall that reaches ground quickly still has fall distance.
   if(startHeight-height>.28||(!nearby&&airTime>.16))flight=true;
   wasAir=true;
  }else{
   if(wasAir&&flight)landingUntil=time+.45;
   wasAir=false;flight=false;airTime=0;startHeight=height;
  }
  previousHeight=height;previousSupport=supportHeight;haveSupport=measuredSupport;
  return state<=2&&!flight&&time>=landingUntil&&(state==0||nearby);
 }
};
inline bool landingOrFallClip(unsigned group){return group==169||group==170||(group>=174&&group<=177)||(group>=179&&group<=182);}
}
