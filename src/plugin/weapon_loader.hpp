#pragma once
#include "weapon_overlay.hpp"
namespace fpa::weapon_motion {
// Original speedloader choreography. Geometry comes from the equipped model's
// closed attachment frames; these are not sampled native animation curves.
struct LoaderPath {PartTarget pose{};double control{};};
inline void relaxLoaderWrist(Targets& target,const Input& input,double weight){
 if(!input.grip.palms||weight<=0)return;
 const auto& arm=input.walk[0];
 const Vec3 forward=rotate(target.wrist[0]*input.grip.wristToPalm[0],{0,1,0});
 const Vec3 idealElbow=target.hand[0]-forward*length(arm.hand-arm.elbow);
 const Vec3 upper=idealElbow-arm.shoulder;const double distance=length(upper);
 if(distance<1e-6)return;
 Vec3 shift=upper*(length(arm.elbow-arm.shoulder)/distance-1);
 const double amount=length(shift);if(amount>.08)shift=shift*(.08/amount);
 shift=shift*weight;
 // Translate the whole grasp, preserving chamber alignment and weapon grip.
 for(unsigned side=0;side<2;side++){target.hand[side]=target.hand[side]+shift;target.pole[side]=target.pole[side]+shift;}
 if(target.primaryFrame)target.primaryPosition=target.primaryPosition+shift;
}
struct LoaderRelease {
 bool tracking{},released{};double time{},phase{},releaseTime{};
 PartTarget previous{},origin{};Vec3 velocity{};
 PartTarget apply(PartTarget held,double now,double currentPhase,double releasePhase){
  const double dt=now-time;
  if(!tracking||dt<0||dt>.2||currentPhase+.1<phase){*this={};time=now;}
  if(!released){
   velocity=tracking&&dt>1e-5?(held.position-previous.position)*(1/dt):Vec3{};
   const double speed=length(velocity);if(speed>8)velocity=velocity*(8/speed);
   if(currentPhase>=releasePhase){released=true;releaseTime=now;origin=held;}
  }
  PartTarget out=held;
  if(released){const double age=std::max(0.,now-releaseTime);out=origin;out.position=origin.position+velocity*age+Vec3{0,-4.905*age*age,0};}
  tracking=true;time=now;phase=currentPhase;previous=out;return out;
 }
};
inline LoaderPath loaderPath(const Input& input,const Targets& target,const PartTarget& hingePose,
 const PartReference& hingeRest,const PartReference& cylinderRest,const PartReference& loaderRest,
 const ContactCalibration& grasp,bool topBreak){
 LoaderPath out{};if(!hingePose.valid||!cylinderRest.valid||!grasp.valid)return out;
 const Quat delta=hingePose.rotation*inverse(hingeRest.rotation);
 const Vec3 cylinder=hingePose.position+rotate(delta,cylinderRest.fromRight-hingeRest.fromRight);
 const Quat cylinderQ=delta*cylinderRest.rotation;
 Vec3 seat=rotate(inverse(cylinderRest.rotation),loaderRest.fromRight-cylinderRest.fromRight);
 Quat seatQ=inverse(cylinderRest.rotation)*loaderRest.rotation;
 // An old hidden animation can leave the loader at a discarded position.
 // Use nominal model-family seating rather than treating that as a socket.
 if(!loaderRest.valid||seat.x>-.01||seat.x<-.05||std::hypot(seat.y,seat.z)>.005||std::hypot(seatQ.y,seatQ.z)>.02){
  seat={topBreak?-.025:-.031,0,0};
  const double half=topBreak?0:.4799655443;seatQ={std::cos(half),std::sin(half),0,0};
 }
 const double phase=input.phase;
 const double approach=topBreak?.49:.40,seated=topBreak?.62:.65;
 const double released=topBreak?.66:.70,withdrawn=topBreak?.73:.83;
 const double distance=.10*(1-smooth((phase-approach)/(seated-approach)))+(topBreak?.05:.12)*smooth((phase-released)/(withdrawn-released));
 const Vec3 aligned=cylinder+rotate(cylinderQ,seat+Vec3{-distance,0,0});
 const Quat alignedQ=cylinderQ*seatQ;
 const Quat freeQ=target.wrist[0]*inverse(grasp.wrist);
 const Vec3 free=target.hand[0]-rotate(freeQ,grasp.offset);
 out.control=smooth((phase-(approach-.10))/.10)*(1-smooth((phase-withdrawn)/.10));
 if(input.mode!=Mode::reload)out.control=0;
 out.pose={true,free*(1-out.control)+aligned*out.control,blend(freeQ,alignedQ,out.control)};
 return out;
}
}
