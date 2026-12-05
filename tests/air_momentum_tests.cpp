#include "../src/plugin/air_momentum.hpp"
#include "../src/plugin/movement_filter.hpp"
#include "../src/plugin/classic_motion.hpp"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
int main(){using namespace fpa;using namespace fpa::movement;
 check(momentumPhase(0,false,1)==MomentumPhase::queued,"queued launch is admitted before native state changes");
 check(momentumPhase(1,false,2)==MomentumPhase::airborne,"jump state retains carry");
 check(momentumPhase(2,true,2)==MomentumPhase::grounded,"supported slope gap remains grounded");
 check(momentumPhase(5,false,1)==MomentumPhase::unsupported,"unsupported controllers never gain carry");
 // Production phase routing: aiming leaves native grounded movement intact but
 // samples displacement, queued launch preserves it, air consumes that sample.
 AirMomentum aimed;aimed.grounded({2,0,-3},true);
 check(momentumPhase(0,false,1)==MomentumPhase::queued&&aimed.haveGround,"queued pose cannot clear aimed takeoff sample");
 aimed.prepareLaunch({2,0,-3},true);aimed.prepareLaunch({},true);
 Vec3 aimedOutput{};check(aimed.airborne({2,0,-3},.016,aimedOutput)&&length(aimedOutput-Vec3{2,0,-3})<1e-9,"aimed launch preserves measured velocity");
 // Match the native delayed-position failure: alternate zero/double moves.
 MotionObservation observation;Vec3 position{};observation.sample(position,.016);
 Vec3 command{5.8,0,0};
 for(int i=1;i<=40;++i){if(!(i%2))position.x+=5.8*.032;observation.sample(position,.016);
  if(observation.valid){auto safe=boundedTakeoff(observation.velocity,command,true);
   check(length(safe)<=5.800001,"delayed position update cannot double takeoff speed");
   check(length(safe)>4.5,"aggregation retains normal travel rather than intermittent zeros");}}
 check(allowAirAnimation(false,false,false,true,0),"ground-state landing group admitted while air carry active");
 check(allowAirAnimation(false,false,false,false,.2),"landing clip admitted through grace");
 LandingMomentum landing;landing.begin(command);Vec3 travel=command;
 for(int i=0;i<15;++i){auto requested=landing.target({},true,.016);travel=limitVelocityChange(travel,requested,.016,10,18);
  check(length(travel-command)<1e-8,"held input retains travel through native zero-root landing clip");}
 const double beforeRelease=length(travel);
 travel=limitVelocityChange(travel,landing.target({},false,.016),.016,10,18);
 check(length(travel)<beforeRelease&&length(travel)>beforeRelease-.3,"release applies bounded friction instead of instant zero");
 LandingMomentum classicLanding;classicLanding.begin(command);Vec3 classicTravel=command;
 for(int i=0;i<15;++i){classicTravel=classic_motion::velocity(classicTravel,classicLanding.target({},true,.016),.016,10,6,1.3);
  check(length(classicTravel-command)<1e-8,"installed classic profile preserves held landing travel");}
 classicTravel=classic_motion::velocity(classicTravel,classicLanding.target({},false,.016),.016,10,6,1.3);
 check(length(classicTravel)>0&&length(classicTravel)<length(command),"installed classic profile brakes on release without instant stop");
 Vec3 wallVelocity=reconcileContact(command,{},true);
 check(length(wallVelocity)==0,"confirmed ground collision clears stored full-speed command");
 wallVelocity=limitVelocityChange(wallVelocity,command,.016,10,18);
 check(length(wallVelocity)>0&&length(wallVelocity)<.17,"ground input recovers smoothly after contact instead of latching stopped");
 MotionObservation wall;wall.sample({},.016);for(int i=0;i<6;++i)wall.sample({},.016);
 check(wall.valid&&length(wall.velocity)==0,"sustained wall contact produces measured zero");
 wall.sample({.1,0,0},.016);for(int i=0;i<5;++i)wall.sample({.1,0,0},.016);
 check(wall.valid&&length(wall.velocity)>0,"ground observation recovers after leaving contact");
 for(int hz:{30,60,120}){
  AirMomentum state;Vec3 output{};state.grounded({3,8,-4},true);
  Vec3 displacement{};
  for(int i=0;i<hz;++i){check(state.airborne({3,0,-4},1./hz,output),"grounded takeoff is retained");displacement=displacement+output*(1./hz);}
  check(length(displacement-Vec3{3,0,-4})<1e-8,"frame independent one-second horizontal travel without input");
  check(output.y==0&&length(output)==5,"no vertical or diagonal boost");
  // Reexpressing the same world vector for camera yaw must not rotate travel.
  for(double yaw:{0.,.7,1.5707963267948966,3.141592653589793}){
   double c=std::cos(yaw),s=std::sin(yaw),right=output.x*c+output.z*s,forward=output.x*s-output.z*c;
   Vec3 world{right*c+forward*s,0,right*s-forward*c};
   check(length(world-output)<1e-8,"camera yaw cannot rotate takeoff momentum");
  }
  for(int i=0;i<hz/5;++i)state.airborne({},1./hz,output);
  check(length(output)==0,"blocked native movement stops carried momentum");
  for(int i=0;i<hz/5;++i)state.airborne({3,0,-4},1./hz,output);
  check(length(output)==0,"clearing a wall cannot restore cancelled momentum");
  state.grounded({1,0,0},true);check(!state.active,"landing ends airborne override");
  state.airborne({1,0,0},1./hz,output);check(length(output-Vec3{1,0,0})<1e-8,"next takeoff uses current ground speed");
  state.reset();check(!state.airborne({},1./hz,output),"load/menu reset cannot resurrect old momentum");
 }
 AirMomentum stationary;Vec3 output{};stationary.grounded({},true);check(stationary.airborne({},.016,output)&&length(output)==0,"stationary jump cannot gain speed");
 AirMomentum slide;slide.grounded({4,0,4},true);slide.airborne({},.016,output);
 for(int i=0;i<5;++i)slide.airborne({2,0,0},.016,output);
 check(length(output-Vec3{2,0,0})<1e-8,"collision slide uses achieved tangent without restoring blocked component");
 check(!slide.airborne({},.5,output)&&!slide.active,"invalid time discards airborne carry");
 std::puts("Air momentum: takeoff, frame rate, yaw, collision, landing and lifecycle regressions passed");
}
