#pragma once
namespace fpa::weapon_motion {
#ifdef FPA_WEAPON_REVIEW
inline bool reviewMechanics=false;
#endif
enum class Family {pistol,rifle,revolver,sniper,minigun,energyRifle,heavyRight};
struct Profile {Family family;bool reload;bool mechanical;const char* label;};
// Fallout 3 WEAP type and reload-animation byte, verified against the installed
// master. A rifle-shaped object is not evidence of a detachable magazine.
inline Profile profile(unsigned type,unsigned reload){
#ifdef FPA_WEAPON_REVIEW
 if(reviewMechanics&&type==9&&reload==0)return {Family::energyRifle,true,true,"OFFLINE ONLY: Fat Man mechanism review"};
 if(reviewMechanics&&type==9&&reload==4)return {Family::energyRifle,true,true,"OFFLINE ONLY: missile launcher mechanism review"};
 if(reviewMechanics&&type==3&&(reload==4||reload==10))return {Family::revolver,true,true,"OFFLINE ONLY: revolver hinges; loader pending"};
 if(reviewMechanics&&type==4&&(reload==7||reload==9))return {Family::energyRifle,true,true,"OFFLINE ONLY: removable energy pistol cell review"};
 if(reviewMechanics&&type==4&&reload==8)return {Family::energyRifle,true,true,"OFFLINE ONLY: Mesmetron battery bay review"};
 if(reviewMechanics&&type==4&&reload==5)return {Family::energyRifle,true,true,"OFFLINE ONLY: hinged laser pistol cell review"};
 if(reviewMechanics&&type==6&&reload==1)return {Family::energyRifle,true,true,"OFFLINE ONLY: plasma rifle harness review"};
 if(reviewMechanics&&type==7&&reload==1)return {Family::energyRifle,true,true,"OFFLINE ONLY: laser rifle cell review"};
 if(reviewMechanics&&type==5&&reload==3)return {Family::rifle,true,true,"OFFLINE ONLY: combat shotgun drum review"};
 if(reviewMechanics&&type==8&&reload==2)return {Family::heavyRight,true,true,"OFFLINE ONLY: gatling laser right-hand cell review"};
 if(reviewMechanics&&type==8&&reload==4)return {Family::minigun,true,true,"OFFLINE ONLY: minigun mechanics review"};
#endif
 if(type==3){
  if(reload==4||reload==10)return {Family::revolver,false,false,"revolver: speedloader contact pending"};
  if(reload==6)return {Family::rifle,true,true,"compact magazine firearm"};
  if(reload==0||reload==2)return {Family::pistol,true,true,"magazine pistol"};
  return {Family::pistol,false,false,"other pistol mechanism"};
 }
 if(type==6){
  if(reload==2)return {Family::sniper,true,true,"sniper magazine and procedural bolt"};
  if(reload==0||reload==4)return {Family::rifle,true,true,"magazine automatic rifle"};
  return {Family::rifle,false,false,"other automatic mechanism"};
 }
 if(type==8)return {Family::minigun,false,false,reload==4?"minigun: feed contact pending":"other heavy mechanism"};
 if(type==4)return {Family::pistol,false,false,"energy pistol: cell contact pending"};
 return {Family::rifle,false,false,"long gun: mechanism-specific contact pending"};
}
}
