#include "../src/plugin/weapon_load.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace fpa;
using namespace fpa::weapon_motion;
namespace {
void check(bool ok,const char* name){if(!ok){std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1);}}
Quat heading(double angle){return {std::cos(angle*.5),0,std::sin(angle*.5),0};}
HeldWeaponLoad settled(unsigned type,Mode mode=Mode::relaxed,unsigned fps=60){
 HeldWeaponLoad s;for(unsigned i=0;i<=fps*3;i++)s.apply({}, {},mode,double(i)/fps,false,0,type);return s;
}
void bounded(const HeldWeaponLoad& s){
 check(finite(s.offset)&&finite(s.velocity)&&finite(s.rate),"finite translation state");
 check(std::isfinite(s.pitch)&&std::isfinite(s.yaw)&&std::isfinite(s.roll),"finite angular state");
 check(length(s.offset)<=.085001&&s.pitch>=-.230001&&s.pitch<=.095001&&std::abs(s.yaw)<=.180001&&std::abs(s.roll)<=.090001,"response stays within visual safety bounds");
}
HeldWeaponLoad replay(unsigned fps){
 HeldWeaponLoad s;
 for(unsigned i=0;i<=fps*2;i++){
  const double t=double(i)/fps;
  s.apply({.08*std::sin(2*t),.025*std::sin(5*t),-.3*t*t},heading(.35*std::sin(2*t)),Mode::relaxed,t,false,.02,6,.12*std::sin(t));bounded(s);
 }
 return s;
}
}
int main(){
 double exactX=.08,exactV=-.2;HeldWeaponLoad::advance(exactX,exactV,-.03,11,.4);
 for(unsigned fps:{30u,60u,120u}){double x=.08,v=-.2;for(unsigned i=0;i<fps*2;i++)HeldWeaponLoad::advance(x,v,-.03,11,.2/fps);check(std::abs(x-exactX)<1e-12&&std::abs(v-exactV)<1e-12,"analytic damped spring agrees under time partition");}
 const auto pistol=settled(3),rifle=settled(6),heavy=settled(8),aim=settled(6,Mode::aim);
 check(pistol.pitch<-.005&&pistol.offset.y<-.003,"stationary hold has actual downward gravity load");
 check(heavy.pitch<rifle.pitch&&rifle.pitch<pistol.pitch&&heavy.offset.y<rifle.offset.y&&rifle.offset.y<pistol.offset.y,"heavier longer weapons settle farther");
 HeldWeaponLoad cruising;for(unsigned i=0;i<=240;i++)cruising.apply({0,0,-2.*i/60.},{},Mode::relaxed,i/60.,false,0,6);
 check(length(cruising.offset-rifle.offset)<1e-5&&std::abs(cruising.pitch-rifle.pitch)<1e-5,"constant velocity has no permanent inertial drag");
 check(std::abs(aim.pitch)<std::abs(rifle.pitch)*.5&&std::abs(aim.offset.y)<std::abs(rifle.offset.y)*.5,"aim support resists gravity more strongly");
 check(std::abs(aim.pitch)<1e-8&&length(aim.offset)<1e-8,"stationary aim compensates gravity and preserves authored sight zero");
 auto aimingMotion=aim;for(unsigned i=1;i<=12;i++){double t=i/60.;aimingMotion.apply({0,t*t,0},{},Mode::aim,3+t,false,0,6);}
 check(std::abs(aimingMotion.pitch)>.0005&&aimingMotion.offset.y<-.0001,"aim retains transient acceleration response");
 auto vertical=settled(6);for(unsigned i=1;i<=120;i++)vertical.apply({}, {},Mode::relaxed,3+i/60.,false,0,6,1.5);
 check(std::abs(vertical.pitch)<std::abs(rifle.pitch)*.2,"vertical weapon orientation reduces gravity torque");
 for(unsigned fps:{30u,60u,120u}){
  const auto s=settled(6,Mode::relaxed,fps);check(std::abs(s.pitch-rifle.pitch)<1e-6&&length(s.offset-rifle.offset)<1e-6,"stationary spring is frame-rate independent");
 }
 const auto a=replay(30),b=replay(60),c=replay(120);
 check(length(a.offset-c.offset)<.004&&length(b.offset-c.offset)<.002&&std::abs(a.pitch-c.pitch)<.012&&std::abs(a.yaw-c.yaw)<.012,"moving load converges across frame rates");
 auto turn=settled(6);for(unsigned i=1;i<=30;i++)turn.apply({},heading(.6*i/30.),Mode::relaxed,3+i/60.,false,0,6);
 check(std::abs(turn.yaw)>.01,"turning creates visible rotational lag");
 const auto actualForward=rotate(heading(.6+turn.yaw),{0,0,-1});
 const double actualAngle=std::atan2(-actualForward.x,-actualForward.z);
 check(actualAngle>0&&actualAngle<.59,"composed weapon orientation lags positive physical body turn");
 auto tightened=rifle;tightened.apply({}, {},Mode::aim,3+1./120.,false,0,6);
 check(std::abs(tightened.pitch-rifle.pitch)<.005&&length(tightened.offset-rifle.offset)<.003,"aim transition retains continuous loaded pose");
 auto held=turn;const auto oldOffset=held.offset;const auto oldVelocity=held.velocity;const auto oldPitch=held.pitch;
 held.apply({.1,.1,.1},heading(1),Mode::relaxed,held.time,false,0,6);
 check(length(held.offset-oldOffset)==0&&length(held.velocity-oldVelocity)==0&&held.pitch==oldPitch,"duplicate scene time does not advance load");
 for(auto mode:{Mode::none,Mode::reload,Mode::equip,Mode::holster,Mode::jam}){
  auto release=turn;release.apply({}, {},mode,release.time,false,0,6);
  check(length(release.offset)==0&&release.pitch==0&&release.yaw==0&&release.roll==0,"unsafe action releases even at duplicate time");
 }
 for(int cause=0;cause<4;cause++){
  auto reset=turn;reset.apply(cause==0?Vec3{3,0,0}:Vec3{}, {},Mode::relaxed,cause==1?reset.time-.1:cause==2?reset.time+1:reset.time+.01,cause==3,0,6);
  check(length(reset.offset)==0&&reset.pitch==0&&length(reset.velocity)==0,"teleport rewind gap and explicit reset clear impulse");
 }
 auto invalid=turn;invalid.apply({std::numeric_limits<double>::quiet_NaN(),0,0},{},Mode::relaxed,4);
 check(invalid.time<0&&length(invalid.offset)==0,"invalid input fails closed");
 auto fall=settled(6);double minimumDip=0;
 for(unsigned i=1;i<=24;i++){double t=i/60.;fall.apply({0,-.5*9.81*t*t,0},{},Mode::relaxed,3+t,false,0,6,0,false);bounded(fall);}
 const double fallPitch=fall.pitch;
 check(fallPitch>rifle.pitch+.015,"freefall acceleration unloads gravity torque");
 for(unsigned i=1;i<=90;i++){fall.apply({0,-.5*9.81*.4*.4,0},{},Mode::relaxed,3.4+i/60.,false,0,6,0,true);minimumDip=std::min(minimumDip,fall.pitch);bounded(fall);}
 check(minimumDip<rifle.pitch-.005,"touchdown acceleration produces additional weight dip");
 check(std::abs(fall.pitch-rifle.pitch)<.002,"landing response settles without sustained oscillation");
 HeldWeaponLoad stress;
 for(unsigned i=0;i<1000;i++){double t=i/120.;stress.apply({.2*std::sin(40*t),.15*std::sin(30*t),.2*std::cos(35*t)},heading(4*std::sin(t)),i%150<75?Mode::aim:Mode::relaxed,t,false,.04,8,std::sin(3*t));bounded(stress);}
 HeldWeaponLoad shotgunTrial,fatmanReference,shotgunOriginal,shotgunAim,originalAim;
 for(unsigned i=0;i<=240;i++){
  const double t=i/60.;const Vec3 position{.1*std::sin(t),0,t*.5};const auto facing=heading(.5*std::sin(t));
  shotgunTrial.apply(position,facing,Mode::relaxed,t,false,.032,5,0,true,false,3);
  fatmanReference.apply(position,facing,Mode::relaxed,t,false,.032,9,0,true,false,0);
  shotgunOriginal.apply(position,facing,Mode::relaxed,t,false,.032,5,0,true,false,0);
  shotgunAim.apply(position,facing,Mode::aim,t,false,.032,5,0,true,false,3);
  originalAim.apply(position,facing,Mode::aim,t,false,.032,5,0,true,false,0);
  check(std::abs(shotgunTrial.pitch-fatmanReference.pitch)<1e-12&&length(shotgunTrial.offset-fatmanReference.offset)<1e-12,"combat shotgun relaxed load matches Fat Man reference");
  check(std::abs(shotgunAim.pitch-originalAim.pitch)<1e-12&&length(shotgunAim.offset-originalAim.offset)<1e-12,"combat shotgun aim response remains unchanged");
 }
 check(shotgunTrial.pitch<shotgunOriginal.pitch-.005,"shotgun trial has visibly stronger relaxed sag");
 for(unsigned type=3;type<=9;type++){
  check(carrySwayScale(type,0,Mode::relaxed,0)==1.35&&carrySwayScale(type,3,Mode::aim,0x4327)==1&&carrySwayScale(type,0,Mode::fire,0)==1,"reduced carry sway covers every firearm without changing aimed/fire gain");
  HeldWeaponLoad enhanced,original;
  for(unsigned i=0;i<=180;i++){const double t=i/60.;enhanced.apply({0,t*.03,t*.02},{},Mode::aim,t,false,0,type,0,true,false,3);original.apply({0,t*.03,t*.02},{},Mode::aim,t,false,0,type);}
  check(length(enhanced.offset-original.offset)<1e-12&&std::abs(enhanced.pitch-original.pitch)<1e-12,"all firearm aimed load remains original");
 }
 check(carryLoad(3,false,3).mass<carryLoad(6,false,3).mass&&carryLoad(3,true,3).mass<carryLoad(6,false,3).mass,"sidearms and compact guns retain lighter support");
 check(carrySwayScale(1,0,Mode::relaxed,0)==1,"melee posture controller is not routed into firearm sway");
 CarrySwayGain gain;gain.apply(1.35,0,true);for(unsigned i=1;i<=120;i++)gain.apply(1.35,i/60.);
 const double beforeAim=gain.value;const double firstAim=gain.apply(1,2+1./60);check(beforeAim-firstAim<.07&&firstAim>1.3,"aim transition does not pop sway amplitude");
 for(unsigned i=2;i<120;i++)gain.apply(1,2+i/60.);check(std::abs(gain.value-1)<1e-6,"aim sway returns to original gain");
 check(gain.apply(1,4,true)==1,"weapon change clears trial gain");
 std::puts("Weapon load: gravity, mass, aimed support, turn lag, freefall/landing, lifecycle, bounds and frame-rate behavior passed");
}
