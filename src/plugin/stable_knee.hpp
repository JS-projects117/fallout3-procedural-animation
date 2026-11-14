#pragma once
#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
namespace fpa {
// Anatomical knee plane independent of a noisy source joint near extension.
struct StableKnee {
 Vec3 localBend{0,0,-1};bool initialized{};
 LimbSolution solve(Vec3 hip,Vec3 ankle,Vec3 sourceKnee,double upper,double lower,Quat heading,double dt,bool reset){
  if(!finite(hip)||!finite(ankle)||!finite(sourceKnee)||upper<=0||lower<=0)return {};
  Vec3 axis=ankle-hip;const double distance=length(axis);if(distance<1e-6)return {};
  axis=axis*(1/distance);
  const auto project=[&](Vec3 v){return v-axis*dot(v,axis);};
  Vec3 front=project(rotate(heading,{0,0,-1}));
  if(length(front)<.05)front=project(Vec3{0,1,0});
  if(length(front)<1e-6)return {};
  front=front*(1/length(front));
  Vec3 side{axis.y*front.z-axis.z*front.y,axis.z*front.x-axis.x*front.z,axis.x*front.y-axis.y*front.x};
  const Vec3 source=project(sourceKnee-hip);
  // Preserve modest source variation but never select the rear hemisphere.
  const double angle=length(source)>.015&&dot(source,front)>0?std::clamp(std::atan2(dot(source,side),dot(source,front)),-.65,.65):0.;
  const Vec3 wanted=front*std::cos(angle)+side*std::sin(angle);
  Vec3 previous=project(rotate(heading,localBend));
  if(reset||!initialized||length(previous)<.05||dot(previous,front)<.4)previous=front;
  else previous=previous*(1/length(previous));
  const double weight=reset||!initialized?1.:1-std::exp(-14.*std::clamp(dt,0.,.1));
  Vec3 bend=previous*(1-weight)+wanted*weight;bend=bend*(1/length(bend));
  localBend=rotate(inverse(heading),bend);initialized=true;
  // A small bend reserve avoids singular snapping at locked extension.
  const double reach=(upper+lower)*.997;
  const Vec3 target=distance>reach?hip+axis*reach:ankle;
  return solveTwoBone({hip,target,hip+bend,upper,lower,bend,axis});
 }
};
}
