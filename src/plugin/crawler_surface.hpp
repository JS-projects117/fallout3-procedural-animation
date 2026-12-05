#pragma once
// Collision-driven crawler traversal in solver coordinates (+Y up, metres).
// Native AI remains responsible for ground pursuit. No unsupported air motion.
namespace fpa::crawler_surface {
struct Hit {Vec3 point{},normal{};};
using Cast=bool(*)(void*,Vec3,Vec3,Hit&);
inline Vec3 unit(Vec3 v,Vec3 fallback={0,1,0}){double n=length(v);return n>.0001?v*(1/n):fallback;}
struct State {bool active{};Vec3 point{},normal{0,1,0},forward{0,0,-1},safeGround{},destination{};double age{},cooldown{3};};
inline bool floor(void* ctx,Cast cast,Vec3 p,Hit& h){return cast(ctx,p+Vec3{0,.3,0},p-Vec3{0,8,0},h)&&h.normal.y>.65;}
inline void release(State& s,void* ctx,Cast cast){
 Hit h{};s.destination=floor(ctx,cast,s.point+s.normal*.8,h)?h.point+Vec3{0,.06,0}:s.safeGround;
 s.active=false;s.cooldown=8;s.age=0;
}
inline void step(State& s,void* ctx,Cast cast,Vec3 actor,Vec3 target,double dt){
 if(!finite(actor)||!finite(target)||dt<=0||dt>.2)return;
 s.cooldown=std::max(0.,s.cooldown-dt);
 const Vec3 up{0,1,0};
 if(!s.active){
  if(s.cooldown>0||length(target-actor)<2)return;
  Vec3 toward=target-actor;toward.y=0;toward=unit(toward,{0,0,-1});
  Vec3 side{-toward.z,0,toward.x};
  // Seek a wall ahead or on either flank. Never attach to actors or props.
  for(Vec3 direction:{toward,side,side*(-1)}){
   Hit h{},g{};
   if(cast(ctx,actor+up*.65,actor+up*.65+direction*1.1,h)&&std::abs(h.normal.y)<.35&&floor(ctx,cast,actor,g)){
    s.active=true;s.point=h.point;s.normal=unit(h.normal);s.forward=up;s.safeGround=g.point+up*.05;s.age=0;
    s.destination=s.point+s.normal*.55-up*.5;return;
   }
  }
  s.cooldown=.35;return;
 }
 s.age+=dt;
 Vec3 toward=target-s.point;Vec3 horizontal=toward;horizontal.y=0;
 if(s.age>14||(s.normal.y<-.65&&length(horizontal)<1.25)||length(target-actor)>25){release(s,ctx,cast);return;}
 Vec3 direction;
 if(std::abs(s.normal.y)<.5){
  Vec3 lateral=horizontal-s.normal*dot(horizontal,s.normal);
  direction=unit(up+unit(lateral,{0,0,0})*.25);
 }else direction=unit(toward-s.normal*dot(toward,s.normal),s.forward);
 const Vec3 ahead=s.point+direction*(1.5*dt);
 Hit h{};const Vec3 probe=s.point+s.normal*.55;
 // Concave edge: the forward ray encounters the ceiling before crossing it.
 if(cast(ctx,probe,probe+direction*.65,h)&&dot(h.normal,s.normal)<.7&&h.normal.y<.4){
  s.point=h.point;s.normal=unit(h.normal);
  Vec3 projected=toward-s.normal*dot(toward,s.normal);s.forward=unit(projected,direction);
 }else if(cast(ctx,ahead+s.normal*.75,ahead-s.normal*.3,h)&&dot(h.normal,s.normal)>.5){
  s.point=h.point;s.normal=unit(h.normal);s.forward=direction;
 }else {release(s,ctx,cast);return;}
 // All four limb zones need nearby static support; fail back to native ground AI at holes/edges.
 const Vec3 right=unit(Vec3{s.forward.y*s.normal.z-s.forward.z*s.normal.y,s.forward.z*s.normal.x-s.forward.x*s.normal.z,s.forward.x*s.normal.y-s.forward.y*s.normal.x},{1,0,0});
 for(double side:{-.25,.25})for(double end:{-.35,.35}){
  const Vec3 p=s.point+right*side+s.forward*end;Hit contact{};
  if(!cast(ctx,p+s.normal*.7,p-s.normal*.3,contact)){release(s,ctx,cast);return;}
 }
 s.destination=s.point+s.normal*.55-up*.5;
}
}
