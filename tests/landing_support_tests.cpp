#include "../src/plugin/landing_support.hpp"
#include "../src/plugin/landing_gate.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
namespace {
float floorZ{},slope{};bool centreMissing{};unsigned rays{};
void check(bool pass,const char* text){if(!pass){std::fprintf(stderr,"FAIL: %s\n",text);std::exit(1);}}
}
namespace fpa::world_ground_query {
bool cast(void*,const float* start,const float* end,Hit& hit,Status* status){
 ++rays;
 const float z=floorZ+slope*start[0];
 if((centreMissing&&start[0]==0)||z<end[2]||z>start[2]){if(status)*status=Status::miss;return false;}
 hit={};hit.point[0]=start[0];hit.point[1]=start[1];hit.point[2]=z;
 const float scale=1/std::sqrt(1+slope*slope);hit.normal[0]=-slope*scale;hit.normal[2]=scale;
 if(status)*status=Status::hit;return true;
}
}
int main(){
 // The old 14-unit movement ray missed this ordinary step envelope while
 // the body ray accepted it, causing contradictory animation decisions.
 floorZ=-21;auto step=fpa::nearbyLandingSupport(nullptr,0,0,0);
 check(step.found&&std::abs(step.height+.3)<1e-6,"shared envelope includes a 30cm nearby support");
 floorZ=-39;check(!fpa::nearbyLandingSupport(nullptr,0,0,0).found,"support beyond the existing 55cm envelope is rejected");
 floorZ=-21;slope=.3f;centreMissing=true;rays=0;
 step=fpa::nearbyLandingSupport(nullptr,0,0,0);
 check(step.found&&rays==2&&std::abs(step.height+.3)<1e-6,"side probe reports actor-centred slope height");
 fpa::LandingGate gate;gate.update(0,1,0,true);
 for(int i=1;i<120;++i){double height=1-i/120.;check(gate.update(i/60.,height,2,true,height-.3),"consistent nearby support retains descending gait");}
 std::puts("Shared landing support: step envelope, real absence and side-plane projection passed");
}
