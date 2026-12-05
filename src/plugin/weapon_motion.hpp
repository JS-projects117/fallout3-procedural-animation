#pragma once
#include "fpa/body.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
namespace fpa::weapon_motion {
enum class Clip:unsigned {aimDown,aimNeutral,aimUp,idle,reload,shoot,equip,holster,shootLast,reloadClosed};
enum class Mode:unsigned {none,relaxed,aim,fire,reload,equip,holster,jam};
constexpr unsigned jointCount=17,clipCount=10;
enum Joint:unsigned {hips,spine,chest,neck,head,leftClavicle,leftUpper,leftForearm,leftHand,rightClavicle,rightUpper,rightForearm,rightHand,weapon,magazine,bolt,auxiliary};
inline bool gun(unsigned type){return type>=3&&type<=9;}
// All two-handed firearm families retain their native weapon choreography.
// Sidearms (including energy pistols), melee and thrown weapons stay separate.
inline bool nativeLongGun(unsigned type,unsigned reload){return (type>=5&&type<=9)||(type==3&&(reload==3||reload==6));}
struct LongGunResponse {double weight,recoil;};
// Accepted carry preset, reduced 10% from the 1.5x shotgun trial.
inline double carrySwayScale(unsigned type,unsigned,Mode mode,unsigned){return gun(type)&&mode==Mode::relaxed?1.35:1.;}
struct CarrySwayGain {
 double value{1},time{-1};
 double apply(double target,double now,bool reset=false){
  const double dt=now-time;
  if(reset||time<0||dt<0||dt>.15){value=1;time=now;return value;}
  if(dt>0)value+=(target-value)*(1-std::exp(-dt/.12));
  time=now;return value;
 }
};
inline LongGunResponse longGunResponse(unsigned type,unsigned reload){
 if(type==3)return {.85,reload==3?1.20:.80};
 if(type==5)return {1.05,reload==3?1.20:1.10};
 if(type==7)return {1.0,.70};
 if(type==8)return {1.20,.65};
 if(type==9)return {1.20,1.15};
 return {1.,1.}; // Accepted assault-rifle response stays exact.
}
inline bool melee(unsigned type){return type==1||type==2;}
inline bool sidearm(unsigned type){return type==3||type==4;}
// One-handed melee carry uses the ordinary walking arms. Active attacks,
// blocks, draw and holster retain their authored upper-body action.
inline Mode meleeMode(bool drawn,bool blocking,unsigned group){
 if(group==23||group==25)return Mode::holster;
 if(group==24)return Mode::equip;
 if(!drawn)return Mode::none;
 if(blocking||(group>=139&&group<=141))return Mode::aim;
 if(group>=26&&group<=138)return Mode::fire;
 return Mode::relaxed;
}
inline bool walkingMelee(unsigned type,bool drawn,bool blocking,Mode mode){return type==1&&drawn&&!blocking&&mode==Mode::relaxed;}
// IDs verified from Fallout3.exe's animation table, not later-game SDK enums.
inline Mode mode(unsigned type,bool drawn,bool aiming,unsigned group){
 if(!gun(type))return Mode::none;
 if(group==23||group==25)return Mode::holster;
 if(group==24)return Mode::equip;
 if(!drawn)return Mode::none;
 if(group>=142&&group<=152)return Mode::reload;
 if(group>=153&&group<=163)return Mode::jam;
 if(group>=26&&group<=91)return Mode::fire;
 return aiming?Mode::aim:Mode::relaxed;
}
inline bool supportedAction(unsigned group){return(group>=17&&group<=91)||(group>=142&&group<=163);}
// HandGrip1..3 are persistent finger layers, not full-body actions. They must
// not suppress procedural locomotion or enter the weapon action clock picker.
// Only admit the specific grip requested by the equipped weapon's WEAP data.
inline bool passiveHandGrip(unsigned group,unsigned type,unsigned configuredGrip){
 return gun(type)&&group>=171&&group<=173&&group==configuredGrip;
}
// A residual upper idle must not veto an NPC actively playing a directional move.
inline bool directionalMove(unsigned group){return (group>=3&&group<=10)||group==15||group==16;}
inline bool residualNpcIdle(bool npc,bool moving,unsigned slot,unsigned group){return npc&&moving&&slot>=2&&(group==1||group==2);}
inline const char* rejectedLayer(unsigned slot,unsigned group,unsigned type,unsigned configuredGrip,bool bankReady){
 if(bankReady&&passiveHandGrip(group,type,configuredGrip))return nullptr;
 if(group==1||group==2||group>163)return "native: special animation";
 if(slot<2&&group>=23&&!(bankReady&&gun(type)&&supportedAction(group)))return "native: full-body weapon action";
 return nullptr;
}
struct Pose {Vec3 p[jointCount]{};Quat q[jointCount]{};};
struct Sequence {float duration{};std::vector<Pose> frames;};
struct Bank {
 Sequence clips[clipCount];double magazineDeparture{-1},magazineReturn{-1};bool ready{};unsigned propMask{},available{};
 bool load(const wchar_t* path){
  ready=false;FILE* f=nullptr;if(_wfopen_s(&f,path,L"rb")||!f)return false;
  std::uint32_t header[5]{};bool good=fread(header,sizeof(header),1,f)==1&&header[0]==0x314D5746&&header[1]==3&&header[2]==jointCount&&header[3]>=8&&header[3]<=clipCount&&header[4]<16;propMask=header[4];available=header[3];
  for(unsigned c=0;c<available&&good;c++){
   std::uint32_t n=0;float duration=0;good=fread(&n,4,1,f)==1&&fread(&duration,4,1,f)==1&&n>=2&&n<=36000&&std::isfinite(duration)&&duration>0&&duration<600;
   if(!good)break;auto& clip=clips[c];clip.duration=duration;clip.frames.resize(n);
   for(auto& pose:clip.frames)for(unsigned j=0;j<jointCount&&good;j++){
    float v[7]{};good=fread(v,sizeof(v),1,f)==1;
    for(float value:v)good=good&&std::isfinite(value)&&std::abs(value)<100;
    pose.p[j]={v[0],v[1],v[2]};pose.q[j]={v[6],v[3],v[4],v[5]};
    const auto q=pose.q[j];const double norm=q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z;good=good&&std::abs(norm-1)<.002;
   }
  }
  good=good&&fgetc(f)==EOF;fclose(f);ready=good;magazineDeparture=magazineReturn=-1;
  if(good&&(propMask&3)==3){
   const auto& frames=clips[unsigned(Clip::reload)].frames;const auto& first=frames.front();
   const Vec3 rest=rotate(inverse(first.q[weapon]),first.p[magazine]-first.p[weapon]);
   for(unsigned i=0;i<frames.size();i++){
    const auto& p=frames[i];const Vec3 offset=rotate(inverse(p.q[weapon]),p.p[magazine]-p.p[weapon]);
    if(length(offset-rest)>.01){const double phase=double(i)/(frames.size()-1);if(magazineDeparture<0)magazineDeparture=phase;magazineReturn=phase;}
   }
  }
  return good;
 }
 Pose sample(Clip id,double phase)const{
  Pose out{};if(!ready||!std::isfinite(phase))return out;
  if(unsigned(id)>=available)id=id==Clip::shootLast?Clip::shoot:Clip::reload;
  const auto& clip=clips[unsigned(id)];const double frame=std::clamp(phase,0.,1.)*(clip.frames.size()-1);
  const auto a=std::size_t(frame),b=std::min(a+1,clip.frames.size()-1);const double t=frame-a;
  for(unsigned j=0;j<jointCount;j++){out.p[j]=clip.frames[a].p[j]*(1-t)+clip.frames[b].p[j]*t;out.q[j]=blend(clip.frames[a].q[j],clip.frames[b].q[j],t);}
  return out;
 }
};
inline double phase(double begin,double end,double scaledTime){
 if(!std::isfinite(begin)||!std::isfinite(end)||!std::isfinite(scaledTime)||end<=begin)return 0;
 return std::clamp((scaledTime-begin)/(end-begin),0.,1.);
}
}
