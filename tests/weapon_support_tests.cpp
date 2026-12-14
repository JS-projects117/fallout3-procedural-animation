#include "../src/plugin/weapon_support.hpp"
#include "../src/plugin/armed_stride.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
using namespace fpa::weapon_support;
namespace {
void check(bool pass,const char* text){if(!pass){std::fprintf(stderr,"FAILED: %s\n",text);std::exit(1);}}
Output steady(unsigned fps,Vec3 velocity,unsigned type=6) {
 State s{};Input i{};i.weaponType=type;update(s,i);
 Output out{};for(unsigned n=0;n<fps*4;++n){i.time=(n+1.)/fps;i.bodyPosition=velocity*i.time;out=update(s,i);}
 return out;
}
struct ShotSample {double value{},rate{},pitch{},drop{};};
std::array<ShotSample,10> alignedShots(unsigned fps) {
 State state{},baseline{};Input i{},quiet{};update(state,i);update(baseline,quiet);
 std::array<ShotSample,10> samples{};
 for(unsigned n=1;n<=fps;++n) {
  i.time=quiet.time=double(n)/fps;
  const bool shot=n==fps/5||n==fps/2;
  if(shot)++i.shotCount;
  auto out=update(state,i);auto unshot=update(baseline,quiet);
  if(n==fps/5)check(state.absorption.value==0&&out.spinePitch==unshot.spinePitch&&out.leftShoulderDrop==unshot.leftShoulderDrop,"new shot is not backdated into elapsed frame or current output");
  if(n%(fps/10)==0)samples[n/(fps/10)-1]={state.absorption.value,state.absorption.rate,out.spinePitch,out.leftShoulderDrop};
 }
 return samples;
}
}
int main() {
 for(unsigned fps:{30u,60u,120u}) {
  FistRunAccent accent;
  for(unsigned n=0;n<=2*fps;++n){
   const double t=double(n)/fps;
   accent.update(1,t,.35*std::sin(t*6.283185307179586));
   for(double gain:accent.gain)check(gain>=.72 && gain<=1.28,"fist swing accents remain bounded");
  }
  check(accent.step==4 && accent.gain[0]!=accent.gain[1],"two strides create four asymmetric step accents at each frame rate");
  auto step=accent.step;accent.update(1,2.,.35);
  check(accent.step==step,"duplicate skeleton update cannot trigger a second accent");
  ArmedStride stride;
  for(unsigned n=0;n<=fps;++n)
   stride.update(1,&stride,double(n)/fps,{0,0,-3.5*n/fps},{-.1,.15,-.4},{.1,0,.4});
  check(stride.runWeight>.999,"steady running selects the full holstered gait");
  check(stride.swing>.95 && stride.lift>.6,"running uses lead foot and opposite shoulder");
  for(unsigned n=1;n<=fps;++n)
   stride.update(1,&stride,1.+double(n)/fps,{0,0,-3.5*(1.+double(n)/fps)},{-.1,0,.4},{.1,.15,-.4});
  check(stride.swing<-.95 && stride.lift<-.6,"switching feet reverses upper body motion");
  for(unsigned n=1;n<=fps;++n)
   stride.update(1,&stride,2.+double(n)/fps,{0,0,-7},{-.1,.15,-.4},{.1,0,.4});
  check(stride.runWeight<.0001 && std::abs(stride.swing)+std::abs(stride.lift)<.0001,"stationary foot motion cannot sustain armed stride");
  ArmedStride head;
  unsigned dips=0; bool dipping=false;
  double low=0.,high=0.;
  for(unsigned n=0;n<4*fps;++n){
   const double t=double(n)/fps;
   head.update(2,&head,t,{0,0,-4*t},{-.1,0,-.2},{.1,0,.2}, .10 + .065*std::cos(12.566370614359*t));
   if(n<2*fps){dipping=head.nod<-.015 || (dipping && head.nod<=.015);continue;}
   low=std::min(low,head.nod);high=std::max(high,head.nod);
   if(head.nod<-.015 && !dipping){++dips;dipping=true;}
   if(head.nod>.015)dipping=false;
  }
  check(dips==4 && low<-.018 && high>.018,"head dips and recovers on each footfall at running speed");
  for(unsigned n=0;n<fps;++n)
   head.update(2,&head,4.+double(n)/fps,{0,0,-16},{-.1,0,0},{.1,0,0});
  check(std::abs(head.nod)<.0001,"head settles after the runner stops");
  auto idle=steady(fps,{}),slow=steady(fps,{0,0,-1}),fast=steady(fps,{0,0,-4});
  check(fast.leftShoulderDrop>slow.leftShoulderDrop&&slow.leftShoulderDrop>idle.leftShoulderDrop,"support scales with measured speed");
  for(Vec3 direction:{Vec3{1,0,0},Vec3{-1,0,0},Vec3{0,0,1}}) {
   auto other=steady(fps,direction*4);
   check(std::abs(other.leftShoulderDrop-fast.leftShoulderDrop)<1e-9,"backward and strafe speeds retain same weight response");
  }
  auto light=steady(fps,{},3),heavy=steady(fps,{},8);
  check(heavy.leftShoulderDrop>light.leftShoulderDrop*2,"authored heavy weapon produces greater static support");
  auto reference=steady(60,{0,0,-4});
  check(std::abs(reference.leftShoulderDrop-fast.leftShoulderDrop)<1e-7,"steady support independent of frame rate");
  State s{};Input i{};update(s,i);Output out{};
  for(unsigned n=0;n<fps*5;++n){i.time=(n+1.)/fps;out=update(s,i);}
  auto fixed=out;
  for(unsigned n=0;n<fps*2;++n) {
   i.time+=1./fps;i.feetValid=true;i.feet={Vec3{-.1,.1*std::sin(n*.3),0},Vec3{.1,0,0}};
   out=update(s,i);
   check(std::abs(out.leftShoulderDrop-fixed.leftShoulderDrop)<1e-9&&std::abs(out.spineRoll)<1e-9,"stationary animation foot motion cannot create continuous body bob");
  }
  i.aiming=true;double previous=out.leftShoulderDrop;
  i.time+=1./fps;out=update(s,i);
  check(out.leftShoulderDrop>0&&out.leftShoulderDrop<=previous,"aim transition is continuous");
  for(unsigned n=0;n<fps*2;++n){i.time+=1./fps;out=update(s,i);}
  check(out.leftShoulderDrop<1e-6&&std::abs(out.spinePitch)<1e-6,"aim settles to authored sights");
  auto frozen=s;update(s,i);
  check(s.left.value==frozen.left.value&&s.left.rate==frozen.left.rate,"duplicate timestamp freezes dynamics");
  i.eligible=false;out=update(s,i);check(!out.active&&!s.initialized,"unsafe action immediately clears even duplicate frame");
  State gait{};Input walk{};walk.feetValid=true;walk.feet={Vec3{-.12,.12,0},Vec3{.12,0,0}};update(gait,walk);
  for(unsigned n=0;n<fps*3;++n){walk.time=(n+1.)/fps;walk.bodyPosition={0,0,-walk.time};out=update(gait,walk);}
  check(out.leftShoulderDrop>out.rightShoulderDrop&&out.spineRoll>0,"measured foot phase drives asymmetric support while moving");
  walk.feet={Vec3{-.12,0,0},Vec3{.12,.12,0}};
  for(unsigned n=0;n<fps*2;++n){walk.time+=1./fps;walk.bodyPosition.z-=1./fps;out=update(gait,walk);}
  check(out.leftShoulderDrop<out.rightShoulderDrop&&out.spineRoll<0,"opposite foot phase reverses support asymmetry");
  for(unsigned n=0;n<fps*3;++n){walk.time+=1./fps;out=update(gait,walk);}
  check(std::abs(out.leftShoulderDrop-out.rightShoulderDrop)<1e-6&&out.measuredSpeed<1e-6,"stop settles measured velocity and asymmetric gait response");
 }
 State s{};Input i{};update(s,i);
 for(unsigned n=1;n<120;++n){i.time=n/60.;i.bodyPosition={0,0,-i.time};update(s,i);}
 i.reset=true;check(!update(s,i).active,"external identity reset clears support");
 i.reset=false;i.time+=.016;i.bodyPosition.x+=3;check(!update(s,i).active,"teleport never becomes shoulder impulse");
 i.time=std::numeric_limits<double>::quiet_NaN();check(!update(s,i).active,"invalid time clears state");
 State shot{};Input firing{};update(shot,firing);
 firing.time=.016;firing.shotCount=1;update(shot,firing);
 check(shot.absorption.rate>0,"first delivered shot can feed slow body absorption");
 auto rate=shot.absorption.rate;update(shot,firing);check(shot.absorption.rate==rate,"duplicate timestamp does not replay shot impulse");
 firing.time+=.016;update(shot,firing);check(shot.absorption.rate<rate,"unchanged shot count adds no second impulse");
 auto prior=output(shot);auto oldValue=shot.absorption.value;rate=shot.absorption.rate;
 firing.shotCount=2;auto delivered=update(shot,firing);
 check(shot.shots==2&&shot.absorption.rate>rate&&shot.absorption.value==oldValue,"new event at duplicate timestamp consumes count and injects velocity exactly now");
 check(delivered.spinePitch==prior.spinePitch&&delivered.leftShoulderDrop==prior.leftShoulderDrop,"zero-dt new event never jumps output");
 rate=shot.absorption.rate;update(shot,firing);check(shot.absorption.rate==rate,"repeated delivery at same timestamp cannot inject twice");
 firing.weaponType=8;check(!update(shot,firing).active,"weapon identity change resets even at repeated timestamp");
 const auto reference=alignedShots(120);
 for(unsigned fps:{30u,60u}) {
  const auto samples=alignedShots(fps);
  for(unsigned n=0;n<samples.size();++n) {
   check(std::abs(samples[n].value-reference[n].value)<1e-12&&std::abs(samples[n].rate-reference[n].rate)<1e-12,"aligned shot absorption agrees at common times across frame rates");
   check(std::abs(samples[n].pitch-reference[n].pitch)<.0003&&std::abs(samples[n].drop-reference[n].drop)<.0003,"downstream support remains close across frame rates after aligned delivery");
  }
 }
 std::puts("Weapon support speed, load, stationary, aim and lifecycle tests passed");
}
