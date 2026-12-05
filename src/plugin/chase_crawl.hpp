// CoachCrawlAnimator/CoachCrawlerPose adaptation: diagonal world-space plants,
// low horizontal torso, two-bone limbs. Fallout bones retain native lengths.
bool crawlerActor(const binding::Owner& owner){
 if(!nativeChaseActor(owner))return false;
 const auto base=read<unsigned char*>(owner.actor,0x1C);
 return (read<unsigned>(base,0xC)&0xFFFFFF)==0x805;
}
struct CrawlContact {Vec3 point{},start{},goal{};double swing{-1};};
struct CrawlState {void* actor{};void* cell{};Object* root{};Vec3 origin{};double time{};CrawlContact contacts[4]{};} crawl;
void chaseCrawlApply(Object* root,const binding::Owner& owner,double now){
 surfaceObserve(owner,now);
 if(owner.lifeState){crawl={};return;}
 Object* live[256]{};const unsigned n=chaseTree(root,live);
 auto find=[&](const char* name)->Object*{for(unsigned i=0;i<n;i++)if(live[i]->name&&!strcmp(live[i]->name,name))return live[i];return nullptr;};
 Object* pelvis=find("Bip01 Pelvis"),*chest=find("Bip01 Spine2"),*head=find("Bip01 Head");
 Object* limbs[4][3]={{find("Bip01 R UpperArm"),find("Bip01 R Forearm"),find("Bip01 R Hand")},
 {find("Bip01 L UpperArm"),find("Bip01 L Forearm"),find("Bip01 L Hand")},
 {find("Bip01 R Thigh"),find("Bip01 R Calf"),find("Bip01 R Foot")},
 {find("Bip01 L Thigh"),find("Bip01 L Calf"),find("Bip01 L Foot")}};
 if(!chest)chest=find("Bip01 Spine1");
 Object* spine=find("Bip01 Spine");
 if(!pelvis||!spine||!chest||!head)return;
 for(auto& limb:limbs)for(auto* bone:limb)if(!bone)return;
 for(unsigned i=0;i<n;i++)if(!valid(live[i]->world))return;
 const Vec3 origin{read<float>(owner.actor,0x2C)/70.,read<float>(owner.actor,0x34)/70.,-read<float>(owner.actor,0x30)/70.};
 const double yaw=read<float>(owner.actor,0x28),dt=now-crawl.time;
 if(!finite(origin)||!std::isfinite(yaw))return;
 const Vec3 forward{std::sin(yaw),0,-std::cos(yaw)},right{std::cos(yaw),0,std::sin(yaw)};
 const bool reset=crawl.actor!=owner.actor||crawl.root!=root||crawl.cell!=owner.cell||dt<0||dt>.3||length(origin-crawl.origin)>2;
 Vec3 velocity=reset||dt<.001?Vec3{}:(origin-crawl.origin)*(1/dt);
 velocity.y=0;if(length(velocity)>6)velocity=velocity*(6/length(velocity));
 const bool moving=length(velocity)>.1;
 crawl.actor=owner.actor;crawl.root=root;crawl.cell=owner.cell;crawl.time=now;crawl.origin=origin;
 // Save every live transform before changing geometry; the existing restore
 // pass checks pointer membership and exact posed bytes before restoring it.
 chaseRun.count=0;
 for(unsigned i=0;i<n;i++){auto& b=chaseRun.bones[chaseRun.count++];b={live[i],live[i]->world,live[i]->world};}
 auto descendant=[](Object* child,Object* parent){for(unsigned j=0;child&&j<50;j++,child=child->parent)if(child==parent)return true;return false;};
 auto transform=[&](Object* bone,Quat q,Vec3 shift=Vec3{}){
  const Vec3 pivot=position(bone->world);
  for(unsigned i=0;i<n;i++)if(descendant(live[i],bone)){
   auto& t=live[i]->world;setPosition(t,pivot+rotate(q,position(t)-pivot)+shift);t.rotation=rotated(t.rotation,q);
  }
 };
 const Quat body=swing(position(chest->world)-position(pelvis->world),forward+Vec3{0,.12,0});
 const Vec3 targetHip=origin+forward*(-.23)+Vec3{0,.52+.015*std::sin(now*8),0};
 // Pelvis and Spine are siblings in the Fallout skeleton. Apply one rigid
 // transform to both anatomical branches about the SAME pelvis pivot, while
 // leaving Bip01/NonAccum world placement untouched. Also supports nested rigs.
 const Vec3 oldHip=position(pelvis->world);
 for(unsigned i=0;i<n;i++)if(descendant(live[i],pelvis)||descendant(live[i],spine)){
  auto& t=live[i]->world;
  setPosition(t,targetHip+rotate(body,position(t)-oldHip));
  t.rotation=rotated(t.rotation,body);
 }
 // Counter-rotate the head so it keeps looking ahead rather than into the floor.
 transform(head,inverse(body));
 for(int i=0;i<4;i++){
  const bool arm=i<2;const double side=i%2==0?1:-1;
  Vec3 candidate=origin+right*(side*(arm?.30:.25))+forward*(arm?.43:-.52)+velocity*.035;
  candidate.y+=arm?.07:.10;
  if(groundAvailable&&owner.cell&&!surface.state.active){
   float start[3]={float(candidate.x*70),float(-candidate.z*70),float((origin.y+.7)*70)};
   float end[3]={start[0],start[1],float((origin.y-.7)*70)};
   world_ground_query::Hit hit{};
   if(world_ground_query::cast(owner.cell,start,end,hit)&&hit.normal[2]>.45)candidate.y=hit.point[2]/70.+(arm?.07:.10);
  }
  auto& c=crawl.contacts[i];
  if(reset){c.point=c.start=c.goal=candidate;c.swing=-1;}
  const double error=length(candidate-c.point);
  const bool active=((int(now/std::clamp(.27-length(velocity)*.035,.12,.23))&1)==0)==(i==0||i==3);
  if(c.swing<0&&error>.14&&((moving&&active)||error>.50)){c.start=c.point;c.goal=candidate;c.swing=0;}
  if(c.swing>=0){
   c.swing=std::min(1.,c.swing+std::clamp(dt,0.,.05)/std::clamp(.21-length(velocity)*.025,.11,.19));
   const double ease=c.swing*c.swing*(3-2*c.swing);
   c.point=c.start*(1-ease)+c.goal*ease+Vec3{0,.14*std::sin(c.swing*3.141592653589793),0};
   if(c.swing>=1)c.swing=-1;
  }
  if(surface.state.active&&surface.identity==owner.actor){
   const double phase=now*9+((i==0||i==3)?0:3.141592653589793);
   c.point=candidate+forward*(.18*std::cos(phase))+Vec3{0,.13*std::max(0.,std::sin(phase)),0};
  }
  auto* a=limbs[i][0];auto* b=limbs[i][1];auto* e=limbs[i][2];
  const Vec3 pa=position(a->world),pb=position(b->world),pe=position(e->world);
  const Vec3 pole=pa+right*(side*.65)+forward*(arm?-.35:.45)+Vec3{0,-.15,0};
  const auto solution=solveTwoBone({pa,c.point,pole,length(pb-pa),length(pe-pb)});
  if(solution.status!=SolveStatus::invalid){
   transform(a,swing(pb-pa,solution.joint-pa));
   transform(b,swing(position(e->world)-position(b->world),solution.end-position(b->world)));
  }
 }
 // Rotate the complete solved crawl onto the actual collision surface.
 // The actor reference is moved by the separate main-thread movement timer.
 if(surface.state.active&&surface.identity==owner.actor){
  const Vec3 normal=surface.state.normal;
  const Quat tilt=swing(Vec3{0,1,0},normal);
  Vec3 heading=surface.state.forward-normal*dot(surface.state.forward,normal);
  const Quat orient=swing(rotate(tilt,forward),crawler_surface::unit(heading,rotate(tilt,forward)))*tilt;
  for(unsigned i=0;i<n;i++)if(descendant(live[i],pelvis)||descendant(live[i],spine)){
   auto& t=live[i]->world;setPosition(t,surface.state.point+rotate(orient,position(t)-origin));t.rotation=rotated(t.rotation,orient);
  }
 }
 bool ok=true;for(unsigned i=0;i<n;i++)if(!valid(live[i]->world)||length(position(live[i]->world)-origin)>5)ok=false;
 for(unsigned i=0;i<chaseRun.count;i++){
  auto& b=chaseRun.bones[i];if(!ok)b.node->world=b.native;b.posed=b.node->world;
 }
}
