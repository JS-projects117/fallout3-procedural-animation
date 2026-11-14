#pragma once
// Additive weapon inertia over native melee trajectories. The native action
// still determines reach and strike timing; measured acceleration and confirmed
// hits drive the secondary response, never a fabricated collision clock.
namespace fpa::weapon_motion {
struct MeleeWeight {
 NativeRifleWeight body{};NativeRifleSway gait{};
 Vec3 previous{},motion{},angles{},rates{};double time{-1};unsigned impacts{};
 struct Output {Vec3 offset{};Quat rotation{};};
 Output apply(Vec3 hip,Vec3 hand,Vec3 leftFoot,Vec3 rightFoot,Quat heading,double now,bool twoHands,double landing,Vec3 hit={},bool reset=false){
  const Vec3 local=rotate(inverse(heading),hand-hip);double dt=now-time;
  if(reset||time<0||dt<0||dt>.25){*this={};time=now;previous=local;dt=0;}
  if(length(hit)>0){rates=rates+hit*(twoHands?6.:5.);const double impulse=length(rates);if(impulse>8)rates=rates*(8/impulse);++impacts;}
  const auto weight=body.apply(hip,heading,Mode::relaxed,now,reset,0);
  const double sway=gait.apply(hip,leftFoot,rightFoot,heading,Mode::relaxed,now,reset);
  if(dt>0){
   Vec3 measured=(local-previous)*(1/dt);const double speed=length(measured);if(speed>12)measured=measured*(12/speed);
   const Vec3 filtered=motion+(measured-motion)*(1-std::exp(-dt/.045));
   Vec3 acceleration=(filtered-motion)*(1/dt);const double force=length(acceleration);if(force>55)acceleration=acceleration*(55/force);
   motion=filtered;previous=local;time=now;
   const double scale=twoHands?1.35:1.;
   Vec3 wanted{std::clamp(-acceleration.z*.009*scale,-.30,.30),std::clamp(-acceleration.x*.010*scale,-.34,.34),std::clamp(acceleration.y*.006*scale,-.24,.24)};
   // Carry weight is driven by measured steps/body motion, not a loop clock.
   // Turn lag, loading on each step, and landing pitch affect the weapon frame
   // even when the native hand pose itself is nearly motionless.
   wanted=wanted+Vec3{-(twoHands?.070:.055)+body.pitch*1.8+gait.dip*2.5+landing*.9,
                     sway*2.1+gait.turn*2.3,sway*4.2+gait.turn*.6};
   // An underdamped response gives a heavy follow-through and small recovery
   // overshoot. Exact integration avoids frame-rate dependent spring energy.
   const double omega=twoHands?8.5:10.5,damping=.72,w=omega*std::sqrt(1-damping*damping);
   const double decay=std::exp(-damping*omega*dt),c=std::cos(w*dt),sn=std::sin(w*dt);
   const Vec3 error=angles-wanted,oldRate=rates;
   angles=wanted+(error*c+(oldRate+error*(damping*omega))*(sn/w))*decay;
   rates=(oldRate*c-(oldRate*(damping*omega)+error*(omega*omega))*(sn/w))*decay;
   const double n=length(angles);if(n>.55){const auto axis=angles*(1/n);angles=axis*.55;const double outward=dot(rates,axis);if(outward>0)rates=rates-axis*outward;}
  }
  const Quat q=Quat{std::cos(angles.y*.5),0,std::sin(angles.y*.5),0}*Quat{std::cos(angles.x*.5),std::sin(angles.x*.5),0,0}*Quat{std::cos(angles.z*.5),0,0,std::sin(angles.z*.5)};
  Vec3 offset=weight*(twoHands?2.2:1.8)+rotate(heading,{sway*1.45,gait.dip*2.2+landing*1.6,0});
  const double distance=length(offset);if(distance>.16)offset=offset*(.16/distance);
  return {offset,heading*q*inverse(heading)};
 }
};
}
