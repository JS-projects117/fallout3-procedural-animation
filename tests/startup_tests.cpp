#include "fpa/startup.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>

using namespace fpa;
namespace {
void check(bool ok,const char* name){if(!ok){std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1);}}
void idle(StartupState& s,double dt){for(int n=0;n<5;++n)startup(s,{0,0,dt});}
}
int main() {
    for(int fps:{30,60,144}) {
        double dt=1./fps;StartupState s{};idle(s,dt);
        auto rest=startup(s,{0,0,dt});check(rest.poseWeight==0&&rest.captureRest,"settled rest allows reference capture");
        for(int n=0;n<fps*2;++n) {
            auto blocked=startup(s,{0,4,dt});
            check(blocked.poseWeight==0&&!blocked.captureRest,"blocked intent never builds a full swing");
        }
        check(s.elapsed==0&&s.travel==0,"blocked wall time does not pre-fill the startup ramp");
        double elapsed=0,previous=0;
        for(int n=0;n<fps;++n) {
            auto out=startup(s,{4,4,dt});elapsed+=dt;
            check(out.poseWeight>=previous&&out.poseWeight<=1,"startup monotonic and bounded");
            if(n==0)check(out.poseWeight<.02,"first step has near-zero slope rather than a full-speed swing");
            if(elapsed<.3-1e-8)check(out.poseWeight<1,"full amplitude cannot precede minimum start time");
            previous=out.poseWeight;
        }
        check(s.phase==StartupPhase::moving&&s.weight==1,"startup completes during achieved movement");
        // Direction changes are represented by speed alone, so cannot restart.
        for(int direction=0;direction<8;++direction) {
            auto out=startup(s,{4,4,dt});check(out.poseWeight==1&&!out.starting,"all directional changes retain established locomotion amplitude");
        }
        auto before=s;auto pause=startup(s,{0,0,0});
        check(pause.poseWeight==before.weight&&s.phase==before.phase&&s.elapsed==before.elapsed,"zero dt freezes envelope and phase");
        for(int n=0;n<fps/12;++n)startup(s,{1,0,dt});
        check(s.phase==StartupPhase::stopping&&s.weight>0&&s.weight<1,"stop smoothly decreases pose amplitude");
        double weight=s.weight;
        auto retap=startup(s,{0,4,dt});
        check(retap.starting&&retap.poseWeight==weight,"retap at zero actual speed preserves interrupted stop weight");
        retap=startup(s,{.1,4,dt});
        check(retap.poseWeight==weight,"retap cannot jump amplitude before speed is achieved");
        for(int n=0;n<fps;++n)startup(s,{4,4,dt});check(s.weight==1,"retap reaches full amplitude again");
        for(int n=0;n<fps;++n)startup(s,{0,0,dt});check(s.weight==0&&s.phase==StartupPhase::idle,"stop fully settles");
        // A slow sneak also starts smoothly; fixed 12cm travel would take too long.
        for(int n=0;n<fps;++n)startup(s,{.2,.2,dt});check(s.weight==1,"slow movement uses scaled travel requirement");
        for(int n=0;n<fps;++n)startup(s,{0,.2,dt});check(s.weight==0,"blocking established movement fades amplitude out");
        auto airborne=startup(s,{2,2,dt,false});check(airborne.poseWeight==1&&!airborne.starting&&!s.initialized,"airborne bypass cannot attenuate jump animation");
        auto loadedMoving=startup(s,{3,3,dt,true,true});check(loadedMoving.poseWeight==1,"reset already moving avoids inventing a rest pose");
        auto resetRest=startup(s,{0,0,0,true,true});check(resetRest.poseWeight==0&&resetRest.captureRest,"reset at rest clears history even when paused");
        for(int n=0;n<fps;++n)startup(s,{3.88,4,dt});
        check(s.phase==StartupPhase::moving&&s.weight==1,"97 percent achieved speed settles despite physics sampling mismatch");
        startup(s,{0,0,0,true,true});
        for(int n=0;n<fps;++n)startup(s,{2,4,dt});
        check(s.phase==StartupPhase::starting&&s.weight<=.5000001,"half achieved speed remains amplitude gated");
    }
    StartupState invalid{};idle(invalid,.016);
    auto bad=startup(invalid,{std::numeric_limits<double>::quiet_NaN(),2,.016});
    check(bad.poseWeight==1&&!invalid.initialized,"invalid speed bypasses and resets");
    auto hitch=startup(invalid,{0,2,.5});check(hitch.poseWeight==1&&!invalid.initialized,"large hitch bypasses stale envelope");
    std::puts("Startup amplitude envelope, blocked intent, retap, direction and frame-rate tests passed");
}
