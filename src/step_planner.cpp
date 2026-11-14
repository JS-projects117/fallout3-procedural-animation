#include "fpa/step_planner.hpp"
#include <algorithm>
#include <cmath>
namespace fpa::step {
namespace {
Vec3 horizontal(Vec3 v){return {v.x,0,v.z};}
double ease(double x){x=std::clamp(x,0.,1.);return x*x*x*(10+x*(-15+6*x));}
Vec3 onSupportPlane(Vec3 target,const Input& i,unsigned foot) {
    if(!i.groundValid[foot]||!finite(i.groundPoints[foot])||!finite(i.groundNormals[foot]))return target;
    Vec3 normal=i.groundNormals[foot];double magnitude=length(normal);
    if(!std::isfinite(magnitude)||magnitude<1e-6)return target;
    normal=normal*(1/magnitude);
    if(normal.y<.65)return target;
    const Vec3 point=i.groundPoints[foot];
    double predicted=point.y-(normal.x*(target.x-point.x)+normal.z*(target.z-point.z))/normal.y;
    // Prediction is allowed to follow a continuous slope, but not an arbitrary
    // distant or malformed plane. The ray still validates the actual endpoint
    // against the unchanged residual step-height bound.
    if(std::isfinite(predicted)&&std::abs(predicted-target.y)<=1.5*i.legLength[foot])target.y=predicted;
    return target;
}
struct Motion {Vec3 position{},velocity{},acceleration{};};
Motion sample(const State& s,double t) {
    const double t2=t*t,t3=t2*t,t4=t3*t,t5=t4*t;
    const double q=ease(t),qd=30*t2-60*t3+30*t4,qdd=60*t-180*t2+120*t3;
    const double h=t-6*t3+8*t4-3*t5,hd=1-18*t2+32*t3-15*t4,hdd=-36*t+96*t2-60*t3;
    const double a=.5*t2-1.5*t3+1.5*t4-.5*t5,ad=t-4.5*t2+6*t3-2.5*t4,add=1-9*t+18*t2-10*t3;
    const double d=s.duration;
    Vec3 delta=s.landing-s.start;
    Motion out{s.start+delta*q+s.startVelocity*(d*h)+s.startAcceleration*(d*d*a),
        delta*(qd/d)+s.startVelocity*hd+s.startAcceleration*(d*ad),
        delta*(qdd/(d*d))+s.startVelocity*(hdd/d)+s.startAcceleration*add};
    // Unit-height sextic bump: position, velocity and acceleration all join
    // stationary support at zero. A sine-squared lift has nonzero endpoint
    // acceleration, introducing a kick at every takeoff and touchdown.
    const double u=1-t;
    out.position.y+=s.lift*64*t3*u*u*u;
    out.velocity.y+=s.lift*192*t2*u*u*(1-2*t)/d;
    out.acceleration.y+=s.lift*384*t*u*(1-5*t+5*t2)/(d*d);
    return out;
}
bool valid(const Input& i) {
    if(!finite(i.root)||!finite(i.velocity)||!finite(i.forward)||!finite(i.right)
        ||!std::isfinite(i.dt)||i.dt<0||i.dt>.1||!std::isfinite(i.turnRate))return false;
    double f=length(horizontal(i.forward)),r=length(horizontal(i.right));
    if(f<.9||f>1.1||r<.9||r>1.1||std::abs(dot(i.forward,i.right))>.1)return false;
    for(unsigned k=0;k<2;++k)if(!finite(i.feet[k])||(i.continuous&&!std::isfinite(i.hipHeight[k]))||!std::isfinite(i.legLength[k])||i.legLength[k]<.25||i.legLength[k]>2.5)return false;
    return true;
}
}
Output evaluate(const State& s) {
    Output out{};if(!s.initialized)return out;
    out.targets=out.landingTargets=out.startTargets=s.anchors;
    out.active=s.blend>0;
    out.retargeted=s.retargeted;out.retargetFromProgress=s.retargetFromProgress;
    if(s.swinging>=0) {
        unsigned k=unsigned(s.swinging);double t=std::clamp(s.elapsed/s.duration,0.,1.);
        out.targets[k]=sample(s,t).position;
        out.landingTargets[k]=s.landing;out.startTargets[k]=s.start;
        out.progress[k]=t;out.swing[k]=true;
        out.phase[k]=t<.2?Phase::lift:t>.8?Phase::landing:Phase::swing;
    }
    for(unsigned k=0;k<2;++k) {
        double separation=length(horizontal(out.targets[k]-s.nominal[k]));
        double reachWeight=std::clamp((.85*s.legLength[k]-separation)/(.20*s.legLength[k]),0.,1.);
        double heading=s.supportYaw[k];
        if(s.swinging==int(k))heading=s.swingStartYaw+std::remainder(s.swingEndYaw-s.swingStartYaw,6.283185307179586)*ease(out.progress[k]);
        double twist=std::abs(std::remainder(s.facingYaw-heading,6.283185307179586));
        // A planted foot must yield before a fast body turn winds up the knee.
        // Replanting recovers ownership; do not rotate a locked contact in place.
        double twistWeight=std::clamp((1.05-twist)/.50,0.,1.);
        out.weights[k]=s.blend*reachWeight*twistWeight;
        if(s.continuous) {
            // Keep leg ownership. Limit the requested reach instead of blending
            // back to an unrelated authored walk when turning or overextended.
            Vec3 offset=horizontal(out.targets[k]-s.nominal[k]);
            double distance=length(offset),limit=s.horizontalReach[k];
            if(distance>limit)out.targets[k]=out.targets[k]-offset+offset*(limit/distance);
            // Old world-height anchors must not drag the hips down a slope.
            // Keep the visual estimate near the current controller floor.
            out.targets[k].y=std::clamp(out.targets[k].y,
                s.nominal[k].y-.18,s.nominal[k].y+.18+(out.swing[k]?s.lift:0.));
            out.weights[k]=s.blend;
        }
    }
    return out;
}
bool projectLanding(State& s,unsigned k,Vec3 contact) {
    if(!s.initialized||k>=2||s.swinging!=int(k)||s.projected||!finite(contact)
        ||s.elapsed/s.duration>.15||length(horizontal(contact-s.landing))>.02
        ||std::abs(contact.y-s.landing.y)>.25*s.legLength[k])return false;
    s.landing.y=contact.y;s.projected=true;return true;
}
Output update(State& s,const Input& i) {
    if(!valid(i)||!i.grounded||!i.eligible){s={};return {};}
    const double speed=length(horizontal(i.velocity));
    const double facing=std::atan2(i.forward.x,-i.forward.z);
    if(speed>7.5*std::min(i.legLength[0],i.legLength[1])){s={};return {};}
    if(i.reset||!s.initialized||length(i.root-s.previousRoot)>.75+speed*i.dt) {
        s={};s.continuous=i.continuous;s.initialized=true;s.anchors=i.feet;s.previousRoot=i.root;s.previousVelocity=i.velocity;s.legLength=i.legLength;
        s.facingYaw=facing;s.supportYaw={facing,facing};
        for(unsigned k=0;k<2;++k) {
            double side=k==0?-1.:1.;
            s.width[k]=side*std::clamp(std::abs(dot(i.feet[k]-i.root,i.right)),.07*i.legLength[k],.16*i.legLength[k]);
            s.height[k]=i.feet[k].y-i.root.y;
            if(s.continuous)s.height[k]=std::clamp(s.height[k],-.12,.12);
            s.nominal[k]=i.root+i.right*s.width[k]+Vec3{0,s.height[k],0};
            if(s.continuous) {
                double reach=.97*i.legLength[k];
                double vertical=std::max(0.,i.hipHeight[k]-.06);
                double available=std::sqrt(std::max(0.,reach*reach-vertical*vertical));
                s.horizontalReach[k]=std::clamp(available,.15*i.legLength[k],.45*i.legLength[k]);
            }
        }
        return evaluate(s);
    }
    if(i.dt==0)return evaluate(s);
    s.facingYaw=facing;
    // Predict only measured increases in travel speed. Braking and heading
    // changes must not invent acceleration along a newly selected direction.
    double speedDerivative=std::clamp((speed-length(horizontal(s.previousVelocity)))/i.dt,-30.,30.);
    double acceleration=std::max(0.,speedDerivative);
    s.previousVelocity=i.velocity;
    s.retargeted=false;s.retargetFromProgress=0;
    s.travel+=length(horizontal(i.root-s.previousRoot));s.previousRoot=i.root;
    s.blend=std::min(1.,s.blend+i.dt/.15);
    bool moving=speed>.06||std::abs(i.turnRate)>.18;
    if(moving&&!s.moving){s.firstStep=true;s.travel=0;}
    s.moving=moving;
    for(unsigned k=0;k<2;++k) {
        s.nominal[k]=i.root+i.right*s.width[k]+Vec3{0,s.height[k],0};
            if(s.continuous) {
                double reach=.97*i.legLength[k];
                double vertical=std::max(0.,i.hipHeight[k]-.06);
                double available=std::sqrt(std::max(0.,reach*reach-vertical*vertical));
                s.horizontalReach[k]=std::clamp(available,.15*i.legLength[k],.45*i.legLength[k]);
            }
    }
    if(s.swinging>=0) {
        double advanced=s.elapsed+i.dt+s.carry;s.carry=0;
        s.elapsed=std::min(s.duration,advanced);
        if(s.elapsed>=s.duration) {
            s.carry=std::max(0.,advanced-s.duration);
            unsigned k=unsigned(s.swinging);s.anchors[k]=s.landing;s.swinging=-1;
            s.supportYaw[k]=s.swingEndYaw;
            s.next=1-k;s.firstStep=false;s.travel=0;
        } else {
            double progress=s.elapsed/s.duration;
            if(!s.brakeAdjusted&&speedDerivative< -4&&progress<.85) {
                unsigned foot=unsigned(s.swinging);
                auto current=sample(s,progress);
                s.swingStartYaw+=std::remainder(s.swingEndYaw-s.swingStartYaw,6.283185307179586)*ease(progress);
                s.swingEndYaw=facing;
                double remaining=s.duration-s.elapsed;
                double stopTime=speed/(-speedDerivative);
                double horizon=std::min(remaining,stopTime);
                Vec3 direction=speed>.001?horizontal(i.velocity)*(1/speed):Vec3{};
                Vec3 landing=onSupportPlane(s.nominal[foot]+direction*(speed*horizon+.5*speedDerivative*horizon*horizon),i,foot);
                // Braking can cancel a predicted forward stride. Replace only
                // its remainder, preserving position, velocity AND acceleration.
                // Terrain projection uses the zero-derivative endpoint basis.
                s.start=current.position;s.startVelocity=current.velocity;s.startAcceleration=current.acceleration;
                // Do not stretch an almost-complete descending arc: preserving
                // its downward velocity over a longer interval would carry the
                // foot below support before the endpoint constraints recover it.
                s.landing=landing;s.duration=remaining;s.elapsed=0;s.carry=0;s.lift=0;
                s.projected=false;s.brakeAdjusted=true;s.retargeted=true;s.retargetFromProgress=progress;
            }
            return evaluate(s);
        }
    }
    double error[2]={length(horizontal(s.nominal[0]-s.anchors[0])),length(horizontal(s.nominal[1]-s.anchors[1]))};
    unsigned k=s.next;
    if(s.firstStep)k=error[1]>error[0]?1:0;
    else if(!moving&&error[k]<=.035*i.legLength[k])k=1-k;
    double threshold=(moving?.10:.035)*i.legLength[k];
    double yawError[2]={std::abs(std::remainder(facing-s.supportYaw[0],6.283185307179586)),std::abs(std::remainder(facing-s.supportYaw[1],6.283185307179586))};
    if(yawError[1-k]>yawError[k]+.1)k=1-k;
    bool start=error[k]>threshold||yawError[k]>.35;
    if(moving&&s.firstStep&&s.travel>.012)start=true;
    if(!start){s.carry=0;return evaluate(s);}
    s.swinging=int(k);s.start=s.anchors[k];s.projected=false;s.elapsed=0;
    s.swingStartYaw=s.supportYaw[k];s.swingEndYaw=facing;
    s.startVelocity={};s.startAcceleration={};s.brakeAdjusted=false;
    // Cadence is a step interval, not the time a native frame spends airborne.
    // Predict touchdown before adding support lead: a world-distance stride cap
    // incorrectly counts root travel as leg extension and forces fast shuffling.
    s.duration=speed<=2?std::clamp(.45-.05*speed,.35,.45)
        :std::clamp(.35-.065*(speed-2),.23,.35);
    const Vec3 velocity=horizontal(i.velocity);
    const Vec3 direction=speed>.001?velocity*(1/speed):Vec3{};
    bool uphill=false;
    for(unsigned foot=0;foot<2;++foot)if(i.groundValid[foot]&&finite(i.groundNormals[foot])&&i.groundNormals[foot].y>.65)
        uphill=uphill||-dot(horizontal(i.groundNormals[foot]),direction)/i.groundNormals[foot].y>.12;
    const bool cautious=i.aiming||dot(direction,i.forward)<-.25||uphill;
    if(cautious&&speed<=2.4)s.duration=std::max(s.duration,.40);
    if(s.firstStep&&acceleration>.5&&speed>.06) {
        // A rest-to-run ramp must put the first foot down before the root
        // outruns the other planted foot. This one shortened step is not the
        // steady running cadence. Solve v*T + .5*a*T*T <= support travel.
        unsigned support=1-k;
        double ahead=dot(horizontal(s.anchors[support]-s.nominal[support]),direction);
        double budget=std::max(.08,.55*i.legLength[support]+ahead);
        double supportTime=2*budget/(speed+std::sqrt(speed*speed+2*acceleration*budget));
        s.duration=std::min(s.duration,std::clamp(supportTime,.14,.28));
    }
    auto travelAt=[&](double duration,double fraction) {
        // A bounded velocity increment avoids extrapolating a brief measured
        // spike indefinitely. No force, mass or intended top speed is assumed.
        double increment=std::min(2.,acceleration*duration);
        return velocity*(duration*fraction)+direction*(.5*increment*duration*fraction*fraction);
    };
    auto landingAt=[&](double duration) {
        Vec3 terminal=velocity+direction*std::min(2.,acceleration*duration);
        Vec3 lead=terminal*(duration*(cautious?.28:(s.firstStep?.35:.5)));
        double size=length(lead),maximum=s.continuous
            ?std::min(.20*i.legLength[k],.65*s.horizontalReach[k])
            :(cautious?.32:.55)*i.legLength[k];
        if(size>maximum)lead=lead*(maximum/size);
        return onSupportPlane(s.nominal[k]+travelAt(duration,1)+lead,i,k);
    };
    // Check the whole eased trajectory against the moving nominal hip, not
    // against the takeoff root. Existing unreachable anchors cannot be repaired
    // by shortening a swing; actual-frame reach weights already yield those.
    const double initialReach=length(horizontal(s.start-s.nominal[k]));
    const double planningReach=s.continuous?s.horizontalReach[k]:.78*i.legLength[k];
    const double permittedReach=std::max(initialReach,planningReach);
    for(unsigned attempt=0;attempt<5&&speed>.06&&initialReach<planningReach;++attempt) {
        Vec3 candidate=landingAt(s.duration);double worst=0;
        for(unsigned sample=0;sample<=20;++sample) {
            double t=sample/20.;
            Vec3 foot=s.start+(candidate-s.start)*ease(t);
            Vec3 predicted=s.nominal[k]+travelAt(s.duration,t);
            worst=std::max(worst,length(horizontal(foot-predicted)));
        }
        if(worst<=permittedReach+.005||s.duration<=.18)break;
        s.duration=std::max(.18,s.duration*.9);
    }
    s.landing=landingAt(s.duration);
    double distance=length(horizontal(s.landing-s.start));
    // A long final settling step has no translating root to help carry it.
    // Bound its peak quintic velocity while retaining zero endpoint slopes.
    if(speed<=.06)s.duration=std::max(s.duration,1.875*distance/1.5);
    s.lift=std::clamp(distance*(cautious?.09:.15),.025*i.legLength[k],(cautious?.055:.10)*i.legLength[k]);
    return evaluate(s);
}
} // namespace fpa::step
