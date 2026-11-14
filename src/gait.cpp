#include "fpa/gait.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
namespace {
bool valid(double v){return std::isfinite(v);}
GaitOutput output(const GaitState& s) {
    return {s.phase,s.phase==GaitPhase::support,s.contactWeight,s.horizontalSpeed,s.verticalSpeed};
}
void phase(GaitState& s,GaitPhase next) {
    if(s.phase==next)return;
    s.phase=next;s.stableTime=0;s.releaseTime=0;
}
void weight(GaitState& s,double target,double dt) {
    double maximum=dt/(target>s.contactWeight?.06:.07);
    s.contactWeight+=std::clamp(target-s.contactWeight,-maximum,maximum);
    s.contactWeight=std::clamp(s.contactWeight,0.,1.);
}
bool configValid(const GaitConfig& c) {
    return valid(c.soleHeight)&&c.soleHeight>=0&&c.soleHeight<=.3
        &&valid(c.toeClearance)&&c.toeClearance>=0&&c.toeClearance<=.2
        &&valid(c.enterHeight)&&c.enterHeight>0&&c.enterHeight<=.25
        &&valid(c.exitHeight)&&c.exitHeight>c.enterHeight&&c.exitHeight<=.5
        &&valid(c.minUpDot)&&c.minUpDot>=0&&c.minUpDot<=1
        &&valid(c.acquireSeconds)&&c.acquireSeconds>0&&c.acquireSeconds<=.2
        &&valid(c.releaseSeconds)&&c.releaseSeconds>0&&c.releaseSeconds<=.2;
}
}
GaitOutput gait(GaitState& s,const GaitInput& i,const GaitConfig& c) {
    if(i.reset||!i.eligible||!finite(i.ankle)||(i.hasToe&&!finite(i.toe))
        ||!finite(i.actorVelocity)||!valid(i.dt)||i.dt<0||i.dt>.1||!configValid(c)
        ||!valid(s.contactWeight)||s.contactWeight<0||s.contactWeight>1
        ||!valid(s.horizontalSpeed)||!valid(s.verticalSpeed)||!valid(s.toeVerticalSpeed)
        ||!valid(s.stableTime)||!valid(s.releaseTime)||!valid(s.supportHeight)
        ||(s.initialized&&(!finite(s.previousAnkle)||(s.hadToe&&!finite(s.previousToe))))) {
        s={};return {};
    }
    if(!i.grounded){s={};s.phase=GaitPhase::swing;return output(s);}
    if(i.dt==0)return output(s);
    Vec3 normal{0,1,0};bool hit=i.ground.hit;
    if(hit) {
        double norm=length(i.ground.normal);
        if(!finite(i.ground.point)||!finite(i.ground.normal)||!valid(norm)||norm<1e-5){s={};return {};}
        normal=i.ground.normal*(1/norm);
        if(normal.y<c.minUpDot){s={};return {};}
    }
    double height=hit?dot(i.ankle-i.ground.point,normal)-c.soleHeight:1.;
    double toeHeight=hit&&i.hasToe?dot(i.toe-i.ground.point,normal)-c.toeClearance:1.;
    double actorSpeed=std::sqrt(i.actorVelocity.x*i.actorVelocity.x+i.actorVelocity.z*i.actorVelocity.z);
    if(!valid(actorSpeed)){s={};return {};}
    double enterSpeed=.45+.08*std::min(actorSpeed,5.);
    double leaveSpeed=enterSpeed+.4+.05*std::min(actorSpeed,5.);
    if(!s.initialized) {
        s={};s.initialized=true;s.hadToe=i.hasToe;s.previousAnkle=i.ankle;s.previousToe=i.toe;
        s.phase=hit&&height<c.enterHeight&&height>=-.07?GaitPhase::landing:GaitPhase::swing;
        return output(s);
    }
    Vec3 displacement=i.ankle-s.previousAnkle;
    // A fresh sample must follow a teleport, rather than dividing it into a
    // plausible stance velocity. Normal foot swings stay below this bound.
    if(length(displacement)>.75+actorSpeed*i.dt){s={};return {};}
    Vec3 velocity=displacement*(1/i.dt);
    double rawHorizontal=std::sqrt(velocity.x*velocity.x+velocity.z*velocity.z);
    double rawVertical=velocity.y;
    double toeVertical=i.hasToe&&s.hadToe?(i.toe.y-s.previousToe.y)/i.dt:0.;
    double alpha=1-std::exp(-i.dt/.02);
    s.horizontalSpeed+=(rawHorizontal-s.horizontalSpeed)*alpha;
    s.verticalSpeed+=(rawVertical-s.verticalSpeed)*alpha;
    s.toeVerticalSpeed+=(toeVertical-s.toeVerticalSpeed)*alpha;
    s.previousAnkle=i.ankle;s.previousToe=i.toe;s.hadToe=i.hasToe;
    if(!hit) {
        phase(s,GaitPhase::swing);weight(s,0,i.dt);return output(s);
    }
    bool near=height<c.enterHeight&&height>=-.07;
    bool toeNear=i.hasToe&&toeHeight>=-.05&&toeHeight<.045;
    bool heelRising=height>s.supportHeight+.025&&rawVertical>.12;
    if(s.phase==GaitPhase::support) {
        if(toeNear&&heelRising)phase(s,GaitPhase::toeOff);
        else if(height>c.exitHeight||height<-.12||(rawVertical>.7&&height>.055))phase(s,GaitPhase::swing);
        else {
            bool departing=s.horizontalSpeed>leaveSpeed||std::abs(s.verticalSpeed)>.75;
            s.releaseTime=departing?s.releaseTime+i.dt:0.;
            if(s.releaseTime>=c.releaseSeconds)phase(s,GaitPhase::swing);
        }
    } else if(s.phase==GaitPhase::toeOff) {
        if(!toeNear||height>c.exitHeight)phase(s,GaitPhase::swing);
        else if(height<s.supportHeight+.015&&rawVertical<=.12)phase(s,GaitPhase::landing);
    } else {
        bool approaching=near&&rawVertical<=.25;
        if(approaching)phase(s,GaitPhase::landing);else phase(s,GaitPhase::swing);
        // The raw sample prevents a filtered falling velocity from unnecessarily
        // delaying acquisition after an actual collision has stopped the foot.
        bool stable=approaching&&s.horizontalSpeed<enterSpeed&&std::abs(rawVertical)<.4;
        s.stableTime=stable?s.stableTime+i.dt:0.;
        if(s.stableTime>=c.acquireSeconds) {
            phase(s,GaitPhase::support);s.supportHeight=height;
        }
    }
    double quality=0;
    if(s.phase==GaitPhase::support)
        quality=std::clamp(1-std::max(0.,s.horizontalSpeed-enterSpeed)/(leaveSpeed-enterSpeed),.35,1.);
    else if(s.phase==GaitPhase::landing)quality=.15;
    weight(s,quality,i.dt);
    return output(s);
}
} // namespace fpa
