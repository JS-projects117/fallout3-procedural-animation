#pragma once
#include "fpa/impact.hpp"
#include <algorithm>
#include <cstring>
namespace fpa::hit_response {
// These exclusions describe animation ownership, not an unsafe actor state.
// Keep the engine pose underneath an impact; menus/death/furniture/knockdown
// and unsupported cameras still take the hard bypass in the caller.
inline bool nativeAction(const char* reason){
 return reason&&(!std::strcmp(reason,"native: special animation")||!std::strcmp(reason,"native: full-body weapon action")||!std::strcmp(reason,"native: scripted action"));
}
struct State {
 std::array<VecSpring,impact::regionCount> joints{};
 std::array<Vec3,impact::regionCount> weight{};
 std::array<double,impact::regionCount> age{};
 double time{-1};unsigned events{},energyEvents{};
 void add(impact::Region region,Vec3 direction,double strength,bool energy,unsigned serial){
  const unsigned r=unsigned(region);const double n=length(direction);
  if(r>=impact::regionCount||!finite(direction)||n<1e-6||!std::isfinite(strength)||strength<=0)return;
  direction=direction*(1/n);
  // Actual armor-reduced hits in capture were ~0.24, not the old preview's
  // 0.85. Use a perceptible flinch floor; damage still orders severity.
  strength=.48+.52*std::sqrt(std::clamp(strength,0.,1.));
  // One seed per impact: variation is stable during recovery, never frame noise.
  unsigned seed=serial^(r*0x9e3779b9u);
  auto random=[&](){seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;seed^=seed>>16;return double(seed&65535)/32767.5-1.;};
  const double variation=1.+.22*random();
  const Vec3 twist{random(),random(),random()};
  const Vec3 lever=r==2?Vec3{-.3,-1,0}:r==3?Vec3{.3,-1,0}:(r>=4&&r<=14&&r!=6)?Vec3{0,-1,0}:Vec3{0,1,0};
  const Vec3 axis{lever.y*direction.z-lever.z*direction.y,lever.z*direction.x-lever.x*direction.z,lever.x*direction.y-lever.y*direction.x};
  auto impulse=[&](unsigned j,Vec3 v){auto& speed=joints[j].velocity;speed=speed+v;const double m=length(speed);if(m>24)speed=speed*(24/m);};
  constexpr double gain[]={1.,.8,1.25,1.25,.8,.8,.65,1.15,1.15,.9,.9,.75,.75,.55,.55,.6,.8};
  impulse(r,(axis+twist*.32)*((energy?17.:20.)*strength*variation*gain[r]));
  // Delayed weight-driven follow-through after the sharp initial kick.
  // This is an artistic angular load, not projectile momentum or ragdoll physics.
  const double side=(r==2||r==7||r==9)?-1.:(r==3||r==8||r==10)?1.:0.;
  weight[r]=Vec3{r==0||r==1||r==15||r==16?-.38:.16,.09*twist.y,side*.38}*strength;
  age[r]=0;
  // Upper-body weight follows a limb hit, while the head lags a chest impulse.
  if(r!=0)impulse(0,Vec3{direction.z,0,-direction.x}*(2.0*strength));
  if(r==0)impulse(1,axis*(-2.2*strength));
  // Carry distal hits up their connected chain without replacing their location.
  if(r==7||r==9)impulse(2,axis*(2.8*strength));
  if(r==8||r==10)impulse(3,axis*(2.8*strength));
  if(r==11||r==13)impulse(4,axis*(2.4*strength));
  if(r==12||r==14)impulse(5,axis*(2.4*strength));
  if(r==16)impulse(15,axis*(1.8*strength));
  ++events;if(energy)++energyEvents;
 }
 void update(double now){
  const double dt=time<0?0:now-time;
  if(!std::isfinite(now)||dt<0||dt>.2){*this={};time=now;return;}
  time=now;
  constexpr double limits[]={.55,.48,.90,.90,.40,.40,.22,.75,.75,.55,.55,.32,.32,.22,.22,.25,.48};
  for(unsigned j=0;j<impact::regionCount;j++){
   age[j]+=dt;
   const double envelope=std::exp(-4.*age[j])*(1.-std::exp(-18.*age[j]));
   auto& s=joints[j];spring(s,weight[j]*envelope,j==1||j==16?13.:j==15?12.:j>=4?10.:9.,dt);
   const double n=length(s.value);if(n>limits[j]){const Vec3 axis=s.value*(1/n);s.value=axis*limits[j];const double speed=dot(s.velocity,axis);if(speed>0)s.velocity=s.velocity-axis*speed;}
  }
 }
};
// Fallout head: local X up, local -Z forward. Native actor pitch is positive down.
inline Quat look(double yaw,double pitch){
 const double p=std::clamp(-pitch,-.85,.85);
 return Quat{std::cos(yaw*.5),0,-std::sin(yaw*.5),0}*Quat{std::cos(p*.5),std::sin(p*.5),0,0}*Quat{.7071067811865476,0,0,.7071067811865476};
}
}
