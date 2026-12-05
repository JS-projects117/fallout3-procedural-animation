#include "../src/plugin/landing_gate.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>

void check(bool condition,const char* message){
 if(!condition){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}
}
int main(){
 for(int hz:{30,60,120}){
  for(double descent:{.2,1.,2.5}){
   fpa::LandingGate gate;gate.update(0,10,0,true,9.9);
   // A controller may stay in falling state throughout a supported decline.
   for(int n=1;n<=hz*4;++n){
    const double t=double(n)/hz,h=10-descent*t;
    check(gate.update(t,h,2,true,h-.1),"continuous supported decline retains walking");
    check(!gate.flight,"terrain height loss is not fall distance");
   }
   check(gate.update(4.+1./hz,10-4*descent,0,true),"decline does not start landing cooldown");
  }
  fpa::LandingGate drop;drop.update(0,1,0,true,.9);
  bool sawFlight=false;
  for(int n=1;n<=hz/2;++n){
   const double t=double(n)/hz,h=1-2*t;
   drop.update(t,h,2,true,0.); // stationary floor, including a new lower plane
   sawFlight=sawFlight||drop.flight;
  }
  check(sawFlight,"real drop toward stationary floor still registers");
  check(!drop.update(.5+1./hz,0,0,true,0),"real landing keeps native recovery");
  check(drop.update(1.,0,0,true,0),"time discontinuity safely reinitializes grounded state");
 }
 fpa::LandingGate jump;jump.update(0,1,0,true,.9);
 check(!jump.update(.02,1.02,1,true,.92)&&jump.flight,"explicit jump always wins over nearby terrain");
 check(!jump.update(.1,1.1,2,true,1.),"measured plane cannot clear a real jump");
 check(!jump.update(.2,1,0,true,.9),"jump landing retained");
 fpa::LandingGate lost;lost.update(0,1,0,true,.9);
 lost.update(.1,.9,2,false);check(!lost.update(.19,.7,2,false)&&lost.flight,"lost support retains fall classification");
 check(!lost.update(.2,.6,2,true,.5)&&lost.flight,"reacquired support cannot erase fall");
 fpa::LandingGate unknown;unknown.update(0,1,0,true);
 unknown.update(.02,1,2,true);check(!unknown.update(.12,.65,2,true),"boolean-only caller cannot conceal short drop");
 fpa::LandingGate ledge;ledge.update(0,1,0,true,.9);
 check(!ledge.update(.1,.65,2,true,.55)&&ledge.flight,"abrupt lower plane cannot cancel a one-frame real drop");
 fpa::LandingGate intermittent;intermittent.update(0,10,0,true,9.9);
 for(int i=1;i<=200;++i)intermittent.update(i*.02,10-i*.01,2,true,9.9-i*.01);
 intermittent.update(4.02,7.99,2,false);
 check(!intermittent.flight,"one missing ray after a long supported decline is not sustained flight");
 check(intermittent.update(4.04,7.98,2,true,7.88),"support reacquisition after one missed ray retains walking");
 fpa::LandingGate invalid;invalid.update(0,1,0,true,.9);
 check(!invalid.update(.1,std::numeric_limits<double>::quiet_NaN(),2,true,.9),"nonfinite input resets safely");
 std::puts("Landing gate: continuous declines, real drops, jumps and missing support passed at 30/60/120 Hz");
}
