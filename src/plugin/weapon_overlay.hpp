#pragma once
#include "weapon_motion.hpp"
namespace fpa::weapon_motion {
struct Arm {Vec3 shoulder{},elbow{},hand{};Quat wrist{};};
struct Grip {
 bool valid{};
 // Neutral geometry measured on the current weapon, never animation curves.
 Vec3 rightFromShoulder{},leftFromRight{},leftFromShoulder{};
 Quat wrist[2]{};
 bool palms{};Quat wristToPalm[2]{};
};
struct Input {
 Arm walk[2]{};Grip grip{};Quat heading{};
 Vec3 shoulderClearance{};
 Vec3 bodyCenter{};bool bodyClearance{};unsigned reloadKind{};
 bool hasReloadAnchor{},contact{};Vec3 reloadAnchor{};double reloadDrop{.035};
 Mode mode{Mode::none};unsigned type{};int loaded{-1};
 bool lastShot{},emptyReload{true},leftSupportReload{},supportDuringCancel{},rigidWeapon{},cellFollowsLatch{true};
 double phase{},pitch{},time{},boltCycleBegin{-1},boltStrokeOverride{-1};
 double latchOverride{-1},cellPullOverride{-1};
 Vec3 cellLatchAxis{0,0,1},cellLatchShift{},cellWithdraw{-.16,0,0};double cellLatchAngle{.4934},cellLower{.20};
};
inline bool leftSupports(const Input& in){return in.leftSupportReload&&(in.mode==Mode::reload||in.supportDuringCancel);}
struct Targets {Vec3 hand[2]{},pole[2]{};Quat wrist[2]{};Pose source{};bool primaryFrame{};Vec3 primaryPosition{};Quat primaryRotation{};};
inline double smooth(double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);}
inline Pose mixed(const Pose& a,const Pose& b,double t){
 Pose out{};for(unsigned j=0;j<jointCount;j++){out.p[j]=a.p[j]*(1-t)+b.p[j]*t;out.q[j]=blend(a.q[j],b.q[j],t);}return out;
}
// Operates only on arms. Pelvis, legs and HOLD network state are not inputs.
inline Targets targets(const Bank& bank,const Input& in){
 Targets out{};
 for(unsigned s=0;s<2;s++){out.hand[s]=in.walk[s].hand;out.pole[s]=in.walk[s].elbow;out.wrist[s]=in.walk[s].wrist;}
 if(!bank.ready||!in.grip.valid||in.mode==Mode::none||(sidearm(in.type)&&in.mode==Mode::relaxed))return out;
 const auto neutral=bank.sample(Clip::aimNeutral,0);
 const bool shoulderReady=(in.type==5&&in.reloadKind==3)||(in.type==6&&(in.reloadKind==0||in.reloadKind==4));
 Pose pose=neutral;
 if(in.mode==Mode::fire){
  const auto shot=bank.sample(in.lastShot?Clip::shootLast:Clip::shoot,in.phase);
  const auto aimed=mixed(neutral,bank.sample(in.pitch>=0?Clip::aimDown:Clip::aimUp,0),std::clamp(std::abs(in.pitch)/1.05,0.,1.));
  for(unsigned j=0;j<jointCount;j++){
   const Quat offset=aimed.q[j]*inverse(neutral.q[j]);
   pose.p[j]=aimed.p[j]+rotate(offset,shot.p[j]-neutral.p[j]);pose.q[j]=offset*shot.q[j];
  }
 }
 else if(in.mode==Mode::reload||in.mode==Mode::jam)pose=bank.sample(in.emptyReload?Clip::reload:Clip::reloadClosed,in.phase);
 else if(in.mode==Mode::equip||in.mode==Mode::holster)pose=neutral;
 else if(in.mode==Mode::aim)pose=mixed(neutral,bank.sample(in.pitch>=0?Clip::aimDown:Clip::aimUp,0),std::clamp(std::abs(in.pitch)/1.05,0.,1.));
 else if(in.mode==Mode::relaxed&&!shoulderReady)pose=bank.sample(Clip::idle,std::fmod(std::max(0.,in.time),bank.clips[unsigned(Clip::idle)].duration)/bank.clips[unsigned(Clip::idle)].duration);
 out.source=pose;
 const unsigned upper[2]={leftUpper,rightUpper},fore[2]={leftForearm,rightForearm},hand[2]={leftHand,rightHand};
 double armScale[2]{};
 for(unsigned s=0;s<2;s++){
  const double a=length(in.walk[s].elbow-in.walk[s].shoulder),b=length(in.walk[s].hand-in.walk[s].elbow);
  const Vec3 first=pose.p[fore[s]]-pose.p[upper[s]],second=pose.p[hand[s]]-pose.p[fore[s]];
  armScale[s]=(a+b)/std::max(.001,length(neutral.p[fore[s]]-neutral.p[upper[s]])+length(neutral.p[hand[s]]-neutral.p[fore[s]]));
  out.pole[s]=in.walk[s].shoulder+rotate(in.heading,first*(a/std::max(.001,length(first))));
  // FPS rigs flare elbows to keep them outside the camera. Bias the bend plane
  // down/out for a full third-person body while retaining recorded movement.
  const Vec3 gravityPole=in.walk[s].shoulder+rotate(in.heading,{s?.16:-.16,-.35,.04});
  const double gravityWeight=in.type>=5?.65:.3;
  out.pole[s]=out.pole[s]*(1-gravityWeight)+gravityPole*gravityWeight;
  out.hand[s]=out.pole[s]+rotate(in.heading,second*(b/std::max(.001,length(second))));
  out.wrist[s]=in.heading*pose.q[hand[s]]*inverse(neutral.q[hand[s]])*in.grip.wrist[s];
 }
 if((in.mode==Mode::reload||in.mode==Mode::jam)&&in.grip.palms&&bank.propMask){
  // Source idle can be one-handed while Fallout AimIS is two-handed. Transfer
  // the recorded palm anatomically rather than baking that pose difference
  // into every reload wrist angle.
  out.wrist[0]=in.heading*pose.q[leftHand]*inverse(in.grip.wristToPalm[0]);
 }
 // Keep the weapon's actual stock/grip geometry rather than imposing pistol
 // reach on rifles. Motion is relative to the reference pose, not its skeleton.
 const Vec3 sourceRight=(pose.p[rightHand]-pose.p[rightUpper])-(neutral.p[rightHand]-neutral.p[rightUpper]);
 out.hand[1]=in.walk[1].shoulder+rotate(in.heading,in.grip.rightFromShoulder+in.shoulderClearance+sourceRight*armScale[1]);
 if(in.mode==Mode::reload){
  const double close=std::sin(std::clamp(in.phase,0.,1.)*3.141592653589793);
  out.hand[1]=out.hand[1]+rotate(in.heading,{0,-in.reloadDrop*close*close,.12*close*close});
 }
 const bool releasing=in.mode==Mode::reload||in.mode==Mode::jam;
 Vec3 support=in.grip.leftFromRight;
 if(releasing){
  const double scale=(armScale[0]+armScale[1])*.5;
  const Vec3 sourceGap=(pose.p[leftHand]-pose.p[rightHand])*scale,neutralGap=(neutral.p[leftHand]-neutral.p[rightHand])*scale;
  // A free hand in the source's idle pose is not a support grip. Anchor reload
  // motion to the actual magazine instead of subtracting that idle-hand pose.
  const Vec3 gripDifference=in.hasReloadAnchor?in.reloadAnchor-(neutral.p[magazine]-neutral.p[rightHand])*scale:rotate(in.grip.wrist[1],support)-neutralGap;
  const Vec3 gap=sourceGap+rotate(pose.q[rightHand]*inverse(neutral.q[rightHand]),gripDifference);
  out.hand[0]=out.hand[1]+rotate(in.heading,gap);
  if(in.hasReloadAnchor){
   const Vec3 held=out.hand[1]+rotate(out.wrist[1],support);
   const double release=smooth(in.phase/.15)*(1-smooth((in.phase-.82)/.18));
   out.hand[0]=held*(1-release)+out.hand[0]*release;
   const Quat heldWrist=out.wrist[1]*inverse(in.grip.wrist[1])*in.grip.wrist[0];
   out.wrist[0]=blend(heldWrist,out.wrist[0],release);
  }
 }else{
  out.hand[0]=out.hand[1]+rotate(out.wrist[1],support);
 }
 if(!releasing)out.wrist[0]=out.wrist[1]*inverse(in.grip.wrist[1])*in.grip.wrist[0];
 if(in.mode==Mode::relaxed){
  // A third-person low-ready is a lowered rigid hold. Do not combine a
  // first-person donor idle wrist tilt with another down rotation: that lifts
  // the stock into the face. Body motion and Dynamics supply natural sway.
  const Vec3 lower=shoulderReady?rotate(in.heading,{0,-.14,-.025}):Vec3{};
  const double tilt=shoulderReady?.10:.22;
  const Quat pitchDown{std::cos(tilt),-std::sin(tilt),0,0};
  // Carry across the chest: this keeps the support grip reachable without
  // lifting the shared weapon frame toward the face. Aiming stays forward.
  const Quat carryYaw=shoulderReady?Quat{std::cos(.20),0,std::sin(.20),0}:Quat{};
  const Quat down=carryYaw*pitchDown;
  const Quat world=in.heading*down*inverse(in.heading);const Vec3 pivot=in.walk[1].shoulder+lower;
  for(unsigned s=0;s<2;s++){out.hand[s]=pivot+rotate(world,out.hand[s]+lower-pivot);out.pole[s]=pivot+rotate(world,out.pole[s]+lower-pivot);out.wrist[s]=world*out.wrist[s];}
 }
 if(in.mode==Mode::equip||in.mode==Mode::holster){
  // Route the weapon outside the right side instead of interpolating a donor
  // first-person holster through the torso. Engine events own attachment time.
  const double t=smooth(in.mode==Mode::holster?in.phase:1-in.phase);
  const Vec3 side=in.walk[1].shoulder+rotate(in.heading,{.14,-.46,.02});
  const Vec3 arc=rotate(in.heading,{.12*std::sin(t*3.141592653589793),0,-.08*std::sin(t*3.141592653589793)});
  const Vec3 old=out.hand[1];out.hand[1]=old*(1-t)+side*t+arc;
  const Quat down=in.heading*Quat{std::cos(.55*t),-std::sin(.55*t),0,0}*inverse(in.heading);
  out.wrist[1]=down*out.wrist[1];
  const double release=smooth(t/.65);
  out.hand[0]=(out.hand[1]+rotate(out.wrist[1],support))*(1-release)+in.walk[0].hand*release;
  out.wrist[0]=blend(down*out.wrist[0],in.walk[0].wrist,release);
 }
 if(leftSupports(in)){
  const Quat delta=pose.q[leftHand]*inverse(neutral.q[leftHand]);
  const Vec3 movement=(pose.p[leftHand]-pose.p[leftUpper])-(neutral.p[leftHand]-neutral.p[leftUpper]);
  out.hand[0]=in.walk[0].shoulder+rotate(in.heading,in.grip.leftFromShoulder+movement*armScale[0]);
  out.wrist[0]=in.heading*delta*in.grip.wrist[0];
  const Vec3 nativeGap=rotate(in.grip.wrist[1],in.grip.leftFromRight)*-1;
  const double scale=(armScale[0]+armScale[1])*.5;
  const Vec3 sourceGap=(pose.p[rightHand]-pose.p[leftHand])*scale;
  const Vec3 neutralGap=(neutral.p[rightHand]-neutral.p[leftHand])*scale;
  const Vec3 held=out.hand[0]+rotate(in.heading,rotate(delta,nativeGap));
  const Vec3 moving=out.hand[0]+rotate(in.heading,sourceGap+rotate(delta,nativeGap-neutralGap));
  const double release=smooth(in.phase/.12)*(1-smooth((in.phase-.85)/.15));
  out.hand[1]=held*(1-release)+moving*release;
  const Quat heldWrist=in.heading*delta*in.grip.wrist[1];
  const Quat movingWrist=in.grip.palms?in.heading*pose.q[rightHand]*inverse(in.grip.wristToPalm[1]):out.wrist[1];
  out.wrist[1]=blend(heldWrist,movingWrist,release);
 }
 return out;
}
struct Filter {
 bool valid{};Vec3 offsets[2]{},poles[2]{},residual[2]{},poleResidual[2]{};Quat wrists[2]{},rotationResidual[2]{};double time{},transitionTime{},phase{};Mode mode{Mode::none};
 void rememberApplied(const Targets& target,const Input& in){
  for(unsigned side=0;side<2;side++){
   const Vec3 hand=side&&target.primaryFrame?target.primaryPosition:target.hand[side];
   const Quat wrist=side&&target.primaryFrame?target.primaryRotation:target.wrist[side];
   offsets[side]=rotate(inverse(in.heading),hand-in.walk[side].shoulder);
   poles[side]=rotate(inverse(in.heading),target.pole[side]-in.walk[side].shoulder);
   wrists[side]=inverse(in.heading)*wrist;
  }
 }
 bool settled(double now,Mode wanted)const{return valid&&mode==wanted&&now-transitionTime>.4&&length(residual[0])<.001&&length(residual[1])<.001;}
 // Decay only the discontinuity at mode changes. Filtering the complete hand
 // signal would slow the accepted walking swing and every recorded recoil.
 Targets apply(const Targets& target,const Input& in,bool reset){
  const double dt=in.time-time;reset=reset||!valid||dt<0||dt>.2;

  const bool restart=(in.mode==Mode::reload||in.mode==Mode::equip||in.mode==Mode::holster)&&in.phase+.1<phase;
  const bool changed=mode!=in.mode||restart;
  if(reset||changed)transitionTime=in.time;
  const double elapsed=std::max(0.,in.time-transitionTime),previous=std::max(0.,elapsed-std::max(0.,dt));
  const double decay=std::exp(-(elapsed-previous)/.065)*(1+elapsed/.065)/(1+previous/.065);
  Targets out=target;
  for(unsigned s=0;s<2;s++){
   const Vec3 p=rotate(inverse(in.heading),target.hand[s]-in.walk[s].shoulder),pole=rotate(inverse(in.heading),target.pole[s]-in.walk[s].shoulder);
   const Quat q=inverse(in.heading)*target.wrist[s];
   if(reset){residual[s]={};poleResidual[s]={};rotationResidual[s]={};}
   else if(changed){residual[s]=offsets[s]-p;poleResidual[s]=poles[s]-pole;rotationResidual[s]=wrists[s]*inverse(q);}
   residual[s]=residual[s]*decay;poleResidual[s]=poleResidual[s]*decay;rotationResidual[s]=blend({},rotationResidual[s],decay);
   offsets[s]=p+residual[s];poles[s]=pole+poleResidual[s];wrists[s]=rotationResidual[s]*q;
   out.hand[s]=in.walk[s].shoulder+rotate(in.heading,offsets[s]);out.pole[s]=in.walk[s].shoulder+rotate(in.heading,poles[s]);out.wrist[s]=in.heading*wrists[s];
  }
  valid=true;time=in.time;phase=in.phase;mode=in.mode;return out;
 }
};
// A damped physical response layered on licensed motion, with bounded energy.
// Only aim/ready/fire use it; reload contact choreography stays authoritative.
struct Dynamics {
 double time{-1},phase{},kick{},kickVelocity{},lag{},lagVelocity{},previousYaw{};
 Mode mode{Mode::none};unsigned type{};
 void apply(Targets& target,const Input& in,bool reset=false){
  const Vec3 forward=rotate(in.heading,{0,0,-1});const double yaw=std::atan2(forward.x,-forward.z);
  if(reset||time<0||in.time<time||in.type!=type){*this={};time=in.time;previousYaw=yaw;type=in.type;mode=in.mode;phase=in.phase;if(in.mode==Mode::fire&&in.phase<.1)kickVelocity=in.type==5?1.0:sidearm(in.type)?.55:.35;return;}
  const double dt=std::clamp(in.time-time,0.,.05);
  const bool held=in.mode==Mode::aim||in.mode==Mode::fire||(!sidearm(in.type)&&in.mode==Mode::relaxed);
  if(!held){kick=kickVelocity=lag=lagVelocity=0;}
  else if(dt>0){
   const bool shot=in.mode==Mode::fire&&(mode!=Mode::fire||in.phase+.05<phase);
   if(shot)kickVelocity+=in.type==5?1.0:sidearm(in.type)?.55:.35;
   const double angularSpeed=std::remainder(yaw-previousYaw,6.28318530718)/dt;
   const double desiredLag=std::clamp(-angularSpeed*(sidearm(in.type)?.006:.014),-.055,.055);
   // Analytic critically damped spring: no numerical energy gain or substeps.
   auto spring=[&](double& position,double& velocity,double target,double omega){
    const double offset=position-target,j=velocity+omega*offset,decay=std::exp(-omega*dt);
    position=target+(offset+j*dt)*decay;velocity=(velocity-omega*j*dt)*decay;
   };
   spring(kick,kickVelocity,0,15);spring(lag,lagVelocity,desiredLag,10);
   kick=std::clamp(kick,0.,.055);lag=std::clamp(lag,-.06,.06);
   const double pitch=kick*(in.type==5?2.0:1.4);
   const Quat rotation=in.heading*Quat{std::cos(pitch*.5),std::sin(pitch*.5),0,0}*inverse(in.heading);
   const Vec3 pivot=target.hand[1],shift=rotate(in.heading,{lag,0,kick});
   for(unsigned s=0;s<2;s++){target.hand[s]=pivot+rotate(rotation,target.hand[s]-pivot)+shift;target.pole[s]=target.pole[s]+shift*.5;target.wrist[s]=rotation*target.wrist[s];}
  }
  time=in.time;previousYaw=yaw;mode=in.mode;phase=in.phase;type=in.type;
 }
};
// Seeded per-shot variation, integrated continuously rather than sampled per
// render frame. Fixed seed makes the preview reproducible; shots still differ.
struct NativeRifleLanding {
 double time{-1},height{},airTime{},distance{},peakSpeed{},lastDistance{},lastImpact{},dip{},velocity{};bool airborne{};unsigned landings{};
 double apply(double y,bool grounded,double now,bool reset=false){
  const double dt=now-time;
  if(reset||time<0||dt<0||dt>.25||std::abs(y-height)>2.5){*this={};time=now;height=y;airborne=!grounded;return 0;}
  if(dt==0)return dip;
  const double downward=(height-y)/dt;time=now;height=y;
  const double omega=13,damping=.8,w=omega*std::sqrt(1-damping*damping),decay=std::exp(-damping*omega*dt),c=std::cos(w*dt),s=std::sin(w*dt);
  const double old=dip,oldVelocity=velocity;
  dip=decay*(old*c+(oldVelocity+damping*omega*old)*s/w);
  velocity=decay*(oldVelocity*c-(damping*omega*oldVelocity+omega*omega*old)*s/w);
  if(!grounded){
   if(!airborne){airTime=distance=peakSpeed=0;airborne=true;}
   airTime+=dt;distance+=std::max(0.,downward*dt);peakSpeed=std::max(peakSpeed,downward);
  }else if(airborne){
   distance+=std::max(0.,downward*dt);peakSpeed=std::max(peakSpeed,downward);
   if(airTime>.09&&distance>.025&&peakSpeed>.5){
    lastDistance=distance;lastImpact=peakSpeed;++landings;
    velocity-=std::min(2.6,peakSpeed*.30+std::sqrt(distance)*.40);
   }
   airborne=false;airTime=distance=peakSpeed=0;
  }
  dip=std::clamp(dip,-.110,.018);return dip;
 }
};
struct NativeRifleRecoil {
 unsigned randomState{0x6D2B79F5u},shots{};double time{-1},phase{};
 Mode previousMode{Mode::none};int previousLoaded{-1};Vec3 pose{},speed{};double roll{},rollSpeed{},response{21};
 double random(){randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;return double(randomState&0xffffff)/16777215.;}
 Vec3 apply(Mode mode,double shotPhase,double now,bool reset=false,int loaded=-1){
  double dt=now-time;
  if(reset||time<0||dt<0||dt>.15){*this={};time=now;dt=0;}
  // Loaded-round changes are authoritative when available. Phase is only a
  // fallback for preview/infinite-ammo sources, never a second impulse source.
  const bool heldFire=mode==Mode::fire||mode==Mode::aim;
  const unsigned count=loaded>=0?(heldFire&&previousLoaded>=0&&loaded<previousLoaded?unsigned(std::min(4,previousLoaded-loaded)):0):
   unsigned(mode==Mode::fire&&(previousMode!=Mode::fire||shotPhase+.05<phase));
  const bool held=mode==Mode::relaxed||mode==Mode::aim||mode==Mode::fire;
  if(!held){pose=speed={};roll=rollSpeed=0;}
  else if(dt>0){
   // Slightly underdamped correction lets the muzzle pass its resting aim by
   // a small amount, like supporting arms correcting the kick. Exact spring
   // integration keeps acceleration/recovery independent of render rate.
   const double omega=response,damping=.78,decay=std::exp(-damping*omega*dt);
   const double w=omega*std::sqrt(1-damping*damping),c=std::cos(w*dt),sn=std::sin(w*dt);
   const Vec3 old=pose,oldSpeed=speed;
   pose=(old*c+(oldSpeed+old*(damping*omega))*(sn/w))*decay;
   speed=(oldSpeed*c-(oldSpeed*(damping*omega)+old*(omega*omega))*(sn/w))*decay;
   const double rollOmega=response*.8,rollDamping=.75,rollDecay=std::exp(-rollDamping*rollOmega*dt);
   const double rw=rollOmega*std::sqrt(1-rollDamping*rollDamping),rc=std::cos(rw*dt),rs=std::sin(rw*dt),oldRoll=roll,oldRollSpeed=rollSpeed;
   roll=rollDecay*(oldRoll*rc+(oldRollSpeed+rollDamping*rollOmega*oldRoll)*rs/rw);
   rollSpeed=rollDecay*(oldRollSpeed*rc-(rollDamping*rollOmega*oldRollSpeed+rollOmega*rollOmega*oldRoll)*rs/rw);
   roll=std::clamp(roll,-.045,.045);
   pose.x=std::clamp(pose.x,-.006,.055);pose.y=std::clamp(pose.y,-.035,.035);pose.z=std::clamp(pose.z,-.002,.016);
  }
  // Advance the old state to the observation time before applying newly
  // observed shots. Injecting first backdated impulses by one render frame.
  for(unsigned shot=0;shot<count;shot++){
   ++shots;speed.x+=1.10+.70*random();speed.y+=(random()-.5)*1.4;speed.z+=.26+.18*random();
   rollSpeed+=(random()-.5)*1.8;
   response=19+5*random(); // varied supporting-arm response, sampled per shot
  }
  time=now;phase=shotPhase;previousMode=mode;previousLoaded=loaded;return pose;
 }
};
// A lightly damped lateral load transfer driven by the actual feet, not a
// free-running sine wave. Stops settle; aiming tightens the supporting arms.
struct NativeRifleSway {
 double time{-1},amount{},position{},velocity{},turn{},turnVelocity{},previousYaw{},dip{},dipVelocity{};
 double stepScale{1},stepTarget{1},drift{},driftTarget{};int strideSide{};unsigned randomState{0xA341316Cu},steps{};Vec3 feet[2]{};
 double random(){randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;return double(randomState&0xffffff)/16777215.;}
 double apply(Vec3 hip,Vec3 left,Vec3 right,Quat heading,Mode mode,double now,bool reset=false){
  const Vec3 local[2]={rotate(inverse(heading),left-hip),rotate(inverse(heading),right-hip)};
  const Vec3 forward=rotate(heading,{0,0,-1});const double yaw=std::atan2(forward.x,-forward.z);
  const double dt=now-time;
  if(reset||time<0||dt<0||dt>.15){*this={};time=now;previousYaw=yaw;feet[0]=local[0];feet[1]=local[1];return 0;}
  if(dt==0)return position;
  const Vec3 a=local[0]-feet[0],b=local[1]-feet[1];
  const double motion=std::min(1.,(std::hypot(a.x,a.z)+std::hypot(b.x,b.z))/(dt*1.8));
  amount+=(motion-amount)*(1-std::exp(-dt/.14));
  feet[0]=local[0];feet[1]=local[1];time=now;
  const bool held=mode==Mode::relaxed||mode==Mode::aim||mode==Mode::fire;
  const double angularSpeed=std::remainder(yaw-previousYaw,6.28318530718)/dt;previousYaw=yaw;
  if(!held){position=velocity=turn=turnVelocity=dip=dipVelocity=0;return 0;}
  const double turnLimit=mode==Mode::relaxed?.09:.025;
  const double turnTarget=std::clamp(-angularSpeed*(mode==Mode::relaxed?.024:.008),-turnLimit,turnLimit);
  const double turnOmega=mode==Mode::relaxed?12:20,turnDecay=std::exp(-turnOmega*dt);
  const double errorTurn=turn-turnTarget,jTurn=turnVelocity+turnOmega*errorTurn;
  turn=turnTarget+(errorTurn+jTurn*dt)*turnDecay;turnVelocity=(turnVelocity-turnOmega*jTurn*dt)*turnDecay;
  // Alternating foot lift supplies a side-step signal even when the feet
  // have little forward separation. Fixed stance width cannot bias the sway.
  const double stride=(local[0].z-local[1].z)/.55+.45*(local[0].y-local[1].y)/.12;
  return stepResponse(stride,mode,dt);
 }
 double stepResponse(double stride,Mode mode,double dt){
  const double limit=mode==Mode::relaxed?.032:.008;
  const int side=stride>.20?1:stride<-.20?-1:strideSide;
  if(amount>.2&&side&&side!=strideSide){
   strideSide=side;++steps;stepTarget=.65+.65*random();driftTarget=(random()-.5)*.010;
  }
  // Pick variation once per step, then interpolate it. Never randomize each
  // render frame: that would add jitter and depend on frame rate.
  stepScale+=(stepTarget-stepScale)*(1-std::exp(-dt/.10));
  drift+=(driftTarget-drift)*(1-std::exp(-dt/.18));
  const double target=(limit*std::clamp(stride,-1.,1.)*stepScale+drift*(mode==Mode::relaxed?1:.2))*amount;
  // Alternating stride extension loads the arms twice per gait cycle. Spring
  // lag supplies a rounded dip/recovery with changing velocity, not a sawtooth.
  const double dipTarget=-std::min(1.,std::abs(stride))*(mode==Mode::relaxed?.028:.010)*amount*stepScale;
  // Load into the step briskly, then let the supporting arms recover more
  // slowly. Position and velocity stay continuous when the response changes.
  const double dipOmega=dipTarget<dip?18:11,dipDecay=std::exp(-dipOmega*dt),dipError=dip-dipTarget,dipJ=dipVelocity+dipOmega*dipError;
  dip=dipTarget+(dipError+dipJ*dt)*dipDecay;dipVelocity=(dipVelocity-dipOmega*dipJ*dt)*dipDecay;
  const double omega=11,damping=.72,decay=std::exp(-damping*omega*dt);
  const double w=omega*std::sqrt(1-damping*damping),c=std::cos(w*dt),sn=std::sin(w*dt);
  const double error=position-target,j=(velocity+damping*omega*error)/w;
  position=target+decay*(error*c+j*sn);
  velocity=decay*(velocity*c-(damping*omega*velocity+omega*omega*error)*sn/w);
  // Aiming lowers the target amplitude, not the current state. Clamping
  // to the new aim limit here caused a one-frame sideways jump.
  position=std::clamp(position,-.0368,.0368);return position;
 }
};
// Secondary weight for the native rifle foundation. This never owns an
// animation clock: it reacts to measured body acceleration and keeps both
// grips on one translated frame. Metres, seconds, and critically damped springs.
struct NativeRifleWeight {
 double time{-1},pitch{},pitchRate{};Vec3 previous{},velocity{},offset{},rate{};
 Vec3 apply(Vec3 body,Quat heading,Mode mode,double now,bool reset=false,double carryClearance=.032){
  double dt=now-time;
  if(!reset&&time>=0&&dt==0)return offset;
  if(reset||time<0||dt<0||dt>.15||length(body-previous)>.75){
   *this={};time=now;previous=body;return {};
  }
  const Vec3 measured=(body-previous)*(1/dt);
  const Vec3 filtered=velocity+(measured-velocity)*(1-std::exp(-dt/.06));
  Vec3 acceleration=(filtered-velocity)*(1/dt);
  const double magnitude=length(acceleration);if(magnitude>12)acceleration=acceleration*(12/magnitude);
  velocity=filtered;previous=body;time=now;
  const bool ready=mode==Mode::relaxed,held=ready||mode==Mode::aim||mode==Mode::fire;
  if(!held){offset=rate={};pitch=pitchRate=0;return {};}
  // Stronger support while aiming; small downwards settling in a relaxed hold.
  const double compliance=ready?.005:.002;
  // A little forward carry clearance prevents the added downward settling
  // from pulling the lowered stock further into the upper arm/chest.
  Vec3 target=acceleration*(-compliance)+Vec3{0,ready?-.012:-.004,0}+rotate(heading,{0,0,ready?-carryClearance:0});
  const double maximum=ready?.035:.016;
  if(length(target)>maximum)target=target*(maximum/length(target));
  const double omega=ready?12:18,decay=std::exp(-omega*dt);
  const Vec3 error=offset-target,j=rate+error*omega;
  offset=target+(error+j*dt)*decay;rate=(rate-j*(omega*dt))*decay;
  // Preserve continuity when relaxed carry changes to the tighter aim state.
  if(length(offset)>.035)offset=offset*(.035/length(offset));
  const double wantedPitch=std::clamp(offset.y*1.2-velocity.y*.04,ready?-.045:-.018,ready?.035:.018);
  const double pitchOmega=18,pitchDecay=std::exp(-pitchOmega*dt),pe=pitch-wantedPitch,pj=pitchRate+pitchOmega*pe;
  pitch=wantedPitch+(pe+pj*dt)*pitchDecay;pitchRate=(pitchRate-pitchOmega*pj*dt)*pitchDecay;
  return offset;
 }
};
inline Vec3 within(Vec3 target,Vec3 center,double reach){const Vec3 d=target-center;const double n=length(d);return n>reach?center+d*(reach/std::max(n,1e-9)):target;}
inline void constrain(Targets& target,const Input& in){
 if(in.mode==Mode::none||(in.mode==Mode::relaxed&&sidearm(in.type)))return;
 const Vec3 previousRight=target.hand[1];
 double reach[2]{};for(unsigned s=0;s<2;s++)reach[s]=(length(in.walk[s].elbow-in.walk[s].shoulder)+length(in.walk[s].hand-in.walk[s].elbow))*.995;
 const bool support=in.contact||in.mode==Mode::aim||in.mode==Mode::fire||(!sidearm(in.type)&&in.mode==Mode::relaxed);
 if(support){
  // Translate the shared grip frame into the intersection of both arm reaches.
  // Never stretch a bone or detach the support hand to reach the gun.
  const Vec3 gap=in.contact?target.hand[0]-target.hand[1]:rotate(target.wrist[1],in.grip.leftFromRight);
  for(unsigned i=0;i<12;i++){
   target.hand[1]=within(target.hand[1],in.walk[1].shoulder,reach[1]);
   target.hand[1]=within(target.hand[1],in.walk[0].shoulder-gap,reach[0]);
  }
  target.hand[0]=target.hand[1]+gap;
 }else for(unsigned s=0;s<2;s++)target.hand[s]=within(target.hand[s],in.walk[s].shoulder,reach[s]);
 if(target.primaryFrame)target.primaryPosition=target.primaryPosition+target.hand[1]-previousRight;
}
struct PartReference {bool valid{};Vec3 fromRight{};Quat rotation{};};
struct PartTarget {bool valid{};Vec3 position{};Quat rotation{};};
// Smooth only a released prop's change to its back socket. Coordinates are
// root-local so player translation/turning cannot make the rifle trail in space.
struct AttachmentSettle {
 double time{-1},begin{-1};std::uintptr_t parent{};Vec3 previous{},offset{};Quat previousRotation{},rotationOffset{};
 PartTarget apply(Vec3 position,Quat rotation,std::uintptr_t nextParent,bool onBack,double now,bool reset=false){
  const bool cold=reset||time<0||now<time||now-time>.2;
  if(cold){*this={};parent=nextParent;}
  if(!cold&&nextParent!=parent){
   begin=-1;
   if(onBack&&length(previous-position)<.65){offset=previous-position;rotationOffset=previousRotation*inverse(rotation);begin=now;}
  }
  if(!onBack)begin=-1;
  if(begin>=0){
   const double u=std::clamp((now-begin)/.14,0.,1.),weight=1-u*u*u*(10+u*(-15+6*u));
   position=position+offset*weight;rotation=blend({},rotationOffset,weight)*rotation;
   if(u>=1)begin=-1;
  }
  time=now;parent=nextParent;previous=position;previousRotation=rotation;return {true,position,rotation};
 }
};

