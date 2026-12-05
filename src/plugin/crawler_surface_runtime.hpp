// Main-thread native command adapter. Scene callbacks publish identity only;
// movement is applied by a timer, outside the skeleton traversal.
struct CrawlCommands {unsigned version;const CommandInfo*(*start)();const CommandInfo*(*end)();const CommandInfo*(*opcode)(unsigned);const CommandInfo*(*name)(const char*);};
CrawlCommands* crawlCommands{};
struct SurfaceRuntime {crawler_surface::State state;unsigned id{};void* identity{};void* cell{};void* root{};double seen{},last{};bool restrained{};} surface;
DWORD surfaceThread{};
struct SurfaceScript {alignas(4) unsigned char script[0x54]{};unsigned locals[5]{};} surfaceScript;
bool surfaceCommand(const char* name,void* actor,int value=0,char axis=0,double number=0,double* resultOut=nullptr){
 if(!crawlCommands)return false;
 const CommandInfo* cmd=crawlCommands->name(name);if(!cmd)return false;
 unsigned char bytes[20]{};unsigned short count=0;unsigned size=2;
 if(axis){count=2;bytes[size++]=axis;bytes[size++]='z';memcpy(bytes+size,&number,8);size+=8;}
 else if(cmd->numParams){count=1;bytes[size++]='n';memcpy(bytes+size,&value,4);size+=4;}
 memcpy(bytes,&count,2);unsigned offset=0;double result=0;
 *reinterpret_cast<unsigned*>(surfaceScript.script+8)=8;
 surfaceScript.locals[0]=reinterpret_cast<unsigned>(surfaceScript.script);
 bool ok=cmd->execute(cmd->params,bytes,reinterpret_cast<TESObjectREFR*>(actor),nullptr,reinterpret_cast<Script*>(surfaceScript.script),reinterpret_cast<ScriptEventList*>(surfaceScript.locals),&result,&offset);
 if(resultOut)*resultOut=result;return ok;
}
bool surfaceCast(void* cell,Vec3 a,Vec3 b,crawler_surface::Hit& h){
 float from[3]={float(a.x*70),float(-a.z*70),float(a.y*70)},to[3]={float(b.x*70),float(-b.z*70),float(b.y*70)};
 world_ground_query::Hit hit{};if(!groundAvailable||!world_ground_query::cast(cell,from,to,hit))return false;
 h.point={hit.point[0]/70.,hit.point[2]/70.,-hit.point[1]/70.};h.normal={hit.normal[0],hit.normal[2],-hit.normal[1]};return true;
}
Vec3 surfacePosition(void* actor){return {read<float>(actor,0x2C)/70.,read<float>(actor,0x34)/70.,-read<float>(actor,0x30)/70.};}
void surfaceMove(void* actor,Vec3 p){
 if(!finite(p))return;
 surfaceCommand("SetPos",actor,0,'X',p.x*70);surfaceCommand("SetPos",actor,0,'Y',-p.z*70);surfaceCommand("SetPos",actor,0,'Z',p.y*70);
}
void surfaceObserve(const binding::Owner& owner,double now){
 if(!crawlCommands)return;
 if(surface.identity!=owner.actor||surface.root!=owner.loadedRoot||surface.cell!=owner.cell){
  surface={};surface.id=owner.formId;surface.identity=owner.actor;surface.root=owner.loadedRoot;surface.cell=owner.cell;
  // Clears restraint persisted in a save taken during a climb, once per load.
  surface.restrained=true;
 }
 surface.seen=now;
}
void surfaceTick(){
 const double now=GetTickCount64()*.001,dt=now-surface.last;surface.last=now;
 if(!surface.id||!crawlCommands)return;
 auto lookup=reinterpret_cast<void*(__cdecl*)(unsigned)>(0x455190);
 void* actor=lookup(surface.id);if(actor!=surface.identity){surface={};return;}
 auto release=[&](bool land){
  if(surface.state.active&&land){crawler_surface::release(surface.state,surface.cell,surfaceCast);surfaceMove(actor,surface.state.destination);}
  surface.state.active=false;if(surface.restrained)surfaceCommand("SetRestrained",actor,0);surface.restrained=false;
 };
 void* loaded=read<void*>(actor,0x5C);
 void* player=*reinterpret_cast<void**>(0x107A104);
 if(!player||read<unsigned>(actor,0xFC)||read<unsigned>(actor,8)&0x820||read<void*>(actor,0x3C)!=surface.cell||!loaded||read<void*>(loaded,0x14)!=surface.root){release(false);surface={};return;}
 double menu=0;if(!surfaceCommand("MenuMode",nullptr,0,0,0,&menu)||menu!=0)return;
 if(now-surface.seen>.5||dt>.2||read<void*>(player,0x3C)!=surface.cell){release(true);return;}
 if(surface.restrained&&!surface.state.active){surfaceCommand("SetRestrained",actor,0);surface.restrained=false;}
 double fighting=0;surfaceCommand("IsInCombat",actor,0,0,0,&fighting);
 if(!fighting){release(true);return;}
 const bool active=surface.state.active;
 crawler_surface::step(surface.state,surface.cell,surfaceCast,surfacePosition(actor),surfacePosition(player),dt);
 if(surface.state.active){
  if(!surface.restrained){if(!surfaceCommand("SetRestrained",actor,1)){surface.state.active=false;return;}surface.restrained=true;log("Crawler attached to static surface");}
  surfaceMove(actor,surface.state.destination);
 }else if(active){surfaceMove(actor,surface.state.destination);release(false);log("Crawler returned to ground pursuit");}
}
void CALLBACK surfaceTimer(HWND,UINT,UINT_PTR,DWORD){
 if(GetCurrentThreadId()!=surfaceThread)return;
 __try{surfaceTick();}__except(EXCEPTION_EXECUTE_HANDLER){surface.state.active=false;log("Crawler movement fault; stopping surface traversal");
  __try{auto lookup=reinterpret_cast<void*(__cdecl*)(unsigned)>(0x455190);void* actor=lookup(surface.id);if(actor&&actor==surface.identity)surfaceCommand("SetRestrained",actor,0);}
  __except(EXCEPTION_EXECUTE_HANDLER){}
  crawlCommands=nullptr;}
}
void surfaceConfigure(const FOSEInterface* f){
 crawlCommands=static_cast<CrawlCommands*>(f->QueryInterface(5));
 if(!crawlCommands||crawlCommands->version!=1){crawlCommands=nullptr;return;}
 surfaceThread=GetCurrentThreadId();SetTimer(nullptr,0,20,surfaceTimer);
}
