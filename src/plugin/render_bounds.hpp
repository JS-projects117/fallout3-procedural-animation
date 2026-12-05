#pragma once
#include "fpa/body.hpp"
#include <array>
#include <cmath>
#include <algorithm>

namespace fpa::render_bounds {
// Pure diagnostics, all distances in ONE caller-selected unit (runtime: metres).
// Never reads native pointers or changes transforms, visibility, or bounds.
struct Sphere {Vec3 center{};double radius{};};
struct Transform {Vec3 position{};Quat rotation{};double scale{1};};
// Inward half-space: dot(normal, point) - constant >= 0.
// Normals need not have unit length. Caller supplies VERIFIED world planes;
// no FOV, camera-node axes, plane ordering, or projection is inferred here.
struct Plane {Vec3 normal{};double constant{};};
struct Frustum {std::array<Plane,6> planes{};unsigned count{};int nearIndex{-1};};
enum class Volume {unknown,inside,intersecting,outside};
enum class Geometry {unknown,rigid,skinned};
enum class Comparison {unknown,skinnedUnknown,fixedPolicy,matching,conservative,inconsistent};
struct Input {
 Geometry geometry{Geometry::unknown};bool modelAvailable{},storedAvailable{};
 // Set for either fixed bounds or a verified native policy that skips updates.
 bool fixedBound{};
 Sphere model{},stored{};Transform world{};Frustum frustum{};
 double tolerance{.0001};
};
struct Result {
 Comparison comparison{Comparison::unknown};Sphere expected{};bool expectedAvailable{};
 Volume expectedVolume{Volume::unknown},storedVolume{Volume::unknown},expectedNear{Volume::unknown};
 double centerError{},radiusError{};unsigned expectedOutsideMask{},storedOutsideMask{};
 // Conservative evidence only: an intersecting sphere does NOT prove pixels
 // inside the frustum. This reports a possible incorrect early rejection.
 bool inconsistentRejectRisk{},consistentNearIntersection{};
};
inline bool valid(const Sphere& s){return finite(s.center)&&std::isfinite(s.radius)&&s.radius>=0;}
inline bool valid(const Transform& t){
 const auto q=t.rotation;const double n=q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z;
 return finite(t.position)&&std::isfinite(t.scale)&&std::isfinite(n)&&std::abs(n-1)<.001;
}
inline bool transform(const Sphere& model,const Transform& world,Sphere& out){
 if(!valid(model)||!valid(world))return false;
 out={world.position+rotate(world.rotation,model.center)*world.scale,model.radius*std::abs(world.scale)};
 return valid(out);
}
inline Volume planeVolume(const Sphere& sphere,const Plane& plane,double tolerance){
 if(!valid(sphere)||!finite(plane.normal)||!std::isfinite(plane.constant)||!std::isfinite(tolerance)||tolerance<0)return Volume::unknown;
 const double norm=length(plane.normal);if(norm<1e-12)return Volume::unknown;
 const double distance=(dot(plane.normal,sphere.center)-plane.constant)/norm;
 if(!std::isfinite(distance))return Volume::unknown;
 if(distance < -sphere.radius-tolerance)return Volume::outside;
 if(distance <= sphere.radius+tolerance)return Volume::intersecting;
 return Volume::inside;
}
inline Volume classify(const Sphere& sphere,const Frustum& frustum,double tolerance,unsigned& outsideMask){
 outsideMask=0;if(!valid(sphere)||frustum.count==0||frustum.count>frustum.planes.size())return Volume::unknown;
 bool intersects=false;
 for(unsigned i=0;i<frustum.count;i++){
  const auto side=planeVolume(sphere,frustum.planes[i],tolerance);
  if(side==Volume::unknown){outsideMask=0;return Volume::unknown;}
  if(side==Volume::outside)outsideMask|=1u<<i;
  if(side==Volume::intersecting)intersects=true;
 }
 return outsideMask?Volume::outside:intersects?Volume::intersecting:Volume::inside;
}
inline Result diagnose(const Input& input){
 Result result{};
 if(!std::isfinite(input.tolerance)||input.tolerance<0)return result;
 if(input.storedAvailable&&valid(input.stored))result.storedVolume=classify(input.stored,input.frustum,input.tolerance,result.storedOutsideMask);
 if(input.geometry==Geometry::skinned){result.comparison=Comparison::skinnedUnknown;return result;}
 if(input.geometry!=Geometry::rigid)return result;
 if(input.fixedBound){result.comparison=Comparison::fixedPolicy;return result;}
 if(!input.modelAvailable||!transform(input.model,input.world,result.expected))return result;
 result.expectedAvailable=true;
 result.expectedVolume=classify(result.expected,input.frustum,input.tolerance,result.expectedOutsideMask);
 if(input.frustum.nearIndex>=0&&unsigned(input.frustum.nearIndex)<input.frustum.count&&input.frustum.count<=input.frustum.planes.size())
  result.expectedNear=planeVolume(result.expected,input.frustum.planes[input.frustum.nearIndex],input.tolerance);
 if(!input.storedAvailable||!valid(input.stored))return result;
 result.centerError=length(input.stored.center-result.expected.center);
 result.radiusError=std::abs(input.stored.radius-result.expected.radius);
 if(result.centerError<=input.tolerance&&result.radiusError<=input.tolerance)result.comparison=Comparison::matching;
 else if(result.centerError+result.expected.radius<=input.stored.radius+input.tolerance)result.comparison=Comparison::conservative;
 else result.comparison=Comparison::inconsistent;
 result.inconsistentRejectRisk=result.comparison==Comparison::inconsistent&&result.storedVolume==Volume::outside&&
  (result.expectedVolume==Volume::inside||result.expectedVolume==Volume::intersecting);
 result.consistentNearIntersection=result.comparison==Comparison::matching&&result.expectedNear==Volume::intersecting&&(result.expectedVolume==Volume::inside||result.expectedVolume==Volume::intersecting);
 return result;
}
} // namespace fpa::render_bounds
