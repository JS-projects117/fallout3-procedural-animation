// Actual adapter methods on owned scene nodes; fixed engine addresses are never
// called. Include the queue implementation to inject already-validated events.
#include "../src/plugin/body_runtime.cpp"
#include "../src/plugin/hit_events.cpp"
#include <cstdlib>
namespace {
using namespace fpa;
using namespace fpa::runtime;
struct Node {
    Object object{};unsigned pad9C{};Object** children{};
    unsigned short allocated{},size{};
};
static_assert(offsetof(Node,children)==0xA0);
Object* __fastcall asNode(Object* object,void*) {return object;}
void* table[4]={nullptr,nullptr,nullptr,reinterpret_cast<void*>(&asNode)};
void check(bool pass,const char* text){if(!pass){std::fprintf(stderr,"FAIL: %s\n",text);std::exit(1);}}
void init(Node& node,const char* name,Vec3 positionValue,Object* parent=nullptr) {
    node={};node.object.vtable=table;node.object.name=name;node.object.parent=parent;
    node.object.world.rotation={{{1,0,0},{0,1,0},{0,0,1}}};node.object.world.scale=1;
    setPosition(node.object.world,positionValue);node.object.local=node.object.world;
}
void event(ActorRuntime& runtime,impact::Region region,std::uint64_t serial) {
    hit_events::Event hit{};
    hit.region=region;hit.directionWorld={0,0,-1};hit.strength=.7;
    hit.serial=serial;hit.timestampMs=GetTickCount64();
    hit_events::queue[0]={reinterpret_cast<std::uintptr_t>(runtime.owner.actor),runtime.owner.formId,
        hit};
}
void base(ActorRuntime& runtime) {
    for(unsigned j=0;j<runtime.count;++j)runtime.saved[j].object->world=runtime.saved[j].base;
}
}
int main() {
    using namespace fpa;using namespace fpa::runtime;
    Node root,spine,head,arm,hand,leg,foot;
    init(root,"Bip01 NonAccum",{});
    init(spine,"Bip01 Spine",{0,1.2,0},&root.object);
    init(head,"Bip01 Head",{0,1.7,0},&spine.object);
    init(arm,"Bip01 L UpperArm",{-.2,1.4,0},&spine.object);
    init(hand,"Bip01 L Hand",{-.4,1.1,-.3},&arm.object);
    init(leg,"Bip01 L Thigh",{-.1,.9,0},&root.object);
    init(foot,"Bip01 L Foot",{-.1,.05,0},&leg.object);
    Object* rootChildren[]={&spine.object,&leg.object};root.children=rootChildren;root.size=2;
    Object* spineChildren[]={&head.object,&arm.object};spine.children=spineChildren;spine.size=2;
    Object* armChildren[]={&hand.object};arm.children=armChildren;arm.size=1;
    Object* legChildren[]={&foot.object};leg.children=legChildren;leg.size=1;
    ActorRuntime runtime{};runtime.owner.actor=reinterpret_cast<void*>(0x1234);runtime.owner.formId=0x14;
    check(runtime.collect(&root.object,-1,0),"owned native-layout graph collected");
    event(runtime,impact::Region::leftArm,1);
    check(runtime.applyImpacts(.016,0),"fresh hit overlays existing native pose");
    check(runtime.impactEvents==1&&length(runtime.impactState.joints[2].value)>0,"unarmed hit drives struck arm");
    check(std::abs(length(position(hand.object.world)-position(arm.object.world))-length(position(hand.object.local)-position(arm.object.local)))<1e-5,"overlay preserves segment length");
    for(unsigned j=0;j<runtime.count;++j)check(!std::memcmp(&runtime.saved[j].object->local,&runtime.saved[j].base,sizeof(Transform)),"native local transforms unchanged");
    check(length(position(leg.object.world)-position(leg.object.local))<1e-6&&length(rotationVector(rotation(leg.object.world.rotation)*inverse(rotation(leg.object.local.rotation))))<1e-6,"unrelated leg branch remains native");
    Transform once[capacity]{};for(unsigned j=0;j<runtime.count;++j)once[j]=runtime.saved[j].object->world;
    auto velocity=runtime.impactState.joints[2].velocity;
    base(runtime);runtime.applyImpacts(0,0);
    check(runtime.impactEvents==1&&length(runtime.impactState.joints[2].velocity-velocity)==0,"duplicate pass neither replays event nor advances impulse");
    for(unsigned j=0;j<runtime.count;++j)check(!std::memcmp(&runtime.saved[j].object->world,&once[j],sizeof(Transform)),"frozen residual reapplied once over restored native base");
    base(runtime);runtime.impactState={};runtime.weaponDrawn=true;
    event(runtime,impact::Region::leftArm,2);runtime.applyImpacts(.016,0);
    check(length(runtime.impactState.joints[2].value)==0&&length(runtime.impactState.joints[0].value)>0,"armed arm hit redirected to torso before grip solver");
    check(length(runtime.impactState.joints[0].velocity)<1.3,"armed redirection uses restrained severity");
    base(runtime);runtime.reactionOnly=true;runtime.rootResidual.value={.01,.02,.03};
    runtime.directionAngle=.2;runtime.stepState.initialized=true;
    auto authored=rotationExp({.2,-.1,.05});runtime.transform(runtime.find("Bip01 Spine"),authored);
    auto before=rotation(spine.object.world.rotation);runtime.applyImpacts(0,0);
    check(length(rotationVector(rotation(spine.object.world.rotation)*inverse(before)))<.1,"reaction overlays rather than replaces current action pose");
    auto expected=rotationExp(runtime.impactState.joints[0].value)*before;
    check(length(rotationVector(rotation(spine.object.world.rotation)*inverse(expected)))<1e-6,"authored action rotation composed with actual residual in correct order");
    check(length(rotationVector(rotation(spine.object.world.rotation)*inverse(before)))>1e-6,"reaction retains a visible nonzero residual over authored pose");
    check(runtime.directionAngle==.2&&runtime.stepState.initialized&&runtime.rootResidual.value.y==.02,"impact method does not run locomotion/rest-pose shaping");
    impactsEnabled=false;base(runtime);event(runtime,impact::Region::head,3);
    check(!runtime.applyImpacts(.016,0)&&length(runtime.impactState.joints[0].velocity)==0,"disabled impact clears residual without touching pose");
    check(!std::memcmp(&spine.object.world,&spine.object.local,sizeof(Transform)),"disabled feature leaves native pose intact");
    impactsEnabled=true;hit_events::setEnabled(false);
    // action() has an early disabled gate before any absolute engine address.
    enabled=false;float time{};unsigned group{};
    check(!runtime.action(time,group).skeletonSupported,"disabled native policy excludes overlay before engine reads");
    std::puts("Impact adapter additivity, armed routing and duplicate-pass tests passed");
}
