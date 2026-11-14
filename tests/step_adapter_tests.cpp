#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/body_runtime.cpp"
#include <cassert>
#include <cmath>
#include <iostream>
namespace {
fpa::world_ground_query::Status queryStatus=fpa::world_ground_query::Status::hit;
}
namespace fpa::world_ground_query {
bool configure() noexcept{return true;}
bool cast(void*,const float* start,const float*,Hit& output,Status* status) {
 if(status)*status=queryStatus;if(queryStatus!=Status::hit)return false;
 output={};output.point[0]=start[0];output.point[1]=start[1];output.normal[2]=1;output.layer=1;output.supportId=123;return true;
}
}
int main() {
 using namespace fpa;using namespace fpa::runtime;
 for(unsigned fps:{30u,60u,120u}) {
  GroundContinuity continuity{};double dt=1./fps;
  assert(!continuity.update(false,false,0,dt,false));
  assert(continuity.update(true,false,0,dt,false));
  assert(continuity.update(false,false,.45,dt,false));
  assert(continuity.update(true,false,0,dt,false));
  assert(!continuity.update(false,true,.2,dt,false));
  assert(continuity.update(true,false,0,dt,false));
  for(unsigned frame=0;frame<fps;++frame) {
   bool supported=continuity.update(false,false,-.15,dt,false);
   if((frame+1)*dt>.060001)assert(!supported);
  }
  assert(continuity.update(true,false,0,dt,false));
  assert(!continuity.update(false,false,-2.,dt,false));
 }
 // Unreachable targets must be corrected before solving, with bend remaining.
 for(Vec3 target:{Vec3{1.3,-2.,0},Vec3{0,2,1.},Vec3{0,.8,0},Vec3{.2,.02,.3}}) {
  Vec3 hip{0,.8,0};auto bounded=reachableFoot(hip,target,.43,.44);
  auto result=solveTwoBone({hip,bounded,{0,.4,-.5},.43,.44});
  assert(length(result.end-bounded)<1e-6);
  assert(length(bounded-hip)<=.87*.97+1e-9);
  assert(length(bounded-hip)>=.015-1e-9);
 }

 continuousGaitEnabled=false;worldQueriesAvailable=true;proceduralStepsEnabled=true;feetEnabled=true;
 ActorRuntime runtime;Object nodes[6]{};
 for(unsigned fps:{30u,60u,120u}) {
  ActorRuntime::LegRelease release{};
  auto authored=rotationExp({-.2,.05,0});release.previous[0]=rotationExp({.6,0,.1});
  auto first=ActorRuntime::releaseRotation(release,0,authored,1./fps,true);
  assert(length(rotationVector(first*inverse(release.previous[0])))<1e-9);
  Quat previous=first;
  for(unsigned frame=0;frame<fps;++frame) {
   auto next=ActorRuntime::releaseRotation(release,0,authored,1./fps,false);
   assert(length(rotationVector(next*inverse(previous)))<.4);
   previous=next;
  }
  assert(length(rotationVector(previous*inverse(authored)))<1e-9);
 }
 runtime.footBasisIdentity[0]=1;runtime.footHeading[0]=0;
 auto pole=runtime.proceduralKneePole(0,{},1.2);
 Vec3 expectedPole=Vec3{std::sin(.75),0,-std::cos(.75)}*.4+Vec3{std::cos(.75),0,std::sin(.75)}*(-.05)+Vec3{0,-.3,0};
 assert(length(pole-expectedPole)<1e-10);
 runtime.stepOutput.swing[0]=true;runtime.stepOutput.progress[0]=.5;
 runtime.startHeading[0]=3.1;runtime.swingHeading[0]=-3.1;
 assert(std::abs(runtime.plannedFootHeading(0)-3.141592653589793)<1e-10);
 runtime.stepOutput={};runtime.footBasisIdentity[0]=0;
 int thighs[]={0,3},calves[]={1,4},feetIndices[]={2,5};
 for(int side=0;side<2;++side)for(int part=0;part<3;++part) {
  int index=side*3+part;nodes[index].world.scale=1;
  nodes[index].world.rotation={{{1,0,0},{0,1,0},{0,0,1}}};
  setPosition(nodes[index].world,{side? .1:-.1,1.045-.5*part,0});
  runtime.saved[index]={&nodes[index],nodes[index].world,nodes[index].world,-1};
 }
 runtime.planSteps({}, {},{0,0,-1},{1,0,0},0,0,.01,true,false,0,thighs,calves,feetIndices);
 assert(runtime.stepState.initialized);
 auto& state=runtime.stepState;state.blend=1;state.moving=true;state.firstStep=false;
 state.swinging=0;state.duration=.4;state.elapsed=.12;state.start=state.anchors[0];
 state.landing=state.start+Vec3{0,0,-.8};state.lift=.08;state.projected=true;
 state.previousVelocity={0,0,-2};state.nominal=state.anchors;
 runtime.stepOutput=step::evaluate(state);runtime.hadSwing[0]=true;
 runtime.startHeading[0]=.1;runtime.swingHeading[0]=.7;
 runtime.startSlope[0]=swing({0,1,0},{.1,.994987437,0});
 runtime.stepGround[0].normal={0,.979795897,.2};
 const double dt=1./60;
 auto oldOutput=runtime.stepOutput;runtime.stepOutput.progress[0]=(state.elapsed+dt)/state.duration;
 Quat expected=runtime.plannedFootRotation(0);runtime.stepOutput=oldOutput;
 runtime.planSteps({0,0,-1.7*dt},{0,0,-1.7},{0,0,-1},{1,0,0},.9,0,dt,true,false,3,thighs,calves,feetIndices);
 assert(runtime.stepOutput.retargeted&&runtime.stepOutput.progress[0]==0);
 Quat actual=runtime.plannedFootRotation(0);
 assert(length(rotationVector(actual*inverse(expected)))<1e-6);
 auto frozenState=runtime.stepState;auto frozenOutput=runtime.stepOutput;
 Quat frozenRotation=runtime.plannedFootRotation(0);auto stepCount=runtime.plannedSteps;
 queryStatus=world_ground_query::Status::busy;
 for(int i=0;i<5;++i) {
  runtime.planSteps({0,0,-.04},{0,0,-1.5},{0,0,-1},{1,0,0},1.,0,.01,true,false,3,thighs,calves,feetIndices);
  assert(runtime.stepState.initialized&&runtime.stepState.elapsed==frozenState.elapsed);
  assert(length(runtime.stepOutput.targets[0]-frozenOutput.targets[0])<1e-12);
  assert(length(rotationVector(runtime.plannedFootRotation(0)*inverse(frozenRotation)))<1e-9);
  assert(runtime.plannedSteps==stepCount);
 }
 assert(runtime.stepBusySeconds<=.05&&runtime.stepBusyHolds==5);
 runtime.planSteps({0,0,-.04},{0,0,-1.5},{0,0,-1},{1,0,0},1.,0,.01,true,false,3,thighs,calves,feetIndices);
 assert(!runtime.stepState.initialized&&!runtime.stepOutput.active&&runtime.stepBusySeconds==0);
 queryStatus=world_ground_query::Status::hit;
 auto resetCount=runtime.stepResets;
 for(int i=0;i<21;++i)
  runtime.planSteps({}, {},{0,0,-1},{1,0,0},0,0,.01,true,false,0,thighs,calves,feetIndices);
 assert(runtime.stepResets==resetCount);
 runtime.planSteps({}, {},{0,0,-1},{1,0,0},0,0,.01,true,false,0,thighs,calves,feetIndices);
 assert(runtime.stepState.initialized);
 queryStatus=world_ground_query::Status::miss;auto held=runtime.stepBusyHolds;
 runtime.planSteps({}, {},{0,0,-1},{1,0,0},0,0,.01,true,false,0,thighs,calves,feetIndices);
 assert(!runtime.stepState.initialized&&runtime.stepBusyHolds==held);
 // Production mode never substitutes native walking for missed terrain rays.
 continuousGaitEnabled=true;runtime.stepState={};runtime.stepRetrySeconds=0;
 queryStatus=world_ground_query::Status::miss;
 for(unsigned frame=0;frame<180;++frame) {
  runtime.planSteps({0,0,-frame*.01},{0,0,-1},{0,0,-1},{1,0,0},0,0,.01,true,false,3,thighs,calves,feetIndices);
  assert(runtime.stepState.initialized);
  if(frame>20)assert(runtime.stepOutput.weights[0]>.999&&runtime.stepOutput.weights[1]>.999);
  assert(!runtime.stepGround[0].hit&&!runtime.stepGround[1].hit);
 }
 continuousGaitEnabled=false;
 // Exercise the actual hierarchical release pass, not just its interpolation.
 runtime.count=6;
 for(int side=0;side<2;++side)for(int part=0;part<3;++part) {
  int index=side*3+part;runtime.saved[index].parent=part?index-1:-1;
 }
 runtime.transform(0,rotationExp({.4,0,0}));
 runtime.stepOutput.weights[0]=1;
 runtime.smoothPlannerRelease(.016,true,0,thighs,calves,feetIndices);
 auto prior=rotation(nodes[0].world.rotation);
 for(unsigned j=0;j<runtime.count;++j)nodes[j].world=runtime.saved[j].base;
 runtime.stepOutput={};++runtime.stepResets;
 runtime.smoothPlannerRelease(.016,true,0,thighs,calves,feetIndices);
 assert(length(rotationVector(rotation(nodes[0].world.rotation)*inverse(prior)))<1e-6);
 assert(std::abs(length(position(nodes[1].world)-position(nodes[0].world))-.5)<1e-6);
 assert(std::abs(length(position(nodes[2].world)-position(nodes[1].world))-.5)<1e-6);
 assert(!runtime.stepOutput.active&&runtime.stepOutput.weights[0]==0);
 runtime.smoothPlannerRelease(.016,false,0,thighs,calves,feetIndices);
 assert(!runtime.legRelease[0].valid);
 wchar_t tempDirectory[MAX_PATH]{};
 assert(GetTempPathW(MAX_PATH,tempDirectory));
 assert(GetTempFileNameW(tempDirectory,L"fpa",0,motionTracePath));
 runtime.owner.isPlayer=true;motionTraceEnabled=true;
 nodes[2].parent=&nodes[1];nodes[5].parent=&nodes[4];
 runtime.weaponAiming=true;runtime.stepState.duration=.4;
 runtime.traceMotion(1.,.016,3,{}, {},feetIndices);
 FILE* trace=nullptr;assert(!_wfopen_s(&trace,motionTracePath,L"r"));
 char header[4096]{},row[4096]{};
 assert(fgets(header,sizeof(header),trace)&&fgets(row,sizeof(row),trace));
 assert(std::count(header,header+strlen(header),',')==std::count(row,row+strlen(row),','));
 assert(strstr(header,"l_reach_clamp,r_reach_clamp,ground_grace"));
 assert(strstr(header,"aiming,step_duration")&&strstr(header,"reset_reason,l_knee_x"));
 assert(strstr(row,",1,0.400000,"));
 fclose(trace);_wremove(motionTracePath);motionTraceEnabled=false;
 std::cout<<"native step adapter tests passed\n";
}
