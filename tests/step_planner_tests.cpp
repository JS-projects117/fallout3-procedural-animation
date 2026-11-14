#include "fpa/step_planner.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
using namespace fpa::step;
namespace {
void check(bool pass,const char* text){if(!pass){std::fprintf(stderr,"FAILED: %s\n",text);std::exit(1);}}
Input input(double dt) {Input i{};i.dt=dt;i.feet={Vec3{-.12,.045,0},Vec3{.12,.045,0}};return i;}
unsigned trace(unsigned fps,Vec3 velocity) {
    State s{};auto i=input(1./fps);update(s,i);unsigned starts=0;int previous=-1;
    Vec3 last[2]={i.feet[0],i.feet[1]};
    for(unsigned n=0;n<fps*4;++n) {
        i.velocity=velocity;i.root=i.root+velocity*i.dt;
        auto out=update(s,i);
        check(!(out.swing[0]&&out.swing[1]),"always retain one support foot");
        for(unsigned k=0;k<2;++k) {
            check(finite(out.targets[k])&&out.weights[k]>=0&&out.weights[k]<=1,"bounded finite outputs");
            double footSpeed=length(out.targets[k]-last[k])/i.dt;
            if(footSpeed>=std::max(3.,5.2*length(velocity)))std::fprintf(stderr,"trajectory fps%u frame%u rootSpeed%.3f foot%u footSpeed%.3f progress%.3f duration%.3f carry%.3f\n",fps,n,length(velocity),k,footSpeed,out.progress[k],s.duration,s.carry);
            check(footSpeed<std::max(3.,5.2*length(velocity)),"foot trajectory bounded across starts and landings");
            last[k]=out.targets[k];
        }
        if(s.swinging>=0&&previous!=s.swinging)++starts;
        previous=s.swinging;
    }
    check(starts>=5,"sustained travel produces alternating steps");
    i.velocity={};
    for(unsigned n=0;n<fps*3;++n)update(s,i);
    check(s.swinging<0,"stop finishes settling steps");
    check(length(Vec3{s.anchors[0].x-s.nominal[0].x,0,s.anchors[0].z-s.nominal[0].z})<.04,"left foot settles beneath stationary root");
    check(length(Vec3{s.anchors[1].x-s.nominal[1].x,0,s.anchors[1].z-s.nominal[1].z})<.04,"right foot settles beneath stationary root");
    return starts;
}
}
int main() {
    for(unsigned fps:{30u,60u,120u}) {
        State turning{};auto motion=input(1./fps);update(turning,motion);
        for(unsigned n=0;n<fps;++n)update(turning,motion);
        motion.forward={1,0,0};motion.right={0,0,1};motion.turnRate=8;
        auto twisted=update(turning,motion);
        check(twisted.weights[0]==0&&twisted.weights[1]==0,"ninety-degree snap turn releases old foot orientation before knee twist");
        motion.turnRate=0;
        for(unsigned n=0;n<fps*3;++n)update(turning,motion);
        auto settled=evaluate(turning);
        check(settled.weights[0]>.99&&settled.weights[1]>.99&&turning.swinging<0,"turn replant recovers both feet and settles without endless marching");
        State uphill{};motion=input(1./fps);motion.aiming=true;
        motion.velocity={0,0,1.5}; // steady travel; acceleration has separate start-ramp coverage
        motion.feet[0].x=-.4;motion.feet[1].x=.4;
        motion.groundValid={true,true};motion.groundPoints={Vec3{-.12,.045,0},Vec3{.12,.045,0}};
        motion.groundNormals={Vec3{0,1,-.25},Vec3{0,1,-.25}};
        update(uphill,motion);
        check(std::abs(uphill.width[0])<=.16*.9&&std::abs(uphill.width[1])<=.16*.9,"wide native pose cannot seed an exaggerated procedural stance");
        unsigned starts=0;int previous=-1;
        for(unsigned n=0;n<fps*4;++n) {
            motion.velocity={0,0,1.5};motion.root=motion.root+motion.velocity*motion.dt;motion.root.y=.25*motion.root.z;
            auto out=update(uphill,motion);
            if(uphill.swinging>=0&&uphill.swinging!=previous) {
                ++starts;
                check(uphill.lift<=.055*.9+1e-9,"aimed backward uphill gait keeps modest foot lift");
                if(starts>2)check(uphill.duration>=.39,"settled aimed backward uphill gait avoids rapid corrective stepping");
                auto predicted=uphill.nominal[unsigned(uphill.swinging)]+motion.velocity*uphill.duration;
                check(length(Vec3{uphill.landing.x-predicted.x,0,uphill.landing.z-predicted.z})<=.32*.9+1e-9,"cautious landing lead stays compact relative to moving root");
            }
            for(unsigned foot=0;foot<2;++foot)check(finite(out.targets[foot]),"uphill targets remain finite");
            previous=uphill.swinging;
        }
        check(starts>=7&&starts<=11,"four-second backward aimed climb has deliberate cadence");
    }
    for(double duration:{.14,.23,.40}) {
        State lift{};auto motion=input(1./120);update(lift,motion);
        lift.blend=1;lift.swinging=0;lift.duration=duration;
        lift.start=lift.landing=motion.feet[0];lift.lift=.09;
        auto position=[&](double time) {auto state=lift;state.elapsed=time;return evaluate(state).targets[0].y;};
        const double h=duration*1e-5;
        const double floor=motion.feet[0].y;
        check(std::abs(position(duration*.5)-floor-.09)<1e-12,"smooth lift preserves requested apex height");
        for(double boundary:{0.,duration}) {
            const double direction=boundary==0?1.:-1.;
            double p0=position(boundary),p1=position(boundary+direction*h),p2=position(boundary+direction*2*h);
            check(std::abs(p0-floor)<1e-12,"lift meets support without a position jump");
            check(std::abs((p1-p0)/h)<1e-6,"lift joins stationary support with zero velocity");
            check(std::abs((p2-2*p1+p0)/(h*h))<.04,"lift joins stationary support with zero acceleration");
        }
        for(unsigned n=0;n<=100;++n) {
            double height=position(duration*n/100.)-floor;
            check(height>=-1e-12&&height<=.09+1e-12,"smooth lift stays above support within requested clearance");
        }
    }
    for(Vec3 velocity:{Vec3{0,0,-1},Vec3{0,0,1},Vec3{1,0,0},Vec3{-.7,0,-.7},Vec3{0,0,-3},Vec3{0,0,-4},Vec3{0,0,4},Vec3{4,0,0}}) {
        unsigned minimum=1000,maximum=0;
        for(unsigned fps:{30u,60u,120u}) {auto count=trace(fps,velocity);minimum=std::min(minimum,count);maximum=std::max(maximum,count);}
        check(maximum-minimum<=3,"frame rates produce comparable cadence");
        if(length(velocity)>=3)check(minimum>=11&&maximum<=21,"four seconds running uses deliberate cadence rather than eight-Hz shuffle");
        if(length(velocity)<=1.01)check(maximum<=13,"walking cadence stays below three-and-quarter steps per second");
    }
    for(unsigned fps:{30u,60u,120u}) {
        State run{};auto motion=input(1./fps);update(run,motion);
        unsigned steadySamples=0,fullySupported=0;bool worldStrideBeyondOldCap=false;
        for(unsigned n=0;n<fps*5;++n) {
            motion.velocity={0,0,-4};motion.root=motion.root+motion.velocity*motion.dt;
            auto output=update(run,motion);
            if(run.swinging>=0&&run.elapsed==0) {
                unsigned foot=unsigned(run.swinging);
                auto predicted=run.nominal[foot]+motion.velocity*run.duration;
                check(length(Vec3{run.landing.x-predicted.x,0,run.landing.z-predicted.z})<=.55*motion.legLength[foot]+1e-8,"touchdown lead bounded relative to predicted hip");
                worldStrideBeyondOldCap=worldStrideBeyondOldCap||length(run.landing-run.start)>1.4*motion.legLength[foot];
            }
            if(n>fps)for(unsigned foot=0;foot<2;++foot) {
                ++steadySamples;if(output.weights[foot]>.999)++fullySupported;
                check(length(Vec3{output.targets[foot].x-run.nominal[foot].x,0,output.targets[foot].z-run.nominal[foot].z})<.85*motion.legLength[foot],"steady running trajectory stays reachable relative to moving root");
            }
        }
        check(worldStrideBeyondOldCap,"moving root permits longer world stride without leg stretch");
        check(fullySupported>.80*steadySamples,"steady run retains procedural influence instead of hiding cadence failure through reach fades");
    }
    for(double acceleration:{10.,30.})for(unsigned fps:{30u,60u,120u}) {
        State ramp{};auto motion=input(1./fps);update(ramp,motion);
        int firstFoot=-1;bool firstFinished=false;double worstFirstReach=0,leastFirstWeight=1;
        for(unsigned n=0;n<fps*3;++n) {
            double time=(n+1)*motion.dt;
            double speed=time<1.5?std::min(4.,acceleration*time):std::max(0.,4.-18*(time-1.5));
            motion.velocity={0,0,-speed};motion.root=motion.root+motion.velocity*motion.dt;
            auto output=update(ramp,motion);
            if(firstFoot<0&&ramp.swinging>=0)firstFoot=ramp.swinging;
            if(firstFoot>=0&&!firstFinished) {
                unsigned foot=unsigned(firstFoot);
                worstFirstReach=std::max(worstFirstReach,length(Vec3{output.targets[foot].x-ramp.nominal[foot].x,0,output.targets[foot].z-ramp.nominal[foot].z}));
                if(ramp.blend>=1)leastFirstWeight=std::min(leastFirstWeight,output.weights[foot]);
                firstFinished=ramp.swinging!=firstFoot;
            }
        }
        std::printf("start ramp %.0f fps%u: first reach %.3f L, least weight %.3f\n",acceleration,fps,worstFirstReach/.9,leastFirstWeight);
        check(firstFinished,"accelerated start completes first swing");
        check(worstFirstReach<.85*.9,"accelerated first-step endpoint remains within current-root reach");
        check(leastFirstWeight>.25,"accelerated first step retains meaningful procedural influence");
        if(ramp.swinging>=0)std::fprintf(stderr,"brake fps%u accel%.0f swing%d elapsed%.3f duration%.3f anchorz%.3f %.3f rootz%.3f landingz%.3f\n",fps,acceleration,ramp.swinging,ramp.elapsed,ramp.duration,ramp.anchors[0].z,ramp.anchors[1].z,motion.root.z,ramp.landing.z);
        check(ramp.swinging<0,"braking finishes its final settling steps");
    }
    {
        State braking{};auto motion=input(1./120);update(braking,motion);
        for(unsigned n=0;n<120;++n){motion.velocity={0,0,-2};motion.root=motion.root+motion.velocity*motion.dt;update(braking,motion);}
        while(braking.swinging<0||braking.elapsed/braking.duration<.3) {
            motion.root=motion.root+motion.velocity*motion.dt;update(braking,motion);
        }
        State expected=braking;double advanced=expected.elapsed+motion.dt+expected.carry;expected.elapsed=advanced;
        unsigned foot=unsigned(expected.swinging);
        auto centre=evaluate(expected).targets[foot];
        constexpr double epsilon=1e-5;
        expected.elapsed=advanced-epsilon;auto before=evaluate(expected).targets[foot];
        expected.elapsed=advanced+epsilon;auto after=evaluate(expected).targets[foot];
        Vec3 velocity=(after-before)*(1/(2*epsilon));
        Vec3 acceleration=(after+before-centre*2)*(1/(epsilon*epsilon));
        motion.velocity={0,0,-1.85};motion.root=motion.root+motion.velocity*motion.dt;
        auto revised=update(braking,motion);
        check(revised.retargeted&&revised.progress[foot]==0,"braking exposes new projection interval explicitly");
        check(length(revised.targets[foot]-centre)<1e-10,"braking retarget position is continuous at actual advanced phase");
        check(length(braking.startVelocity-velocity)<1e-6,"braking retarget preserves analytic foot velocity");
        check(length(braking.startAcceleration-acceleration)<1e-4,"braking retarget preserves analytic foot acceleration including lift arc");
        auto contact=revised.landingTargets[foot];contact.y+=.04;
        check(projectLanding(braking,foot,contact),"retargeted path accepts new terrain endpoint");
        check(length(braking.startVelocity-velocity)<1e-6&&length(braking.startAcceleration-acceleration)<1e-4,"terrain projection preserves remainder boundary derivatives");
        motion.root=motion.root+motion.velocity*motion.dt;
        check(!update(braking,motion).retargeted,"retarget signal lasts one positive-dt update");
    }
    for(double phase:{.55,.7,.78,.82}) {
        State descending{};auto motion=input(.005);update(descending,motion);
        descending.blend=1;descending.swinging=0;descending.duration=.30;
        descending.elapsed=phase*.30;descending.lift=.09;
        descending.start={-.12,.045,0};descending.landing={-.12,.045,-.7};
        descending.previousVelocity={0,0,-2};motion.velocity={0,0,-1.9};
        auto revised=update(descending,motion);
        check(revised.retargeted,"descending swing braking is retargeted");
        auto ground=revised.landingTargets[0];ground.y=.045;
        check(projectLanding(descending,0,ground),"descending brake retains known floor");
        for(unsigned n=0;n<=200;++n) {
            auto sample=descending;sample.elapsed=sample.duration*n/200.;
            check(evaluate(sample).targets[0].y>=.045-1e-8,"braking descent never penetrates flat support plane");
        }
    }
    {
        // A continuous 16.7-degree hill rises more than the residual step-height
        // limit across a moving actor's predicted stride. Predict the plane,
        // then reserve the unchanged residual guard for actual discontinuities.
        State slope{},noPlane{};auto terrain=input(1./60);
        terrain.velocity={0,0,-2};terrain.groundPoints=terrain.feet;
        terrain.groundNormals={Vec3{0,1,.3},Vec3{0,1,.3}};
        terrain.groundValid={true,true};
        update(slope,terrain);auto plain=terrain;plain.groundValid={false,false};update(noPlane,plain);
        while(slope.swinging<0) {
            terrain.root=terrain.root+terrain.velocity*terrain.dt;terrain.root.y=-.3*terrain.root.z;
            plain=terrain;plain.groundValid={false,false};update(noPlane,plain);update(slope,terrain);
        }
        unsigned foot=unsigned(slope.swinging);auto output=evaluate(slope);
        Vec3 contact=output.landingTargets[foot];contact.y=.045-.3*contact.z;
        check(std::abs(contact.y-output.landingTargets[foot].y)<1e-10,"verified support plane predicts uphill touchdown height");
        check(std::abs(contact.y-noPlane.landing.y)>.25*terrain.legLength[foot],"continuous hill exceeds old current-floor prediction tolerance");
        check(!projectLanding(noPlane,foot,contact),"disabled support-plane prediction preserves conservative old behavior");
        auto cliff=slope;Vec3 cliffContact=contact;cliffContact.y+=.26*terrain.legLength[foot];
        check(!projectLanding(cliff,foot,cliffContact),"cliff beyond predicted plane still fails unchanged residual guard");
        check(projectLanding(slope,foot,contact),"legitimate continuous hill projects without widening residual threshold");
        for(unsigned n=0;n<5;++n){terrain.root=terrain.root+terrain.velocity*terrain.dt;terrain.root.y=-.3*terrain.root.z;update(slope,terrain);}
        terrain.velocity={0,0,-1.7};terrain.root=terrain.root+terrain.velocity*terrain.dt;terrain.root.y=-.3*terrain.root.z;
        auto braking=update(slope,terrain);
        check(braking.retargeted,"uphill braking requests a new endpoint");
        contact=braking.landingTargets[foot];contact.y=.045-.3*contact.z;
        check(std::abs(contact.y-braking.landingTargets[foot].y)<1e-10&&projectLanding(slope,foot,contact),"braking uses the same verified support plane");
        for(unsigned n=0;n<=200;++n) {
            auto sample=slope;sample.elapsed=sample.duration*n/200.;
            auto target=evaluate(sample).targets[foot];
            check(target.y>=.045-.3*target.z-1e-8,"braking trajectory clears continuous uphill support plane");
        }
    }
    State s{};auto i=input(1./60);update(s,i);
    for(unsigned n=0;n<120;++n)update(s,i);
    check(s.swinging<0,"blocked stationary actor never marches in place");
    i.turnRate=1;
    unsigned turns=0;int previous=-1;
    for(unsigned n=0;n<180;++n) {
        double yaw=(n+1)*i.dt;i.right={std::cos(yaw),0,std::sin(yaw)};i.forward={std::sin(yaw),0,-std::cos(yaw)};
        update(s,i);if(s.swinging>=0&&previous!=s.swinging)++turns;previous=s.swinging;
    }
    check(turns>=2,"turn-in-place replants observed rotated stance");
    for(unsigned fps:{30u,60u,120u}) {
        State reverse{};auto motion=input(1./fps);update(reverse,motion);
        for(unsigned n=0;n<fps*3;++n) {
            motion.velocity=n<fps?Vec3{0,0,-2}:n<fps*2?Vec3{0,0,2}:Vec3{2,0,0};
            motion.root=motion.root+motion.velocity*motion.dt;
            auto output=update(reverse,motion);
            check(!(output.swing[0]&&output.swing[1]),"reversal never lifts both feet");
            for(unsigned foot=0;foot<2;++foot) {
                check(finite(output.targets[foot]),"reversal remains finite");
                if(output.weights[foot]>.999999)
                    check(length(Vec3{output.targets[foot].x-reverse.nominal[foot].x,0,output.targets[foot].z-reverse.nominal[foot].z})<=.65*motion.legLength[foot]+1e-6,"full influence remains inside conservative leg envelope");
            }
        }
    }
    {
        State irregular{};auto motion=input(.1);update(irregular,motion);
        for(unsigned n=0;n<150;++n) {
            motion.dt=n%3==0?.1:n%3==1?.017:.035;
            motion.velocity=n%20<10?Vec3{2,0,0}:Vec3{-2,0,0};
            motion.root=motion.root+motion.velocity*motion.dt;
            auto output=update(irregular,motion);
            for(unsigned foot=0;foot<2;++foot) {
                double reach=length(Vec3{output.targets[foot].x-irregular.nominal[foot].x,0,output.targets[foot].z-irregular.nominal[foot].z});
                if(output.weights[foot]>.999999)check(reach<=.65*motion.legLength[foot]+1e-6,"final target reach determines weights after long irregular update");
            }
        }
    }
    s={};i=input(1./60);update(s,i);i.velocity={0,0,-1};
    for(unsigned n=0;n<60&&s.swinging<0;++n){i.root=i.root+i.velocity*i.dt;update(s,i);}
    check(s.swinging>=0&&s.elapsed==0,"first step starts at zero phase");
    unsigned foot=unsigned(s.swinging);auto before=evaluate(s);Vec3 ground=s.landing;ground.y+=.1;
    check(projectLanding(s,foot,ground),"early bounded terrain projection accepted");
    check(length(evaluate(s).targets[foot]-before.targets[foot])<1e-12,"projected landing does not pop liftoff");
    check(!projectLanding(s,foot,ground),"committed terrain endpoint does not drift");
    i.velocity={};
    while(s.swinging==int(foot)) {
        auto output=update(s,i);
        if(output.retargeted) {
            auto positionBefore=output.targets[foot];
            auto projected=output.landingTargets[foot];projected.y=ground.y;
            check(projectLanding(s,foot,projected),"braking explicitly requests fresh terrain projection");
            check(length(evaluate(s).targets[foot]-positionBefore)<1e-12,"braking terrain projection preserves current swing position");
        }
    }
    check(std::abs(s.anchors[foot].y-ground.y)<1e-12,"terrain projection persists into support anchor");
    auto hold=evaluate(s);i.dt=0;auto paused=update(s,i);
    check(length(paused.targets[0]-hold.targets[0])==0,"duplicate pass freezes phase");
    i.grounded=false;check(!update(s,i).active&&!s.initialized,"airborne yields fully to native motion");
    i=input(.2);check(!update(s,i).active,"hitch yields native");
    i=input(1./60);update(s,i);i.root.x=100;check(!update(s,i).active,"teleport resets weights");
    i.velocity.x=std::numeric_limits<double>::quiet_NaN();check(!update(s,i).active,"invalid input clears planner");
    for(unsigned fps:{30u,60u,120u}) {
        State continuous{};auto motion=input(1./fps);motion.continuous=true;motion.hipHeight={.86,.86};
        update(continuous,motion);
        for(unsigned frame=0;frame<fps*6;++frame) {
            double yaw=frame<fps?0.:frame<fps*3?1.57:-1.57;
            motion.forward={std::sin(yaw),0,-std::cos(yaw)};
            motion.right={std::cos(yaw),0,std::sin(yaw)};
            motion.velocity=frame<fps*3?Vec3{0,0,-1.5}:Vec3{0,-.6,1.};
            motion.root=motion.root+motion.velocity*motion.dt;
            auto output=update(continuous,motion);
            for(unsigned foot=0;foot<2;++foot) {
                check(finite(output.targets[foot]),"continuous turn/reversal has finite targets");
                check(output.targets[foot].y>=continuous.nominal[foot].y-.180001,
                    "descending terrain cannot retain distant stale floor anchors");
                check(output.targets[foot].y<=continuous.nominal[foot].y+.180001+continuous.lift,
                    "stale elevated support cannot lift target away from current floor");
                if(frame>fps)check(output.weights[foot]>.999,"continuous gait never yields to native walk on turns or reach limits");
                if(frame%20==0) {
                    auto frozen=motion;frozen.dt=0;auto held=update(continuous,frozen);
                    check(length(held.targets[foot]-output.targets[foot])<1e-10,
                        "zero-time render passes preserve continuous foot trajectory");
                    check(held.weights[foot]==output.weights[foot],"zero-time passes preserve ownership");
                }
                auto delta=output.targets[foot]-continuous.nominal[foot];delta.y=0;
                check(length(delta)<=continuous.horizontalReach[foot]+1e-8,"continuous targets respect measured hip-height reach");
                check(continuous.horizontalReach[foot]<.4*motion.legLength[foot],"upright hips constrain stride before final IK clamp");
            }
        }
    }
    std::puts("step planner tests passed");
}
