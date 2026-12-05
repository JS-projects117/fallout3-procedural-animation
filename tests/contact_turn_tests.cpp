#include "../src/plugin/contact_lock.hpp"
#include <cstdio>
#include <cstdlib>
using namespace fpa;
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
void poseAt(Vec3* pose,double yaw){
 const Quat q{std::cos(yaw*.5),0,std::sin(yaw*.5),0};
 for(int side=0;side<2;side++){const int h=side?13:5;const double x=side?.13:-.13;
  pose[h]=rotate(q,{x,.9,0});pose[h+1]=rotate(q,{x,.45,-.03});pose[h+2]=rotate(q,{x,0,0});pose[h+3]=rotate(q,{x,0,-.12});}
}
int main(){
 for(int hz:{30,60,120})for(double speed:{-6.,6.}){
  contact::State state{};Vec3 pose[21]{};bool stance[2];double reach[2]={.95,.95};const double dt=1./hz;
  poseAt(pose,0);stance[0]=stance[1]=true;contact::apply(state,pose,stance,reach,dt,true);
  check(state.feet[0].planted&&state.feet[1].planted,"quiet feet start planted");
  for(int i=1;i<=hz*3;i++){
   poseAt(pose,i*dt*speed);stance[0]=stance[1]=true;contact::apply(state,pose,stance,reach,dt,false);
   const Vec3 centre=(pose[5]+pose[13])*.5;Vec3 lateral=pose[13]-pose[5];lateral=lateral*(1/length(lateral));
   for(int side=0;side<2;side++){int ankle=side?15:7;check(!state.feet[side].planted,"rapid spin releases both contact locks");check(finite(pose[ankle]),"turn remains finite");check((side?1.:-1.)*dot(pose[ankle]-centre,lateral)>.025,"turning foot stays on anatomical side");}
  }
  for(int i=0;i<hz;i++){poseAt(pose,3*speed);stance[0]=stance[1]=true;contact::apply(state,pose,stance,reach,dt,false);}
  check(state.feet[0].planted&&state.feet[1].planted,"idle feet can replant after spin without waiting for clip swing");
 }
 contact::State state{};Vec3 pose[21]{};bool stance[2]={true,true};double reach[2]={.95,.95};
 poseAt(pose,0);contact::apply(state,pose,stance,reach,1./60,true);const Vec3 anchor=pose[7];
 for(int i=1;i<30;i++){poseAt(pose,0);pose[7].z+=.01;stance[0]=stance[1]=true;contact::apply(state,pose,stance,reach,1./60,false);check(length(pose[7]-anchor)<1e-8,"small straight stance motion retains world anchor");}
 bool released=false;for(int i=1;i<60;i++){poseAt(pose,i*.015);stance[0]=stance[1]=true;contact::apply(state,pose,stance,reach,1./60,false);released|=state.feet[0].released;}
 check(released,"slow accumulated heading change releases before excessive twist");
 contact::State duplicate{};poseAt(pose,0);duplicate.feet[0].initialized=true;duplicate.feet[0].released=true;duplicate.feet[0].recovering=true;duplicate.feet[0].recoveryTime=1;duplicate.feet[0].output=pose[7];stance[0]=true;stance[1]=false;contact::apply(duplicate,pose,stance,reach,0,false);check(duplicate.feet[0].released&&!duplicate.feet[0].planted,"duplicate-time scene pass cannot replant");
 puts("Contact turn release, spin side limits, settled replant and quiet contact regressions passed");
}
