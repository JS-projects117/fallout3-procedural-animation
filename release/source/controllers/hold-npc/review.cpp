#include <winsock2.h>
#include <ws2tcpip.h>
#include <chrono>
#include <unordered_map>
#include <memory>
#include "original-controller.hpp"
constexpr unsigned MAGIC=0x31415046;
struct Request{unsigned magic,session,sequence,flags;float time,x,y,z,yaw,upper,lower,width;};
struct Response{unsigned magic,session,sequence,flags;float time,yaw,points[21][3];};
static_assert(sizeof(Request)==48);static_assert(sizeof(Response)==276);
const int mapping[21]={1,10,12,13,14,2,3,4,5,15,16,17,18,6,7,8,9,19,20,21,22};
struct Actor{
 std::function<void(const Input&,Output&)> update;Output output{};Request previous{};float accumulated=0;unsigned frames=0;unsigned long long touched=0;
 Actor(Shared& shared):update(make_controller(shared)){}
};
vec3 game(vec3 p){return vec3(-p.x,p.y,-p.z);}
int main(int argc,char**argv){
 Shared shared;
 // Geometry reference is used only by the Fallout output adapter. It does not
 // modify the learned controller, its contacts, weights, or skeleton.
 array1d<vec3> refp(shared.db.nbones());array1d<quat> refq(shared.db.nbones());
 forward_kinematics_full(refp,refq,shared.db.bone_positions(0),shared.db.bone_rotations(0),shared.db.bone_parents);
 vec3 rest[21];for(int j=0;j<21;j++)rest[j]=game(quat_inv_mul_vec3(refq(0),refp(mapping[j])-refp(0)));
 const float sourceLeg=length(rest[6]-rest[5])+length(rest[7]-rest[6]);
 WSADATA wsa;if(WSAStartup(MAKEWORD(2,2),&wsa))return 3;SOCKET sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
 sockaddr_in bindto{};bindto.sin_family=AF_INET;bindto.sin_port=htons(getenv("HOLD_PORT")?static_cast<unsigned short>(atoi(getenv("HOLD_PORT"))):5182);bindto.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 int buffer=1024*1024;setsockopt(sock,SOL_SOCKET,SO_RCVBUF,(char*)&buffer,sizeof(buffer));
 if(bind(sock,(sockaddr*)&bindto,sizeof(bindto))!=0){fprintf(stderr,"Port 5182 bind failed\n");return 4;}
 std::unordered_map<unsigned,std::unique_ptr<Actor>> actors;unsigned long long lastPrune=0;fprintf(stderr,"Ready: HOLD NPC controller; isolated endpoint state; HOLD_LEARNED selects trained networks\n");fflush(stderr);
 while(true){
  Request r{};sockaddr_in sender{};int size=sizeof(sender);int n=recvfrom(sock,(char*)&r,sizeof(r),0,(sockaddr*)&sender,&size);
  if(n!=sizeof(r)||r.magic!=MAGIC||sender.sin_addr.s_addr!=htonl(INADDR_LOOPBACK))continue;
  if(!std::isfinite(r.time)||!std::isfinite(r.x)||!std::isfinite(r.z)||!std::isfinite(r.yaw)||r.upper<.15f||r.upper>1||r.lower<.15f||r.lower>1)continue;
  const auto now=GetTickCount64();
  if(now-lastPrune>1000){for(auto it=actors.begin();it!=actors.end();){if(now-it->second->touched>30000)it=actors.erase(it);else ++it;}lastPrune=now;}
  // Each game actor owns one socket. A session reset replaces only that
  // socket's controller; it cannot clear the whole crowd as the old cap did.
  const unsigned key=sender.sin_port;
  auto found=actors.find(key);
  if(found==actors.end()){
   if(actors.size()>=256){auto oldest=actors.begin();for(auto it=actors.begin();it!=actors.end();++it)if(it->second->touched<oldest->second->touched)oldest=it;actors.erase(oldest);}
   found=actors.emplace(key,std::make_unique<Actor>(shared)).first;
  }else if(found->second->frames&&found->second->previous.session!=r.session)found->second=std::make_unique<Actor>(shared);
  auto& a=*found->second;a.touched=now;if(a.frames&&r.sequence<=a.previous.sequence)continue;
  float dt=a.frames?r.time-a.previous.time:1.f/60;bool reset=!a.frames||(r.flags&1)||dt<=0||dt>.15f;
  const float motionScale=(r.upper+r.lower)/sourceLeg;vec3 velocity=reset?vec3():vec3(-(r.x-a.previous.x)/(dt*motionScale),0,-(r.z-a.previous.z)/(dt*motionScale));if(length(velocity)*motionScale>15)continue;
  quat facing=quat_from_angle_axis(-r.yaw,vec3(0,1,0));
  if(reset){a.update=make_controller(shared);a.accumulated=0;for(int k=0;k<60;k++)a.update({vec3(),facing},a.output);dt=1.f/60;}
  a.accumulated+=dt;while(a.accumulated>=1.f/60-.000001f){a.update({velocity,facing},a.output);a.accumulated-=1.f/60;}
  Response response{};response.magic=MAGIC;response.session=r.session;response.sequence=r.sequence;response.time=r.time;response.yaw=r.yaw;
  response.flags=r.flags|224u|(a.output.contacts[0]?8u:0u)|(a.output.contacts[1]?16u:0u);
  vec3 points[21];float scale=motionScale;
  for(int j=0;j<21;j++)points[j]=game(a.output.positions[mapping[j]]-a.output.positions[0])*scale;
  // Express anatomical spine, neck and clavicle deltas in the normalized
  // convention already understood by Fallout's non-stretching pose adapter.
  quat heading=a.output.rotations[0];
  // Keep genuine lateral sway, but remove excessive upper-body roll as one
  // coherent group so the arms do not retain a different lean from the chest.
  const vec3 torso=quat_inv_mul_vec3(heading,points[3]-points[1]);
  const vec3 neutralTorso=rest[3]-rest[1];
  const float neutralRoll=atan2f(neutralTorso.x,neutralTorso.y);
  const float roll=atan2f(torso.x,torso.y)-neutralRoll;
  const float targetRoll=.10471976f*tanhf(.45f*roll/.10471976f);
  const quat straighten=quat_from_angle_axis(roll-targetRoll,quat_mul_vec3(heading,vec3(0,0,1)));
  for(int j:{1,2,3,4,9,10,11,12,17,18,19,20})points[j]=points[0]+quat_mul_vec3(straighten,points[j]-points[0]);
  for(int j:{1,2,3,9,17}){
   int end=j+1;vec3 dir=quat_inv_mul_vec3(heading,game(points[end]-points[j]));dir=game(dir);
   quat delta=quat_between(normalize(rest[end]-rest[j]),normalize(dir));
   vec3 neutral=j==9?vec3(-1,0,0):j==17?vec3(1,0,0):vec3(0,1,0);
   vec3 corrected=game(quat_mul_vec3(heading,game(quat_mul_vec3(delta,neutral))));
   // Preserve the limb chain's original vectors when relocating its root.
   vec3 shift=points[j]+corrected*length(points[end]-points[j])-points[end];
   int last=j==9?12:j==17?20:4;for(int k=end;k<=last;k++)points[k]=points[k]+shift;
  }
  bool valid=true;for(int j=0;j<21;j++){valid=valid&&std::isfinite(points[j].x)&&std::isfinite(points[j].y)&&std::isfinite(points[j].z)&&length(points[j])<3;response.points[j][0]=points[j].x;response.points[j][1]=points[j].y;response.points[j][2]=points[j].z;}
  if(valid)sendto(sock,(char*)&response,sizeof(response),0,(sockaddr*)&sender,size);
  a.previous=r;a.frames++;if(a.frames%120==0){fprintf(stderr,"session=%u frames=%u valid=%d hips=%.3f chest=%.3f\n",r.session,a.frames,valid,points[0].y,points[2].y);fflush(stderr);}
 }
}

