#include "fpa/startup.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
namespace {
constexpr double startSeconds=.30,stopSeconds=.18;
constexpr double intentThreshold=.08,restThreshold=.025,resumeThreshold=.06;
bool finite(double v){return std::isfinite(v);}
double ease(double x){x=std::clamp(x,0.,1.);return x*x*x*(10+x*(-15+6*x));}
StartupOutput output(const StartupState& s,const StartupInput& i) {
    return {std::clamp(s.weight,0.,1.),s.phase==StartupPhase::starting,
        s.phase==StartupPhase::stopping,s.phase==StartupPhase::idle
        &&i.intendedSpeed<=intentThreshold&&i.measuredSpeed<=restThreshold};
}
void enter(StartupState& s,StartupPhase phase) {
    s.phase=phase;s.fromWeight=s.weight;s.elapsed=0;s.travel=0;s.blockedTime=0;
}
}
StartupOutput startup(StartupState& s,const StartupInput& i) {
    if(!finite(i.measuredSpeed)||i.measuredSpeed<0||!finite(i.intendedSpeed)||i.intendedSpeed<0
        ||!finite(i.dt)||i.dt<0||i.dt>.1||!finite(s.weight)||s.weight<0||s.weight>1
        ||!finite(s.fromWeight)||!finite(s.elapsed)||!finite(s.travel)||!finite(s.blockedTime)
        ||!i.grounded) {s={};return {};}
    const bool wants=i.intendedSpeed>intentThreshold;
    if(i.reset||!s.initialized) {
        s={};s.initialized=true;s.hadIntent=wants;
        if(i.measuredSpeed>resumeThreshold) {s.phase=StartupPhase::moving;s.weight=1;}
        return output(s,i);
    }
    if(i.dt==0)return output(s,i);
    double ratio=std::clamp(i.measuredSpeed/std::max(i.intendedSpeed,.15),0.,1.);
    bool moving=i.measuredSpeed>restThreshold;
    bool blocked=wants&&(!moving||ratio<.12);
    s.blockedTime=blocked?s.blockedTime+i.dt:0;
    switch(s.phase) {
    case StartupPhase::idle:
        if(wants)enter(s,StartupPhase::starting);
        break;
    case StartupPhase::starting:
        if(!wants)enter(s,StartupPhase::stopping);
        else if(s.blockedTime>=.10&&s.weight>.01)enter(s,StartupPhase::stopping);
        break;
    case StartupPhase::moving:
        if(!wants||s.blockedTime>=.10)enter(s,StartupPhase::stopping);
        break;
    case StartupPhase::stopping:
        if(wants&&(!s.hadIntent||(i.measuredSpeed>resumeThreshold&&ratio>=.12)))
            enter(s,StartupPhase::starting);
        break;
    }
    if(s.phase==StartupPhase::starting) {
        if(moving&&ratio>=.12) {
            s.elapsed+=i.dt;s.travel+=i.measuredSpeed*i.dt;
            const double travelRequired=std::clamp(i.intendedSpeed*.06,.015,.12);
            double progress=std::min({s.elapsed/startSeconds,s.travel/travelRequired,ratio});
            // A changing desired speed cannot rewind a start mid-stride. Sustained
            // blockage fades through the stopping state instead of snapping back.
            s.weight=std::max(s.weight,s.fromWeight+(1-s.fromWeight)*ease(progress));
            // Collision projection and sampled actor velocity rarely equal the
            // requested speed exactly. Treat a settled 95% as achieved, while
            // retaining the ratio gate for genuinely constrained movement.
            if(s.elapsed>=startSeconds&&s.travel>=travelRequired&&ratio>=.95)
                {s.weight=1;s.phase=StartupPhase::moving;}
        }
    } else if(s.phase==StartupPhase::stopping) {
        s.elapsed+=i.dt;s.weight=s.fromWeight*(1-ease(s.elapsed/stopSeconds));
        if(s.elapsed>=stopSeconds){s.weight=0;s.phase=StartupPhase::idle;}
    }
    s.hadIntent=wants;
    return output(s,i);
}
} // namespace fpa
