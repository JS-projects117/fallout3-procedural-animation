"""Measure reconstruction fidelity, explicitly not held-out generalization."""
from pathlib import Path
import ast
import json
import os
import sys
import numpy as np
import torch

root=Path(__file__).resolve().parents[2]
work=root/'out/distributable-trials/hold/resources'
os.chdir(work);sys.path.insert(0,str(work));os.environ['MPLBACKEND']='Agg'
# Reuse exact normalization and character-space transforms from training.
# Stop before batch construction, optimizers, exports or any training updates.
tree=ast.parse((work/'train_decompressor.py').read_text())
main=next(n for n in tree.body if isinstance(n,ast.If))
stop=next(i for i,n in enumerate(main.body) if isinstance(n,ast.Assign)
          and any(isinstance(t,ast.Name) and t.id=='indices' for t in n.targets))
main.body=main.body[:stop]
scope={'__name__':'__main__'}
exec(compile(ast.fix_missing_locations(tree),'reconstruction-setup','exec'),scope)
checkpoint=torch.load(work/'decompressor.checkpoint.pt',weights_only=False)
encoder=scope['network_compressor'];decoder=scope['network_decompressor']
encoder.load_state_dict(checkpoint['networks']['network_compressor'])
decoder.load_state_dict(checkpoint['networks']['network_decompressor'])
encoder.eval();decoder.eval()
heldout='--heldout' in sys.argv
if heldout:
    from train_common import load_database,load_features
    data_dir=root/'out/distributable-trials/hold-validation/resources'
    train_provenance=json.loads((work/'provenance.json').read_text())
    validation_provenance=json.loads((data_dir/'provenance.json').read_text())
    for field in ['file','sha256']:
        if {c[field] for c in train_provenance['sourceClips']} & {c[field] for c in validation_provenance['sourceClips']}:
            raise RuntimeError('Held-out source overlaps training data: '+field)
    data=load_database(data_dir/'database.bin')
    features=load_features(data_dir/'features.bin')
    normalization=load_features(work/'features.bin')
    q=scope['quat']
    yp=data['bone_positions'].copy();yr=data['bone_rotations'].copy()
    yv=data['bone_velocities'].copy();ya=data['bone_angular_velocities'].copy()
    gr,gp,gv,ga=q.fk_vel(yr,yp,yv,ya,data['bone_parents'])
    qr=q.inv_mul(gr[:,:1],gr)
    arrays=dict(Ypos=yp,Yrot=yr,Ytxy=q.to_xform_xy(yr),Yvel=yv,Yang=ya,
        Qpos=q.inv_mul_vec(gr[:,:1],gp-gp[:,:1]),Qtxy=q.to_xform_xy(qr),
        Qvel=q.inv_mul_vec(gr[:,:1],gv),Qang=q.inv_mul_vec(gr[:,:1],ga),
        Yrvel=q.inv_mul_vec(yr[:,0],yv[:,0]),Yrang=q.inv_mul_vec(yr[:,0],ya[:,0]),
        Yextra=data['contact_states'].astype(np.float32),
        X=(features['features']*features['features_scale']+features['features_offset']-normalization['features_offset'])/normalization['features_scale'])
    for key,value in arrays.items():scope[key]=torch.as_tensor(value.astype(np.float32))
    scope['nframes']=len(yp)
sample=np.arange(0,scope['nframes'],1 if heldout else 60)
count=len(sample);nb=scope['nbones']
with torch.no_grad():
    parts=[scope[name][sample,1:].reshape(1,count,-1) for name in
           ['Ypos','Ytxy','Yvel','Yang','Qpos','Qtxy','Qvel','Qang']]
    parts += [scope[name][sample].reshape(1,count,-1) for name in ['Yrvel','Yrang','Yextra']]
    latent=encoder((torch.cat(parts,dim=-1)-scope['compressor_mean_in'])/scope['compressor_std_in'])
    output=decoder(torch.cat([scope['X'][sample][None],latent],dim=-1))
    output=(output*scope['decompressor_std_out']+scope['decompressor_mean_out'])[0].cpu().numpy()
    true_pos=scope['Ypos'][sample].cpu().numpy();true_rot=scope['Yrot'][sample].cpu().numpy()
    pos=np.concatenate([true_pos[:,:1],output[:,:3*(nb-1)].reshape(count,nb-1,3)],axis=1)
    rot=np.concatenate([true_rot[:,:1],scope['quat'].from_xform_xy(output[:,3*(nb-1):9*(nb-1)].reshape(count,nb-1,3,2))],axis=1)
    _,world=scope['quat'].fk(rot,pos,scope['parents'])
    _,truth=scope['quat'].fk(true_rot,true_pos,scope['parents'])
    errors=np.linalg.norm(world-truth,axis=-1)*100
    contacts=output[:,-2:]>0.5
    truth_contacts=scope['Yextra'][sample].cpu().numpy()>0.5
report={'kind':'held-out recording reconstruction with training normalization' if heldout else 'training-set reconstruction fidelity; not held-out generalization',
        'checkpoint_iterations':checkpoint['iterations'],'sample_count':count,
        'mean_joint_error_cm':float(errors[:,1:].mean()),
        'p95_joint_error_cm':float(np.quantile(errors[:,1:],.95)),
        'mean_foot_error_cm':float(errors[:,[4,5,8,9]].mean()),
        'p95_foot_error_cm':float(np.quantile(errors[:,[4,5,8,9]],.95)),
        'mean_head_error_cm':float(errors[:,14].mean()),
        'contact_accuracy':float((contacts==truth_contacts).mean()),
        'finite':bool(np.isfinite(errors).all())}
(work/f'{"heldout" if heldout else "reconstruction"}-{checkpoint["iterations"]}.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
