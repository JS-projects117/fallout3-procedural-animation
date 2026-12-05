#pragma once
#include "world_ground_query.hpp"
#include <limits>
namespace fpa {
struct LandingSupport {bool found{};double height=std::numeric_limits<double>::quiet_NaN();};
// Both the movement hook and pose eligibility must use the same step envelope.
// Coordinates are native game XYZ; the returned plane height is metres.
inline LandingSupport nearbyLandingSupport(void* cell,float x,float y,float z){
 const float offsets[]={0,7,-7};
 for(float offset:offsets){
  float from[]={x+offset,y,z+7},to[]={x+offset,y,z-38.5f};
  world_ground_query::Hit hit{};
  if(!world_ground_query::cast(cell,from,to,hit)||hit.normal[2]<=.65f)continue;
  const double centreHeight=hit.point[2]+hit.normal[0]*offset/hit.normal[2];
  if(centreHeight>=z-38.5&&centreHeight<=z+7)return {true,centreHeight/70.};
 }
 return {};
}
}
