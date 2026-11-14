#include "fpa/gait.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

using namespace fpa;
namespace {
constexpr double pi=3.14159265358979323846;
void check(bool ok,const char* name){if(!ok){std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1);}}
GaitInput sample(Vec3 ankle,double dt,Vec3 actorVelocity={}) {
    GaitInput i{};i.ankle=ankle;i.toe=ankle+Vec3{0,-.03,-.12};
    i.ground={true,{ankle.x,0,ankle.z},{0,1,0},1};i.actorVelocity=actorVelocity;i.dt=dt;i.hasToe=true;
    return i;
}
void stand(GaitState& s,double dt,Vec3 ankle={0,.045,0},double seconds=.3) {
    for(int n=0;n<int(std::ceil(seconds/dt));++n)gait(s,sample(ankle,dt));
}
void trace(int fps,double speed,double supportSeconds,double flightSeconds,double stride,bool backward) {
    double dt=1./fps,sign=backward?1.:-1.;GaitState s{};Vec3 anchor{0,.045,0};
    Vec3 actorVelocity{0,0,sign*speed};stand(s,dt,anchor);
    check(s.phase==GaitPhase::support,"trace begins in established support");
    unsigned toeOffSeen=0,swingSeen=0,landingSeen=0;
    for(int cycle=0;cycle<4;++cycle) {
        for(int n=0;n<int(std::ceil(supportSeconds/dt));++n) {
            auto out=gait(s,sample(anchor,dt,actorVelocity));
            check(out.stance&&out.phase==GaitPhase::support,"support remains stable independent of cycle duration");
        }
        Vec3 toe=anchor+Vec3{0,-.03,sign*.12};
        int liftFrames=int(std::ceil(.08/dt));
        for(int n=1;n<=liftFrames;++n) {
            double t=double(n)/liftFrames;
            auto i=sample(anchor+Vec3{0,.06*t,0},dt,actorVelocity);i.toe=toe;
            auto out=gait(s,i);
            if(out.phase==GaitPhase::toeOff){++toeOffSeen;check(!out.stance,"heel lift releases ankle anchor while toe stays down");}
        }
        int flightFrames=int(std::ceil(flightSeconds/dt));
        for(int n=1;n<=flightFrames;++n) {
            double t=double(n)/flightFrames;
            Vec3 ankle=anchor+Vec3{0,.06*(1-t)+.16*std::sin(pi*t),sign*stride*t};
            auto out=gait(s,sample(ankle,dt,actorVelocity));
            if(out.phase==GaitPhase::swing)++swingSeen;
            if(out.phase==GaitPhase::landing)++landingSeen;
            if(t>.2&&t<.8)check(!out.stance,"mid-swing never receives a static ankle lock");
            check(out.contactWeight>=0&&out.contactWeight<=1,"trace contact hint bounded");
        }
        anchor.z+=sign*stride;
        for(int n=0;n<int(std::ceil(.12/dt));++n) {
            auto out=gait(s,sample(anchor,dt,actorVelocity));
            if(out.phase==GaitPhase::landing)++landingSeen;
        }
        check(s.phase==GaitPhase::support,"stationary landing reacquires support promptly");
    }
    check(toeOffSeen>0&&swingSeen>0&&landingSeen>0,"observed walk/run/limp trace exercises all physical phases");
}
}
int main() {
    for(int fps:{30,60,144}) {
        double dt=1./fps;
        trace(fps,1.8,.30,.36,.62,false); // walking
        trace(fps,4.5,.15,.25,.95,false); // running
        trace(fps,1.2,.35,.38,.4,true);   // backwards
        trace(fps,.8,.65,.48,.32,false); // long asymmetric support / limp
        GaitState s{};stand(s,dt);
        check(s.contactWeight>.99,"standing develops full confidence");
        auto saved=s;auto pause=sample({2,1,0},0);auto paused=gait(s,pause);
        check(paused.stance&&s.previousAnkle.x==saved.previousAnkle.x&&s.contactWeight==saved.contactWeight,"paused sample neither releases nor moves history");
        auto missing=sample({0,.045,0},dt);missing.ground.hit=false;
        check(!gait(s,missing).stance&&s.phase==GaitPhase::swing,"lost ground releases support");
        stand(s,dt);auto kick=sample({.4,.6,-.2},dt);kick.eligible=false;
        auto kicked=gait(s,kick);check(kicked.phase==GaitPhase::unknown&&!kicked.stance&&kicked.contactWeight==0,"action-excluded kick cannot masquerade as a plant");
        stand(s,dt);auto teleport=gait(s,sample({20,.045,0},dt));
        check(teleport.phase==GaitPhase::unknown&&!s.initialized,"teleport discards foot history");
        stand(s,dt,{20,.045,0});check(s.phase==GaitPhase::support,"new location can establish a fresh support");
        auto airborne=sample({20,1,0},dt);airborne.grounded=false;
        check(gait(s,airborne).phase==GaitPhase::swing&&!s.initialized,"airborne state releases without retaining a stale anchor");
        // A .5m/s authored world slide during a slow root-driven walk is plausible
        // support evidence; the old fixed .35m/s acquisition rule rejected it.
        s={};double x=0;
        for(int n=0;n<fps/2;++n){x+=.5*dt;gait(s,sample({x,.045,0},dt,{2,0,0}));}
        check(s.phase==GaitPhase::support,"modest actor-aware threshold tolerates authored root-motion slide");
        for(int n=0;n<int(std::ceil(.15/dt));++n){x+=2.5*dt;gait(s,sample({x,.045,0},dt,{2,0,0}));}
        check(s.phase!=GaitPhase::support,"sustained fast foot motion still releases");
        // Standing/blocked actor has no artificial maximum support duration.
        s={};stand(s,dt,{0,.045,0},3.0);check(s.phase==GaitPhase::support,"blocked standing does not force a fabricated step");
        auto step=sample({0,.165,0},dt);step.ground.point.y=.12;
        for(int n=0;n<int(std::ceil(.2/dt));++n)gait(s,step);
        check(s.phase==GaitPhase::support,"raised step uses relative support plane rather than absolute foot height");
        // Two independently observed feet can be in different phases indefinitely.
        GaitState other{};stand(other,dt);
        auto swing=sample({0,.4,0},dt);gait(s,swing);
        check(!gait(s,swing).stance&&gait(other,sample({0,.045,0},dt)).stance,"one foot swinging does not release or schedule the other foot");
    }
    GaitState slope{};double dt=1./60;Vec3 normal{.6,.8,0};
    for(int n=0;n<30;++n) {
        auto i=sample(normal*.045,dt);i.ground.point={};i.ground.normal=normal;
        i.toe=Vec3{0,0,-.12}+normal*.015;gait(slope,i);
    }
    check(slope.phase==GaitPhase::support,"support plane handles a traversable slope");
    auto steep=sample({0,.045,0},dt);steep.ground.normal={.9,.2,0};
    check(gait(slope,steep).phase==GaitPhase::unknown,"unwalkable slope is not trusted");
    auto invalid=sample({0,.045,0},dt);invalid.ankle.x=std::numeric_limits<double>::quiet_NaN();
    check(gait(slope,invalid).phase==GaitPhase::unknown&&!slope.initialized,"invalid pose fails closed");
    GaitState noToe{};for(int n=0;n<30;++n){auto i=sample({0,.045,0},dt);i.hasToe=false;gait(noToe,i);}
    check(noToe.phase==GaitPhase::support,"optional toe absence does not disable standing contact");
    auto reset=sample({0,.045,0},0);reset.reset=true;
    check(gait(noToe,reset).phase==GaitPhase::unknown&&!noToe.initialized,"reset clears even at zero dt");
    std::puts("Observed gait phases: walk/run/back/limp, heel lift, slope/steps, pause/reset and independent feet passed");
}
