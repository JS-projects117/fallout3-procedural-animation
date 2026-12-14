#pragma once
#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
namespace fpa::classic_motion {
// Original ground response: retained lateral momentum, directional acceleration,
// and a finite stop distance. Native collision and vertical motion stay external.
inline Vec3 velocity(Vec3 current,Vec3 wanted,double dt,double acceleration=10,double friction=6,double stopSpeed=1.3){
 if(!finite(current)||!finite(wanted)||!std::isfinite(dt)||dt<0||dt>.1)return {};
 const double cap=length(wanted),initial=length(current);const unsigned steps=std::max(1u,unsigned(std::ceil(dt*240)));const double step=dt/steps;
 for(unsigned i=0;i<steps;i++){
  double speed=length(current);
  if(speed>1e-8)current=current*(std::max(0.,speed-std::max(speed,stopSpeed)*friction*step)/speed);
  if(cap>1e-8){const auto direction=wanted*(1/cap);const double missing=cap-dot(current,direction);if(missing>0)current=current+direction*std::min(missing,cap*acceleration*step);}
  speed=length(current);const double maximum=std::max(cap,initial);if(speed>maximum&&maximum>0)current=current*(maximum/speed);
 }
 return current;
}
struct View {
 double phase{},amplitude{},roll{},shift{},bob{},side{};Vec3 previousVelocity{},filteredVelocity{};
 void update(Vec3 velocity,double yaw,double dt,bool grounded,bool aiming,double bobMetres,double rollRadians,double sideMetres){
  if(!finite(velocity)||dt<=0||dt>.1){*this={};return;}
  filteredVelocity=filteredVelocity+(velocity-filteredVelocity)*(1-std::exp(-18*dt));velocity=filteredVelocity;
  const double speed=std::hypot(velocity.x,velocity.z),blend=1-std::exp(-12*dt),aimScale=aiming?.15:1.;
  const double wanted=grounded?(std::clamp(speed/3.,0.,1.) + .55*std::clamp((speed-3.)/2.8,0.,1.))*aimScale:0;
  amplitude+=(wanted-amplitude)*blend;
  // phase is a full left/right stride; vertical bob occurs twice per stride.
  if(grounded&&speed>.05)phase=std::fmod(phase+dt*(.65+std::min(speed,5.8)*.13)*6.283185307179586,6.283185307179586);
  const double lateral=velocity.x*std::cos(yaw)+velocity.z*std::sin(yaw);
  const double foreSpeed=velocity.x*std::sin(yaw)-velocity.z*std::cos(yaw);
  const double strideLean=.36*std::sin(phase)*amplitude*foreSpeed/std::max(.1,speed);
  const double wantedRoll=grounded?(strideLean-std::clamp(lateral/3.,-1.,1.)*aimScale)*rollRadians:0.;
  roll+=(wantedRoll-roll)*blend;
  const auto accel=(velocity-previousVelocity)*(1/dt);previousVelocity=velocity;
  const double forward=accel.x*std::sin(yaw)-accel.z*std::cos(yaw);
  shift+=(std::clamp(-forward*.0005,-.008,.008)*aimScale + .32*bobMetres*amplitude*std::cos(2*phase)*foreSpeed/std::max(.1,speed)-shift)*blend;
  bob=std::sin(phase*2)*bobMetres*amplitude;side=std::sin(phase)*sideMetres*amplitude;
 }
};
}