inline PartTarget part(const Bank& bank,const Input& in,const Targets& target,unsigned role,const PartReference& reference){
 PartTarget out{};if(!reference.valid||role<weapon||role>auxiliary||!(bank.propMask&(1u<<(role-weapon))))return out;
 const auto neutral=bank.sample(Clip::aimNeutral,0);const auto& source=target.source;
 const unsigned side=leftSupports(in)?0:1,hand=side?rightHand:leftHand,upper=side?rightUpper:leftUpper,fore=side?rightForearm:leftForearm;
 const double sourceLength=length(neutral.p[fore]-neutral.p[upper])+length(neutral.p[hand]-neutral.p[fore]);
 const double scale=(length(in.walk[side].elbow-in.walk[side].shoulder)+length(in.walk[side].hand-in.walk[side].elbow))/std::max(.001,sourceLength);
 const Quat sourceDelta=source.q[hand]*inverse(neutral.q[hand]);
 const Vec3 relative=rotate(inverse(sourceDelta),source.p[role]-source.p[hand]);
 const Vec3 movement=in.rigidWeapon&&role==weapon?Vec3{}:(relative-(neutral.p[role]-neutral.p[hand]))*scale;
 const Vec3 anchor=side&&target.primaryFrame?target.primaryPosition:target.hand[side];
 const Quat wrist=side&&target.primaryFrame?target.primaryRotation:target.wrist[side];
 const Quat targetDelta=wrist*inverse(in.heading*in.grip.wrist[side]);
 const Vec3 referenceOffset=reference.fromRight-(side?Vec3{}:rotate(in.grip.wrist[1],in.grip.leftFromRight));
 out.position=anchor+rotate(targetDelta*in.heading,referenceOffset+movement);
 const Quat articulation=in.rigidWeapon&&role==weapon?Quat{}:inverse(sourceDelta)*source.q[role]*inverse(neutral.q[role]);
 out.rotation=targetDelta*in.heading*articulation*reference.rotation;out.valid=true;return out;
}
// The stock's local bounding corners are measured from the installed model.
// Keep those corners in front of a torso envelope, then solve both arm reaches.
// This is a lightweight runtime constraint; mesh intersections are checked offline.
inline double bodyClearance(Targets& target,const Input& in,const Bank& bank,const PartReference& gunReference){
 if(!in.bodyClearance||!gunReference.valid||in.mode==Mode::none||in.mode==Mode::equip||in.mode==Mode::holster)return 0;
 const bool rifle=in.type==6&&in.reloadKind==0,shotgun=in.type==5&&in.reloadKind==3;
 if(!rifle&&!shotgun)return 0;
 const Vec3 low=rifle?Vec3{-.336,-.011,-.083}:Vec3{-.280,-.021,-.038};
 const Vec3 high=rifle?Vec3{-.320,.012,.034}:Vec3{-.259,.024,.099};
 double correction=0;
 for(unsigned iteration=0;iteration<16;iteration++){
  const auto gun=part(bank,in,target,weapon,gunReference);if(!gun.valid)break;
  double push=0;
  for(unsigned c=0;c<8;c++){
   const Vec3 p=rotate(inverse(in.heading),gun.position+rotate(gun.rotation,{c&1?high.x:low.x,c&2?high.y:low.y,c&4?high.z:low.z})-in.bodyCenter);
   const double section=1-p.x*p.x/(.18*.18)-p.y*p.y/(.30*.30);
   if(section>0){const double front=-.14*std::sqrt(section);push=std::max(push,p.z-front+.025);}
  }
  if(push<.001)break;
  const Vec3 shift=rotate(in.heading,{0,0,-std::min(push,.04)});
  for(auto& hand:target.hand)hand=hand+shift;
  correction+=length(shift);constrain(target,in);
 }
 return correction;
}
// Open the target latch before the source box departs and close it after the
// replacement is seated. A source cover tap is not a compatible target hinge.
inline double latchOpen(const Bank& bank,const Input& input){
 if(input.latchOverride>=0)return input.latchOverride;
 if(input.mode!=Mode::reload||bank.magazineDeparture<0)return 0;
 return smooth((input.phase-bank.magazineDeparture+.12)/.10)*(1-smooth((input.phase-bank.magazineReturn-.02)/.10));
}
inline PartTarget hingeAngle(const PartTarget& gun,const PartReference& gunRest,const PartReference& lidRest,Vec3 axis,double angle){
 PartTarget out{};if(!gun.valid||!gunRest.valid||!lidRest.valid)return out;
 const double half=angle*.5;
 const Quat swing{std::cos(half),axis.x*std::sin(half),axis.y*std::sin(half),axis.z*std::sin(half)};
 out.position=gun.position+rotate(gun.rotation*inverse(gunRest.rotation),lidRest.fromRight-gunRest.fromRight);
 out.rotation=gun.rotation*swing*inverse(gunRest.rotation)*lidRest.rotation;out.valid=true;return out;
}
inline PartTarget hinge(const Bank& bank,const Input& input,const PartTarget& gun,const PartReference& gunRest,const PartReference& lidRest,Vec3 axis,double travel){
 return hingeAngle(gun,gunRest,lidRest,axis,travel*latchOpen(bank,input));
}
inline double revolverOpening(const Input& input){
 return input.mode==Mode::reload?smooth((input.phase-.08)/.17)*(1-smooth((input.phase-.84)/.13)):0;
}
// Drum-fed shotgun: hold the action open while the magazine is exchanged.
// Travel is applied in the equipped weapon frame, not the donor rifle frame.
inline double drumBoltStroke(const Bank& bank,const Input& input){
 if(input.mode==Mode::reload)return latchOpen(bank,input);
 if(input.mode==Mode::fire)return smooth(input.phase/.08)*(1-smooth((input.phase-.12)/.18));
 return 0;
}
inline double sniperBoltStroke(const Bank& bank,const Input& input){
 if(input.boltStrokeOverride>=0)return input.boltStrokeOverride;
 if(input.mode==Mode::fire)return smooth(input.phase/.25)*(1-smooth((input.phase-.30)/.40));
 if(input.mode!=Mode::reload)return 0;
 const double begin=input.boltCycleBegin>=0?input.boltCycleBegin:std::clamp(bank.magazineReturn+.04,.68,.80);
 if(begin>=1)return 0;
 const double u=(input.phase-begin)/(1-begin);
 return smooth(u/.30)*(1-smooth((u-.38)/.20));
}
inline PartTarget slider(const PartTarget& gun,const PartReference& gunRest,const PartReference& partRest,Vec3 localDisplacement){
 PartTarget out{};if(!gun.valid||!gunRest.valid||!partRest.valid)return out;
 const Quat delta=gun.rotation*inverse(gunRest.rotation);
 out.position=gun.position+rotate(delta,partRest.fromRight-gunRest.fromRight)+rotate(gun.rotation,localDisplacement);
 out.rotation=delta*partRest.rotation;out.valid=true;return out;
}
inline double cellPull(const Bank& bank,const Input& input){
 if(input.cellPullOverride>=0)return input.cellPullOverride;
 if(input.mode!=Mode::reload||bank.magazineReturn<=bank.magazineDeparture)return 0;
 const double u=std::clamp((input.phase-bank.magazineDeparture)/(bank.magazineReturn-bank.magazineDeparture),0.,1.);
 return smooth(u/.40)*(1-smooth((u-.60)/.40));
}
struct CellMechanism {
 bool valid{},canceling{};Mode mode{Mode::none};double time{},phase{},start{},open{},pull{},startOpen{},startPull{},grip{},entry{-1};
 void apply(const Bank& bank,Input& input,double handWeight){
  input.latchOverride=input.cellPullOverride=-1;
  if(!valid||input.time<time||input.time-time>.2){*this={};valid=true;mode=input.mode;open=latchOpen(bank,input);pull=cellPull(bank,input);}
  const bool changed=input.mode!=mode||(input.mode==Mode::reload&&input.phase+.1<phase);
  if(changed){
   if(input.mode==Mode::reload||mode==Mode::reload){
    start=input.time;startOpen=open;startPull=pull;
    canceling=input.mode!=Mode::reload;grip=handWeight;
    entry=input.mode==Mode::reload?input.time:-1;
   }
  }
  if(input.mode==Mode::reload){
   canceling=false;const double blendIn=entry<0?1:smooth((input.time-entry)/.12);
   open=startOpen*(1-blendIn)+latchOpen(bank,input)*blendIn;
   pull=startPull*(1-blendIn)+cellPull(bank,input)*blendIn;
  }else if(canceling){
   const double age=input.time-start;
   pull=startPull*(1-smooth(age/.18));
   open=startOpen*(1-smooth((age-.18)/.12));
   if(age>=.30){open=pull=0;canceling=false;}
  }else open=pull=0;
  input.latchOverride=open;input.cellPullOverride=pull;time=input.time;phase=input.phase;mode=input.mode;
 }
 double contact()const{return canceling?grip*(1-smooth((time-start-.18)/.12)):0;}
};
inline PartTarget energyLatch(const Bank& bank,const Input& input,const PartTarget& gun,
 const PartReference& gunRest,const PartReference& latchRest){
 const double opening=latchOpen(bank,input);
 auto result=hingeAngle(gun,gunRest,latchRest,input.cellLatchAxis,input.cellLatchAngle*opening);
 if(result.valid)result.position=result.position+rotate(gun.rotation,input.cellLatchShift*opening);
 return result;
}
// Original hinged-cell choreography. The socket follows its actual latch;
// withdrawal and insertion are authored in that latch frame, not copied KFs.
inline PartTarget energyCellPath(const Bank& bank,const Input& input,const Targets& target,
 const PartReference& gunRest,const PartReference& latchRest,const PartReference& cellRest){
 const auto gun=part(bank,input,target,weapon,gunRest);
 const auto latch=latchRest.valid&&input.cellFollowsLatch?energyLatch(bank,input,gun,gunRest,latchRest):gun;
 const auto& socketRest=latchRest.valid&&input.cellFollowsLatch?latchRest:gunRest;
 if(!latch.valid||!cellRest.valid)return {};
 const Quat delta=latch.rotation*inverse(socketRest.rotation);
 Vec3 offset{},lower{};
 {
  const double pull=cellPull(bank,input);
  offset=input.cellWithdraw*pull;
  lower={0,-input.cellLower*pull*pull,0};
 }
 return {true,latch.position+rotate(delta,cellRest.fromRight-socketRest.fromRight)+rotate(latch.rotation,offset)+lower,delta*cellRest.rotation};
}
// A grasp is identified by a nearby hand staying fixed relative to a moving
// part, not merely by passing near the magazine on its way elsewhere.
inline double sourceContact(const Bank& bank,const Input& in){
 if(in.mode!=Mode::reload||!(bank.propMask&2))return 0;
 Clip id=in.emptyReload?Clip::reload:Clip::reloadClosed;if(unsigned(id)>=bank.available)id=Clip::reload;
 const double duration=bank.clips[unsigned(id)].duration;if(duration<=0)return 0;
 const double step=std::min(.02,1./(duration*60));
 const double a=std::max(0.,in.phase-step),b=std::min(1.,in.phase+step);
 const auto p=bank.sample(id,in.phase),before=bank.sample(id,a),after=bank.sample(id,b),neutral=bank.sample(Clip::aimNeutral,0);
 const unsigned loader=leftSupports(in)?rightHand:leftHand,support=leftSupports(in)?leftHand:rightHand;
 const auto relative=[loader](const Pose& pose){return rotate(inverse(pose.q[magazine]),pose.p[loader]-pose.p[magazine]);};
 const double velocity=length(relative(after)-relative(before))/std::max(.0001,(b-a)*duration);
 const Vec3 current=rotate(inverse(p.q[support]),p.p[magazine]-p.p[support]);
 const Vec3 home=rotate(inverse(neutral.q[support]),neutral.p[magazine]-neutral.p[support]);
 return smooth((.22-length(relative(p)))/.06)*smooth((.35-velocity)/.2)*smooth((length(current-home)-.01)/.02);
}
struct ContactCalibration {
 bool valid{};Vec3 offset{},previous{},windowStart{};Quat wrist{};double time{-1},stableSince{-1};
 bool observe(Vec3 relative,Quat rotation,double now,bool candidate){
  if(valid)return false; // A grip calibration is a fixed socket, not a curve.
  const double dt=now-time;if(dt==0)return false;
  const bool stable=candidate&&time>=0&&dt>0&&dt<.1&&length(relative-previous)/dt<.5&&length(relative-windowStart)<.018;
  if(!stable){stableSince=now;windowStart=relative;}
  previous=relative;time=now;
  if(!stable||now-stableSince<.04)return false;
  offset=relative;wrist=rotation;valid=true;return true;
 }
};
}
