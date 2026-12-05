#include "../src/plugin/render_bounds.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace fpa;
using namespace fpa::render_bounds;
namespace {
void check(bool ok,const char* text){if(!ok){std::fprintf(stderr,"FAILED: %s\n",text);std::exit(1);}}
Frustum fixtureFrustum(){
 Frustum f{};f.count=6;f.nearIndex=0;
 // Actual NiCamera-local axes, treated as world for this fixture:
 // +X forward, +Y right, -Z up. 90-degree horizontal field, narrower vertical.
 f.planes={Plane{{1,0,0},.1},Plane{{-1,0,0},-10},Plane{{1,1,0},0},Plane{{1,-1,0},0},Plane{{.5,0,1},0},Plane{{.5,0,-1},0}};
 return f;
}
Input rigid(){Input i{};i.geometry=Geometry::rigid;i.modelAvailable=i.storedAvailable=true;i.model={{},.2};i.world.position={2,0,0};i.stored={{2,0,0},.2};i.frustum=fixtureFrustum();return i;}
}
int main(){
 auto i=rigid();auto r=diagnose(i);check(r.comparison==Comparison::matching&&r.expectedVolume==Volume::inside&&!r.inconsistentRejectRisk,"matching visible rigid geometry");
 // A native pre-animation sphere stayed to the right after the mesh moved in.
 i.stored.center={2,4,0};r=diagnose(i);
 check(r.comparison==Comparison::inconsistent&&r.storedVolume==Volume::outside&&r.expectedVolume==Volume::inside&&r.inconsistentRejectRisk,"stale sphere can falsely reject otherwise potentially visible geometry");
 check(r.storedOutsideMask==(1u<<3),"report the rejecting right plane");
 // Correct bounds crossing the near plane are NOT stale-bound evidence.
 i=rigid();i.world.position={.15,0,0};i.model.radius=.1;i.stored={{.15,0,0},.1};r=diagnose(i);
 check(r.comparison==Comparison::matching&&r.expectedNear==Volume::intersecting&&r.consistentNearIntersection&&!r.inconsistentRejectRisk,"correct near-plane intersection separated from stale rejection");
 i.frustum.planes[3].normal={};r=diagnose(i);
 check(r.expectedNear==Volume::intersecting&&r.expectedVolume==Volume::unknown&&!r.consistentNearIntersection,"valid near plane with unknown side plane cannot affirm clipping diagnosis");
 i.frustum=fixtureFrustum();
 i.world.position={-.3,0,0};i.stored.center=i.world.position;r=diagnose(i);
 check(r.expectedVolume==Volume::outside&&r.storedVolume==Volume::outside&&!r.inconsistentRejectRisk,"correctly rejected geometry is not a bound defect");
 i=rigid();i.stored={{2.1,0,0},.6};r=diagnose(i);
 check(r.comparison==Comparison::conservative&&!r.inconsistentRejectRisk,"padded containing sphere is conservative, not stale failure");
 // Offset model centers, rotation, and signed transform scale must all agree.
 Sphere out{};Transform t{{1,1,1},{std::cos(.7853981633974483),0,std::sin(.7853981633974483),0},-2};
 check(transform({{1,0,0},.75},t,out)&&length(out.center-Vec3{1,1,3})<1e-9&&std::abs(out.radius-1.5)<1e-12,"model center rotates and scales; radius uses absolute scale");
 // Plane equation scale cannot affect signed distance or rejection.
 i=rigid();i.stored.center={2,4,0};const auto original=diagnose(i);
 for(auto& p:i.frustum.planes){p.normal=p.normal*7;p.constant*=7;}r=diagnose(i);
 check(r.storedVolume==original.storedVolume&&r.storedOutsideMask==original.storedOutsideMask&&r.inconsistentRejectRisk,"non-unit native planes are normalized for sphere distances");
 i.geometry=Geometry::skinned;r=diagnose(i);check(r.comparison==Comparison::skinnedUnknown&&!r.expectedAvailable&&!r.inconsistentRejectRisk,"skinned geometry cannot use rigid model sphere");
 i.geometry=Geometry::unknown;r=diagnose(i);check(r.comparison==Comparison::unknown&&!r.expectedAvailable,"unverified native layout stays unknown");
 i=rigid();i.fixedBound=true;r=diagnose(i);check(r.comparison==Comparison::fixedPolicy&&!r.expectedAvailable,"native fixed-bound policy not mistaken for stale dynamic bound");
 i=rigid();i.frustum.planes[3].normal={};r=diagnose(i);check(r.expectedVolume==Volume::unknown&&!r.inconsistentRejectRisk,"invalid plane cannot yield culling evidence");
 i=rigid();i.stored.radius=-1;r=diagnose(i);check(r.comparison==Comparison::unknown&&r.storedVolume==Volume::unknown,"invalid stored sphere stays unknown");
 i=rigid();i.world.rotation={0,0,0,0};r=diagnose(i);check(!r.expectedAvailable,"invalid world rotation rejected");
 i=rigid();i.world.position.x=std::numeric_limits<double>::quiet_NaN();r=diagnose(i);check(!r.expectedAvailable,"nonfinite native data rejected");
 i=rigid();i.frustum={};r=diagnose(i);check(r.comparison==Comparison::matching&&r.expectedVolume==Volume::unknown,"bounds comparison remains possible without inventing a frustum");
 puts("Render bounds: transformed rigid spheres, conservative rejection evidence, near-plane intersection, scale and unknown/skinned cases passed");
}
