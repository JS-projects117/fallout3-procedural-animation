// Exercise the native adapter's actual graph transforms and transactional grip
// methods using owned synthetic nodes. No fixed game address is accessed.
#include "../src/plugin/body_runtime.cpp"
#include <cstdlib>

namespace {
using namespace fpa;
using namespace fpa::runtime;
struct Node {
    Object object{};
    unsigned pad9C{};
    Object** children{};
    unsigned short allocated{},size{};
};
static_assert(offsetof(Node,children)==0xA0);
Object* __fastcall asNode(Object* object,void*) {return object;}
void* table[4]={nullptr,nullptr,nullptr,reinterpret_cast<void*>(&asNode)};
void check(bool condition,const char* message) {
    if(!condition){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}
}
void init(Node& node,const char* name,Vec3 point,Object* parent=nullptr) {
    node={};node.object.vtable=table;node.object.name=name;node.object.parent=parent;
    node.object.world.rotation={{{1,0,0},{0,1,0},{0,0,1}}};
    node.object.world.scale=1;setPosition(node.object.world,point);node.object.local=node.object.world;
}
}
int main() {
    using namespace fpa;
    using namespace fpa::runtime;
    for(unsigned group:{23u,26u,74u,139u,163u}) {
        for(unsigned slot=2;slot<=6;++slot)
            check(ActorRuntime::upperBodyWeaponSequence(slot,group),"upper weapon layer must not disable independent locomotion");
        for(unsigned slot:{0u,1u,7u})
            check(!ActorRuntime::upperBodyWeaponSequence(slot,group),"base movement and special actions keep full-body ownership");
    }
    for(unsigned group:{0u,17u,164u,167u,255u})
        check(!ActorRuntime::upperBodyWeaponSequence(4,group),"weapon-layer exception cannot admit stagger death or unknown groups");
    {
        std::array<PelvisLeg,2> support={PelvisLeg{{.6,.8,0},{},1,1},PelvisLeg{{},{},1,0}};
        Spring soft{};std::array<PelvisLeg,2> swings{};
        auto shift=feasibleSupportShift(support,swings,{.045,0,0},.30,1,soft,1./60);
        check(length(support[0].hip+shift-support[0].target)<=.98+1e-8,"balance included before final support feasibility solve");
        auto fallback=feasibleSupportShift(support,swings,{.5,0,0},.30,1,soft,1./60);
        check(fallback.x==0&&length(support[0].hip+fallback-support[0].target)<=.98+1e-8,"unreachable decorative balance yields to support correction");
    }
    {
        // Reproduced geometry: the support is reachable but an early swing is
        // 23cm outside reach. Accommodation must improve it smoothly, never
        // breaking the support or expanding the existing 30cm budget.
        std::array<PelvisLeg,2> supports={PelvisLeg{{0,.75,0},{},.8718,1},PelvisLeg{}};
        std::array<PelvisLeg,2> swings={PelvisLeg{{.017,.896,.653},{},.8718,1},PelvisLeg{}};
        double finals[3]{};unsigned sample=0;
        for(unsigned fps:{30u,60u,120u}) {
            Spring soft{};Vec3 shift{};
            for(unsigned frame=0;frame<fps;++frame) {
                shift=feasibleSupportShift(supports,swings,{},.30,1,soft,1./fps);
                check(std::abs(shift.y)<=.30+1e-10,"soft swing keeps bounded hip budget");
                check(length(supports[0].hip+shift)<=supports[0].reach*.98+1e-8,"swing never displaces hard support outside reach");
                if(frame==0)check(std::abs(shift.y)<.025,"swing-only crouch does not snap on first frame");
            }
            check(length(swings[0].hip)-length(swings[0].hip+shift)>.18,"observed swing excess materially improved within budget");
            finals[sample++]=shift.y;
        }
        check(std::abs(finals[0]-finals[1])<1e-8&&std::abs(finals[1]-finals[2])<1e-8,"constant geometry soft accommodation independent of frame rate");
        supports[0].hip={0,-.8,0};Spring soft{};Vec3 constrained{};
        for(unsigned frame=0;frame<120;++frame)constrained=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(length(supports[0].hip+constrained)<=supports[0].reach*.98+1e-8,"opposed swing demand cannot steal hard support reach");
        check(constrained.y>-.06,"conflicting swing uses available support interval only");
        supports[0]={{0,1.4,0},{},.8,1};soft={};
        auto impossible=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(impossible.y<-.2999,"infeasible support keeps best bounded help instead of zero fallback");
        supports[0]={{1.2,.8,0},{},1,1};soft={};
        impossible=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(impossible.y<-.2999&&length(supports[0].hip+impossible)<length(supports[0].hip),"horizontal infeasibility still minimizes bounded support error");
        supports[0]={{0,1.23,0},{},1,1};swings={};soft={-.05,.1};
        auto forced=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(std::abs(forced.y+.25)<1e-8&&std::abs(soft.value-forced.y)<1e-12,"hard support projects spring history to displayed shift");
        swings[0]=supports[0];supports[0]={{0,.7,0},{},1,1};
        auto released=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(std::abs(released.y-forced.y)<1e-8,"old supporting leg becoming swing retains hip continuity");
        swings={};
        released=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(released.y<-.24&&released.y>=forced.y,"release of hard and soft demand eases from displayed hip instead of stale spring state");
        supports[0]={{0,.6,0},{},1,1};swings={};soft={};
        double previousReference=0;bool haveReference=false;
        rebaseHipSpring(soft,.6,previousReference,haveReference);
        supports[0].hip.y+=.15;
        rebaseHipSpring(soft,.75,previousReference,haveReference);
        check(std::abs(soft.value+.15)<1e-12,"native hip bob rebases offset without changing displayed body height");
        auto compensated=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(std::abs(supports[0].hip.y+compensated.y-.6)<.005,"native fifteen-centimetre bob becomes gradual body response rather than snap");
        double beforeTranslation=soft.value;
        rebaseHipSpring(soft,.75,previousReference,haveReference);
        check(soft.value==beforeTranslation,"unchanged actor-relative reference does not cancel actor elevation");
        supports[0].hip.y+=.5;
        rebaseHipSpring(soft,1.25,previousReference,haveReference);
        compensated=feasibleSupportShift(supports,swings,{},.30,1,soft,1./60);
        check(std::abs(compensated.y)<=.30+1e-12,"reference rebasing never overrides bounded final correction");
    }
    for(bool attached:{false,true}) {
        Node root,spine,upper[2],lower[2],hand[2],finger[2],weapon,muzzle,head,leg;
        init(root,"Bip01 NonAccum",{});
        init(spine,"Bip01 Spine",{0,1.2,0},&root.object);
        init(head,"Bip01 Head",{0,1.7,0},&spine.object);
        init(leg,"Bip01 L Thigh",{-.1,.9,0},&root.object);
        init(upper[0],"Bip01 L UpperArm",{-.22,1.4,0},&spine.object);
        init(lower[0],"Bip01 L Forearm",{-.32,1.13,-.16},&upper[0].object);
        init(hand[0],"Bip01 L Hand",{-.12,1.05,-.4},&lower[0].object);
        init(upper[1],"Bip01 R UpperArm",{.22,1.4,0},&spine.object);
        init(lower[1],"Bip01 R Forearm",{.35,1.12,-.12},&upper[1].object);
        init(hand[1],"Bip01 R Hand",{.06,1.08,-.38},&lower[1].object);
        init(finger[0],"Bip01 L Finger2",{-.1,1.05,-.45},&hand[0].object);
        init(finger[1],"Bip01 R Finger2",{.08,1.08,-.43},&hand[1].object);
        init(weapon,"Weapon",{0,1.05,-.5},attached?&hand[1].object:&root.object);
        init(muzzle,"MuzzleFlash",{0,1.05,-.8},&weapon.object);
        Object* rootChildren[]={&spine.object,&leg.object,&weapon.object};
        Object* spineChildren[]={&upper[0].object,&upper[1].object,&head.object};
        Object* upperChildren[2][1]={{&lower[0].object},{&lower[1].object}};
        Object* lowerChildren[2][1]={{&hand[0].object},{&hand[1].object}};
        Object* handChildren[2][2]={{&finger[0].object,nullptr},{&finger[1].object,&weapon.object}};
        Object* weaponChildren[]={&muzzle.object};
        root.children=rootChildren;root.size=attached?2:3;
        spine.children=spineChildren;spine.size=3;
        weapon.children=weaponChildren;weapon.size=1;
        for(unsigned k=0;k<2;++k) {
            upper[k].children=upperChildren[k];upper[k].size=1;
            lower[k].children=lowerChildren[k];lower[k].size=1;
            hand[k].children=handChildren[k];hand[k].size=k&&attached?2:1;
        }
        ActorRuntime runtime{};runtime.weaponDrawn=true;runtime.weaponAiming=true;
        check(runtime.collect(&root.object,-1,0),"current armed graph collected");
        ActorRuntime::GripFrame grip{};
        check(runtime.captureGrip(grip),"both independent arm chains captured");
        runtime.transform(0,{}, {.015,-.02,.01});
        runtime.transform(runtime.find("Bip01 Spine"),rotationExp({.035,.06,-.025}));
        runtime.transform(runtime.find("Bip01 L Thigh"),rotationExp({.08,0,0}));
        check(runtime.preserveGrip(grip),"native sequential swings preserve reachable grip");
        check(runtime.gripApplied&&runtime.gripCorrections==1,"successful grip reported");
        for(unsigned j=0;j<runtime.count;++j) {
            auto& saved=runtime.saved[j];
            bool exact=runtime.descendant(j,grip.hand[0])||runtime.descendant(j,grip.hand[1])
                ||runtime.descendant(j,grip.weapon);
            if(exact)check(!std::memcmp(&saved.object->world,&saved.base,sizeof(Transform)),"hands, fingers, weapon and muzzle exactly authored");
            check(!std::memcmp(&saved.object->local,&saved.base,sizeof(Transform)),"native locals not mutated");
        }
        for(unsigned k=0;k<2;++k) {
            double upperLength=length(position(lower[k].object.world)-position(upper[k].object.world));
            double lowerLength=length(position(hand[k].object.world)-position(lower[k].object.world));
            check(std::abs(upperLength-grip.upperLength[k])<.00002,"upper limb length retained");
            check(std::abs(lowerLength-grip.lowerLength[k])<.00002,"lower limb length retained");
        }
        // Body weight transfer may translate the entire carried assembly. Both
        // hands must retain their relative grip and the gun's aim orientation.
        for(unsigned j=0;j<runtime.count;++j)runtime.saved[j].object->world=runtime.saved[j].base;
        Vec3 carryShift{.01,-.17,.02};
        runtime.transform(0,{},carryShift);
        runtime.transform(runtime.find("Bip01 Spine"),rotationExp({.02,0,0}));
        check(runtime.preserveGrip(grip,carryShift),"shared body translation retains reachable carry grip");
        for(unsigned j=0;j<runtime.count;++j) {
            auto& saved=runtime.saved[j];
            if(runtime.descendant(j,grip.hand[0])||runtime.descendant(j,grip.hand[1])||runtime.descendant(j,grip.weapon)) {
                check(length(position(saved.object->world)-position(saved.base)-carryShift)<.00001,"carry assembly moves by one shared translation");
                check(!std::memcmp(&saved.object->world.rotation,&saved.base.rotation,sizeof(Matrix)),"carry translation preserves authored aim and finger rotations");
            }
        }
        // Torso impacts and body inertia must carry the gun and both hands,
        // rather than being cancelled by a world-locked authored grip.
        for(unsigned j=0;j<runtime.count;++j)runtime.saved[j].object->world=runtime.saved[j].base;
        runtime.weaponAiming=false;
        Vec3 pivot=position(spine.object.world);
        Quat response=rotationExp({.07,-.05,.025});
        runtime.transform(0,{},carryShift);
        runtime.transform(runtime.find("Bip01 Spine"),response);
        check(runtime.preserveGrip(grip,carryShift,true),"un-aimed grip follows procedural torso response");
        for(unsigned j=0;j<runtime.count;++j) {
            auto& node=runtime.saved[j];
            if(runtime.descendant(j,grip.hand[0])||runtime.descendant(j,grip.hand[1])||runtime.descendant(j,grip.weapon)) {
                Vec3 expected=pivot+rotate(response,position(node.base)-pivot)+carryShift;
                check(length(position(node.object->world)-expected)<.00002,"hands fingers gun and muzzle share torso transform exactly once");
                auto expectedRotation=response*rotation(node.base.rotation);
                check(length(rotationVector(rotation(node.object->world.rotation)*inverse(expectedRotation)))<1e-6,"weapon retains procedural angular response");
                check(!std::memcmp(&node.object->local,&node.base,sizeof(Transform)),"native action locals survive carry response");
            }
        }
        for(unsigned k=0;k<2;++k) {
            check(std::abs(length(position(lower[k].object.world)-position(upper[k].object.world))-grip.upperLength[k])<.00002,"follow preserves upper arm length");
            check(std::abs(length(position(hand[k].object.world)-position(lower[k].object.world))-grip.lowerLength[k])<.00002,"follow preserves forearm length");
        }
        runtime.weaponAiming=true;
        check(runtime.preserveGrip(grip,carryShift,true),"aim mode retains reachable authored grip");
        check(!std::memcmp(&weapon.object.world.rotation,&runtime.saved[grip.weapon].base.rotation,sizeof(Matrix)),"aim mode keeps exact authored weapon axes");
        // Make one arm unreachable while the other remains valid. The solve must
        // reject both before writing either arm; then the production rollback
        // must remove root/torso/leg/weapon corrections, not just arm rotations.
        runtime.transform(grip.upper[1],{}, {2,0,0});
        Transform beforeFailure[capacity]{};
        for(unsigned j=0;j<runtime.count;++j)beforeFailure[j]=runtime.saved[j].object->world;
        check(!runtime.preserveGrip(grip),"one unreachable arm rejects pair");
        for(unsigned j=0;j<runtime.count;++j)
            check(!std::memcmp(&runtime.saved[j].object->world,&beforeFailure[j],sizeof(Transform)),"failed pair solve is transactional");
        runtime.rootResidual.value={.1,.1,.1};runtime.directionAngle=.1;runtime.bodyApplied=true;
        runtime.rollbackGrip();
        for(unsigned j=0;j<runtime.count;++j) {
            auto& saved=runtime.saved[j];
            check(!std::memcmp(&saved.object->world,&saved.base,sizeof(Transform)),"fallback restores entire scene including root and weapon");
            check(!std::memcmp(&saved.corrected,&saved.base,sizeof(Transform)),"fallback snapshot matches displayed pose");
        }
        check(!runtime.bodyApplied&&!runtime.gripApplied&&runtime.gripFallbacks==1,"fallback state reported");
        check(length(runtime.rootResidual.value)==0&&runtime.directionAngle==0,"fallback clears persistent root corrections");
    }
    std::puts("Armed native adapter: separate/attached weapon grip and full rollback passed");
}
