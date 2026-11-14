import * as T from 'three';
import {V,solveKnee,pointsFromRig} from './rig.js';

export const FALLOUT_NAMES={nonAccum:'Bip01 NonAccum',hips:'Bip01 Pelvis',spine:'Bip01 Spine',spine1:'Bip01 Spine1',chest:'Bip01 Spine2',neck:'Bip01 Neck',neck1:'Bip01 Neck1',head:'Bip01 Head'};
for(const [side,letter] of [['left','L'],['right','R']])for(const [key,suffix] of Object.entries({Thigh:'Thigh',Shin:'Calf',Foot:'Foot',Toe:'Toe0',Shoulder:'Clavicle',Arm:'UpperArm',Forearm:'Forearm',Hand:'Hand'}))FALLOUT_NAMES[side+key]=`Bip01 ${letter} ${suffix}`;

// Display retargeter: the controllers keep their accepted gait; every comparison
// is drawn with the same captured Fallout hierarchy, offsets and segment lengths.
// The capture is a calibration pose, not an assumed T-pose or inferred bind pose.
export class FalloutRig {
  constructor(frame){
    this.root=new T.Group();this.bones={};this.all=[];
    const rawById=new Map(),named=new Map();
    const inverseHeading=new T.Quaternion().setFromAxisAngle(V(0,1,0),frame.yaw);
    for(const raw of frame.bones){
      const node=new T.Bone();node.name=raw.name;
      const p=V().fromArray(raw.world.p).applyQuaternion(inverseHeading);
      const q=inverseHeading.clone().multiply(new T.Quaternion().fromArray(raw.world.q));
      const world=new T.Matrix4().compose(p,q,V(raw.world.s,raw.world.s,raw.world.s));
      const parent=rawById.get(raw.parent)||this.root;parent.add(node);
      const local=parent.matrixWorld.clone().invert().multiply(world);
      local.decompose(node.position,node.quaternion,node.scale);node.updateMatrixWorld(true);
      rawById.set(raw.id,node);named.set(raw.name,node);this.all.push(node);
    }
    for(const [key,name] of Object.entries(FALLOUT_NAMES)){
      const node=named.get(name);if(!node)throw new Error('Missing captured skeleton joint: '+name);this.bones[key]=node;
    }
    this.footRest=Object.fromEntries(['left','right'].map(side=>[side,{direction:this.position(side+'Toe').sub(this.position(side+'Foot')),rotation:this.bones[side+'Foot'].getWorldQuaternion(new T.Quaternion())}]));
    this.torsoRest={spine:this.position('chest').sub(this.position('spine')),chest:this.position('neck').sub(this.position('chest'))};
    this.neckRest=this.position('head').sub(this.position('neck'));
    this.headRest=this.bones.head.getWorldQuaternion(new T.Quaternion());
    this.rest=this.all.map(b=>({p:b.position.clone(),q:b.quaternion.clone(),s:b.scale.clone()}));
  }
  position(name){return this.bones[name].getWorldPosition(V());}
  rotate(name,q){
    const node=this.bones[name],world=q.clone().multiply(node.getWorldQuaternion(new T.Quaternion()));
    const parent=node.parent.getWorldQuaternion(new T.Quaternion());
    node.quaternion.copy(parent.invert().multiply(world));node.updateMatrixWorld(true);
  }
  aim(start,end,direction){
    if(direction.lengthSq()<1e-10)return;
    this.rotate(start,new T.Quaternion().setFromUnitVectors(this.position(end).sub(this.position(start)).normalize(),direction.clone().normalize()));
  }
  arm(start,middle,end,first,second){
    this.aim(start,middle,first);
    const axis=first.clone().normalize(),current=this.position(end).sub(this.position(middle));
    const desired=second.clone();current.addScaledVector(axis,-current.dot(axis));desired.addScaledVector(axis,-desired.dot(axis));
    if(current.lengthSq()>1e-8&&desired.lengthSq()>1e-8){
      const angle=Math.atan2(axis.dot(current.clone().cross(desired)),current.dot(desired));
      this.rotate(start,new T.Quaternion().setFromAxisAngle(axis,angle));
    }
    this.aim(middle,end,second);
  }
  update(pose,input){
    this.all.forEach((node,i)=>{node.position.copy(this.rest[i].p);node.quaternion.copy(this.rest[i].q);node.scale.copy(this.rest[i].s);});
    this.root.position.copy(input.p);this.root.rotation.set(0,-input.yaw,0);this.root.updateMatrixWorld(true);
    const desired=pose.points;
    const common=this.bones.nonAccum,target=this.position('nonAccum').add(desired.hips.clone().sub(this.position('hips')));
    common.position.copy(common.parent.worldToLocal(target));common.updateMatrixWorld(true);
    this.rotate(pose.fitFallout?'nonAccum':'hips',new T.Quaternion().setFromUnitVectors(this.position('rightThigh').sub(this.position('leftThigh')).normalize(),desired.rightThigh.clone().sub(desired.leftThigh).normalize()));
    for(const [start,end] of [['spine','chest'],['chest','neck']]){
      const direction=desired[end].clone().sub(desired[start]);
      if(pose.fitFallout){const delta=new T.Quaternion().setFromUnitVectors(V(0,1,0),direction.normalize());this.aim(start,end,this.torsoRest[start].clone().applyQuaternion(this.root.quaternion).applyQuaternion(delta));}
      else this.aim(start,end,direction);
    }
    if(pose.fitFallout){
      const delta=new T.Quaternion().setFromUnitVectors(V(0,1,0),desired.head.clone().sub(desired.neck).normalize());
      this.aim('neck','head',this.neckRest.clone().applyQuaternion(this.root.quaternion).applyQuaternion(delta));
      const base=this.root.quaternion.clone().multiply(this.headRest);
      const upright=new T.Quaternion().setFromUnitVectors(V(1,0,0).applyQuaternion(base),V(0,1,0)).multiply(base);
      const target=delta.clone().multiply(upright);
      this.rotate('head',target.multiply(this.bones.head.getWorldQuaternion(new T.Quaternion()).invert()));
    }else this.aim('neck','head',desired.head.clone().sub(desired.neck));
    for(const side of ['left','right']){
      const thigh=side+'Thigh',shin=side+'Shin',foot=side+'Foot',toe=side+'Toe';
      const h=this.position(thigh),k=this.position(shin),a=this.position(foot);
      const upper=h.distanceTo(k),lower=k.distanceTo(a),target=desired[foot].clone();
      const delta=target.clone().sub(h),reach=T.MathUtils.clamp(delta.length(),Math.abs(upper-lower)+.0001,upper+lower-.0001);
      target.copy(h).addScaledVector(delta.normalize(),reach);
      const knee=solveKnee(h,target,desired[shin],upper,lower);
      this.aim(thigh,shin,knee.sub(h));this.aim(shin,foot,target.sub(this.position(shin)));
      if(pose.fitFallout){
        const rest=this.footRest[side],delta=new T.Quaternion().setFromUnitVectors(rest.direction.clone().applyQuaternion(this.root.quaternion).normalize(),desired[toe].clone().sub(desired[foot]).normalize());
        const target=delta.multiply(this.root.quaternion).multiply(rest.rotation);
        this.rotate(foot,target.multiply(this.bones[foot].getWorldQuaternion(new T.Quaternion()).invert()));
      }else this.aim(foot,toe,desired[toe].clone().sub(desired[foot]));
      const shoulderDirection=desired[side+'Arm'].clone().sub(desired[side+'Shoulder']);
      if(pose.fitFallout){const neutral=V(side==='left'?-1:1,0,0).applyQuaternion(this.root.quaternion);this.rotate(side+'Shoulder',new T.Quaternion().setFromUnitVectors(neutral,shoulderDirection.normalize()));}
      else this.aim(side+'Shoulder',side+'Arm',shoulderDirection);
      this.arm(side+'Arm',side+'Forearm',side+'Hand',desired[side+'Forearm'].clone().sub(desired[side+'Arm']),desired[side+'Hand'].clone().sub(desired[side+'Forearm']));
    }
    const points=pointsFromRig(this),rotations=Object.fromEntries(Object.entries(this.bones).map(([key,node])=>[key,node.getWorldQuaternion(new T.Quaternion()).toArray()]));
    return {...pose,points,rotations};
  }
}
