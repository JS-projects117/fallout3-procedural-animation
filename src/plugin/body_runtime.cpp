#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "body_runtime.hpp"
#include "actor_binding.hpp"
#include "first_person_runtime.hpp"
#include "collision_layers.hpp"
#include "ground_query.hpp"
#include "world_ground_query.hpp"
#include "rotation_bridge.hpp"
#include "movement_runtime.hpp"
#include "hit_events.hpp"
#include "probe_math.hpp"
#include "fpa/body.hpp"
#include "fpa/locomotion.hpp"
#include "fpa/startup.hpp"
#include "fpa/gait.hpp"
#include "fpa/secondary.hpp"
#include "fpa/weapon_pose.hpp"
#include "fpa/step_planner.hpp"
#include "fpa/adaptive_gait.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

namespace fpa::runtime {
namespace {
using probe::Matrix;
struct Transform { Matrix rotation; float position[3]; float scale; };
struct Object {
    void** vtable; unsigned refs; const char* name; char pad0[12];
    Object* parent; void* collision; char pad1[20]; Transform local,world;
};
static_assert(sizeof(Object)==0x9C);
struct UpdateData { float time; bool controllers,parallel; char pad[6]; };
using Pass=void(__thiscall*)(Object*,UpdateData*,unsigned);
Pass passes[3]{};
std::atomic_flag busy=ATOMIC_FLAG_INIT;
constexpr unsigned capacity=256;
struct Saved { Object* object{}; Transform base{},corrected{}; int parent{-1}; };
DynamicsConfig dynamicsConfig{};
bool transitionsEnabled=true,directionEnabled=true,dynamicsEnabled=true;
bool startupEnabled=true,secondaryEnabled=true;
bool proceduralStepsEnabled=true,impactsEnabled=true,adaptiveGaitEnabled=false;
bool continuousGaitEnabled=true;
bool motionTraceEnabled=false;
bool worldQueriesAvailable=false;
double transitionSeconds=.22;
bool enabled=true, feetEnabled=true,pelvisEnabled=true,torsoEnabled=true,headEnabled=true,armsEnabled=true;
unsigned statusRefreshSeconds=8;
bool excludedGroups[256]{};
wchar_t logPath[MAX_PATH]{};
wchar_t motionTracePath[MAX_PATH]{};
bool statusMessages=true,hudAvailable=false,lastF8=false,lastF9=false;
unsigned configEpoch{};
template<class T> T read(const void* p,unsigned offset) {return *reinterpret_cast<const T*>(static_cast<const char*>(p)+offset);}
template<class T> T call(void* p,unsigned offset) {return reinterpret_cast<T(__thiscall*)(void*)>((*static_cast<void***>(p))[offset/4])(p);}
void log(const char* text) {
    FILE* f=nullptr;if(_wfopen_s(&f,logPath,L"a")||!f)return;
    fprintf(f,"tick=%llu pid=%lu %s\n",GetTickCount64(),GetCurrentProcessId(),text);fclose(f);
}
// Proper rotation between engine (+Z up) and core (+Y up); units are metres.
constexpr double units=70.;
Vec3 position(const Transform& t) {return {t.position[0]/units,t.position[2]/units,-t.position[1]/units};}
Vec3 direction(float x,float y,float z) {return {x,z,-y};}
void setPosition(Transform& t,Vec3 p) {t.position[0]=float(p.x*units);t.position[1]=float(-p.z*units);t.position[2]=float(p.y*units);}
struct ReachInterval {double low,high;bool feasible;};
ReachInterval supportInterval(const std::array<PelvisLeg,2>& legs,Vec3 horizontal,double maximum) {
    ReachInterval interval{-maximum,maximum,true};
    for(const auto& leg:legs)if(leg.weight>=.01) {
        Vec3 d=leg.hip+horizontal-leg.target;
        const double squared=leg.reach*leg.reach*.98*.98-d.x*d.x-d.z*d.z;
        if(squared<0){interval.feasible=false;continue;}
        double extent=std::sqrt(squared);
        interval.low=std::max(interval.low,-extent-d.y);
        interval.high=std::min(interval.high,extent-d.y);
    }
    interval.feasible=interval.feasible&&interval.low<=interval.high;
    return interval;
}
// Convex squared reach violation. Unlike conflict->zero, the bounded minimum
// still helps a temporarily unreachable support without expanding the budget.
double bestReachHeight(const std::array<PelvisLeg,2>& legs,Vec3 horizontal,
    double low,double high,double preferred) {
    auto derivative=[&](double y) {
        double total=0;
        for(const auto& leg:legs)if(leg.weight>=.01) {
            Vec3 d=leg.hip+horizontal-leg.target;d.y+=y;
            double excess=dot(d,d)-leg.reach*leg.reach*.98*.98;
            if(excess>0)total+=4*leg.weight*excess*d.y;
        }
        return total;
    };
    preferred=std::clamp(preferred,low,high);
    const double direction=derivative(preferred);
    if(std::abs(direction)<1e-12)return preferred;
    if(direction>0)high=preferred;else low=preferred;
    for(unsigned iteration=0;iteration<36;++iteration) {
        double middle=(low+high)*.5;
        double slope=derivative(middle);
        if(slope>0||(slope==0&&direction<0))high=middle;else low=middle;
    }
    return (low+high)*.5;
}
Vec3 feasibleSupportShift(const std::array<PelvisLeg,2>& supports,
    const std::array<PelvisLeg,2>& swings,Vec3 requested,double maximum,
    double influence,Spring& soft,double dt) {
    if(!finite(requested)||!std::isfinite(maximum)||maximum<0)return {};
    Vec3 horizontal{requested.x,0,requested.z};
    auto interval=supportInterval(supports,horizontal,maximum);
    if(!interval.feasible) {
        // Decorative balance cannot take priority over planted support.
        horizontal={};interval=supportInterval(supports,horizontal,maximum);
    }
    if(!interval.feasible) {
        double y=bestReachHeight(supports,horizontal,-maximum,maximum,requested.y);
        soft={y,0};return horizontal+Vec3{0,y,0};
    }
    double baseline=std::clamp(requested.y,interval.low,interval.high);
    double desired=bestReachHeight(swings,horizontal,interval.low,interval.high,baseline);
    desired=baseline+(desired-baseline)*std::clamp(influence,0.,1.);
    spring(soft,desired,14,dt);
    // Smooth only optional swing accommodation. Hard support remains the final
    // constraint, including immediately when the supporting side changes.
    double y=std::clamp(soft.value,interval.low,interval.high);
    if(y!=soft.value){soft.value=y;soft.velocity=0;}
    return horizontal+Vec3{0,y,0};
}
// Debounce only brief, low-vertical-speed loss of controller support.
// Authored jumps and sustained falls must release immediately/after the grace.
struct GroundContinuity {
    bool established{};
    double missing{};
    bool update(bool grounded,bool jumping,double verticalSpeed,double dt,bool reset) {
        if(reset||jumping||!std::isfinite(verticalSpeed)||std::abs(verticalSpeed)>1.) {
            established=false;missing=0;
            if(jumping||!grounded)return false;
        }
        if(grounded){established=true;missing=0;return true;}
        if(dt>0)missing+=dt;
        if(!established||missing>.06){established=false;return false;}
        return true;
    }
};
Vec3 reachableFoot(Vec3 hip,Vec3 target,double upper,double lower) {
    Vec3 delta=target-hip;double distance=length(delta);
    const double maximum=(upper+lower)*.97;
    const double minimum=std::abs(upper-lower)+.005;
    if(!finite(delta)||!std::isfinite(distance)||maximum<=minimum)return hip+Vec3{0,-maximum,0};
    if(distance<1e-8)return hip+Vec3{0,-minimum,0};
    return hip+delta*(std::clamp(distance,minimum,maximum)/distance);
}
void rebaseHipSpring(Spring& soft,double reference,double& previous,bool& haveReference) {
    // The spring represents displayed body height, not an offset tied to the
    // current stock pose. Actor translation is removed by the caller.
    if(haveReference)soft.value-=reference-previous;
    previous=reference;haveReference=true;
}
Matrix rotated(Matrix m,Quat q) {
    for(int c=0;c<3;++c) {
        Vec3 v=rotate(q,direction(m.m[0][c],m.m[1][c],m.m[2][c]));
        m.m[0][c]=float(v.x);m.m[1][c]=float(-v.z);m.m[2][c]=float(v.y);
    }
    return m;
}
unsigned char* player() {return *reinterpret_cast<unsigned char**>(0x107A104);}
bool target(Object* o) noexcept {
    __try {return o&&o->name&&strcmp(o->name,"Bip01 NonAccum")==0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool pollPlayerToggle() {
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    bool key=pid==GetCurrentProcessId()&&(GetAsyncKeyState(VK_F8)&0x8000);
    bool toggled=key&&!lastF8;
    if(toggled) {
        enabled=!enabled;++configEpoch;
        first_person::setEnabled(enabled);
        movement::setEnabled(enabled);
        hit_events::setEnabled(enabled&&impactsEnabled);
        log(enabled?"F8: enabled":"F8: disabled");
    }
    lastF8=key;
    bool stepKey=pid==GetCurrentProcessId()&&(GetAsyncKeyState(VK_F9)&0x8000);
    if(stepKey&&!lastF9){proceduralStepsEnabled=!proceduralStepsEnabled;++configEpoch;toggled=true;log(proceduralStepsEnabled?"F9: procedural steps ON":"F9: procedural steps OFF");}
    lastF9=stepKey;return toggled;
}
struct ActorRuntime {
    binding::Owner owner{};
    Object* skeleton{};
    unsigned long long lastSeen{};
    unsigned seenEpoch{};
    bool resetPending{};
    unsigned postureKey{};
    bool havePosture{};
    bool cameraContextReported{};
    bool weaponDrawn{},weaponAiming{},gripApplied{},armedLowerOnly{};
    bool previousWeaponDrawn{},haveWeaponState{};
    unsigned long armedFrames{},gripCorrections{},gripFallbacks{};
    double gripError{};
    bool reactionOnly{},previousReactionOnly{},impactApplied{};
    impact::State impactState{};
    unsigned long impactEvents{},impactFrames{};
    unsigned char* actor() const {return static_cast<unsigned char*>(owner.actor);}
Saved saved[capacity]{};
unsigned count{};
std::uintptr_t generation{};
FootState feet[2]{}; GaitState gaitStates[2]{}; GaitOutput gaitOutputs[2]{}; BodyState bodyState{};
double contactWeights[2]{},simulationDt{};
step::State stepState{};
step::Output stepOutput{};
adaptive::State adaptiveFeet[2]{};
adaptive::Output adaptiveOutput[2]{};
ContactSample stepGround[2]{};
Quat footBasis[2]{},startSlope[2]{},stepRotationResidual[2]{};
std::uintptr_t footBasisIdentity[2]{};
double footHeading[2]{},swingHeading[2]{},startHeading[2]{};
bool hadSwing[2]{};
VecSpring stepBalance{};
Spring swingHip{};
double previousHipReference{};bool haveHipReference{};
unsigned long plannedSteps{};
unsigned long stepResets{};
unsigned long stepBusyHolds{};
double stepBusySeconds{};
double stepRetrySeconds{};
struct LegRelease {
    Quat previous[3]{},offset[3]{};
    double elapsed{.14},weight{};
    unsigned long resets{};
    bool valid{};
} legRelease[2]{};
world_ground_query::Status lastGroundStatus=world_ground_query::Status::unavailable;
const char* stepResetReason="none";
double stepSupportDifference{};
Vec3 desiredFeet[2]{};
double reachExcess[2]{},endpointError[2]{};
Vec3 tracedHips[2]{},tracedShift{};double tracedReach[2]{};
Vec3 oldPosition{},oldVelocity{};
DynamicsState dynamicsState{};
Spring directionSpring{};
VecSpring accelerationSpring{};
VecSpring rootResidual{};
Vec3 previousRootLocal{};
bool haveRootLocal{};
StartupState startupState{};
StartupOutput startupOutput{};
unsigned long starts{};
std::uintptr_t currentClip{},previousClip{};
unsigned previousGroup=255;
unsigned currentGroupKey{};
unsigned controllerState{};
GroundContinuity groundContinuity{};
double reachClamp[2]{};
double directionAngle{},bodyCompression{};
unsigned long transitionCount{},landings{};
struct BoneHistory {const char* name;RotationInertia inertia;std::uintptr_t identity{};Quat rest{};bool haveRest{};};
BoneHistory bones[21]={
    {"Bip01 Pelvis",{}},{"Bip01 Spine",{}},{"Bip01 Spine1",{}},{"Bip01 Spine2",{}},
    {"Bip01 Neck",{}},{"Bip01 Neck1",{}},{"Bip01 Head",{}},
    {"Bip01 L Thigh",{}},{"Bip01 L Calf",{}},{"Bip01 L Foot",{}},
    {"Bip01 R Thigh",{}},{"Bip01 R Calf",{}},{"Bip01 R Foot",{}},
    {"Bip01 L Clavicle",{}},{"Bip01 R Clavicle",{}},
    {"Bip01 L UpperArm",{}},{"Bip01 R UpperArm",{}},
    {"Bip01 L Forearm",{}},{"Bip01 R Forearm",{}},
    {"Bip01 L Hand",{}},{"Bip01 R Hand",{}}
};
struct SecondaryBone {
    const char* name;const char* end;
    secondary::Config config;
    double response;
    secondary::State state{};
    Quat parent{};
    std::uintptr_t identity{};
};
SecondaryBone secondaryBones[7]={
    {"Bip01 Head",nullptr,{5,.95,.10,12},.3},
    {"Bip01 L UpperArm","Bip01 L Forearm",{3.8,.85,.12,12},1.},
    {"Bip01 R UpperArm","Bip01 R Forearm",{3.8,.85,.12,12},1.},
    {"Bip01 L Forearm","Bip01 L Hand",{3,.80,.20,12},1.5},
    {"Bip01 R Forearm","Bip01 R Hand",{3,.80,.20,12},1.5},
    {"Bip01 L Hand","Bip01 L Finger2",{2.5,.85,.14,12},.6},
    {"Bip01 R Hand","Bip01 R Finger2",{2.5,.85,.14,12},.6}
};
double secondaryPeak{};
double oldYaw{}; float oldTime{-1}; bool haveMotion{};
bool faulted=false;
const char* faultStage="idle";
int recordFault(EXCEPTION_POINTERS* exception,const char* operation) {
    auto record=exception?exception->ExceptionRecord:nullptr;
    MEMORY_BASIC_INFORMATION memory{};
    if(record)VirtualQuery(record->ExceptionAddress,&memory,sizeof(memory));
    char text[512];sprintf_s(text,"actor=%08X exception operation=%s stage=%s code=%08lX ip=%p module=%p rva=%08lX access=%llu address=%p",owner.formId,operation,faultStage,
        record?record->ExceptionCode:0,record?record->ExceptionAddress:nullptr,memory.AllocationBase,
        record?static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(record->ExceptionAddress)-reinterpret_cast<std::uintptr_t>(memory.AllocationBase)):0,
        record&&record->NumberParameters?static_cast<unsigned long long>(record->ExceptionInformation[0]):0,
        record&&record->NumberParameters>1?reinterpret_cast<void*>(record->ExceptionInformation[1]):nullptr);
    log(text);return EXCEPTION_EXECUTE_HANDLER;
}
bool bodyApplied=false;
unsigned long long lastStatus{}, pendingSince{};
char pendingStatus[256]{}, shownStatus[256]{};
unsigned long frames{},hits{},corrections{};
unsigned long survived{},overwritten{},queryMiss{},queryRejected{};
double gaps[2]{},speeds[2]{},displacements[2]{},peakDisplacement{};
unsigned lastLayer{};
unsigned long long lastLog{};
const char* reason="waiting for skeleton";
void reset(unsigned sourceLine=0) {
    if(owner.isPlayer&&(haveMotion||stepState.initialized)) {
        char entry[256];sprintf_s(entry,"Player reset source_line=%u reason=%s animation_time=%.6f controller=%u",sourceLine,reason,oldTime,controllerState);log(entry);
    }
    groundContinuity={};reachClamp[0]=reachClamp[1]=0;
    impactState={};impactApplied=false;
    feet[0]={};feet[1]={};gaitStates[0]={};gaitStates[1]={};gaitOutputs[0]={};gaitOutputs[1]={};
    contactWeights[0]=contactWeights[1]=0;simulationDt=0;bodyState={};haveMotion=false;oldTime=-1;
    dynamicsState={};directionSpring={};accelerationSpring={};previousClip=0;previousGroup=255;
    rootResidual={};previousRootLocal={};haveRootLocal=false;
    directionAngle=0;bodyCompression=0;
    startupState={};startupOutput={};havePosture=false;
    stepState={};stepOutput={};stepGround[0]={};stepGround[1]={};stepBalance={};
    stepRetrySeconds=0;legRelease[0]={};legRelease[1]={};
    adaptiveFeet[0]={};adaptiveFeet[1]={};adaptiveOutput[0]={};adaptiveOutput[1]={};
    stepRotationResidual[0]={};stepRotationResidual[1]={};stepBusySeconds=0;swingHip={};haveHipReference=false;previousHipReference=0;
    hadSwing[0]=hadSwing[1]=false;
    for(auto& b:bones){b.inertia={};b.haveRest=false;}
    for(auto& b:secondaryBones){b.state={};b.identity=0;b.parent={};}
}
bool collect(Object* o,int parent,unsigned depth) {
    if(!o||depth>48||count>=capacity)return false;
    for(unsigned j=0;j<count;++j)if(saved[j].object==o)return false;
    unsigned index=count++;saved[index]={o,o->world,o->world,parent};
    if(!probe::validRotation(o->world.rotation)||!finite(position(o->world))||!std::isfinite(o->world.scale)||o->world.scale<=0)return false;
    if(!call<Object*>(o,12))return true;
    auto children=read<Object**>(o,0xA0);auto n=read<unsigned short>(o,0xA6);
    if(n>capacity||(!children&&n))return false;
    for(unsigned j=0;j<n;++j)if(children[j]&&(children[j]->parent!=o||!collect(children[j],int(index),depth+1)))return false;
    return true;
}
// Walk the CURRENT graph: never dereference a retained pointer after a rebuild.
void restoreTree(Object* o,unsigned depth,unsigned& visited) {
    if(!o||depth>48||++visited>capacity)return;
    for(unsigned j=0;j<count;++j)if(saved[j].object==o) {
        bool changed=memcmp(&saved[j].base,&saved[j].corrected,sizeof(Transform))!=0;
        if(memcmp(&o->world,&saved[j].corrected,sizeof(Transform))==0) {if(changed)++survived;o->world=saved[j].base;}
        else if(changed)++overwritten;
        break;
    }
    if(!call<Object*>(o,12))return;
    auto children=read<Object**>(o,0xA0);auto n=read<unsigned short>(o,0xA6);
    if(n>capacity||(!children&&n))return;
    for(unsigned j=0;j<n;++j)if(children[j]&&children[j]->parent==o)restoreTree(children[j],depth+1,visited);
}
// Undo only world transforms still byte-identical to ours. Locals never change.
void restore(Object* root) {
    if(generation!=reinterpret_cast<std::uintptr_t>(root)){count=0;reset(__LINE__);if(owner.isPlayer)movement::reset();generation=reinterpret_cast<std::uintptr_t>(root);return;}
    unsigned visited=0;restoreTree(root,0,visited);
    count=0;
}
int find(const char* name) {for(unsigned j=0;j<count;++j)if(saved[j].object->name&&strcmp(saved[j].object->name,name)==0)return int(j);return -1;}
bool descendant(unsigned index,int parent) {for(int j=int(index);j>=0;j=saved[j].parent)if(j==parent)return true;return false;}
void transform(int index,Quat q,Vec3 translation={}) {
    if(index<0)return;
    Vec3 pivot=position(saved[index].object->world);
    for(unsigned j=unsigned(index);j<count;++j)if(descendant(j,index)) {
        auto& t=saved[j].object->world;
        setPosition(t,pivot+rotate(q,position(t)-pivot)+translation);t.rotation=rotated(t.rotation,q);
    }
}
// Prefer an independent, static-only ray under the current world's lock. The
// guarded camera query remains a fallback only when its backend was selected.
ContactSample ground(Vec3 at) {
    ContactSample out{};
    lastGroundStatus=world_ground_query::Status::unavailable;
    float start[3]={float(at.x*units),float(-at.z*units),float((at.y+.25)*units)};
    float end[3]={start[0],start[1],float((at.y-.5)*units)};
    if(worldQueriesAvailable) {
        faultStage="independent world ground ray";
        world_ground_query::Hit hit{};
        if(!world_ground_query::cast(owner.cell,start,end,hit,&lastGroundStatus)){++queryMiss;return out;}
        lastLayer=hit.layer;
        out.point={hit.point[0]/units,hit.point[2]/units,-hit.point[1]/units};
        out.normal=direction(hit.normal[0],hit.normal[1],hit.normal[2]);
        if(!finite(out.point)||!finite(out.normal)||out.normal.y<.65){lastGroundStatus=world_ground_query::Status::miss;return out;}
        out.hit=true;out.supportId=hit.supportId;++hits;return out;
    }
    // This is the player's camera-query context, not a field on NPC Actor.
    auto actualPlayer=player();
    auto context=actualPlayer?read<void*>(actualPlayer,0x1D8):nullptr;
    if(!cameraContextReported) {
        char message[160];sprintf_s(message,"actor=%08X camera ground context=%s; static support only",owner.formId,context?"available":"unavailable");log(message);
        cameraContextReported=true;
    }
    if(!context||!read<void*>(context,0))return out;
    alignas(16) unsigned char contact[0x40]{};
    faultStage="native ground cast";
    if(!ground_query::cast(context,start,end,contact)){faultStage="ground miss";++queryMiss;return out;}
    faultStage="ground result";
    auto collidable=read<void*>(contact,0x28);if(!collidable)return out;
    unsigned layer=read<unsigned>(collidable,0x1C)&127;
    lastLayer=layer;
    if(!staticSupportLayer(layer)){++queryRejected;return out;}
    out.point={end[0]/units,end[2]/units,-end[1]/units};
    out.normal=direction(read<float>(contact,0x10),read<float>(contact,0x14),read<float>(contact,0x18));
    double n=length(out.normal);if(!finite(out.point)||!finite(out.normal)||n<.5||n>1.5)return {};
    out.normal=out.normal*(1/n);if(out.normal.y<.65)return {};
    out.hit=true;out.supportId=reinterpret_cast<std::uintptr_t>(collidable);++hits;return out;
}
bool jumpGroup(unsigned id) {return id==168||id==169||id==170||(id>=174&&id<=177)||(id>=179&&id<=182);}
bool movingGroup(unsigned id) {return id>=3&&id<=10;}
bool armBone(const char* name) {
    return strstr(name,"Clavicle")||strstr(name,"UpperArm")||strstr(name,"Forearm")||strstr(name," Hand");
}
bool smoothPose(bool transition,double dt,bool clear) {
    bool adjusted=false;
    for(unsigned j=0;j<count;++j) {
        auto o=saved[j].object;if(!o->name)continue;
        for(auto& b:bones)if(strcmp(o->name,b.name)==0) {
            // Preserve the authored aiming/grip articulation. Parent torso and
            // pelvis corrections are compensated with two-arm IK at the end.
            if((weaponDrawn&&armBone(b.name))||(weaponAiming&&(strstr(b.name,"Spine")||strstr(b.name,"Neck")||strstr(b.name,"Head")))) {
                b.inertia={};b.haveRest=false;b.identity=0;break;
            }
            Quat baseParent=o->parent?rotation(saved[j].parent>=0?saved[saved[j].parent].base.rotation:o->parent->world.rotation):Quat{};
            Quat baseLocal=inverse(baseParent)*rotation(saved[j].base.rotation);
            auto identity=reinterpret_cast<std::uintptr_t>(o);
            if(clear||b.identity!=identity)b.haveRest=false;
            if(startupEnabled&&startupOutput.captureRest&&dt>0){b.rest=baseLocal;b.haveRest=true;}
            bool gaitBone=strstr(b.name,"Head")==nullptr&&strstr(b.name,"Neck")==nullptr;
            bool preserveCycle=adaptiveGaitEnabled&&!proceduralStepsEnabled
                &&(strstr(b.name,"Thigh")||strstr(b.name,"Calf")||strstr(b.name,"Foot")||strstr(b.name,"Toe"));
            if(startupEnabled&&b.haveRest&&gaitBone&&!preserveCycle&&startupOutput.poseWeight<1) {
                baseLocal=blend(b.rest,baseLocal,startupOutput.poseWeight);adjusted=true;
            }
            // A duplicate render pass freezes the residual, not the newly
            // evaluated authored base. Never replay an earlier pass's pose.
            auto local=!transitionsEnabled?baseLocal:dt==0&&!clear&&b.identity==identity&&b.inertia.initialized
                ?evaluateInertia(b.inertia,baseLocal)
                :inertialize(b.inertia,baseLocal,transition,dt,clear||b.identity!=identity,transitionSeconds);
            b.identity=identity;
            Quat parent=o->parent?rotation(o->parent->world.rotation):Quat{};
            auto delta=normalize(parent*local*inverse(rotation(o->world.rotation)));
            transform(int(j),delta);
            adjusted=adjusted||length(b.inertia.offset)>.002;
            break;
        }
    }
    return adjusted;
}
bool secondaryPose(double dt,Vec3 acceleration,bool grounded,bool clear) {
    bool adjusted=false;
    Vec3 effective=grounded?Vec3{0,-dynamicsConfig.gravity,0}-acceleration:Vec3{};
    double magnitude=length(effective);
    if(magnitude>25)effective=effective*(25/magnitude);
    // Parents precede children, so each joint responds to the motion of its own
    // newly corrected parent. No retained engine pointer is dereferenced.
    for(auto& b:secondaryBones) {
        if(weaponDrawn&&b.end) {b.state={};b.identity=0;continue;}
        if(weaponAiming&&!b.end) {b.state={};b.identity=0;continue;}
        if((b.end&&!armsEnabled)||(!b.end&&!headEnabled))continue;
        int index=find(b.name);if(index<0)continue;
        auto o=saved[index].object;
        Quat parent=o->parent?rotation(o->parent->world.rotation):Quat{};
        Quat authored=inverse(parent)*rotation(o->world.rotation);
        auto identity=reinterpret_cast<std::uintptr_t>(o);
        bool restart=clear||b.identity!=identity;
        if(dt>0&&!restart&&b.state.initialized)secondary::transport(b.state,inverse(parent)*b.parent);
        Vec3 segment={0,1,0};
        int end=b.end?find(b.end):-1;
        if(end>=0)segment=position(saved[end].object->world)-position(o->world);
        else if(o->parent)segment=position(o->world)-position(o->parent->world);
        Vec3 torque=secondary::segmentTorque(rotate(inverse(parent),segment),rotate(inverse(parent),effective),b.response);
        auto config=b.config;config.frequencyHz*=std::sqrt(80/dynamicsConfig.massKg);
        Quat result=secondary::update(b.state,{authored,torque,dt,restart},config);
        auto delta=normalize(parent*result*inverse(rotation(o->world.rotation)));
        double angle=length(rotationVector(result*inverse(authored)));
        secondaryPeak=std::max(secondaryPeak,angle);
        adjusted=adjusted||angle>.001;
        transform(index,delta);
        if(dt>0||restart){b.parent=parent;b.identity=identity;}
    }
    return adjusted;
}
static bool upperBodyWeaponSequence(unsigned slot,unsigned group) {
    // AnimData slots 2..6: left arm, left hand, weapon, weapon-up/down.
    // Slot 7 is special idle, not an ordinary weapon layer.
    return slot>=2&&slot<=6&&group>=23&&group<=163;
}
PolicyInput action(float& animationTime,unsigned& group) {
    PolicyInput out{};auto p=actor();weaponDrawn=false;weaponAiming=false;reactionOnly=false;
    if(!enabled||faulted){reason="disabled";return out;}
    if(owner.isPlayer&&(!read<unsigned char>(p,0x5A8)||read<unsigned char>(p,0x5AB))){reason="first person or forced camera";return out;}
    if(reinterpret_cast<bool(__cdecl*)()>(0x619160)()||*reinterpret_cast<int*>(0x108D0A0)){reason="menu or VATS";return out;}
    if(read<unsigned>(p,0xFC)||read<unsigned char>(p,0x140)||read<unsigned char>(p,0x141)){reason="dead or swimming";return out;}
    auto proc=read<void*>(p,0x60);if(!proc){reason="no actor process";return out;}
    if(call<unsigned>(p,0x214)||call<unsigned>(proc,0x408)){reason="sitting or knocked";return out;}
    weaponAiming=call<bool>(proc,0x400);
    weaponDrawn=call<bool>(proc,0x450)||weaponAiming;
    if(!haveWeaponState||previousWeaponDrawn!=weaponDrawn) {
        for(auto& bone:bones){bone.haveRest=false;bone.inertia={};}
        for(auto& bone:secondaryBones){bone.state={};bone.identity=0;}
        haveWeaponState=true;previousWeaponDrawn=weaponDrawn;
    }
    auto cc=call<void*>(proc,0x288);if(!cc){reason="unknown controller";return out;}
    controllerState=read<unsigned>(cc,0x270);
    if(controllerState>2){reason="unsupported controller state";return out;}
    auto anim=call<void*>(proc,109*4);if(!anim){reason="no animation";return out;}
    animationTime=read<float>(anim,0xD0);
    unsigned idle=read<unsigned short>(anim,0x4C)&255;
    if(idle==1||idle==2){reason="special idle";return out;}
    unsigned motion=read<unsigned short>(anim,0x4E)&255;
    auto motionSequence=read<void*>(anim,0xE4);
    unsigned selectedSlot=motionSequence&&read<unsigned>(motionSequence,0x44)!=0&&((motion>=3&&motion<=10)||motion==15||motion==16||jumpGroup(motion))?1:0;
    currentGroupKey=read<unsigned short>(anim,0x4C+selectedSlot*2);group=currentGroupKey&255;
    currentClip=reinterpret_cast<std::uintptr_t>(read<void*>(anim,0xE0+selectedSlot*4));
    if(excludedGroups[group]){reason="excluded animation group";return out;}
    for(unsigned slot=1;slot<8;++slot) {
        auto sequence=read<void*>(anim,0xE0+slot*4);
        if(!sequence||read<unsigned>(sequence,0x44)==0)continue;
        auto id=read<unsigned short>(anim,0x4C+slot*2)&255;
        if(excludedGroups[id]||id==1||id==2){reason="excluded or special action";return out;}
        // A weapon sequence in an upper-body slot must not shut down the
        // independently selected idle/movement sequence and its leg planner.
        // Full-body actions in the base/movement slots still own locomotion.
        if(id>=23&&id<=163){if(!upperBodyWeaponSequence(slot,id))reactionOnly=true;continue;}
        if(id>22&&!jumpGroup(id)&&!(slot==2&&id>=171&&id<=173)){reason="native stagger/death or unknown sequence";return out;}
    }
    if(read<void*>(anim,0x124)||read<void*>(anim,0x128)){reason="scripted idle";return out;}
    // Only observed stock locomotion group IDs, including turn-in-place.
    if(group>=23&&group<=163)reactionOnly=true;
    if(!reactionOnly&&group!=0&&(group<3||group>10)&&(group<15||group>22)&&!jumpGroup(group)){reason="unknown animation group";return out;}
    unsigned flags=0;
    if(owner.isPlayer) {
        auto mover=read<void*>(p,0x184);if(!mover||read<std::uintptr_t>(mover,0)!=0xE1EE04){reason="unknown mover";return out;}
        flags=read<unsigned>(mover,0x94);
        if(controllerState==0&&!jumpGroup(group)&&(flags&~0x77Fu)){reason="unsupported movement flags";return out;}
    }
    out.action=(group==0||(group>=17&&group<=22))?Action::idle:(group>=7&&group<=10?Action::run:Action::walk);
    if(owner.isPlayer&&(flags&0x400))out.action=Action::sneak;
    // NPC posture encoding is not decoded here. Any upper group-byte change
    // invalidates a captured rest pose instead of assuming PlayerMover layout.
    unsigned nextPosture=owner.isPlayer?(flags&0x400):(currentGroupKey&0xFF00);
    if(havePosture&&nextPosture!=postureKey) {
        for(auto& bone:bones)bone.haveRest=false;
        startupState={};startupOutput={};
        stepState={};stepOutput={};
    }
    postureKey=nextPosture;havePosture=true;
    out.confidence=1;out.grounded=controllerState==0;out.skeletonSupported=true;
    if(!out.grounded)out.action=Action::airborne;
    reason=reactionOnly?"native action with additive impacts":"active";return out;
}
struct GripFrame {
    int upper[2]{-1,-1},lower[2]{-1,-1},hand[2]{-1,-1};
    int weapon{-1},head{-1};
    double upperLength[2]{},lowerLength[2]{};
};
bool captureGrip(GripFrame& grip) {
    grip.upper[0]=find("Bip01 L UpperArm");grip.upper[1]=find("Bip01 R UpperArm");
    grip.lower[0]=find("Bip01 L Forearm");grip.lower[1]=find("Bip01 R Forearm");
    grip.hand[0]=find("Bip01 L Hand");grip.hand[1]=find("Bip01 R Hand");
    grip.weapon=find("Weapon");grip.head=find("Bip01 Head");
    for(int k=0;k<2;++k) {
        if(grip.upper[k]<0||grip.lower[k]<0||grip.hand[k]<0)return false;
        if(!descendant(unsigned(grip.lower[k]),grip.upper[k])||!descendant(unsigned(grip.hand[k]),grip.lower[k]))return false;
        if(grip.weapon>=0&&descendant(unsigned(grip.upper[k]),grip.weapon))return false;
        grip.upperLength[k]=length(position(saved[grip.lower[k]].base)-position(saved[grip.upper[k]].base));
        grip.lowerLength[k]=length(position(saved[grip.hand[k]].base)-position(saved[grip.lower[k]].base));
        if(grip.upperLength[k]<.05||grip.lowerLength[k]<.05||grip.upperLength[k]>.8||grip.lowerLength[k]>.8)return false;
    }
    return !descendant(unsigned(grip.upper[0]),grip.upper[1])&&!descendant(unsigned(grip.upper[1]),grip.upper[0]);
}
void rollbackGrip(bool resetHistory=true) {
    // The rollback covers every torso, root and leg adjustment too. Keeping a
    // partial body correction after an unreachable grip would distort aiming.
    for(unsigned j=0;j<count;++j){saved[j].object->world=saved[j].base;saved[j].corrected=saved[j].base;}
    if(resetHistory)reset(__LINE__);
    bodyApplied=false;gripApplied=false;++gripFallbacks;
    reason="weapon grip reach fallback";
}
bool preserveGrip(const GripFrame& grip,Vec3 carryShift={},bool followBody=false) {
    // Transform both authored hands and the weapon by one shared torso delta.
    // Restoring their original world positions here cancels the very recoil /
    // body response just applied above. Aim retains the exact authored axes.
    Quat carryRotation{};Vec3 pivot{},followShift=carryShift;
    int spine=find("Bip01 Spine");
    if(followBody&&!weaponAiming&&spine>=0) {
        const auto& base=saved[spine].base;
        const auto& current=saved[spine].object->world;
        pivot=position(base);
        carryRotation=rotation(current.rotation)*inverse(rotation(base.rotation));
        followShift=position(current)-pivot;
    }
    auto carried=[&](const Transform& base) {
        Transform result=base;
        if(followBody&&!weaponAiming&&spine>=0) {
            setPosition(result,pivot+rotate(carryRotation,position(base)-pivot)+followShift);
            result.rotation=rotated(base.rotation,carryRotation);
        } else if(length(followShift)>0) setPosition(result,position(base)+followShift);
        return result;
    };
    weapon_pose::Input input{};
    for(int k=0;k<2;++k) {
        Vec3 shoulder=position(saved[grip.upper[k]].object->world),elbow=position(saved[grip.lower[k]].object->world),hand=position(saved[grip.hand[k]].object->world);
        input.arms[k]={shoulder,elbow,hand,grip.upperLength[k],grip.lowerLength[k],elbow,elbow-shoulder};
        const auto target=carried(saved[grip.hand[k]].base);
        input.authoredHands[k]={position(target),rotation(target.rotation),target.scale};
    }
    input.weaponPresent=grip.weapon>=0;
    if(input.weaponPresent) {
        const auto target=carried(saved[grip.weapon].base);
        input.authoredWeapon={position(target),rotation(target.rotation),target.scale};
    }
    auto solution=weapon_pose::solve(input);
    if(!solution.valid)return false;
    for(int k=0;k<2;++k) {
        transform(grip.upper[k],solution.arms[k].upperSwing);
        transform(grip.lower[k],solution.arms[k].lowerSwing);
        double error=length(position(saved[grip.hand[k]].object->world)-input.authoredHands[k].position);
        gripError=std::max(gripError,error);
        if(!std::isfinite(error)||error>.002)return false;
    }
    // Preserve authored finger articulation and relative grip under the shared
    // carry transform. One union walk avoids touching an attached weapon
    // twice when it is already beneath the right-hand subtree.
    for(unsigned j=0;j<count;++j)if(descendant(j,grip.hand[0])||descendant(j,grip.hand[1])
        ||(grip.weapon>=0&&descendant(j,grip.weapon))) {
            saved[j].object->world=carried(saved[j].base);
        }
    if(weaponAiming&&grip.head>=0) {
        auto head=saved[grip.head].object;
        transform(grip.head,rotation(saved[grip.head].base.rotation)*inverse(rotation(head->world.rotation)));
        head->world.rotation=saved[grip.head].base.rotation;
    }
    gripApplied=true;++gripCorrections;return true;
}
void planSteps(Vec3 pos,Vec3 velocity,Vec3 forward,Vec3 right,double yaw,double turn,double dt,
    bool eligible,bool clear,unsigned group,const int* thigh,const int* calf,const int* foot) {
    if(!proceduralStepsEnabled){stepState={};stepOutput={};stepRetrySeconds=0;return;}
    if(clear||!eligible)stepRetrySeconds=0;
    if(stepRetrySeconds>0) {
        stepRetrySeconds=std::max(0.,stepRetrySeconds-dt);
        stepState={};stepOutput={};return;
    }
    step::Input input{};
    input.root=pos;input.velocity=velocity;input.forward=forward;input.right=right;
    input.turnRate=turn;input.dt=dt;input.grounded=eligible;
    input.aiming=weaponAiming;input.continuous=continuousGaitEnabled;
    input.eligible=proceduralStepsEnabled&&feetEnabled&&eligible;input.reset=clear;
    bool fresh=clear||!stepState.initialized;
    for(int k=0;k<2;++k) {
        auto ankle=position(saved[foot[k]].base);
        input.feet[k]=ankle;
        input.hipHeight[k]=position(saved[thigh[k]].base).y-pos.y-.045;
        input.legLength[k]=length(position(saved[calf[k]].base)-position(saved[thigh[k]].base))
            +length(ankle-position(saved[calf[k]].base));
        if(input.eligible&&fresh) {
            // A stock swing pose is not a floor reference. Seed both anchors
            // from verified terrain, while output weights ease in from zero.
            stepGround[k]=ground({ankle.x,pos.y+.045,ankle.z});
            if(!stepGround[k].hit&&continuousGaitEnabled)input.feet[k]={ankle.x,pos.y+.045,ankle.z};
            else if(!stepGround[k].hit){input.eligible=false;++stepResets;stepResetReason="initial ground missing";stepRetrySeconds=.20;}
            else input.feet[k]=stepGround[k].point+Vec3{0,.045,0};
            footHeading[k]=startHeading[k]=swingHeading[k]=yaw;hadSwing[k]=false;
        }
        input.groundValid[k]=stepGround[k].hit;
        input.groundPoints[k]=stepGround[k].point+Vec3{0,.045,0};
        input.groundNormals[k]=stepGround[k].normal;
        auto identity=reinterpret_cast<std::uintptr_t>(saved[foot[k]].object);
        if(footBasisIdentity[k]!=identity)footBasisIdentity[k]=0;
        if(!footBasisIdentity[k]&&group==0&&length(Vec3{velocity.x,0,velocity.z})<.08&&stepGround[k].hit) {
            auto heading=rotationExp({0,-yaw,0});
            auto slope=swing({0,1,0},stepGround[k].normal);
            footBasis[k]=inverse(heading)*inverse(slope)*rotation(saved[foot[k]].base.rotation);
            footBasisIdentity[k]=identity;
        }
    }
    const auto previousState=stepState;
    const auto previousOutput=stepOutput;
    const ContactSample previousGround[2]={stepGround[0],stepGround[1]};
    auto unavailable=[&](const char* cause,int k) {
        // A contended physics world is not evidence that support disappeared.
        // Freeze only an established plan, briefly; never invent a new contact.
        if(lastGroundStatus==world_ground_query::Status::busy&&previousState.initialized&&!clear
            &&dt>0&&stepBusySeconds+dt<=.05) {
            stepBusySeconds+=dt;++stepBusyHolds;
            stepState=previousState;stepOutput=previousOutput;
            stepGround[0]=previousGround[0];stepGround[1]=previousGround[1];
            return;
        }
        ++stepResets;stepResetReason=cause;
        stepSupportDifference=stepGround[k].point.y+.045
            -(stepOutput.swing[k]?stepOutput.landingTargets[k].y:stepOutput.targets[k].y);
        stepState={};stepOutput={};stepBalance={};stepBusySeconds=0;
        stepRetrySeconds=.20;
    };
    stepOutput=step::update(stepState,input);
    if(!stepState.initialized)return;
    // Validate all contacts before committing orientation or step counters, so a
    // transient busy query can roll back this update as one transaction.
    for(int k=0;k<2;++k) {
        if(dt>0&&stepOutput.swing[k]&&stepOutput.progress[k]==0) {
            auto probe=stepOutput.landingTargets[k];
            if(continuousGaitEnabled)probe.y=pos.y+.045;
            stepGround[k]=ground(probe);
            if(!stepGround[k].hit||!step::projectLanding(stepState,unsigned(k),stepGround[k].point+Vec3{0,.045,0})) {
                if(!continuousGaitEnabled){unavailable(stepGround[k].hit?"landing projection bounds":"landing ground missing",k);return;}
                // Missing geometry removes terrain adaptation, not locomotion.
                // A controller-relative visual floor is not a verified contact.
                stepGround[k]={};stepResetReason="procedural floor estimate";
            }
        } else if(dt>0&&!stepOutput.swing[k]&&stepOutput.active) {
            auto support=ground(stepOutput.targets[k]);
            if(!support.hit||std::abs(support.point.y+.045-stepOutput.targets[k].y)>.08) {
                if(!continuousGaitEnabled){unavailable(support.hit?"support height changed":"support ground missing",k);return;}
                stepGround[k]={};stepResetReason="procedural support estimate";continue;
            }
            stepGround[k]=support;
        }
    }
    if(dt>0)stepBusySeconds=0;
    for(int k=0;k<2;++k) {
        if(dt>0&&stepOutput.swing[k]&&stepOutput.progress[k]==0) {
            if(stepOutput.retargeted) {
                // Preserve the old trajectory's orientation at the advanced
                // braking instant, including toe pitch and interpolated slope.
                auto nextOutput=stepOutput;stepOutput=previousOutput;
                stepOutput.progress[k]=nextOutput.retargetFromProgress;
                auto nextGround=stepGround[k];stepGround[k]=previousGround[k];
                Quat retained=plannedFootRotation(k);
                double t=nextOutput.retargetFromProgress,u=t*t*t*(10+t*(-15+6*t));
                auto oldSlope=previousGround[k].hit?swing({0,1,0},previousGround[k].normal):Quat{};
                startSlope[k]=blend(startSlope[k],oldSlope,u);
                startHeading[k]+=std::remainder(swingHeading[k]-startHeading[k],6.283185307179586)*u;
                footHeading[k]=startHeading[k];swingHeading[k]=yaw;
                stepOutput=nextOutput;stepGround[k]=nextGround;
                stepRotationResidual[k]={};
                stepRotationResidual[k]=retained*inverse(plannedFootRotation(k));
            } else {
                if(hadSwing[k])footHeading[k]=swingHeading[k];
                startSlope[k]=previousGround[k].hit?swing({0,1,0},previousGround[k].normal):Quat{};
                ++plannedSteps;startHeading[k]=footHeading[k];swingHeading[k]=yaw;
                stepRotationResidual[k]={};
            }
        }
        if(dt>0) {
            if(hadSwing[k]&&!stepOutput.swing[k])footHeading[k]=swingHeading[k];
            hadSwing[k]=stepOutput.swing[k];
        }
    }
    stepOutput=step::evaluate(stepState);
}

static Quat releaseRotation(LegRelease& state,unsigned bone,Quat current,double dt,bool release) {
    // Pose-only handoff: no invented ground contact or retained IK target.
    // Caller snapshots all raw world rotations before parent transforms change.
    if(bone==0)state.elapsed=release?0.:std::min(.14,state.elapsed+dt);
    if(release)state.offset[bone]=state.previous[bone]*inverse(current);
    double t=std::clamp(state.elapsed/.14,0.,1.);
    double u=t*t*t*(10+t*(-15+6*t));
    return blend(state.offset[bone],{},u)*current;
}
void smoothPlannerRelease(double dt,bool grounded,double yaw,const int* thigh,const int* calf,const int* foot) {
    for(int k=0;k<2;++k) {
        auto& state=legRelease[k];
        if(!grounded){state={};continue;}
        int indices[]={thigh[k],calf[k],foot[k]};Quat raw[3]{};
        for(unsigned j=0;j<3;++j)raw[j]=rotation(saved[indices[j]].object->world.rotation);
        // Do not preserve old world-facing rotations across fast actor turns.
        bool release=state.valid&&state.weight>.01&&state.resets!=stepResets
            &&std::abs(std::remainder(yaw-oldYaw,6.283185307179586))<.15;
        for(unsigned j=0;j<3;++j) {
            Quat target=releaseRotation(state,j,raw[j],dt,release);
            if(state.elapsed<.14) {
                auto current=rotation(saved[indices[j]].object->world.rotation);
                transform(indices[j],target*inverse(current));
            }
            state.previous[j]=rotation(saved[indices[j]].object->world.rotation);
        }
        state.valid=true;state.weight=stepOutput.weights[k];state.resets=stepResets;
    }
}
double plannedFootHeading(int k) const {
    if(!stepOutput.swing[k])return footHeading[k];
    double t=stepOutput.progress[k],u=t*t*t*(10+t*(-15+6*t));
    return startHeading[k]+std::remainder(swingHeading[k]-startHeading[k],6.283185307179586)*u;
}
Vec3 proceduralKneePole(int k,Vec3 hip,double yaw) const {
    // Keep the knee near the planted foot's heading without winding it away
    // from the actor. The planner releases excessive contact torsion.
    double heading=yaw;
    if(footBasisIdentity[k])heading+=std::clamp(std::remainder(plannedFootHeading(k)-yaw,6.283185307179586),-.45,.45);
    Vec3 forward{std::sin(heading),0,-std::cos(heading)},right{std::cos(heading),0,std::sin(heading)};
    return hip+forward*.4+right*(k==0?-.05:.05)+Vec3{0,-.3,0};
}
Quat plannedFootRotation(int k) const {
    double heading=footHeading[k],pitch=0,slopeWeight=1;
    if(stepOutput.swing[k]) {
        double t=stepOutput.progress[k],u=t*t*t*(10+t*(-15+6*t));
        heading=startHeading[k]+std::remainder(swingHeading[k]-startHeading[k],6.283185307179586)*u;
        double envelope=std::sin(3.141592653589793*t);
        pitch=-.12*std::sin(6.283185307179586*t)*envelope*envelope;slopeWeight=u;
    }
    if(continuousGaitEnabled)heading=stepState.facingYaw+std::clamp(
        std::remainder(heading-stepState.facingYaw,6.283185307179586),-.45,.45);
    Vec3 axis{std::cos(heading),0,std::sin(heading)};
    auto slope=stepGround[k].hit?swing({0,1,0},stepGround[k].normal):Quat{};
    if(stepOutput.swing[k])slope=blend(startSlope[k],slope,slopeWeight);
    Quat residual{};
    if(stepOutput.swing[k]) {
        double t=stepOutput.progress[k],u=t*t*t*(10+t*(-15+6*t));
        residual=blend(stepRotationResidual[k],{},u);
    }
    return residual*rotationExp(axis*pitch)*slope*rotationExp({0,-heading,0})*footBasis[k];
}
bool applyImpacts(double dt,double yaw) {
    faultStage="additive bullet response";
    if(!impactsEnabled){impactState={};return false;}
    Vec3 right{std::cos(yaw),0,std::sin(yaw)},forward{std::sin(yaw),0,-std::cos(yaw)};
    hit_events::Event event{};
    while(hit_events::take(actor(),owner.formId,event)) {
        auto region=event.region;double strength=event.strength;
        if(weaponDrawn&&(region==impact::Region::leftArm||region==impact::Region::rightArm)){region=impact::Region::torso;strength*=.55;}
        Vec3 local{dot(event.directionWorld,right),event.directionWorld.y,-dot(event.directionWorld,forward)};
        if(impact::add(impactState,{region,local,strength}))++impactEvents;
    }
    auto output=impact::update(impactState,dt);
    const char* names[]={"Bip01 Spine","Bip01 Head","Bip01 L UpperArm","Bip01 R UpperArm","Bip01 L Thigh","Bip01 R Thigh","Bip01 Pelvis","Bip01 L Forearm","Bip01 R Forearm","Bip01 L Hand","Bip01 R Hand","Bip01 L Calf","Bip01 R Calf","Bip01 L Foot","Bip01 R Foot","Bip01 Neck","Bip01 Head"};
    for(unsigned j=0;j<impact::regionCount;++j) {
        if((j==0&&!torsoEnabled)||(j==1&&!headEnabled)||((j==2||j==3)&&(!armsEnabled||weaponDrawn)))continue;
        Vec3 axis=rotationVector(output.rotations[j]);
        transform(find(names[j]),rotationExp(right*axis.x+Vec3{0,axis.y,0}-forward*axis.z));
    }
    if(output.active)++impactFrames;
    return output.active;
}
void traceMotion(float time,double dt,unsigned group,Vec3 pos,Vec3 velocity,const int* foot) {
    if(!motionTraceEnabled||!owner.isPlayer||dt<=0)return;
    FILE* file=nullptr;
    if(_wfopen_s(&file,motionTracePath,L"a")){motionTraceEnabled=false;return;}
    fseek(file,0,SEEK_END);
    if(ftell(file)==0)fprintf(file,"tick,pid,time,dt,group,steps,active,root_x,root_y,root_z,v_x,v_y,v_z,l_base_x,l_base_y,l_base_z,r_base_x,r_base_y,r_base_z,l_out_x,l_out_y,l_out_z,r_out_x,r_out_y,r_out_z,l_weight,r_weight,l_progress,r_progress,l_swing,r_swing,armed,grip,impact,controller,l_reach_excess,r_reach_excess,l_endpoint_error,r_endpoint_error,l_hip_x,l_hip_y,l_hip_z,r_hip_x,r_hip_y,r_hip_z,l_target_x,l_target_y,l_target_z,r_target_x,r_target_y,r_target_z,l_leg_length,r_leg_length,hip_shift_x,hip_shift_y,hip_shift_z,aiming,step_duration,step_elapsed,step_carry,retargeted,step_resets,reset_reason,l_knee_x,l_knee_y,l_knee_z,r_knee_x,r_knee_y,r_knee_z,adaptive,l_adapt_x,l_adapt_y,l_adapt_z,r_adapt_x,r_adapt_y,r_adapt_z,l_locked,r_locked,l_reach_clamp,r_reach_clamp,ground_grace\n");
    auto lb=position(saved[foot[0]].base)-pos,rb=position(saved[foot[1]].base)-pos;
    auto lo=position(saved[foot[0]].object->world)-pos,ro=position(saved[foot[1]].object->world)-pos;
    fprintf(file,"%llu,%lu,%.6f,%.6f,%u,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%d,%d,%u,%.6f,%.6f,%.6f,%.6f",
        GetTickCount64(),GetCurrentProcessId(),time,dt,group,proceduralStepsEnabled,stepOutput.active,
        pos.x,pos.y,pos.z,velocity.x,velocity.y,velocity.z,
        lb.x,lb.y,lb.z,rb.x,rb.y,rb.z,lo.x,lo.y,lo.z,ro.x,ro.y,ro.z,
        stepOutput.weights[0],stepOutput.weights[1],stepOutput.progress[0],stepOutput.progress[1],
        stepOutput.swing[0],stepOutput.swing[1],weaponDrawn,gripApplied,impactApplied,controllerState,
        reachExcess[0],reachExcess[1],endpointError[0],endpointError[1]);
    auto lh=tracedHips[0]-pos,rh=tracedHips[1]-pos,lt=desiredFeet[0]-pos,rt=desiredFeet[1]-pos;
    fprintf(file,",%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f",
        lh.x,lh.y,lh.z,rh.x,rh.y,rh.z,lt.x,lt.y,lt.z,rt.x,rt.y,rt.z,tracedReach[0],tracedReach[1],tracedShift.x,tracedShift.y,tracedShift.z);
    // Feet have already been checked as direct children of their calf nodes.
    auto lk=position(saved[foot[0]].object->parent->world)-pos;
    auto rk=position(saved[foot[1]].object->parent->world)-pos;
    fprintf(file,",%d,%.6f,%.6f,%.6f,%d,%lu,%s,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f",
        weaponAiming,stepState.duration,stepState.elapsed,stepState.carry,stepOutput.retargeted,
        stepResets,stepResetReason,lk.x,lk.y,lk.z,rk.x,rk.y,rk.z);
    auto lc=adaptiveOutput[0].correction,rc=adaptiveOutput[1].correction;
    fprintf(file,",%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%.6f,%.6f,%d\n",
        adaptiveGaitEnabled&&!proceduralStepsEnabled,lc.x,lc.y,lc.z,rc.x,rc.y,rc.z,adaptiveOutput[0].locked,adaptiveOutput[1].locked,reachClamp[0],reachClamp[1],
        groundContinuity.established&&groundContinuity.missing>0);
    fclose(file);
}
void apply(Object* root) {
    faultStage="action eligibility";
    bodyApplied=false;gripApplied=false;armedLowerOnly=false;gripError=0;
    ++frames;float animTime=-1;unsigned group=255;auto eligibility=action(animTime,group);
    if(!eligibility.skeletonSupported){hit_events::Event ignored{};while(hit_events::take(actor(),owner.formId,ignored)){}reset(__LINE__);return;}
    faultStage="collect skeleton";
    if(!collect(root,-1,0)){count=0;reset(__LINE__);reason="unsupported skeleton transforms";return;}
    GripFrame grip{};
    if(weaponDrawn) {
        ++armedFrames;
        if(!captureGrip(grip)){++gripFallbacks;reset(__LINE__);reason="unsupported armed skeleton";return;}
    }
    int thigh[2]={find("Bip01 L Thigh"),find("Bip01 R Thigh")};
    int calf[2]={find("Bip01 L Calf"),find("Bip01 R Calf")};
    int foot[2]={find("Bip01 L Foot"),find("Bip01 R Foot")};
    int toe[2]={find("Bip01 L Toe0"),find("Bip01 R Toe0")};
    int spine=find("Bip01 Spine"),head=find("Bip01 Head");
    for(int k=0;k<2;++k)if(thigh[k]<0||calf[k]<0||foot[k]<0||saved[calf[k]].parent!=thigh[k]||saved[foot[k]].parent!=calf[k]){reset(__LINE__);reason="unsupported leg chain";return;}
    // Validate each current actor's geometry before any pose mutation.
    for(int k=0;k<2;++k) {
        double upper=length(position(saved[calf[k]].base)-position(saved[thigh[k]].base));
        double lower=length(position(saved[foot[k]].base)-position(saved[calf[k]].base));
        if(upper<.1||lower<.1||upper>1.2||lower>1.2) {
            reset(__LINE__);reason="unsupported limb lengths";return;
        }
    }
    double dt=*reinterpret_cast<float*>(0x1090BAC);
    if(!std::isfinite(dt)||dt<0||dt>.1||!std::isfinite(animTime)){reset(__LINE__);reason="paused or discontinuous time";return;}
    bool advance=dt>0&&animTime!=oldTime; if(!advance)dt=0;
    if(!owner.isPlayer&&haveMotion&&advance&&animTime>oldTime) {
        // Nearby actors need not update on every render frame. AnimData+D0 is
        // cumulative actor-animation time (native 0x462427 adds its update delta),
        // so divide their displacement by elapsed actor time, not player frame dt.
        double actorDelta=double(animTime)-double(oldTime);
        if(actorDelta>.10001) {reset(__LINE__);reason="sparse actor animation update";return;}
        dt=std::min(actorDelta,.1);
    }
    if(dt>0)simulationDt=dt;
    Vec3 pos={read<float>(actor(),0x2C)/units,read<float>(actor(),0x34)/units,-read<float>(actor(),0x30)/units};
    double yaw=read<float>(actor(),0x28);
    if(!finite(pos)||!std::isfinite(yaw)){reset(__LINE__);reason="invalid actor transform";return;}
    bool discontinuity=!haveMotion||length(pos-oldPosition)>1.5||animTime<oldTime;
    if(discontinuity){reset(__LINE__);oldPosition=pos;oldYaw=yaw;haveMotion=true;}
    if(reactionOnly!=previousReactionOnly) {
        auto retained=impactState;reset(__LINE__);impactState=retained;
        oldPosition=pos;oldYaw=yaw;haveMotion=true;previousReactionOnly=reactionOnly;
    }
    if(reactionOnly) {
        // Preserve the current native attack/reload/equip pose, layering only
        // the small angular impulse. No transition/rest/gait warping runs here.
        impactApplied=applyImpacts(dt,yaw);bodyApplied=impactApplied;
        if(weaponDrawn&&!preserveGrip(grip,{},true)){rollbackGrip();impactApplied=false;}
        for(unsigned j=0;j<count;++j)if(!probe::validRotation(saved[j].object->world.rotation)||!finite(position(saved[j].object->world))){rollbackGrip();reason="invalid impact reverted";return;}
        for(unsigned j=0;j<count;++j)saved[j].corrected=saved[j].object->world;
        if(advance){oldTime=animTime;oldPosition=pos;oldVelocity={};oldYaw=yaw;haveMotion=true;previousGroup=currentGroupKey;previousClip=currentClip;}
        return;
    }
    Vec3 velocity=dt>0?(pos-oldPosition)*(1/dt):oldVelocity;
    Vec3 acceleration=dt>0&&!discontinuity?(velocity-oldVelocity)*(1/dt):Vec3{};
    double turn=dt>0&&!discontinuity?std::remainder(yaw-oldYaw,6.28318530718)/dt:0;
    if(proceduralStepsEnabled&&continuousGaitEnabled)
        eligibility.grounded=groundContinuity.update(eligibility.grounded,jumpGroup(group),velocity.y,dt,discontinuity);
    const bool clipChanged=advance&&!discontinuity&&(currentGroupKey!=previousGroup||currentClip!=previousClip);
    if(clipChanged)++transitionCount;
    double horizontalSpeed=length(Vec3{velocity.x,0,velocity.z});
    double intendedSpeed=movingGroup(group)?std::max(horizontalSpeed,.4):0.;
    if(owner.isPlayer) {
        auto motion=movement::telemetry();
        if(motion.valid)intendedSpeed=length(motion.desiredVelocity);
        auto intentMover=read<void*>(actor(),0x184);
        if(intentMover&&(read<unsigned>(intentMover,0x94)&15))intendedSpeed=std::max(intendedSpeed,.4);
    }
    bool wasStarting=startupOutput.starting;
    const bool ordinaryGait=eligibility.grounded&&!jumpGroup(group)&&(group==0||movingGroup(group));
    startupOutput=startupEnabled?startup(startupState,{horizontalSpeed,intendedSpeed,dt,ordinaryGait,discontinuity}):StartupOutput{};
    if(group!=0)startupOutput.captureRest=false;
    if(startupOutput.starting&&!wasStarting){++starts;log("Gait start: rest-to-stride amplitude ramp engaged");}
    faultStage="pose transition";
    bool transitionApplied=(transitionsEnabled||startupEnabled)&&smoothPose(clipChanged,dt,discontinuity);
    Vec3 forward={std::sin(yaw),0,-std::cos(yaw)},right={std::cos(yaw),0,std::sin(yaw)};
    // Smooth only subtree translation at clip boundaries. Per-bone translations
    // and scales remain authored, so this cannot stretch a limb.
    Vec3 wholeBodyShift{};
    Vec3 rootRelative=position(root->world)-pos;
    Vec3 rootLocal={dot(rootRelative,right),rootRelative.y,-dot(rootRelative,forward)};
    if(transitionsEnabled&&dt>0) {
        if(clipChanged&&haveRootLocal) {
            rootResidual.value=previousRootLocal-rootLocal;
            double magnitude=length(rootResidual.value);
            if(magnitude>.08)rootResidual.value=rootResidual.value*(.08/magnitude);
            rootResidual.velocity={};
        } else spring(rootResidual,{},4.6/transitionSeconds,dt);
    }
    if(weaponDrawn&&length(rootResidual.value)>.02)rootResidual.value=rootResidual.value*(.02/length(rootResidual.value));
    if(transitionsEnabled) {
        Vec3 offset=right*rootResidual.value.x+Vec3{0,rootResidual.value.y,0}-forward*rootResidual.value.z;
        transform(0,{},offset);
        wholeBodyShift=wholeBodyShift+offset;
    }
    if(dt>0){previousRootLocal=rootLocal+rootResidual.value;haveRootLocal=true;}
    if(length(acceleration)>30)acceleration=acceleration*(30/length(acceleration));
    spring(accelerationSpring,acceleration,18,dt);
    auto dyn=dynamicsEnabled?dynamics(dynamicsState,{velocity,accelerationSpring.value,forward,right,turn,dt,eligibility.grounded,discontinuity},dynamicsConfig):DynamicsOutput{};
    if(dyn.landed)++landings;
    bodyCompression=dyn.compression;
    double authored=0;
    if(group==4||group==8||group==175||group==180)authored=3.141592653589793;
    if(group==5||group==9||group==176||group==181)authored=-1.570796326794897;
    if(group==6||group==10||group==177||group==182)authored=1.570796326794897;
    const bool adaptiveMode=adaptiveGaitEnabled&&!proceduralStepsEnabled;
    double desiredDirection=directionEnabled&&!adaptiveMode&&!proceduralStepsEnabled&&eligibility.grounded&&group!=0&&group!=15&&group!=16?directionWarp(velocity,forward,right,authored):0.;
    spring(directionSpring,desiredDirection,16,dt);directionAngle=directionSpring.value;
    if(directionEnabled) {
        transform(find("Bip01 Pelvis"),rotationExp({0,-directionAngle,0}));
        transform(spine,rotationExp({0,-directionAngle*(weaponDrawn?.10:.25),0}));
        transform(head,rotationExp({0,directionAngle*(weaponDrawn?.10:.25),0}));
    }
    faultStage="procedural step planning";
    planSteps(pos,velocity,forward,right,yaw,turn,dt,eligibility.grounded&&!jumpGroup(group),discontinuity,group,thigh,calf,foot);
    ContactSample contacts[2]{};Vec3 targets[2]{};double lengths[2][2]{};
    std::array<PelvisLeg,2> legs{},swingLegs{};
    for(int k=0;k<2;++k) {
        Vec3 h=position(saved[thigh[k]].object->world), knee=position(saved[calf[k]].object->world), ankle=position(saved[foot[k]].object->world);
        lengths[k][0]=length(knee-h);lengths[k][1]=length(ankle-knee);
        if(lengths[k][0]<.1||lengths[k][1]<.1||lengths[k][0]>1.2||lengths[k][1]>1.2){reset(__LINE__);reason="unsupported limb lengths";return;}
        if(adaptiveMode) {
            // Phase and terrain adaptation start from untouched authored motion.
            // Probe around the controller floor, not the elevated swing foot.
            auto nativeAnkle=position(saved[foot[k]].base);
            Vec3 probeAt{nativeAnkle.x,pos.y+.045,nativeAnkle.z};
            contacts[k]=eligibility.grounded?ground(probeAt):ContactSample{};
            adaptive::Input input{};
            input.ankle=nativeAnkle;input.root=pos;input.velocity=velocity;
            input.yaw=yaw;input.dt=dt;input.legLength=lengths[k][0]+lengths[k][1];
            input.ground=contacts[k];input.grounded=eligibility.grounded;
            input.eligible=feetEnabled;input.reset=discontinuity;
            input.hasToe=toe[k]>=0&&descendant(unsigned(toe[k]),foot[k]);
            if(input.hasToe)input.toe=position(saved[toe[k]].base);
            if(adaptiveFeet[k].locked)input.anchorGround=ground(adaptiveFeet[k].anchor);
            adaptiveOutput[k]=adaptive::update(adaptiveFeet[k],input);
            auto& output=adaptiveOutput[k];gaitOutputs[k]=output.cycle;
            // Keep current clip-transition/body motion while applying a bounded
            // offset. No procedural swing trajectory or knee pole replaces it.
            targets[k]=ankle+output.correction;
            desiredFeet[k]=targets[k];reachExcess[k]=length(targets[k]-h)-input.legLength;
            contactWeights[k]=output.active?1.:0.;
            speeds[k]=output.cycle.horizontalSpeed;
            gaps[k]=contacts[k].hit?nativeAnkle.y-contacts[k].point.y-.045:1.;
            legs[k]={h,targets[k],input.legLength,output.supportWeight};
            swingLegs[k]={};
            continue;
        }
        contacts[k]=eligibility.grounded?ground(ankle):ContactSample{};
        constexpr double sole=.045;
        gaps[k]=contacts[k].hit?dot(ankle-contacts[k].point,contacts[k].normal)-sole:1.;
        bool hasToe=toe[k]>=0&&descendant(unsigned(toe[k]),foot[k]);
        Vec3 toePosition=hasToe?position(saved[toe[k]].object->world):Vec3{};
        if(hasToe) {
            double toeLength=length(toePosition-ankle);
            hasToe=toeLength>.005&&toeLength<.4;
        }
        GaitInput footMotion{};
        footMotion.ankle=ankle;footMotion.toe=toePosition;footMotion.ground=contacts[k];
        footMotion.actorVelocity=velocity;footMotion.dt=dt;footMotion.hasToe=hasToe;
        footMotion.grounded=eligibility.grounded;footMotion.eligible=feetEnabled;
        footMotion.reset=discontinuity;
        gaitOutputs[k]=gait(gaitStates[k],footMotion);
        speeds[k]=gaitOutputs[k].horizontalSpeed;
        bool planted=gaitOutputs[k].stance;
        bool supported=false;
        if(eligibility.grounded&&feet[k].phase!=ContactPhase::free) {
            auto old=ground(feet[k].target);
            supported=old.hit&&old.supportId==feet[k].supportId&&std::abs(old.point.y+sole-feet[k].target.y)<.035;
        }
        auto candidate=contacts[k];candidate.point.y+=sole;
        const double limbReach=lengths[k][0]+lengths[k][1];
        // Acquisition must include the available pelvis travel; otherwise a
        // target needing hip lowering can never acquire and request that lowering.
        FootConfig cfg{};cfg.maxReach=limbReach+(pelvisEnabled?.08:0.);
        updateFoot(feet[k],{dt,h,feetEnabled&&eligibility.grounded,planted,discontinuity||!eligibility.grounded,supported,candidate},cfg);
        // The contact-state fade retains the old world anchor. The observed gait
        // hint releases its influence during heel lift even if the toe is still
        // supported, rather than pinning the ankle through push-off.
        contactWeights[k]=feet[k].weight*gaitOutputs[k].contactWeight;
        targets[k]=ankle+(feet[k].target-ankle)*contactWeights[k];
        double plannedWeight=stepOutput.weights[k];
        targets[k]=targets[k]+(stepOutput.targets[k]-targets[k])*plannedWeight;
        desiredFeet[k]=targets[k];reachExcess[k]=length(targets[k]-h)-limbReach;
        double supportWeight=stepOutput.swing[k]?0.:plannedWeight;
        legs[k]={h,targets[k],limbReach,contactWeights[k]*(1-plannedWeight)+supportWeight};
        swingLegs[k]={h,targets[k],limbReach,stepOutput.swing[k]?plannedWeight:0.};
        contactWeights[k]=std::max(contactWeights[k],plannedWeight);
    }
    faultStage="pelvis and leg solve";
    // Procedural support owns hip feasibility too. The old small additive cap
    // allowed an authored first-frame hip lift to pull BOTH planted feet up.
    Vec3 hipShift{};
    if(pelvisEnabled&&eligibility.grounded) {
        if(feetEnabled&&contacts[0].hit&&contacts[1].hit)hipShift=hipShift+dyn.pelvisOffset;
        Vec3 balanceTarget{};
        if(stepOutput.active&&(stepOutput.swing[0]||stepOutput.swing[1])) {
            int support=stepOutput.swing[0]?1:0;
            double side=dot(stepOutput.targets[support]-pos,right);
            balanceTarget=right*std::clamp(side*.15,-.025,.025);
        }
        spring(stepBalance,balanceTarget,16,dt);hipShift=hipShift+stepBalance.value;
        if(stepOutput.active) {
            if(dt>0)rebaseHipSpring(swingHip,(legs[0].hip.y+legs[1].hip.y)*.5-pos.y,
                previousHipReference,haveHipReference);
            hipShift=feasibleSupportShift(legs,swingLegs,hipShift,continuousGaitEnabled?.08:.30,
                std::max(stepOutput.weights[0],stepOutput.weights[1]),swingHip,dt);
        } else {
            swingHip={};haveHipReference=false;
            auto hip=pelvis(legs,.08);
            if(!hip.conflict)hipShift.y+=hip.offset*std::min(contactWeights[0],contactWeights[1]);
        }
        const double hipLimit=weaponAiming?.015:.025;
        if(weaponDrawn&&!stepOutput.active&&length(hipShift)>hipLimit)hipShift=hipShift*(hipLimit/length(hipShift));
        transform(0,{},hipShift);
        wholeBodyShift=wholeBodyShift+hipShift;
    }
    for(int k=0;k<2;++k)if(contactWeights[k]>.001||length(hipShift)>.0001) {
        Vec3 h=position(saved[thigh[k]].object->world), knee=position(saved[calf[k]].object->world), ankle=position(saved[foot[k]].object->world);
        reachClamp[k]=0;
        if(continuousGaitEnabled&&stepOutput.weights[k]>.001) {
            auto bounded=reachableFoot(h,targets[k],lengths[k][0],lengths[k][1]);
            reachClamp[k]=length(bounded-targets[k]);targets[k]=bounded;
        }
        desiredFeet[k]=targets[k];reachExcess[k]=length(targets[k]-h)-(lengths[k][0]+lengths[k][1]);
        Vec3 stablePole=proceduralKneePole(k,h,yaw);
        Vec3 pole=knee+(stablePole-knee)*stepOutput.weights[k];
        auto solved=solveTwoBone({h,targets[k],pole,lengths[k][0],lengths[k][1]});
        if(solved.status==SolveStatus::invalid)continue;
        auto upperSwing=swing(knee-h,solved.joint-h);
        if(stepOutput.weights[k]<.001)upperSwing=limit(upperSwing,.35);
        transform(thigh[k],upperSwing);
        knee=position(saved[calf[k]].object->world);ankle=position(saved[foot[k]].object->world);
        auto lowerSwing=swing(ankle-knee,solved.end-knee);
        if(stepOutput.weights[k]<.001)lowerSwing=limit(lowerSwing,.5);
        transform(calf[k],lowerSwing);
        // Retain the native foot's absolute orientation, including its terrain
        // alignment. Adding another up-to-normal rotation would double the slope.
        transform(foot[k],inverse(lowerSwing*upperSwing));++corrections;
        if(stepOutput.weights[k]>.001&&footBasisIdentity[k]) {
            auto current=rotation(saved[foot[k]].object->world.rotation);
            auto desired=blend(current,plannedFootRotation(k),stepOutput.weights[k]);
            transform(foot[k],desired*inverse(current));
        }
    }
    if(dynamicsEnabled&&!eligibility.grounded)for(int k=0;k<2;++k) {
        auto lift=rotationExp(right*(dyn.kneeFlex*.4)),fold=rotationExp(right*(-dyn.kneeFlex));
        transform(thigh[k],lift);transform(calf[k],fold);transform(foot[k],inverse(fold*lift));
    }
    Vec3 normal={0,1,0};if(contacts[0].hit&&contacts[1].hit)normal=(contacts[0].normal+contacts[1].normal)*.5;
    faultStage="body dynamics";
    auto b=body(bodyState,{eligibility,acceleration,normal,turn,dt,discontinuity});
    if(dynamicsEnabled){b.torso=dyn.torso;b.head=dyn.head;b.leftArm=dyn.leftArm;b.rightArm=dyn.rightArm;}
    if(weaponDrawn){b.torso=limit(b.torso,weaponAiming?.06:.10);b.head=limit(b.head,.05);b.leftArm={};b.rightArm={};}
    if(torsoEnabled)transform(spine,b.torso);
    if(headEnabled&&torsoEnabled)transform(head,b.head);
    if(armsEnabled){transform(find("Bip01 L UpperArm"),b.leftArm);transform(find("Bip01 R UpperArm"),b.rightArm);}
    bool secondaryApplied=secondaryEnabled&&secondaryPose(dt,accelerationSpring.value,eligibility.grounded,discontinuity);
    impactApplied=applyImpacts(dt,yaw);
    auto moved=[](Quat q){return std::abs(q.x)+std::abs(q.y)+std::abs(q.z)>.0005;};
    bodyApplied=(torsoEnabled&&spine>=0&&moved(b.torso))
        ||(headEnabled&&torsoEnabled&&head>=0&&moved(b.head))
        ||(armsEnabled&&(moved(b.leftArm)||moved(b.rightArm)))
        ||impactApplied||transitionApplied||secondaryApplied||length(rootResidual.value)>.001||std::abs(directionAngle)>.002||length(hipShift)>.001||dyn.kneeFlex>.002;
    faultStage="weapon grip";
    if(weaponDrawn&&!preserveGrip(grip,wholeBodyShift,true)) {
        // Restore authored hips before rebuilding legs; retaining shifted leg
        // worlds below restored parents would detach the chain.
        rollbackGrip(false);armedLowerOnly=true;
        // Shared carry translation preserves grip geometry and aim orientation
        // while allowing the whole body to settle over grounded feet.
        transform(0,{},wholeBodyShift);bodyApplied=length(wholeBodyShift)>.001;
        rootResidual={};previousRootLocal={};haveRootLocal=false;dynamicsState={};bodyState={};
        for(auto& bone:bones)bone.inertia={};
        for(auto& bone:secondaryBones){bone.state={};bone.identity=0;}
        for(int k=0;k<2;++k)if(contactWeights[k]>.001) {
            Vec3 h=position(saved[thigh[k]].object->world),knee=position(saved[calf[k]].object->world),ankle=position(saved[foot[k]].object->world);
            auto restoredTarget=adaptiveMode?ankle+adaptiveOutput[k].correction
                :ankle+(feet[k].target-ankle)*(feet[k].weight*gaitOutputs[k].contactWeight);
            restoredTarget=restoredTarget+(stepOutput.targets[k]-restoredTarget)*stepOutput.weights[k];
            if(continuousGaitEnabled&&stepOutput.weights[k]>.001) {
                auto bounded=reachableFoot(h,restoredTarget,length(knee-h),length(ankle-knee));
                reachClamp[k]=length(bounded-restoredTarget);restoredTarget=bounded;
            }
            desiredFeet[k]=restoredTarget;
            reachExcess[k]=length(restoredTarget-h)-length(knee-h)-length(ankle-knee);
            auto stablePole=proceduralKneePole(k,h,yaw);
            auto solved=solveTwoBone({h,restoredTarget,knee+(stablePole-knee)*stepOutput.weights[k],length(knee-h),length(ankle-knee)});
            if(solved.status==SolveStatus::invalid)continue;
            auto upperSwing=swing(knee-h,solved.joint-h);
            if(stepOutput.weights[k]<.001)upperSwing=limit(upperSwing,.35);
            transform(thigh[k],upperSwing);
            knee=position(saved[calf[k]].object->world);ankle=position(saved[foot[k]].object->world);
            auto lowerSwing=swing(ankle-knee,solved.end-knee);
            if(stepOutput.weights[k]<.001)lowerSwing=limit(lowerSwing,.5);
            transform(calf[k],lowerSwing);transform(foot[k],inverse(lowerSwing*upperSwing));++corrections;
            if(stepOutput.weights[k]>.001&&footBasisIdentity[k]) {
                auto current=rotation(saved[foot[k]].object->world.rotation);
                transform(foot[k],blend(current,plannedFootRotation(k),stepOutput.weights[k])*inverse(current));
            }
        }
        reason="active";
    }
    tracedShift=wholeBodyShift;
    smoothPlannerRelease(dt,eligibility.grounded,yaw,thigh,calf,foot);
    for(int k=0;k<2;++k){tracedHips[k]=position(saved[thigh[k]].object->world);tracedReach[k]=lengths[k][0]+lengths[k][1];}
    for(int k=0;k<2;++k){displacements[k]=length(position(saved[foot[k]].object->world)-position(saved[foot[k]].base));peakDisplacement=std::max(peakDisplacement,displacements[k]);endpointError[k]=length(position(saved[foot[k]].object->world)-desiredFeet[k]);}
    for(unsigned j=0;j<count;++j) {
        auto& t=saved[j].object->world;
        if(!probe::validRotation(t.rotation)||!finite(position(t))) {
            for(unsigned k=0;k<count;++k)saved[k].object->world=saved[k].base;
            reset(__LINE__);reason="invalid correction reverted";return;
        }
    }
    for(unsigned j=0;j<count;++j)saved[j].corrected=saved[j].object->world;
    traceMotion(animTime,dt,group,pos,velocity,foot);
    if(advance){oldTime=animTime;oldPosition=pos;oldVelocity=velocity;oldYaw=yaw;haveMotion=true;previousGroup=currentGroupKey;previousClip=currentClip;}
}
void guardedBefore(Object* o) noexcept {
    faultStage="restore skeleton";
    __try {restore(o);} __except(recordFault(GetExceptionInformation(),"before")){count=0;reset(__LINE__);faulted=true;log("Disabled after stale skeleton access");}
}
void guardedAfter(Object* o) noexcept {
    __try {apply(o);} __except(recordFault(GetExceptionInformation(),"after")){faulted=true;reason="adapter fault";log("Disabled after adapter fault; restart required");}
}
void showStatus(bool toggled) noexcept {
    if(!statusMessages||!hudAvailable)return;
    if(owner.isPlayer&&read<unsigned char>(actor(),0x5A8)==0)return;
    __try {
        if(reinterpret_cast<bool(__cdecl*)()>(0x619160)())return;
        char message[256]{};
        if(faulted)sprintf_s(message,"FPA IK: ERROR - disabled for this session");
        else if(!enabled)sprintf_s(message,"FPA IK: OFF (F8 to enable)");
        else if(strcmp(reason,"active")!=0&&!reactionOnly)sprintf_s(message,"FPA IK: PAUSED - %s",reason);
        else {
            bool left=contactWeights[0]>.01&&displacements[0]>.001;
            bool right=contactWeights[1]>.01&&displacements[1]>.001;
            sprintf_s(message,"FPA IK: %s | Feet: %s | Body: %s",
                left||right||bodyApplied?"ACTIVE":"ON",
                left&&right?"L + R":left?"L":right?"R":feetEnabled?"waiting":"off",
                bodyApplied?"adjusting":torsoEnabled||armsEnabled?"neutral":"off");
        }
        if(enabled)strcat_s(message,proceduralStepsEnabled?" | Procedural gait (F9)":adaptiveGaitEnabled?" | Adaptive native gait (F9)":" | Stock gait (F9)");
        auto now=GetTickCount64();
        if(strcmp(message,pendingStatus)!=0){strcpy_s(pendingStatus,message);pendingSince=now;}
        // Coalesce footfall changes, but provide immediate F8 feedback.
        if(!toggled&&lastStatus&&((now-lastStatus<3000)
            ||(strcmp(message,shownStatus)==0&&now-lastStatus<statusRefreshSeconds*1000ull)
            ||now-pendingSince<600))return;
        auto ui=*reinterpret_cast<unsigned char**>(0x1075B24);
        if(!ui||!*ui||!*reinterpret_cast<void**>(0x10762B4))return;
        // Disassembly: this wrapper unconditionally returns AL=0, including on
        // successful enqueue. Never use that value as an acknowledgement/retry.
        using Notify=void(__cdecl*)(const char*,unsigned,const char*,const char*,float);
        strcpy_s(shownStatus,message);lastStatus=now;
        reinterpret_cast<Notify>(0x61B850)(message,2,nullptr,nullptr,3.f);
        char entry[300];sprintf_s(entry,"HUD submitted: %s",message);log(entry);
    } __except(EXCEPTION_EXECUTE_HANDLER){hudAvailable=false;log("HUD notifications disabled after UI error");}
}
void dispatch(int which,Object* o,UpdateData* data,unsigned flags) {
    guardedBefore(o);
    if(resetPending||seenEpoch!=configEpoch) {
        reset(__LINE__);resetPending=false;seenEpoch=configEpoch;
        if(owner.isPlayer)movement::reset();
    }
    passes[which](o,data,flags);
    binding::Owner refreshed{};
    if(!binding::findOwner(o,refreshed)||refreshed.actor!=owner.actor
        ||refreshed.formId!=owner.formId||refreshed.loadedRoot!=owner.loadedRoot) {
        count=0;reset(__LINE__);return;
    }
    if(refreshed.cell!=owner.cell||refreshed.process!=owner.process)reset(__LINE__);
    owner=refreshed;
    bool toggled=owner.isPlayer&&pollPlayerToggle();
    if(toggled){seenEpoch=configEpoch;reset(__LINE__);}
    guardedAfter(o);
    if(owner.isPlayer) {
        movement::setEnabled(enabled&&!faulted);
        showStatus(toggled);
    }
    if(GetTickCount64()-lastLog>5000) {
        char line[800];sprintf_s(line,"actor=%08X player=%d frames=%lu hits=%lu corrections=%lu nodes=%u state=%s feet=(%.2f %.2f) gaps_m=(%.3f %.3f) correction_m=(%.3f %.3f) survived=%lu overwritten=%lu misses=%lu rejected=%lu layer=%u",owner.formId,owner.isPlayer,frames,hits,corrections,count,reason,contactWeights[0],contactWeights[1],gaps[0],gaps[1],displacements[0],displacements[1],survived,overwritten,queryMiss,queryRejected,lastLayer);log(line);lastLog=GetTickCount64();
        auto phaseName=[](GaitPhase phase) {
            switch(phase) {
            case GaitPhase::support:return "support";case GaitPhase::toeOff:return "toe-off";
            case GaitPhase::swing:return "swing";case GaitPhase::landing:return "landing";
            default:return "unknown";
            }
        };
        sprintf_s(line,"actor=%08X gait=(%s %s) hint=(%.2f %.2f) horizontal_mps=(%.3f %.3f) vertical_mps=(%.3f %.3f) actor_dt=%.5f",owner.formId,phaseName(gaitOutputs[0].phase),phaseName(gaitOutputs[1].phase),gaitOutputs[0].contactWeight,gaitOutputs[1].contactWeight,speeds[0],speeds[1],gaitOutputs[0].verticalSpeed,gaitOutputs[1].verticalSpeed,simulationDt);log(line);
        sprintf_s(line,"actor=%08X armed=%d aiming=%d grip=%d lower_only=%d armed_frames=%lu grip_corrections=%lu grip_fallbacks=%lu grip_error_m=%.6f",owner.formId,weaponDrawn,weaponAiming,gripApplied,armedLowerOnly,armedFrames,gripCorrections,gripFallbacks,gripError);log(line);
        sprintf_s(line,"actor=%08X procedural_steps=%lu active=%d weights=(%.3f %.3f) swing=(%d %d) progress=(%.3f %.3f)",owner.formId,plannedSteps,stepOutput.active,stepOutput.weights[0],stepOutput.weights[1],stepOutput.swing[0],stepOutput.swing[1],stepOutput.progress[0],stepOutput.progress[1]);log(line);
        sprintf_s(line,"actor=%08X step_resets=%lu last_reset=%s support_delta_m=%.4f",owner.formId,stepResets,stepResetReason,stepSupportDifference);log(line);
        sprintf_s(line,"actor=%08X impacts=%lu impact_frames=%lu impact_active=%d reaction_only=%d steps_enabled=%d",owner.formId,impactEvents,impactFrames,impactApplied,reactionOnly,proceduralStepsEnabled);log(line);
        if(owner.isPlayer) {
            auto eventStats=hit_events::telemetry();
            sprintf_s(line,"bullet_events installed=%d calls=%llu queued=%llu consumed=%llu expired=%llu dropped=%llu faults=%llu",eventStats.installed,eventStats.calls,eventStats.queued,eventStats.consumed,eventStats.expired,eventStats.dropped,eventStats.faults);log(line);
            sprintf_s(line,"bullet_rejected target=%llu base=%llu missing=%llu projectile=%llu weapon=%llu damage=%llu region=%llu direction=%llu last_table=%08X kind=%u limb=%u missing_mask=%u damage=%.3f argument=%.3f",
                eventStats.rejected[0],eventStats.rejected[1],eventStats.rejected[2],eventStats.rejected[3],eventStats.rejected[4],eventStats.rejected[5],eventStats.rejected[6],eventStats.rejected[7],eventStats.lastProjectileTable,eventStats.lastWeaponKind,eventStats.lastLimb,eventStats.lastMissingMask,eventStats.lastDamage,eventStats.lastArgumentDamage);log(line);
        }
        sprintf_s(line,"actor=%08X locomotion transitions=%lu landings=%lu direction_deg=%.1f compression_m=%.3f controller=%u starts=%lu stride_weight=%.3f starting=%d stopping=%d secondary_peak_deg=%.2f",owner.formId,transitionCount,landings,directionAngle*57.2957795,bodyCompression,controllerState,starts,startupOutput.poseWeight,startupOutput.starting,startupOutput.stopping,secondaryPeak*57.2957795);log(line);
    }
}
};
constexpr unsigned actorCapacity=192;
ActorRuntime actors[actorCapacity]{};
ActorRuntime& acquire(const binding::Owner& owner,Object* skeleton) {
    auto now=GetTickCount64();
    ActorRuntime* replacement=nullptr;
    for(auto& state:actors) {
        if(state.owner.actor==owner.actor&&state.owner.formId==owner.formId
            &&state.owner.loadedRoot==owner.loadedRoot&&state.skeleton==skeleton) {
            state.resetPending=state.resetPending||now-state.lastSeen>300
                ||state.owner.process!=owner.process||state.owner.cell!=owner.cell;
            state.owner=owner;state.lastSeen=now;return state;
        }
        if(!state.owner.actor){if(!replacement||replacement->owner.actor)replacement=&state;}
        else if(!state.owner.isPlayer&&(!replacement||(replacement->owner.actor&&state.lastSeen<replacement->lastSeen)))replacement=&state;
    }
    // Eviction discards value state only. Never follow retained engine pointers.
    if(!replacement)replacement=&actors[0];
    replacement->~ActorRuntime();
    new(replacement) ActorRuntime{};
    replacement->owner=owner;replacement->skeleton=skeleton;
    replacement->lastSeen=now;replacement->seenEpoch=configEpoch;
    return *replacement;
}
void dispatch(int which,Object* o,UpdateData* data,unsigned flags) {
    if(!data||data->parallel) {passes[which](o,data,flags);return;}
    bool firstPerson=first_person::target(o);
    if((!firstPerson&&!target(o))||busy.test_and_set(std::memory_order_acquire)) {
        passes[which](o,data,flags);return;
    }
    if(firstPerson) {
        first_person::before(o);
        passes[which](o,data,flags);
        pollPlayerToggle();
        first_person::after(o);
    } else {
        binding::Owner owner{};
        if(binding::findOwner(o,owner))acquire(owner,o).dispatch(which,o,data,flags);
        else passes[which](o,data,flags);
    }
    busy.clear(std::memory_order_release);
}
void __fastcall full(Object* o,void*,UpdateData* d,unsigned f){dispatch(0,o,d,f);}
void __fastcall selected(Object* o,void*,UpdateData* d,unsigned f){dispatch(1,o,d,f);}
void __fastcall rigid(Object* o,void*,UpdateData* d,unsigned f){dispatch(2,o,d,f);}
}
bool install() noexcept {
    GetEnvironmentVariableW(L"LOCALAPPDATA",logPath,MAX_PATH);wcscat_s(logPath,L"\\FalloutProceduralAnimation\\body-runtime.log");
    wcscpy_s(motionTracePath,logPath);auto traceSlash=wcsrchr(motionTracePath,L'\\');
    if(traceSlash)wcscpy_s(traceSlash+1,MAX_PATH-size_t(traceSlash+1-motionTracePath),L"motion-trace-v4.csv");
    wchar_t ini[MAX_PATH]{};GetModuleFileNameW(nullptr,ini,MAX_PATH);auto slash=wcsrchr(ini,L'\\');if(!slash)return false;
    wcscpy_s(slash+1,MAX_PATH-size_t(slash+1-ini),L"Data\\FOSE\\Plugins\\FalloutProceduralAnimation.ini");
    if(GetPrivateProfileIntW(L"Profile",L"Version",1,ini)!=1){log("Unsupported configuration version");return false;}
    const wchar_t* keys[]={L"Enabled",L"Feet",L"Pelvis",L"Torso",L"Head",L"Arms"};
    for(auto key:keys)if(GetPrivateProfileIntW(L"Modules",key,1,ini)>1){log("Invalid module value; expected 0 or 1");return false;}
    wchar_t exclusions[1024]{};
    GetPrivateProfileStringW(L"Profile",L"ExcludeGroups",L"",exclusions,1024,ini);
    wchar_t* cursor=exclusions;
    while(*cursor) {
        wchar_t* end=nullptr;long id=wcstol(cursor,&end,10);
        if(end==cursor||id<0||id>255||(*end&&*end!=L',')){log("Invalid ExcludeGroups list");return false;}
        excludedGroups[id]=true;cursor=*end?end+1:end;
    }
    enabled=GetPrivateProfileIntW(L"Modules",L"Enabled",1,ini)!=0;
    feetEnabled=GetPrivateProfileIntW(L"Modules",L"Feet",1,ini)!=0;
    pelvisEnabled=GetPrivateProfileIntW(L"Modules",L"Pelvis",1,ini)!=0;
    torsoEnabled=GetPrivateProfileIntW(L"Modules",L"Torso",1,ini)!=0;
    headEnabled=GetPrivateProfileIntW(L"Modules",L"Head",1,ini)!=0;
    armsEnabled=GetPrivateProfileIntW(L"Modules",L"Arms",1,ini)!=0;
    const wchar_t* motionKeys[]={L"Transitions",L"Directional",L"Dynamics",L"Startup",L"Secondary",L"ProceduralSteps",L"Impacts",L"AdaptiveGait"};
    for(auto key:motionKeys)if(GetPrivateProfileIntW(L"Locomotion",key,1,ini)>1){log("Invalid Locomotion switch");return false;}
    transitionsEnabled=GetPrivateProfileIntW(L"Locomotion",L"Transitions",1,ini)!=0;
    directionEnabled=GetPrivateProfileIntW(L"Locomotion",L"Directional",1,ini)!=0;
    dynamicsEnabled=GetPrivateProfileIntW(L"Locomotion",L"Dynamics",1,ini)!=0;
    startupEnabled=GetPrivateProfileIntW(L"Locomotion",L"Startup",1,ini)!=0;
    secondaryEnabled=GetPrivateProfileIntW(L"Locomotion",L"Secondary",1,ini)!=0;
    impactsEnabled=GetPrivateProfileIntW(L"Locomotion",L"Impacts",1,ini)!=0;
    proceduralStepsEnabled=GetPrivateProfileIntW(L"Locomotion",L"ProceduralSteps",1,ini)!=0;
    adaptiveGaitEnabled=GetPrivateProfileIntW(L"Locomotion",L"AdaptiveGait",0,ini)!=0;
    motionTraceEnabled=GetPrivateProfileIntW(L"Diagnostics",L"MotionTrace",0,ini)==1;
    struct Setting {const wchar_t* name;double* value;double minimum,maximum;};
    Setting settings[]={{L"MassKg",&dynamicsConfig.massKg,40,160},{L"ResponseGravity",&dynamicsConfig.gravity,3,25},{L"TransitionSeconds",&transitionSeconds,.05,.5}};
    for(auto setting:settings) {
        wchar_t text[64]{},fallback[32]{};swprintf_s(fallback,L"%.3f",*setting.value);
        GetPrivateProfileStringW(L"Locomotion",setting.name,fallback,text,64,ini);
        wchar_t* end=nullptr;double value=wcstod(text,&end);
        while(end&&(*end==L' '||*end==L'\t'))++end;
        if(!end||end==text||*end||!std::isfinite(value)||value<setting.minimum||value>setting.maximum){log("Invalid Locomotion numeric setting");return false;}
        *setting.value=value;
    }
    statusMessages=GetPrivateProfileIntW(L"HUD",L"StatusMessages",1,ini)!=0;
    statusRefreshSeconds=std::clamp(GetPrivateProfileIntW(L"HUD",L"RefreshSeconds",8,ini),3u,60u);
    const unsigned char notification[]={0x6A,0xFF,0x68,0x28,0x02,0xC8,0x00,0x64,0xA1};
    hudAvailable=memcmp(reinterpret_cast<void*>(0x61B850),notification,sizeof(notification))==0;
    if(!hudAvailable)log("HUD notification signature mismatch; status messages unavailable");
    auto table=reinterpret_cast<void**>(0xE213CC);
    const std::uintptr_t expected[]={0x82DB90,0x82DCF0,0x82E030};
    for(int j=0;j<3;++j)if(table[41+j]!=reinterpret_cast<void*>(expected[j])) {
        char mismatch[160];sprintf_s(mismatch,"NiNode slot %d mismatch: expected %08X, got %p; body runtime rejected",41+j,unsigned(expected[j]),table[41+j]);log(mismatch);return false;
    }
    const unsigned char ray[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x6A,0xFF};
    if(memcmp(reinterpret_cast<void*>(0x568BE0),ray,sizeof(ray))){log("Terrain query signature mismatch");return false;}
    worldQueriesAvailable=world_ground_query::configure();
    if(worldQueriesAvailable)log("Independent static world rays selected; camera phantom is not used");
    else if(!ground_query::install()){log("Static ground query filter unavailable; scene hooks not installed");return false;}
    if(!first_person::configure())log("First-person module unavailable; third-person modules remain available");
    first_person::setEnabled(enabled);
    void* hooks[]={reinterpret_cast<void*>(&full),reinterpret_cast<void*>(&selected),reinterpret_cast<void*>(&rigid)};
    DWORD old=0;if(!VirtualProtect(table+41,12,PAGE_READWRITE,&old))return false;
    for(int j=0;j<3;++j){passes[j]=reinterpret_cast<Pass>(table[41+j]);table[41+j]=hooks[j];}
    DWORD unused=0;VirtualProtect(table+41,12,old,&unused);
    if(!movement::install())log("Movement filter unavailable; animation modules remain available");
    movement::setEnabled(enabled);
    if(!hit_events::install())log("Bullet event hook unavailable; additive impacts disabled");
    hit_events::setEnabled(enabled&&impactsEnabled);
    log("Actor-isolated locomotion runtime installed: player and loaded NPC humanoids; 192-state cache; static camera-context probes; native NPC movement and gravity preserved");return true;
}
}
