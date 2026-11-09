#include "fpa/core.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace fpa;
namespace {
int checks = 0;
void check(bool ok, const char* message) {
    ++checks;
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
bool near(double a, double b, double eps=1e-6) { return std::abs(a-b) <= eps; }
bool near(Vec3 a, Vec3 b, double eps=1e-6) { return length(a-b) <= eps; }
Vec3 rotate(Vec3 a) { return {-a.y, a.x, a.z}; }
FootInput contact(double dt) {
    FootInput i;
    i.dt=dt; i.root={0,0.8,0}; i.eligible=true; i.stance=true;
    i.anchorSupported=true; i.candidate={true,{0,0,0},{0,1,0},42};
    return i;
}
void solverTests() {
    LimbInput i{{0,0,0},{1,0,0},{0,1,0},1,1};
    auto s=solveTwoBone(i);
    check(s.status==SolveStatus::solved, "reachable status");
    check(near(s.joint,{0.5,std::sqrt(0.75),0}), "known analytic joint");
    check(near(s.end,i.target), "reachable endpoint");
    for (double upper : {0.1,1.0,2.0}) for (double lower : {0.1,1.0,2.0})
    for (double distance : {0.0,0.01,0.5,1.0,3.0,10.0}) {
        LimbInput sample{{0,0,0},{distance,0,0},{0,1,0},upper,lower};
        auto out=solveTwoBone(sample);
        check(out.status!=SolveStatus::invalid, "finite range solution");
        check(near(length(out.joint-sample.root),upper), "upper length preserved");
        check(near(length(out.end-out.joint),lower), "lower length preserved");
    }
    auto transformed=i;
    const Vec3 offset{3,-2,5};
    transformed.root=rotate(i.root)+offset;
    transformed.target=rotate(i.target)+offset;
    transformed.pole=rotate(i.pole)+offset;
    auto moved=solveTwoBone(transformed);
    check(near(moved.joint,rotate(s.joint)+offset), "rotation and translation covariance");
    i.pole={2,0,0}; i.previousBend={0,0,1};
    check(solveTwoBone(i).joint.z>0, "singular pole uses previous bend");
    i.target={5,0,0};
    check(solveTwoBone(i).status==SolveStatus::clamped, "far target clamped");
    i.upper=0;
    check(solveTwoBone(i).status==SolveStatus::invalid, "zero segment rejected");
    i.upper=-1;
    check(solveTwoBone(i).status==SolveStatus::invalid, "negative segment rejected");
    i.upper=1; i.target.x=std::numeric_limits<double>::quiet_NaN();
    check(solveTwoBone(i).status==SolveStatus::invalid, "NaN rejected");
    i.target.x=std::numeric_limits<double>::infinity();
    check(solveTwoBone(i).status==SolveStatus::invalid, "infinity rejected");
}
void contactTests() {
    FootState s; auto i=contact(0.05);
    check(updateFoot(s,i), "valid acquisition");
    check(s.phase==ContactPhase::planted && near(s.weight,0.5), "blend in");
    i.root.x=0.1; i.candidate.point.x=0.2;
    updateFoot(s,i);
    check(near(s.target,{0,0,0}) && s.supportId==42, "world anchor stays fixed");
    i.dt=0; i.stance=false; updateFoot(s,i);
    check(s.phase==ContactPhase::planted && near(s.weight,1), "pause preserves state");
    i.dt=0.03; updateFoot(s,i);
    check(s.phase==ContactPhase::releasing && near(s.weight,0.75), "stance loss fades out");
    i.stance=true; i.dt=0.12; updateFoot(s,i);
    check(s.phase==ContactPhase::free, "release completes before reacquisition");
    updateFoot(s,i); i.reset=true; updateFoot(s,i);
    check(s.phase==ContactPhase::free && s.weight==0, "reset clears without replanting");
    i=contact(0.1); updateFoot(s,i); i.anchorSupported=false; i.dt=0.01; updateFoot(s,i);
    check(s.phase==ContactPhase::releasing, "lost support releases");
    s={}; i=contact(0.1); updateFoot(s,i); i.eligible=false; updateFoot(s,i);
    check(s.phase==ContactPhase::releasing, "airborne or disabled releases");
    s={}; i=contact(0.1); updateFoot(s,i); i.root.x=10; updateFoot(s,i);
    check(s.phase==ContactPhase::releasing, "unreachable anchor releases");
    s={}; i=contact(0.1); i.candidate.normal={1,0,0}; updateFoot(s,i);
    check(s.phase==ContactPhase::free, "wall rejected for foot planting");
    i.candidate.normal={0,0,0};
    check(!updateFoot(s,i), "zero normal rejected");
    i=contact(-0.1); check(!updateFoot(s,i), "negative dt rejected");
    for (int rate : {30,60,120}) {
        s={}; i=contact(1.0/rate);
        for (int n=0;n<rate;++n) updateFoot(s,i);
        check(near(s.weight,1) && near(s.target,{0,0,0}), "one second plant at varied rates");
        i.stance=false;
        for (int n=0;n<rate;++n) updateFoot(s,i);
        check(s.phase==ContactPhase::free, "one second release at varied rates");
    }
    FootState a,b; auto aInput=contact(1.0/60), bInput=contact(1.0/120);
    for (int n=0;n<3;++n) updateFoot(a,aInput);
    for (int n=0;n<6;++n) updateFoot(b,bInput);
    check(near(a.weight,b.weight), "partial blend independent of sample rate");
}
void boundaryTests() {
    LegFrame f; f.hip={0,0.8,0}; f.knee={0.2,0.4,0}; f.ankle={0,0,0};
    f.pole={1,0.4,0}; f.upperLength=0.5; f.lowerLength=0.5; f.contact=contact(0.1);
    FootState state; Vec3 bend;
    auto out=solveLeg(f,state,bend);
    check(out.weight>0 && out.pose.status==SolveStatus::solved, "adapter contract solves planted leg");
    check(near(out.pose.end,{0,0,0}), "leg reaches contact");
    f.upperLength=0;
    out=solveLeg(f,state,bend);
    check(out.weight==0 && state.phase==ContactPhase::free, "invalid leg falls back to base pose");
}
}
int main() {
    solverTests(); contactTests(); boundaryTests();
    std::cout << checks << " checks passed\n";
}
