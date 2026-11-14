#pragma once
#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
namespace fpa::terrain {
struct Ground {bool hit{};double height{};double ankleClearance{.08};};
struct Foot {bool initialized{},stance{};double surface{},anchor{},missing{};Vec3 anchorPosition{};};
struct State {Foot feet[2]{};bool initialized{};Vec3 previousRoot{};double rootY{},pelvisOffset{},bodySupportY{},bodySupportVelocity{};double offsets[2]{};};
inline void applyStored(const State& state,Vec3* pose){
 for(int i=0;i<21;i++)if(i!=7&&i!=8&&i!=15&&i!=16)pose[i].y+=state.pelvisOffset;
 pose[7].y+=state.offsets[0];pose[8].y+=state.offsets[0];pose[15].y+=state.offsets[1];pose[16].y+=state.offsets[1];
 pose[6].y+=(state.offsets[0]-state.pelvisOffset)*.5;pose[14].y+=(state.offsets[1]-state.pelvisOffset)*.5;
}
// Vertical terrain accommodation only: stride and cadence stay with Mesquida.
inline void adapt(State& state,Vec3* pose,Vec3 root,const Ground* ground,
                  const bool* stance,const double* reach,double dt,bool reset){
 if(reset){
  // Helper resynchronization is not an actor teleport. Preserve the visual
  // height filter across nearby resets; reset contacts independently.
  const bool nearby=state.initialized&&std::abs(root.y-state.rootY)<.75&&length(Vec3{root.x-state.previousRoot.x,0,root.z-state.previousRoot.z})<1.;
  const double y=root.y+state.pelvisOffset,velocity=0.;state={};
  if(nearby){state.initialized=true;state.bodySupportY=y;state.bodySupportVelocity=velocity;state.rootY=root.y;state.previousRoot=root;}
 }
 if(dt<=0||dt>.15){applyStored(state,pose);return;}
 bool support[2]={stance[0],stance[1]};
 // Across different treads, transfer support to the leading foot. Keeping
 // both feet pinned forces an impossible leg span as the actor crosses a riser.
 const Vec3 movement=state.initialized?root-state.previousRoot:Vec3{};
 if(support[0]&&support[1]&&ground[0].hit&&ground[1].hit&&std::abs(ground[0].height-ground[1].height)>.10){
  const double advance=(pose[7].x-pose[15].x)*movement.x+(pose[7].z-pose[15].z)*movement.z;
  if(std::abs(advance)>1e-7)support[advance>0?1:0]=false;
 }
 double offsets[2]{};
 for(int side=0;side<2;side++){
  auto& foot=state.feet[side];
  const bool valid=ground[side].hit&&std::isfinite(ground[side].height)&&std::abs(ground[side].height-root.y)<.65;
  if(!foot.initialized){foot.surface=valid?ground[side].height:root.y;foot.anchor=foot.surface;foot.initialized=true;}
  foot.missing=valid?0:foot.missing+dt;
  const Vec3 sample=pose[side?15:7];
  const Vec3 horizontal{sample.x-foot.anchorPosition.x,0,sample.z-foot.anchorPosition.z};
  // The gait moves feet horizontally during stance. A retained tread height
  // is no longer valid once that foot has travelled off the sampled tread.
  if(valid&&(!support[side]||!foot.stance||length(horizontal)>.04)){
   foot.anchor=ground[side].height;foot.anchorPosition=sample;
  }
  const double target=foot.missing<.12?foot.anchor:root.y;
  // Track fast root descent without saturating at a slower world-space
  // speed than the actor. Keep ordinary flat-ground filtering unchanged.
  const double rootSpeed=state.initialized?std::abs(root.y-state.rootY)/dt:0.;
  const double gain=20.+std::min(60.,rootSpeed*20.);
  const double rate=2.+rootSpeed;
  const double delta=(target-foot.surface)*(1-std::exp(-gain*dt));
  foot.surface+=std::clamp(delta,-rate*dt,rate*dt);
  // A smoothing lag is acceptable above descending ground, never below a
  // verified tread. Keep the pelvis smoothing separate from sole clearance.
  if(valid)foot.surface=std::max(foot.surface,ground[side].height);
  offsets[side]=std::clamp(foot.surface-root.y,-.55,.55);
  foot.stance=support[side];
 }
 // Release a contact that has become unreachable even at the lowest
 // permitted pelvis position, rather than treating a trailing tread as a pin.
 for(int side=0;side<2;side++)if(support[side]){
  const int thigh=side?13:5;const Vec3 d=pose[thigh]+Vec3{0,-.16,0}-(pose[thigh+2]+Vec3{0,offsets[side],0});
  if(d.y>0&&length(d)>reach[side]*.98){support[side]=false;state.feet[side].stance=false;}
 }
 const double w0=support[0]?1.:0.,w1=support[1]?1.:0.;
 const double preferred=std::clamp((offsets[0]*w0+offsets[1]*w1)/std::max(1.,w0+w1),-.12,.10);
 std::array<PelvisLeg,2> supports{};
 for(int side=0;side<2;side++){const int thigh=side?13:5;supports[side]={pose[thigh]+Vec3{0,preferred,0},pose[thigh+2]+Vec3{0,offsets[side],0},reach[side],support[side]?1.:0.};}
 const bool uneven=std::max(std::abs(offsets[0]),std::abs(offsets[1]))>.008;
 const auto feasible=uneven?fpa::pelvis(supports,.28):PelvisResult{};
 double target=std::clamp(preferred+(feasible.conflict?0:feasible.offset),-.16,.15);
 // Keep the supported leg out of a deep squat when terrain moves the pelvis.
 double minimum=-.16,maximum=.15;
 for(int side=0;side<2;side++)if(support[side]){
  const int thigh=side?13:5;const Vec3 d=pose[thigh]-(pose[thigh+2]+Vec3{0,offsets[side],0});
  const double horizontal=d.x*d.x+d.z*d.z;
  minimum=std::max(minimum,std::sqrt(std::max(0.,std::pow(reach[side]*.78,2)-horizontal))-d.y);
  maximum=std::min(maximum,std::sqrt(std::max(0.,std::pow(reach[side]*.98,2)-horizontal))-d.y);
 }
 if(minimum<=maximum)target=std::clamp(target,minimum,maximum);
 // Smooth the support height in world space. Hard-clamping a smoothed
 // pelvis to a changing reach interval caused extra 20-30 cm body jumps.
 const double worldTarget=root.y+target;
 if(!state.initialized)state.bodySupportY=worldTarget;
 else {
  // Exact critically damped spring: position AND velocity stay continuous
  // when the actor steps to a new height or the support foot changes.
  constexpr double omega=36.;
  const double error=state.bodySupportY-worldTarget;
  const double term=state.bodySupportVelocity+omega*error,decay=std::exp(-omega*dt);
  state.bodySupportY=worldTarget+(error+term*dt)*decay;
  state.bodySupportVelocity=(state.bodySupportVelocity-omega*term*dt)*decay;
 }
 state.pelvisOffset=state.bodySupportY-root.y;
 state.rootY=root.y;state.previousRoot=root;state.initialized=true;
 // A swinging foot is not a support: keep its clearance target reachable
 // instead of pulling the pelvis down toward a tread behind the moving actor.
 for(int side=0;side<2;side++){
  const int thigh=side?13:5;const Vec3 d=pose[thigh]-pose[thigh+2];
  const double vertical=std::sqrt(std::max(0.,std::pow(reach[side]*.98,2)-d.x*d.x-d.z*d.z));
  const double minimumOffset=d.y+state.pelvisOffset-vertical;
  if(offsets[side]<minimumOffset){offsets[side]=minimumOffset;state.feet[side].stance=false;}
 }
 // Actual foot dimensions differ from the source rig. These targets carry
 // the native ankle-to-toe span; enforce clearance at both sample locations.
 for(int side=0;side<2;side++)if(ground[side].hit&&std::isfinite(ground[side].height)&&std::abs(ground[side].height-root.y)<.65){
  const int ankle=side?15:7;
  const double sole=std::min(pose[ankle].y-ground[side].ankleClearance,pose[ankle+1].y-.02);
  offsets[side]=std::max(offsets[side],ground[side].height-sole);
 }
 state.offsets[0]=offsets[0];state.offsets[1]=offsets[1];
 applyStored(state,pose);
}
}

