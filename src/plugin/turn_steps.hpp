#pragma once
#include "fpa/step_planner.hpp"
#include <algorithm>
#include <cmath>

namespace fpa {
struct TurnSteps {
    step::State planner{};
    step::Output steps{};
    Vec3 previous{}, velocity{};
    double time{-1}, heading{}, rate{}, unsupportedTime{}, weight{};
    int lastSupport{-1};
    unsigned session{};

    void update(unsigned id,double now,Vec3 root,double yaw,bool grounded,unsigned contacts,
                const Vec3* pose,const double* reach) {
        const double dt=now-time;
        if (!grounded || session!=id || time<0 || dt<0 || dt>.15 || length(root-previous)>1.5) {
            *this={}; session=id; time=now; heading=yaw; previous=root; return;
        }
        if (dt==0) return;
        const Vec3 delta=root-previous;
        const double blend=-std::expm1(-dt*12.);
        velocity=velocity+(Vec3{delta.x/dt,0,delta.z/dt}-velocity)*blend;
        rate+=(std::abs(std::remainder(yaw-heading,6.283185307179586))/dt-rate)*blend;
        previous=root; heading=yaw; time=now;
        const double speed=length(velocity);
        const bool circling=speed>1.6 && rate>1.0;
        const int support=contacts==1?0:contacts==2?1:-1;
        if (!circling || (support>=0 && support!=lastSupport)) unsupportedTime=0.;
        else unsupportedTime+=dt;
        if (support>=0) lastSupport=support;
        const bool recover=circling && unsupportedTime>.42;
        weight+=((recover?1.:0.)-weight)*-std::expm1(-dt*(recover?12.:9.));
        if (!recover && weight<.005) {weight=0.;planner={};steps={};return;}
        step::Input in{};
        in.continuous=true; in.root=root; in.right={std::cos(yaw),0,std::sin(yaw)};
        in.forward={std::sin(yaw),0,-std::cos(yaw)};
        in.dt=std::min(dt,.1); in.turnRate=rate;
        // Limit cadence predictions at sprint speed; the anchors still use the real world position.
        in.velocity=velocity*std::min(1.,7.4*std::min(reach[0],reach[1])/std::max(speed,.001));
        for(int side=0;side<2;++side){
            const int hip=side?13:5;
            in.feet[side]=pose[hip+2];in.feet[side].y=root.y+.07;
            in.legLength[side]=reach[side];in.hipHeight[side]=pose[hip].y-root.y-.07;
        }
        steps=step::update(planner,in);
    }
    void apply(Vec3* pose,bool* stance) const {
        if(!steps.active || weight<=0.)return;
        for(int side=0;side<2;++side){
            const int ankle=side?15:7;
            const auto delta=(steps.targets[side]-pose[ankle])*(weight*steps.weights[side]);
            pose[ankle]=pose[ankle]+delta;pose[ankle+1]=pose[ankle+1]+delta;
            if(weight*steps.weights[side]>.5)stance[side]=!steps.swing[side];
        }
    }
};
}
