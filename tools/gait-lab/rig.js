import * as T from 'three';

export const V=(x=0,y=0,z=0)=>new T.Vector3(x,y,z);
export function makeRig(p) {
  const root=new T.Group(), bones={};
  function bone(name,parent,x,y,z) {const b=new T.Bone();b.name=name;b.position.set(x,y,z);parent.add(b);bones[name]=b;return b;}
  const hips=bone('hips',root,0,p.upper+p.lower+.045,0);
  const spine=bone('spine',hips,0,.13,0),chest=bone('chest',spine,0,.22,0);
  const neck=bone('neck',chest,0,.14,0);bone('head',neck,0,.12,0);
  const mapping={hips:'hips',spine:'spine',chest:'chest',neck:'neck',head:'head'};
  for(const [side,sign] of [['left',-1],['right',1]]) {
    const thigh=bone(side+'Thigh',hips,sign*p.width/2,0,0);
    const shin=bone(side+'Shin',thigh,0,-p.upper,0);
    const foot=bone(side+'Foot',shin,0,-p.lower,0);
    bone(side+'Toe',foot,0,-.025,-.16);
    const shoulder=bone(side+'Shoulder',chest,sign*.10,.07,0);
    const arm=bone(side+'Arm',shoulder,sign*.10,0,0);
    const forearm=bone(side+'Forearm',arm,sign*.27,0,0);
    bone(side+'Hand',forearm,sign*.25,0,0);
    mapping[side]={thigh:side+'Thigh',shin:side+'Shin',foot:side+'Foot',toe:side+'Toe'};
    mapping[side+'Arm']={shoulder:side+'Shoulder',upperArm:side+'Arm',forearm:side+'Forearm',hand:side+'Hand'};
  }
  root.updateMatrixWorld(true);return {root,bones,mapping};
}
export function pointsFromRig(rig) {
  rig.root.updateMatrixWorld(true);const result={};
  for(const [name,b] of Object.entries(rig.bones))result[name]=b.getWorldPosition(V());
  return result;
}
export function solveKnee(hip,ankle,pole,a,b) {
  const delta=ankle.clone().sub(hip),d=delta.length();
  const along=delta.normalize(),distance=Math.min(a+b-.0001,Math.max(Math.abs(a-b)+.0001,d));
  const x=(a*a-b*b+distance*distance)/(2*distance);
  const bend=pole.clone().sub(hip);bend.addScaledVector(along,-bend.dot(along));
  if(bend.lengthSq()<1e-10)bend.set(0,0,-1);
  return hip.clone().addScaledVector(along,x).addScaledVector(bend.normalize(),Math.sqrt(Math.max(0,a*a-x*x)));
}
export function torsoPoints(hips,yaw,phase,intensity=1,run=0,armed=false) {
  const q=new T.Quaternion().setFromAxisAngle(V(0,1,0),-yaw);
  const local=(x,y,z)=>V(x,y,z).applyQuaternion(q).add(hips);
  const swing=Math.sin(phase*Math.PI*2)*intensity;
  const result={hips:hips.clone(),spine:local(0,.13,-.025*run),chest:local(0,.35,-.06*run),neck:local(0,.49,-.07*run),head:local(0,.61,-.07*run)};
  for(const [side,sign] of [['left',-1],['right',1]]) {
    const armSwing=sign*swing*(.13+.08*run);
    result[side+'Shoulder']=local(sign*.1,.42,sign*swing*.02);
    result[side+'Arm']=local(sign*.2,.42,sign*swing*.02);
    result[side+'Forearm']=local(sign*.22,.17,armed?-.16:armSwing);
    result[side+'Hand']=local(sign*.19,armed?.20:-.04,armed?-.38:armSwing*1.7-.03-run*.12);
  }
  return result;
}

const LINKS=[['hips','spine'],['spine','chest'],['chest','neck'],['neck','head']];
for(const s of ['left','right'])LINKS.push(['hips',s+'Thigh'],[s+'Thigh',s+'Shin'],[s+'Shin',s+'Foot'],[s+'Foot',s+'Toe'],['chest',s+'Shoulder'],[s+'Shoulder',s+'Arm'],[s+'Arm',s+'Forearm'],[s+'Forearm',s+'Hand']);
LINKS.push(['nonAccum','hips'],['nonAccum','spine'],['spine','spine1'],['spine1','chest'],['neck','neck1'],['neck1','head'],['neck','leftShoulder'],['neck','rightShoulder']);
export class Mannequin {
  constructor(scene,color) {
    this.group=new T.Group();scene.add(this.group);this.links=[];this.joints=[];
    const mat=new T.MeshStandardMaterial({color,roughness:.6,metalness:.1});
    const sphere=new T.SphereGeometry(1,12,8),cylinder=new T.CylinderGeometry(1,1,1,10);
    for(const [a,b] of LINKS) {
      const m=new T.Mesh(cylinder,mat);this.group.add(m);this.links.push({a,b,m});
    }
    for(const name of ['hips','head','leftShin','rightShin','leftFoot','rightFoot','chest']) {
      const m=new T.Mesh(sphere,mat);this.group.add(m);this.joints.push({name,m});
    }
    this.axes=new T.AxesHelper(.18);this.group.add(this.axes);this.axes.visible=false;
    this.nose=new T.Mesh(new T.ConeGeometry(.045,.11,8),new T.MeshStandardMaterial({color:0xf6ecd6}));this.group.add(this.nose);
  }
  show(points,root,yaw) {
    const offset=V(-root.x,0,-root.z);
    for(const {a,b,m} of this.links) {
      if(points.nonAccum&&((a==='hips'&&b==='spine')||(a==='spine'&&b==='chest')||(a==='neck'&&b==='head')||(a==='chest'&&b.endsWith('Shoulder')))){m.visible=false;continue;}
      if(!points[a]||!points[b]){m.visible=false;continue;}m.visible=true;
      const delta=points[b].clone().sub(points[a]);
      m.position.copy(points[a]).addScaledVector(delta,.5).add(offset);
      m.quaternion.setFromUnitVectors(V(0,1,0),delta.clone().normalize());
      const radius=a.includes('Thigh')?.065:a.includes('Shin')?.048:a==='spine'?.13:a==='hips'&&b==='spine'?.12:.035;
      m.scale.set(radius,Math.max(.001,delta.length()),radius);
    }
    for(const {name,m} of this.joints) {
      if(!points[name]){m.visible=false;continue;}m.visible=true;
      m.position.copy(points[name]).add(offset);
      const r=name==='head'?.105:name==='chest'?.14:name==='hips'?.10:.055;
      m.scale.set(r,r,r);
    }
    const forward=V(Math.sin(yaw),0,-Math.cos(yaw));
    this.nose.position.copy(points.head).add(offset).addScaledVector(forward,.115);
    this.nose.quaternion.setFromUnitVectors(V(0,1,0),forward);
  }
  showBoneAxes(points,rotations,name,root) {
    this.axes.visible=!!(points[name]&&rotations?.[name]);
    if(!this.axes.visible)return;
    this.axes.position.copy(points[name]).add(V(-root.x,0,-root.z));
    this.axes.quaternion.fromArray(rotations[name]);
  }
}
