"""Extract the author's complete animation update, excluding graphics/gamepad UI.
Only input/output boundaries change. Keep projector, stepper, decompressor,
inertialization, simulation prediction, root adjustment, contact locking and IK.
"""
from pathlib import Path
s=Path('out/reference-comparison/motion-matching/Motion-Matching-main/controller.cpp').read_text()
out=Path('out/full-controller');out.mkdir(exist_ok=True)
functions=s[s.index('float orbit_camera_update_azimuth('):s.index('float orbit_camera_update_altitude(')]+s[s.index('vec3 desired_velocity_update('):s.index('void draw_axis(')]
functions+=s[s.index('vec3 adjust_character_position('):s.index('//--------------------------------------',s.index('quat clamp_character_rotation('))]
init=s[s.index('    // Pose & Inertializer Data'):s.index('    // Go\n')]
begin=init.index('    nnet decompressor, stepper, projector;')
end=init.index('    nnet_evaluation ',begin)
init=init[:begin]+'    nnet &decompressor=shared.decompressor, &stepper=shared.stepper, &projector=shared.projector;\n'+init[end:]
init=init.replace('bool lmm_enabled = false','bool lmm_enabled = true')
body=s[s.index('        // Check if we should force a search'):s.index('        // Update camera')]
a=body.index('        trajectory_desired_rotations_predict(');b=body.index('        trajectory_rotations_predict(',a)
body=body[:a]+'        for(int i=0;i<4;i++)trajectory_desired_rotations(i)=desired_rotation;\n'+body[b:]
a=body.index('        trajectory_desired_velocities_predict(');b=body.index('        trajectory_positions_predict(',a)
body=body[:a]+'        for(int i=0;i<4;i++)trajectory_desired_velocities(i)=desired_velocity;\n'+body[b:]
header='''// Generated from original controller.cpp by tools/gait-lab/build-full-controller.py.
// Upstream MIT code: Daniel Holden, orangeduck/Motion-Matching. See LICENSE.
#define __restrict__ __restrict
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include "common.h"
#include "vec.h"
#include "quat.h"
#include "spring.h"
#include "array.h"
#include "character.h"
#include "database.h"
#include "nnet.h"
#include "lmm.h"
struct Shared {
 database db; nnet decompressor,stepper,projector;
 Shared(){
 database_load(db,"resources/database.bin");
 database_build_matching_features(db,.75f,1.f,1.f,1.f,1.5f);
 nnet_load(decompressor,"resources/decompressor.bin");nnet_load(stepper,"resources/stepper.bin");nnet_load(projector,"resources/projector.bin");
 }
};
struct Input {vec3 velocity;quat facing;};
struct Output {vec3 positions[23];quat rotations[23];bool contacts[2];};
'''
factory='''
std::function<void(const Input&,Output&)> make_controller(Shared& shared){
 database& db=shared.db;
 array1d<vec3> obstacles_positions(0),obstacles_scales(0);
'''+init+'''
 return [=,&db,&decompressor,&stepper,&projector](const Input& input,Output& output) mutable {
 const float dt=1.0f/60.0f;
 const vec3 desired_velocity_curr=input.velocity;
 const quat desired_rotation_curr=input.facing;
'''+body+'''
 for(int i=0;i<23;i++){output.positions[i]=global_bone_positions(i);output.rotations[i]=global_bone_rotations(i);}
 for(int i=0;i<2;i++)output.contacts[i]=contact_states(i);
 };
}
'''
(out/'original-controller.hpp').write_text(header+functions+factory)
print('Extracted complete learned controller and contact/IK update')
