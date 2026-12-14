#include "../src/plugin/contact_lock.hpp"
#include "../src/plugin/turn_response.hpp"
#include "../src/plugin/turn_steps.hpp"
#include <fstream>
#include <cstdio>
#include <cstdlib>
using namespace fpa;
void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
void poseAt(Vec3* pose,double yaw){
 const Quat q{std::cos(yaw*.5),0,std::sin(yaw*.5),0};
 for(int side=0;side<2;side++){const int h=side?13:5;const double x=side?.13:-.13;
  pose[h]=rotate(q,{x,.9,0});pose[h+1]=rotate(q,{x,.45,-.03});pose[h+2]=rotate(q,{x,0,0});pose[h+3]=rotate(q,{x,0,-.12});}
}
// Optional replay rows: time, session, root xyz, yaw, observed contacts, then
// requested hip/ankle/toe positions and measured leg length for each side.
int main(int argc,char** argv){
 if(argc==2){
  std::ifstream rows(argv[1]);check(bool(rows),"open replay");
  TurnSteps turn;double t,yaw,reach[2];unsigned id,mask;Vec3 root{},pose[21]{};
  unsigned active=0,changes=0;int last=-1;
  while(rows>>t>>id>>root.x>>root.y>>root.z>>yaw>>mask){
   for(int side=0;side<2;++side){int hip=side?13:5;
    for(int j:{hip,hip+2,hip+3})rows>>pose[j].x>>pose[j].y>>pose[j].z;
    rows>>reach[side];
   }
   check(bool(rows),"complete replay row");
   turn.update(id,t,root,yaw,true,mask,pose,reach);
   if(turn.weight>.8 && turn.steps.active){
    bool stance[2]={bool(mask&1),bool(mask&2)};turn.apply(pose,stance);
    int side=stance[0]&&!stance[1]?0:stance[1]&&!stance[0]?1:-1;
    if(side>=0){if(last>=0 && side!=last)++changes;last=side;}
    ++active;
   }else last=-1;
  }
  std::printf("recovery samples=%u alternating support transfers=%u\n",active,changes);
  return active && changes>1 ? 0 : 1;
 }
 for(int hz:{30,60,120})for(int scenario:{0,1,2,3}){
  TurnSteps turn;Vec3 root{},pose[21]{};double reach[]={.94,.94};int previous=-1,switches=0;
  for(int i=0;i<hz*4;++i){
   double dt=1./hz,t=i*dt,yaw=scenario==1?0.:t*3.;
   if(scenario!=2)root=root+Vec3{std::sin(yaw),0,-std::cos(yaw)}*(5.8*dt);
   poseAt(pose,-yaw);for(auto& joint:pose)joint=joint+root;
   unsigned mask=scenario==3?(int(t*5)%2?1u:2u):1u;
   turn.update(1,t,root,yaw,true,mask,pose,reach);
   bool stance[]={bool(mask&1),bool(mask&2)};turn.apply(pose,stance);
   if(scenario==0 && t>1.){
    check(turn.weight>.9 && stance[0]!=stance[1],"moving turn has one support foot");
    int side=stance[0]?0:1;if(previous>=0&&previous!=side)++switches;previous=side;
   } else if(scenario!=0)check(turn.weight==0,"straight travel, pivot and healthy curved gait retain source");
  }
  if(scenario==0)check(switches>=5,"stalled curved gait alternates support repeatedly");
  turn.update(1,4.,root,0,false,1,pose,reach);check(turn.weight==0,"airborne releases turn recovery");
 }

 for (int hz : {30,60,120}) {
  for (double rate : {-6., .4, 6.}) {
   TurnResponse response;
   for (int i=0; i<=hz; ++i)
    response.update(1, double(i)/hz, std::remainder(rate*i/hz, 6.283185307179586));
   const double expected = std::abs(rate)<1.5 ? 0. : std::copysign(.1575,rate);
   check(std::abs(response.lead-expected)<.001,"fast turns compensate in either direction through yaw wrap");
   for(int i=1;i<=hz/2;++i) response.update(1,1.+double(i)/hz,rate);
   check(std::abs(response.lead)<.001,"stopping returns to the original pose");
   check(response.update(2,0.,0.)==0,"session reset discards turn history");
  }
 }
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
