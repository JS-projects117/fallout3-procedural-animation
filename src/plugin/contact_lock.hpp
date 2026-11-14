#pragma once
#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
namespace fpa::contact {
struct Foot {bool planted{},released{},recovering{},recoveryLift{},initialized{};double recoveryTime{},lift{};Vec3 anchor{},offset{},releasePosition{},output{},velocity{};};
struct State {Foot feet[2]{};};
inline void apply(State& state,Vec3* pose,bool* stance,const double* reach,double dt,bool reset,double weight=1.){
 if(reset||weight<=.001)state={};
 if(weight<=.001)return;
 const Vec3 centre=(pose[5]+pose[13])*.5;
 Vec3 lateral=pose[13]-pose[5];lateral.y=0;
 const double width=length(lateral);lateral=width>1e-6?lateral*(1./width):Vec3{1,0,0};
 for(int side=0;side<2;side++){
  auto& f=state.feet[side];const int ankle=side?15:7;
  const bool originalStance=stance[side];if(weight<.95)stance[side]=false;
  const Vec3 raw=pose[ankle];const bool wasPlanted=f.planted;const double sign=side?1.:-1.;f.lift=0;
  if(!f.initialized){f.output=raw;f.initialized=true;}
  if(!stance[side])f.released=false;
  if(stance[side]&&!f.planted&&!f.released){f.anchor=f.output;f.planted=true;}
  if(f.planted&&stance[side]){
   const Vec3 hip=pose[ankle-2];const double dx=f.anchor.x-hip.x,dz=f.anchor.z-hip.z;
   if(dx*dx+dz*dz+std::pow(raw.y-hip.y,2)>std::pow(reach[side]*.98,2)||sign*dot(f.anchor-centre,lateral)<width*.18){f.released=true;f.planted=false;}
  }else f.planted=false;
  if(f.planted){f.offset={f.anchor.x-raw.x,0,f.anchor.z-raw.z};f.recovering=false;f.velocity={};}
  else {
   // Start recovery at the actual locked contact, not the new raw target.
   // Reusing the old relative offset caused a jump as soon as support ended.
   if(wasPlanted){f.releasePosition=f.anchor;f.recoveryTime=0;f.recovering=true;f.recoveryLift=f.released;}
   else f.recoveryTime+=std::max(0.,dt);
   // Track the moving recovery target with a continuous position/velocity
   // state. A timed blend from a fixed anchor amplified target motion and
   // produced a catch-up jump near the end of its 120 ms window.
   if(wasPlanted){f.output=f.anchor;f.velocity={};}
   else if(dt>0){
    const double omega=55.,decay=std::exp(-omega*dt);
    const Vec3 error=f.output-raw,term=f.velocity+error*omega;
    f.output=raw+(error+term*dt)*decay;
    f.velocity=(f.velocity-term*(omega*dt))*decay;
   }
   f.offset={f.output.x-raw.x,0,f.output.z-raw.z};
   const double t=std::clamp(f.recoveryTime/.12,0.,1.);
   if(f.recoveryLift)f.lift=.04*std::sin(3.141592653589793*t);
  }
  if(!f.planted){
   const double sideDistance=sign*dot(raw+f.offset-centre,lateral);
   if(sideDistance<width*.12)f.offset=f.offset+lateral*(sign*(width*.12-sideDistance));
  }
  f.output=raw+f.offset;
  stance[side]=stance[side]&&!f.released;
  if(weight<.95)stance[side]=originalStance;
  const Vec3 correction=f.offset*weight;f.lift*=weight;
  pose[ankle]=pose[ankle]+correction;pose[ankle+1]=pose[ankle+1]+correction;
  pose[ankle-1]=pose[ankle-1]+correction*.5;
 }
}
inline void applyLift(const State& state,Vec3* pose){
 for(int side=0;side<2;side++){const int ankle=side?15:7;pose[ankle].y+=state.feet[side].lift;pose[ankle+1].y+=state.feet[side].lift;}
}
}
