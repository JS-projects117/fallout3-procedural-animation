#include "fpa/adaptive_gait.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
using namespace fpa::adaptive;
void check(bool ok,const char* message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
Input sample(double dt) {
    Input i{};i.dt=dt;i.ankle={-.12,.045,0};i.toe={-.12,.015,-.12};i.hasToe=true;
    i.ground={true,{-.12,0,0},{0,1,0},1};i.anchorGround=i.ground;return i;
}
int main() {
    for(unsigned fps:{30u,60u,120u}) {
        State s{};auto i=sample(1./fps);
        for(unsigned n=0;n<fps;++n)update(s,i);
        check(s.locked&&s.supportWeight>.99,"stationary native stance acquires verified support");
        check(length(s.correction.value)<1e-10,"flat authored stance unchanged");
        auto original=update(s,i);i.yaw=1.4;
        auto turning=update(s,i);
        check(!turning.locked,"rapid turn releases anchor without locking knee to old heading");
        for(unsigned n=0;n<fps;++n)check(!update(s,i).locked,"same stance cannot repeatedly regrab after twist release");
        i.ankle.y=.25;i.toe.y=.22;
        for(unsigned n=0;n<fps/4;++n)update(s,i);
        i.ankle.y=.045;i.toe.y=.015;
        for(unsigned n=0;n<fps/2;++n)update(s,i);
        check(s.locked,"new native swing and landing permit reacquisition");
        // A raised surface adjusts pose gradually, not by replacing a gait.
        s={};i=sample(1./fps);i.ground.point.y=.12;i.anchorGround=i.ground;
        Vec3 previous{};
        for(unsigned n=0;n<fps;++n) {
            auto out=update(s,i);
            check(length(out.correction-previous)<=.8*i.dt+1e-9,"terrain correction speed stays bounded");
            check(std::abs(out.correction.x)<1e-10&&std::abs(out.correction.z)<1e-10,"terrain height cannot widen stance or invent stride");
            previous=out.correction;
        }
        check(std::abs(s.correction.value.y-.12)<.001,"verified raised terrain produces intended sole-height adjustment");
        i.ground.hit=false;i.anchorGround.hit=false;
        auto missing=update(s,i);
        check(!missing.locked&&length(missing.correction-previous)<=.8*i.dt+1e-9,"ray miss releases support with bounded correction decay");
        for(unsigned n=0;n<fps;++n)update(s,i);
        check(length(s.correction.value)<.001,"missing ground converges to unchanged native trajectory");
        auto paused=s;i.dt=0;auto frozen=update(s,i);
        check(length(frozen.correction-paused.correction.value)<1e-12,"duplicate render pass cannot advance correction");
        i.dt=1./fps;i.grounded=false;s.correction.value={0,.1,0};s.correction.velocity={};
        auto air=update(s,i);
        check(!air.locked&&air.supportWeight==0,"jump immediately releases support ownership");
        check(length(air.correction-Vec3{0,.1,0})<=.8*i.dt+1e-9,"airborne transition cannot pop retained correction");
        for(unsigned n=0;n<fps;++n)air=update(s,i);
        check(length(air.correction)<.001,"airborne offset converges to native pose");
        // Preserve complete authored swing paths at different tempos/directions.
        for(Vec3 velocity:{Vec3{0,0,-1.5},Vec3{0,0,1.5},Vec3{1.5,0,0}}) {
            s={};i=sample(1./fps);i.velocity=velocity;i.hasToe=false;
            for(unsigned n=0;n<fps*3;++n) {
                const double t=n*i.dt;
                i.root=velocity*t;i.root.y=.15*t;
                i.ankle=i.root+Vec3{-.12,.19+.08*std::sin(t*9.),.25*std::cos(t*9.)};
                i.ground.point={i.ankle.x,i.root.y+.06,i.ankle.z};i.ground.normal={0,1,0};
                auto out=update(s,i);
                check(std::abs(out.target.x-i.ankle.x)<1e-9&&std::abs(out.target.z-i.ankle.z)<1e-9,"swing keeps authored timing direction and lateral width");
                check(std::abs(out.correction.y)<=.061,"uphill root movement does not accumulate terrain offset");
            }
        }
    }
    State invalid{};auto i=sample(.016);update(invalid,i);i.root.x=100;
    check(!update(invalid,i).active&&!invalid.initialized,"teleport discards old anchor");
    i=sample(.016);i.dt=std::numeric_limits<double>::quiet_NaN();
    check(!update(invalid,i).active,"invalid frame fails closed");
    std::puts("Native-cycle terrain adaptation tests passed");
}
