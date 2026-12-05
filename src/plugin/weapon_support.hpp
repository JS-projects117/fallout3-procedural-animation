#pragma once
#include "weapon_load.hpp"
#include <array>
#include <cstdint>

namespace fpa::weapon_support {
struct Input {
 Vec3 bodyPosition{};Quat heading{};double time{};
 unsigned weaponType{6};bool compact{},aiming{},grounded{true},eligible{true},reset{};
 std::array<Vec3,2> feet{};bool feetValid{};
 std::uint64_t shotCount{}; // optional monotonic delivered-shot counter; zero disables
};
struct Output {
 double spinePitch{},spineRoll{},leftShoulderDrop{},rightShoulderDrop{},measuredSpeed{};
 bool active{};
};
struct Spring {
 double value{},rate{};
 void advance(double target,double omega,double dt) {
  const double e=value-target,j=rate+omega*e,d=std::exp(-omega*dt);
  value=target+(e+j*dt)*d;rate=(rate-omega*j*dt)*d;
 }
 void bound(double maximum) {
  if(value>maximum){value=maximum;rate=std::min(0.,rate);}
  if(value< -maximum){value=-maximum;rate=std::max(0.,rate);}
 }
};
struct State {
 bool initialized{},measured{},compact{};unsigned weaponType{};
 Vec3 previousPosition{},velocity{};double time{};
 std::uint64_t shots{};
 Spring pitch{},roll{},left{},right{},absorption{};
};
inline Output output(const State& s) {
 Output out{s.pitch.value,s.roll.value,std::max(0.,s.left.value),std::max(0.,s.right.value),
  length(Vec3{s.velocity.x,0,s.velocity.z}),false};
 out.active=std::abs(out.spinePitch)+std::abs(out.spineRoll)+out.leftShoulderDrop+out.rightShoulderDrop>.0001;
 return out;
}
// Pure per-actor visual support model. Position is physical actor translation,
// never an animated pelvis/weapon position. Metres, seconds and radians; +Y up.
// Pitch/roll are actor-basis X/Z rotations; shoulder outputs are positive
// depression magnitudes whose bone-axis signs are assigned by the adapter.
// carryLoad values are authored effective loads, not inferred inventory masses.
inline Output update(State& s,const Input& i) {
 double norm=i.heading.w*i.heading.w+i.heading.x*i.heading.x+i.heading.y*i.heading.y+i.heading.z*i.heading.z;
 const bool valid=finite(i.bodyPosition)&&std::isfinite(i.time)&&std::isfinite(norm)&&norm>.5&&norm<1.5
  &&(!i.feetValid||(finite(i.feet[0])&&finite(i.feet[1])));
 if(!valid||!i.eligible){s={};return {};}
 double dt=i.time-s.time;
 if(i.reset||!s.initialized||dt<0||dt>.15||length(i.bodyPosition-s.previousPosition)>.75
     ||s.weaponType!=i.weaponType||s.compact!=i.compact) {
  s={};s.initialized=true;s.time=i.time;s.previousPosition=i.bodyPosition;
  s.weaponType=i.weaponType;s.compact=i.compact;s.shots=i.shotCount;return {};
 }
 const auto load=weapon_motion::carryLoad(i.weaponType,i.compact);
 const double burden=std::clamp(std::sqrt(load.mass*load.lever/(3.4*.17)),.35,1.8);
 auto observeShot=[&] {
  if(i.shotCount>s.shots&&!i.aiming) {
   const double events=double(std::min<std::uint64_t>(i.shotCount-s.shots,4));
   s.absorption.rate=std::min(.16,s.absorption.rate+.035*events*burden);
  }
  s.shots=i.shotCount;
 };
 // Delivery is observed at now, including a repeated scene timestamp. Consume
 // it exactly once without advancing any spring or changing the displayed pose.
 if(dt==0){observeShot();return output(s);}
 Vec3 measured=(i.bodyPosition-s.previousPosition)*(1/dt);
 if(!finite(measured)||length(measured)>30){s={};return {};}
 Vec3 velocity=s.measured?s.velocity+(measured-s.velocity)*(1-std::exp(-dt/.085)):measured;
 Vec3 acceleration=s.measured?(velocity-s.velocity)*(1/dt):Vec3{};
 const double magnitude=length(acceleration);if(magnitude>14)acceleration=acceleration*(14/magnitude);
 const double speed=length(Vec3{velocity.x,0,velocity.z});
 Vec3 local=rotate(inverse(normalize(i.heading)),acceleration);
 const double travel=std::clamp(speed/3.,0.,1.);
 double footPhase=0;
 if(i.feetValid) {
  const Vec3 between=i.feet[1]-i.feet[0];
  const double separation=std::max(.15,length(Vec3{between.x,0,between.z}));
  footPhase=std::clamp((i.feet[0].y-i.feet[1].y)/separation,-.5,.5);
 }
 // This slow support response does not generate a muzzle kick or change aim.
 s.absorption.advance(0,9.,dt);s.absorption.bound(.012);
 const double supported=i.grounded?1.:.12,aim=i.aiming?0.:1.;
 const double pitchTarget=aim*std::clamp(burden*(.012*supported+.004*travel+.0015*local.z)+s.absorption.value,-.045,.055);
 const double rollTarget=aim*std::clamp(burden*(-.0018*local.x+.012*footPhase*travel),-.035,.035);
 const double drop=aim*burden*(.026*supported+.012*travel+.0015*std::clamp(local.y,-5.,8.)+s.absorption.value);
 const double difference=aim*burden*(.009*footPhase*travel+.0008*local.x);
 const double omega=std::clamp(std::sqrt(65./(load.inertia+.45)),7.,13.);
 s.pitch.advance(pitchTarget,omega,dt);s.roll.advance(rollTarget,omega,dt);
 s.left.advance(std::clamp(drop+difference,0.,.075),omega,dt);
 s.right.advance(std::clamp(drop-difference,0.,.075),omega,dt);
 s.pitch.bound(.06);s.roll.bound(.04);s.left.bound(.08);s.right.bound(.08);
 s.previousPosition=i.bodyPosition;s.velocity=velocity;s.measured=true;s.time=i.time;
 const auto result=output(s);
 // Advance OLD state through the elapsed interval before injecting a new
 // velocity impulse. Never backdate this event into the frame just evaluated.
 observeShot();return result;
}
} // namespace fpa::weapon_support
