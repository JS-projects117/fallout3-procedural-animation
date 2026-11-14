from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = root / 'out/distributable-trials/100style'
dest = root / 'out/distributable-trials/hold'
dest.mkdir(parents=True, exist_ok=True)
header = (source / 'original-controller.hpp').read_text()
header = header.replace('database db; nnet decompressor,stepper,projector;',
    'database db; nnet decompressor,stepper,projector; bool learned=false; FILE* query_dump=nullptr;')
header = header.replace('database_build_matching_features(db,.75f,1.f,1.f,1.f,1.5f);', '''database_build_matching_features(db,.75f,1.f,1.f,1.f,1.5f);
 database_save_matching_features(db,"resources/features.bin");
 learned=getenv("HOLD_LEARNED") && strcmp(getenv("HOLD_LEARNED"),"1")==0;
 if(getenv("HOLD_QUERY_DUMP"))query_dump=fopen(getenv("HOLD_QUERY_DUMP"),"w");
 if(learned){
  nnet_load(decompressor,"resources/decompressor.bin");
  nnet_load(stepper,"resources/stepper.bin");
  nnet_load(projector,"resources/projector.bin");
 }
''')
header = header.replace('bool lmm_enabled = false;', 'bool lmm_enabled = shared.learned;')
header = header.replace('bool lmm_enabled = shared.learned;', 'bool lmm_enabled = shared.learned;FILE* query_dump=shared.query_dump;')
header = header.replace('// Project query onto nearest feature vector', '''if(query_dump){for(int j=0;j<query.size;j++)fprintf(query_dump,"%s%.9g",j?",":"",(query(j)-db.features_offset(j))/db.features_scale(j));fprintf(query_dump,"\\n");}
                // Project query onto nearest feature vector''')
header = header.replace('nnet_evaluation decompressor_evaluation, stepper_evaluation, projector_evaluation;', '''nnet_evaluation decompressor_evaluation, stepper_evaluation, projector_evaluation;
    if(lmm_enabled){decompressor_evaluation.resize(decompressor);stepper_evaluation.resize(stepper);projector_evaluation.resize(projector);}''')
header = header.replace('float ik_foot_height = 0.02f;', 'float ik_foot_height = 0.031f;')
header = header.replace('float ik_max_length_buffer = 0.015f;', 'float ik_max_length_buffer = 0.006f;')
header = header.replace('float ik_blending_halflife = 0.1f;', 'float ik_blending_halflife = 0.03f;')
header = header.replace('float ik_unlock_radius = 0.2f;', 'float ik_unlock_radius = 0.2f;\n    float hold_pelvis_drop=0;')
header = header.replace('adjusted_bone_positions = bone_positions;', '''adjusted_bone_positions = bone_positions;
        adjusted_bone_positions(1).y -= hold_pelvis_drop;
        float hold_required_drop=0;''')
header = header.replace('// Perform simple two-joint IK to place heel', '''// Preserve planted reach by lowering the pelvis only as much as needed.
                // Input contact sampling above uses the unmodified source pose.
                const vec3 hold_target_heel=contact_position_clamp+global_bone_positions(heel_bone)-global_bone_positions(toe_bone);
                const vec3 hold_hip=global_bone_positions(hip_bone);
                const float hold_length=length(global_bone_positions(knee_bone)-hold_hip)+length(global_bone_positions(heel_bone)-global_bone_positions(knee_bone))-ik_max_length_buffer;
                const float hold_horizontal=(hold_target_heel.x-hold_hip.x)*(hold_target_heel.x-hold_hip.x)+(hold_target_heel.z-hold_hip.z)*(hold_target_heel.z-hold_hip.z);
                if(contact_locks(i)&&hold_horizontal<hold_length*hold_length)
                    hold_required_drop=maxf(hold_required_drop,clampf(hold_hip.y-hold_target_heel.y-sqrtf(hold_length*hold_length-hold_horizontal),0.f,.04f));
                global_bone_computed.zero();
                for(int bone : {toe_bone,heel_bone,knee_bone,hip_bone,root_bone})
                    forward_kinematics_partial(global_bone_positions,global_bone_rotations,global_bone_computed,adjusted_bone_positions,bone_rotations,db.bone_parents,bone);
                // Perform simple two-joint IK to place heel''')
