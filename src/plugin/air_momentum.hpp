#pragma once
#include "fpa/core.hpp"
#include <algorithm>
#include <cmath>
namespace fpa::movement {
inline bool allowAirAnimation(bool supported,bool airborne,bool queued,bool carrying,double landingSeconds){
 return supported||airborne||queued||carrying||landingSeconds>0;
}
enum class MomentumPhase { grounded, queued, airborne, unsupported };
inline MomentumPhase momentumPhase(unsigned controllerState,bool supportedGap,unsigned request){
 if(controllerState>2)return MomentumPhase::unsupported;
 if(controllerState!=0&&!supportedGap)return MomentumPhase::airborne;
 return request==1?MomentumPhase::queued:MomentumPhase::grounded;
}
// Position updates can arrive less frequently than Move calls. Aggregate their
// displacement over the same simulated time interval instead of dividing a
// two-frame position step by one frame's dt.
struct MotionObservation {
 Vec3 origin{},velocity{}; double elapsed{}; bool initialized{},valid{},fresh{};
 void reset(){*this={};}
 void sample(Vec3 position,double dt){
  fresh=false;
  if(!initialized){origin=position;initialized=true;return;}
  elapsed+=dt;
  if(elapsed<.08)return;
  Vec3 measured=(position-origin)*(1/elapsed);measured.y=0;
  origin=position;elapsed=0;
  if(!finite(measured)||length(measured)>15){valid=false;return;}
  velocity=measured;valid=true;fresh=true;
 }
};
inline Vec3 boundedTakeoff(Vec3 measured,Vec3 command,bool commandValid){
 measured.y=0;command.y=0;
 if(!finite(measured))return {};
 const double speed=length(measured),cap=commandValid?length(command):15.;
 return speed>cap&&speed>0?measured*(cap/speed):measured;
}
inline Vec3 reconcileContact(Vec3 commanded,Vec3 achieved,bool fresh){
 const double speed=length(commanded);
 if(fresh&&speed>.05&&dot(achieved,commanded)<speed*speed*.35)
  return boundedTakeoff(achieved,commanded,true);
 return commanded;
}
struct LandingMomentum {
 double remaining{};Vec3 carry{};
 void reset(){*this={};}
 void begin(Vec3 velocity){carry=velocity;remaining=.45;}
 Vec3 target(Vec3 nativeTarget,bool heldDirection,double dt){
  if(remaining<=0)return nativeTarget;
  remaining=std::max(0.,remaining-dt);
  // A landing clip can provide zero root motion despite held movement. Keep
  // the collision-limited carry until locomotion resumes, then ordinary input.
  return heldDirection&&length(nativeTarget)<.05?carry:nativeTarget;
 }
};
// The retained quantity is world horizontal velocity. The engine still owns
// integration/collision. Observed blocking can only reduce this carry; input
// or camera rotation cannot create acceleration while airborne.
struct AirMomentum {
 Vec3 groundVelocity{},carried{};
 bool haveGround{},active{},queued{};
 double blockedTime{};
 void reset(){*this={};}
 void grounded(Vec3 achieved,bool valid){
  active=false;queued=false;blockedTime=0;carried={};
  if(!valid||!finite(achieved)||length(achieved)>15){groundVelocity={};haveGround=false;return;}
  achieved.y=0;groundVelocity=achieved;haveGround=true;
 }
 void prepareLaunch(Vec3 achieved,bool valid){
  if(queued)return;
  grounded(achieved,valid);queued=true;
 }
 bool airborne(Vec3 achieved,double dt,Vec3& output,bool observed=true){
  if(!std::isfinite(dt)||dt<=0||dt>.1||!finite(achieved)){reset();return false;}
  achieved.y=0;
  if(!active){if(!haveGround)return false;carried=groundVelocity;active=true;blockedTime=0;output=carried;return true;}
  double speed=length(carried);
  if(speed>.05&&observed){
   double along=dot(achieved,carried)/speed;
   blockedTime=along<speed*.35?blockedTime+dt:0;
   if(blockedTime>=.04){
    // Adopt the actual collision-limited tangent; never reintroduce a blocked
    // component once the actor clears a wall during the same jump.
    double measured=length(achieved);carried=measured>speed?achieved*(speed/measured):achieved;
    if(length(carried)<.05)carried={};blockedTime=0;
   }
  }
  output=carried;return true;
 }
};
}
