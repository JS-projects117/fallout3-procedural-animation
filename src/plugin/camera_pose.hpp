#pragma once
#include "fpa/body.hpp"
namespace fpa::classic_motion {
struct CameraPose {Vec3 position{};Quat rotation{};double scale{1};};
// Always reconstruct from native parent/local inputs. Never use last frame's
// corrected world transform, and never feed the view effect into local pose.
inline CameraPose cameraPose(const CameraPose& parent,const CameraPose& local,Vec3 offset={},Quat delta={}){
 return {parent.position+rotate(parent.rotation,local.position*parent.scale)+offset,
         delta*parent.rotation*local.rotation,parent.scale*local.scale};
}
}
