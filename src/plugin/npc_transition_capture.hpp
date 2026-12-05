#pragma once
// Included inside the bridge's anonymous namespace after finishNpcImpactGuarded.
// Read-only, opt-in diagnostic. All retained native addresses are identity tokens;
// every later sample walks the current borrowed graph again before reading it.
namespace npc_capture {
constexpr unsigned jointCount=21,maxActors=3,bufferSize=32768;
constexpr unsigned long long byteLimit=96ull*1024*1024,durationMs=90000;
struct Joint {
 bool valid{},parentValid{};std::uintptr_t identity{},parent{};
 Vec3 p{},parentP{};Quat q{},parentQ{};
};
struct Snapshot {
 Joint joints[jointCount]{};Vec3 root{};double yaw{};
 std::uintptr_t skeleton{},parent{};unsigned long long tick{};bool valid{};
};
struct Slot {
 unsigned form{};std::uintptr_t actor{},loadedRoot{};
 unsigned long long last{},seen{};Snapshot base{};bool pending{};
};
Slot slots[maxActors]{};
bool configured=false,enabledCapture=false,stopped=false;
FILE* output=nullptr;unsigned long long started{},written{},faults{};

void configure(){
 if(configured)return;configured=true;
 wchar_t path[MAX_PATH]{};const auto n=GetModuleFileNameW(nullptr,path,MAX_PATH);
 if(!n||n>=MAX_PATH)return;auto slash=wcsrchr(path,L'\\');if(!slash)return;
 const auto remaining=MAX_PATH-size_t(slash+1-path);
 if(wcscpy_s(slash+1,remaining,L"Data\\FOSE\\Plugins\\FalloutMesquidaMotion.ini"))return;
 enabledCapture=GetPrivateProfileIntW(L"Diagnostics",L"NpcCapture",0,path)!=0;
}
bool active(const binding::Owner& owner,unsigned long long now){
 configure();
 if(!enabledCapture||stopped||owner.isPlayer||!owner.actor||!owner.loadedRoot||owner.lifeState)return false;
 if(started&&(now<started||now-started>durationMs)){stopped=true;if(output){fclose(output);output=nullptr;}return false;}
 return true;
}
Slot* slot(const binding::Owner& owner,bool allocate){
 const auto now=GetTickCount64();
 for(auto& s:slots)if(s.form&&now>=s.seen&&now-s.seen>2000)s={};
 for(auto& s:slots)if(s.form==owner.formId&&s.form){
  const auto actor=reinterpret_cast<std::uintptr_t>(owner.actor),root=reinterpret_cast<std::uintptr_t>(owner.loadedRoot);
  if(s.actor!=actor||s.loadedRoot!=root){s={};s.form=owner.formId;s.actor=actor;s.loadedRoot=root;}
  s.seen=now;return &s;
 }
 if(allocate)for(auto& s:slots)if(!s.form){s.form=owner.formId;s.actor=reinterpret_cast<std::uintptr_t>(owner.actor);s.loadedRoot=reinterpret_cast<std::uintptr_t>(owner.loadedRoot);s.seen=now;return &s;}
 return nullptr;
}
bool candidate(const binding::Owner& owner){
 bool capacity=false;for(const auto& s:slots)if(!s.form){capacity=true;break;}
 if(!capacity||!owner.process)return false;
 auto anim=call<void*>(owner.process,109*4);if(!anim)return false;
 for(unsigned i=0;i<8;i++){
  auto clip=read<void*>(anim,0xE0+i*4);if(!clip||!read<unsigned>(clip,0x44))continue;
  const auto group=read<unsigned short>(anim,0x4C+i*2)&255;
  if(weapon_motion::directionalMove(group)||landingOrFallClip(group)||group==168)return true;
 }
 return false;
}
bool snapshot(Object* branch,const binding::Owner& owner,Snapshot& out){
 out={};if(!branch)return false;
 Object* tree[256]{};unsigned size=0;
 if(!gatherBoundNodes(branch,tree,size,0))return false;
 out.root={read<float>(owner.actor,0x2C)/70.,read<float>(owner.actor,0x34)/70.,-read<float>(owner.actor,0x30)/70.};
 out.yaw=read<float>(owner.actor,0x28);if(!finite(out.root)||!std::isfinite(out.yaw))return false;
 Object* nonAccum=nullptr;
 for(unsigned i=0;i<size;i++)if(tree[i]->name&&!strcmp(tree[i]->name,"Bip01 NonAccum")){nonAccum=tree[i];break;}
 if(!nonAccum)return false;
 out.skeleton=reinterpret_cast<std::uintptr_t>(nonAccum);out.parent=reinterpret_cast<std::uintptr_t>(nonAccum->parent);
 unsigned found=0;
 for(unsigned j=0;j<jointCount;j++)for(unsigned i=0;i<size;i++){
  auto node=tree[i];if(!node->name||strcmp(node->name,names[j]))continue;
  if(!valid(node->world))return false;
  auto& value=out.joints[j];value.identity=reinterpret_cast<std::uintptr_t>(node);value.parent=reinterpret_cast<std::uintptr_t>(node->parent);
  value.p=position(node->world)-out.root;value.q=runtime::rotation(node->world.rotation);value.valid=true;
  // Parent must belong to this current traversal. Never follow an unchecked
  // parent outside it, and never substitute the previous sampled parent.
  for(unsigned k=0;k<size;k++)if(tree[k]==node->parent&&valid(tree[k]->world)){
   value.parentP=position(tree[k]->world)-out.root;value.parentQ=runtime::rotation(tree[k]->world.rotation);value.parentValid=true;break;
  }
  ++found;break;
 }
 out.tick=GetTickCount64();out.valid=found==jointCount;return out.valid;
}
void nativeImpl(Object* branch,const binding::Owner& owner){
 const auto now=GetTickCount64();if(!active(owner,now))return;
 auto s=slot(owner,false);if(s&&now>=s->last&&now-s->last<33)return;
 if(!s&&!candidate(owner))return;
 if(s)s->pending=false;
 Snapshot current{};if(!snapshot(branch,owner,current))return;
 if(!s)s=slot(owner,true);if(!s)return;
 s->base=current;s->pending=true;
}
struct Text {
 char data[bufferSize]{};unsigned used{};bool good{true};
 template<class... Args>void put(const char* format,Args... args){
  if(!good)return;const int n=_snprintf_s(data+used,bufferSize-used,_TRUNCATE,format,args...);
  if(n<0){good=false;return;}used+=unsigned(n);
 }
 void vector(Vec3 p){put("[%.7f,%.7f,%.7f]",p.x,p.y,p.z);}
 void rotation(Quat q){put("[%.8f,%.8f,%.8f,%.8f]",q.x,q.y,q.z,q.w);}
};
const char* boolean(bool b){return b?"true":"false";}
bool open(){
 if(output)return true;wchar_t path[MAX_PATH]{};
 const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);if(!n||n>=MAX_PATH)return false;
 if(wcscat_s(path,L"\\FalloutProceduralAnimation"))return false;CreateDirectoryW(path,nullptr);
 const auto end=wcslen(path);if(swprintf_s(path+end,MAX_PATH-end,L"\\npc-transitions-%lu.jsonl",GetCurrentProcessId())<0)return false;
 output=_wfsopen(path,L"wb",_SH_DENYNO);return output!=nullptr;
}
void finalImpl(Object* parent,const binding::Owner& owner){
 const auto now=GetTickCount64();if(!active(owner,now))return;
 auto s=slot(owner,false);if(s&&now>=s->last&&now-s->last<33){s->pending=false;return;}
 if(!s&&!candidate(owner))return;
 Snapshot current{};if(!snapshot(parent,owner,current)){if(s)s->pending=false;return;}
 if(!s)s=slot(owner,true);if(!s)return;
 const bool baseline=s->pending&&s->base.valid&&current.tick>=s->base.tick&&current.tick-s->base.tick<=100
  &&s->base.skeleton==current.skeleton&&s->base.parent==reinterpret_cast<std::uintptr_t>(parent);
 s->pending=false;
 const bool state=baseline&&actorFormId==owner.formId&&!actorIsPlayer;
 const bool supportFresh=state&&landingGate.last>=0&&std::abs(double(now)*.001-landingGate.last)<=.1;
 std::uintptr_t controllerIdentity{};int controller=-1;int groups[8]={-1,-1,-1,-1,-1,-1,-1,-1};bool idleKnown=false,scripted=false,queued=false;
 if(owner.process){
  if(auto cc=call<void*>(owner.process,0x288)){controllerIdentity=reinterpret_cast<std::uintptr_t>(cc);controller=int(read<unsigned>(cc,0x270));}
  if(auto anim=call<void*>(owner.process,109*4)){
   const auto idle=native_idle::read(anim);idleKnown=idle.valid;scripted=native_idle::blocking(idle);queued=idle.pending!=0;
   for(unsigned i=0;i<8;i++){auto clip=read<void*>(anim,0xE0+i*4);if(clip&&read<unsigned>(clip,0x44))groups[i]=read<unsigned short>(anim,0x4C+i*2)&255;}
  }
 }
 Text text;
 text.put("{\"schema\":2,\"actor\":%u,\"tick\":%llu,\"stage\":\"parent_complete\",\"root\":",owner.formId,current.tick);text.vector(current.root);
 text.put(",\"yaw\":%.8f,\"skeleton\":\"%08X\",\"controller\":%u,\"controllerState\":%d,\"supported\":%s,\"flight\":%s,\"source\":",
  current.yaw,unsigned(current.skeleton),unsigned(controllerIdentity),controller,controller==0?"true":supportFresh?boolean(actorGrounded):"null",supportFresh?boolean(landingGate.flight):"null");
 if(state)text.put("%u",unsigned(transitionSource));else text.put("null");
 text.put(",\"scripted\":%s,\"queuedIdle\":%s,\"nativeOnly\":%s,\"groups\":[",idleKnown?boolean(scripted):"null",idleKnown?boolean(queued):"null",state&&(!enabled||faulted)?"true":"null");
 for(unsigned i=0;i<8;i++)text.put("%s%d",i?",":"",groups[i]);
 text.put("],\"planted\":");
 if(state&&transitionSource==PoseSource::proceduralGround&&transitionFinished)text.put("[%s,%s]",boolean(transitionPlanted[0]),boolean(transitionPlanted[1]));else text.put("null");
 text.put(",\"baselineStage\":%s,\"baselineAgeMs\":",baseline?"\"nonaccum_complete_pre_overlay\"":"null");
 if(baseline)text.put("%llu",current.tick-s->base.tick);else text.put("null");
 text.put(",\"faults\":%llu,\"joints\":[",faults);
 for(unsigned j=0;j<jointCount;j++){
  const auto& v=current.joints[j];const auto& b=s->base.joints[j];const bool paired=baseline&&v.identity==b.identity&&v.parent==b.parent;
  text.put("%s{\"name\":\"%s\",\"parent\":",j?",":"",names[j]);
  int namedParent=-1;for(unsigned k=0;k<jointCount;k++)if(current.joints[k].identity==v.parent)namedParent=int(k);
  if(namedParent>=0)text.put("\"%s\"",names[namedParent]);else text.put("null");
  text.put(",\"p\":");text.vector(v.p);text.put(",\"q\":");text.rotation(v.q);
  text.put(",\"parent_p\":");if(v.parentValid)text.vector(v.parentP);else text.put("null");
  text.put(",\"parent_q\":");if(v.parentValid)text.rotation(v.parentQ);else text.put("null");
  text.put(",\"native\":");if(paired)text.vector(b.p);else text.put("null");
  text.put(",\"native_q\":");if(paired)text.rotation(b.q);else text.put("null");
  text.put(",\"native_parent_p\":");if(paired&&b.parentValid)text.vector(b.parentP);else text.put("null");
  text.put(",\"native_parent_q\":");if(paired&&b.parentValid)text.rotation(b.parentQ);else text.put("null");text.put("}");
 }
 text.put("]}\n");if(!text.good)return;
 if(written+text.used>byteLimit){stopped=true;if(output){fclose(output);output=nullptr;}return;}
 if(!open()){stopped=true;return;}
 if(fwrite(text.data,1,text.used,output)!=text.used){stopped=true;fclose(output);output=nullptr;return;}
 written+=text.used;s->last=now;if(!started)started=now;
 // Flush each bounded sample so a crash never hides the last completed poses.
 if(fflush(output)){stopped=true;fclose(output);output=nullptr;}
}
void native(Object* branch,const binding::Owner& owner) noexcept {
 __try{nativeImpl(branch,owner);}__except(EXCEPTION_EXECUTE_HANDLER){if(++faults>=3)stopped=true;for(auto& s:slots)s.pending=false;}
}
void final(Object* parent,const binding::Owner& owner) noexcept {
 __try{finalImpl(parent,owner);}__except(EXCEPTION_EXECUTE_HANDLER){if(++faults>=3)stopped=true;for(auto& s:slots)s.pending=false;}
}
}