header = header.replace('// Full pass of forward kinematics to compute', '''hold_pelvis_drop += clampf((hold_required_drop-hold_pelvis_drop)*(1.f-expf(-20.f*dt)),-.15f*dt,.15f*dt);
        // Full pass of forward kinematics to compute''')
header = header.replace('bool contacts[2];', 'bool contacts[2];bool locks[2];vec3 targets[2];float reach[2];')
header = header.replace('// Perform simple two-joint IK to place heel', '''// Report the actual IK target and requested reach for motion review.
                output.targets[i]=contact_position_clamp;
                output.reach[i]=length(contact_position_clamp+global_bone_positions(heel_bone)-global_bone_positions(toe_bone)-global_bone_positions(hip_bone))/(length(global_bone_positions(knee_bone)-global_bone_positions(hip_bone))+length(global_bone_positions(heel_bone)-global_bone_positions(knee_bone)));
                // Perform simple two-joint IK to place heel''')
header = header.replace('output.contacts[i]=contact_states(i);', 'output.contacts[i]=contact_states(i);\n for(int i=0;i<2;i++)output.locks[i]=contact_locks(i);')
(dest / 'original-controller.hpp').write_text(header)
review = (source / 'review.cpp').read_text()
review = review.replace('bindto.sin_port=htons(5182);', 'bindto.sin_port=htons(getenv("HOLD_PORT")?static_cast<unsigned short>(atoi(getenv("HOLD_PORT"))):5182);')
review = review.replace('vec3 velocity=reset?vec3():vec3(-(r.x-a.previous.x)/dt,0,-(r.z-a.previous.z)/dt);if(length(velocity)>15)continue;',
    'const float motionScale=(r.upper+r.lower)/sourceLeg;vec3 velocity=reset?vec3():vec3(-(r.x-a.previous.x)/(dt*motionScale),0,-(r.z-a.previous.z)/(dt*motionScale));if(length(velocity)*motionScale>15)continue;')
review = review.replace('float scale=(r.upper+r.lower)/sourceLeg;', 'float scale=motionScale;')
review = review.replace(' Shared shared;', ''' Shared shared;
 if(argc>1&&strcmp(argv[1],"--features")==0){printf("frames=%d features=%d\\n",shared.db.nframes(),shared.db.nfeatures());return 0;}''')
review = review.replace('Ready: 100STYLE database motion matching on loopback 5182; per-session actor state; no neural weights',
    'Ready: HOLD controller on loopback 5182; per-session actor state; HOLD_LEARNED selects trained networks')
review = review.replace('    if(i<120)velocity=vec3();', '''    if(strcmp(argv[2],"run")==0)velocity=vec3(0,0,3.2f);
    if(strcmp(argv[2],"stopstart")==0){float phase=fmodf(t,6.f);velocity=phase<2?vec3():phase<4?vec3(0,0,1.4f):vec3(0,0,2.8f);}
    if(strcmp(argv[2],"spin")==0){float angle=maxf(0,t-3.f)*.8f;facing=quat_from_angle_axis(angle,vec3(0,1,0));velocity=quat_mul_vec3(facing,vec3(0,0,1.4f));}
    if(strcmp(argv[2],"zigzag")==0)velocity=vec3(sinf(t*1.7f)*1.2f,0,-.9f);
    if(strcmp(argv[2],"pace")==0)velocity=vec3(0,0,.4f+2.8f*sinf(t*.6f)*sinf(t*.6f));
    if(i<120)velocity=vec3();''')
review = review.replace(r'printf("],\"contacts\":[%d,%d]}",out.contacts[0],out.contacts[1]);',
    r'printf("],\"contacts\":[%d,%d],\"locks\":[%d,%d],\"targets\":[[%g,%g,%g],[%g,%g,%g]],\"reach\":[%g,%g]}",out.contacts[0],out.contacts[1],out.locks[0],out.locks[1],out.targets[0].x,out.targets[0].y,out.targets[0].z,out.targets[1].x,out.targets[1].y,out.targets[1].z,out.reach[0],out.reach[1]);')
(dest / 'review.cpp').write_text(review)
cmake = (source / 'CMakeLists.txt').read_text().replace('style_review', 'hold_controller').replace('style-review', 'hold-controller')
(dest / 'CMakeLists.txt').write_text(cmake)
print(dest)
