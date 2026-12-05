#pragma once
#include "weapon_motion.hpp"
#include <algorithm>
#include <cmath>

namespace fpa::weapon_motion {
// Authored effective loads, not Fallout inventory-weight units. The hands and
// supporting arms contribute inertia and stiffness as well as the weapon.
struct CarryLoad {double mass,lever,inertia;};
inline CarryLoad carryLoad(unsigned type,bool compact=false,unsigned reload=0){
 // Enhanced relaxed-carry profile. Light weapons retain lighter support;
 // long guns share the accepted heavy response. These are visual load units.
 if(reload==3&&gun(type)){
  if(compact)return {2.8,.14,.22};
  if(type==3||type==4)return {1.5,.095,.12};
  return {7.5,.16,.65};
 }
 if(compact)return {2.2,.12,.16};
 if(type==3||type==4)return {1.1,.085,.07};
 if(type==8||type==9)return {7.5,.16,.65};
 if(type==5||type==7)return {4.2,.19,.30};
 return {3.4,.17,.23};
}
struct HeldWeaponLoad {
 double time{-1},pitch{},yaw{},roll{},pitchRate{},yawRate{},rollRate{},previousYaw{},previousAim{};
 Vec3 previous{},velocity{},offset{},rate{};
 unsigned type{},reload{};bool compact{},wasGrounded{true},measuredOnce{};
 // Exact underdamped spring for a constant target over this interval.
 static void advance(double& x,double& v,double target,double omega,double dt){
  constexpr double damping=.86;
  const double w=omega*std::sqrt(1-damping*damping),d=std::exp(-damping*omega*dt);
  const double c=std::cos(w*dt),s=std::sin(w*dt),e=x-target,old=v;
  x=target+d*(e*c+(old+damping*omega*e)*s/w);
  v=d*(old*c-(damping*omega*old+omega*omega*e)*s/w);
 }
 static Vec3 bound(Vec3 v,double maximum){const double n=length(v);return n>maximum?v*(maximum/n):v;}
 static void clampState(double& x,double& v,double lo,double hi){
  if(x<lo){x=lo;v=std::max(0.,v);}if(x>hi){x=hi;v=std::min(0.,v);}
 }
 Vec3 apply(Vec3 body,Quat heading,Mode mode,double now,bool reset=false,double clearance=.032,
            unsigned nextType=6,double aimPitch=0,bool grounded=true,bool isCompact=false,unsigned nextReload=0){
  const bool held=mode==Mode::relaxed||mode==Mode::aim||mode==Mode::fire;
  const double qnorm=heading.w*heading.w+heading.x*heading.x+heading.y*heading.y+heading.z*heading.z;
  if(!finite(body)||!std::isfinite(now)||!std::isfinite(aimPitch)||!std::isfinite(clearance)||!std::isfinite(qnorm)||qnorm<.5||qnorm>1.5){*this={};return {};}
  const Vec3 forward=rotate(heading,{0,0,-1});const double headingYaw=std::atan2(forward.x,-forward.z);
  const double dt=now-time;
  // Unsafe actions release immediately, even on repeated scene timestamps.
  if(!held||reset||time<0||dt<0||dt>.15||length(body-previous)>.75||type!=nextType||reload!=nextReload||compact!=isCompact){
   *this={};time=now;previous=body;previousYaw=headingYaw;previousAim=aimPitch;type=nextType;reload=nextReload;compact=isCompact;wasGrounded=grounded;return {};
  }
  if(dt==0)return offset;
  const bool ready=mode==Mode::relaxed;
  const auto load=carryLoad(type,compact,ready?reload:0);
  const double support=ready?1.:3.2;
  // Strong visual carry preset; aimed equilibrium and support remain unchanged.
  const double strength=ready?2.0:1.0;
  const Vec3 measured=(body-previous)*(1/dt);
  const Vec3 filtered=measuredOnce?velocity+(measured-velocity)*(1-std::exp(-dt/.075)):measured;
  const Vec3 acceleration=measuredOnce?bound((filtered-velocity)*(1/dt),18.):Vec3{};
  measuredOnce=true;
  const Vec3 localAcceleration=rotate(inverse(heading),acceleration);
  const double turn=std::clamp(std::remainder(headingYaw-previousYaw,6.283185307179586)/dt,-8.,8.);
  const double look=std::clamp((aimPitch-previousAim)/dt,-6.,6.);
  const double stiffness=70.*std::sqrt(load.mass/3.4)*support;
  const double omega=std::sqrt(stiffness/(load.inertia+.48));
  // Effective downward load in the accelerating body's frame. During free
  // fall a_y approaches -g; on touchdown the rising support force loads arms.
  const double gravity=std::clamp(9.81+acceleration.y,0.,24.);
  // Aimed hands compensate the static weight to retain authored sight zero;
  // transient acceleration still loads the grip. Carry keeps visible sag.
  const double supportedGravity=ready?gravity:gravity-9.81;
  const double torque=-load.mass*load.lever*supportedGravity*std::cos(std::clamp(aimPitch,-1.5,1.5));
  const double pitchTarget=std::clamp(strength*torque/stiffness+look*(ready?.032:.005),ready?-.22:-.13,ready?.085:.055);
  const double turnCompliance=std::sqrt((load.inertia+.12)/.35)*(ready?.052:.007);
  // atan2(forward.x,-forward.z) has the opposite sign to a +Y rotation.
  // A positive measured turn therefore needs a positive-Y lag correction.
  const double yawTarget=std::clamp(turn*turnCompliance,ready?-.17:-.10,ready?.17:.10);
  const double rollTarget=std::clamp(localAcceleration.x*(ready?.007:.0015),ready?-.085:-.055,ready?.085:.055);
  advance(pitch,pitchRate,pitchTarget,omega,dt);
  advance(yaw,yawRate,yawTarget,omega,dt);
  advance(roll,rollRate,rollTarget,omega,dt);
  const double visualDrop=ready?1.65:1.;
  const double compliance=.0035*visualDrop*std::sqrt(load.mass/3.4)/support;
  Vec3 target=Vec3{acceleration.x,0,acceleration.z}*(-compliance)+Vec3{0,-visualDrop*load.mass*supportedGravity/(1500.*support),0}
             +rotate(heading,{0,0,ready?-std::clamp(clearance,0.,.04):0});
  target=bound(target,ready?.080:.060);
  advance(offset.x,rate.x,target.x,omega,dt);advance(offset.y,rate.y,target.y,omega,dt);advance(offset.z,rate.z,target.z,omega,dt);
  clampState(pitch,pitchRate,-.23,.095);clampState(yaw,yawRate,-.18,.18);clampState(roll,rollRate,-.09,.09);
  const double n=length(offset);if(n>.085){offset=offset*(.085/n);const double outward=dot(rate,offset)/(.085*.085);if(outward>0)rate=rate-offset*outward;}
  previous=body;velocity=filtered;previousYaw=headingYaw;previousAim=aimPitch;time=now;wasGrounded=grounded;
  return offset;
 }
};
}
