// Compile the actual adapter helpers into this test translation unit. No engine
// address is called: synthetic NiNode graphs exercise collection/restoration.
#include "../src/plugin/first_person_runtime.cpp"
#include <cstdlib>

namespace {
using namespace fpa::first_person;
struct Node {
    Object object{};
    unsigned pad9C{};
    Object** children{};
    unsigned short allocated{},size{};
};
static_assert(offsetof(Node,children)==0xA0);
static_assert(offsetof(Node,size)==0xA6);
Object* __fastcall asNode(Object* object,void*) {return object;}
void* table[4]={nullptr,nullptr,nullptr,reinterpret_cast<void*>(&asNode)};
unsigned failures{};
void check(bool ok,const char* what) {
    if(!ok){std::fprintf(stderr,"FAIL: %s\n",what);++failures;}
}
void init(Node& node,const char* name,Object* parent=nullptr) {
    node={};node.object.vtable=table;node.object.name=name;node.object.parent=parent;
    node.object.local.rotation={{{1,0,0},{0,1,0},{0,0,1}}};
    node.object.local.scale=1;node.object.world=node.object.local;
}
void restore(Node& root) {unsigned visited=0;restoreTree(&root.object,0,visited);}
}

int main() {
    using namespace fpa::first_person;
    // Adjacent native IDs are different actions: the separate grip whitelist
    // must not accidentally admit PipBoy or equip/reload ranges.
    for(unsigned id=171;id<=173;++id)check(allowedGroup(id),"hand-grip group admitted");
    for(unsigned id=174;id<=177;++id)check(allowedGroup(id),"directional jump remains admitted");
    check(!allowedGroup(178),"PipBoyChild adjacent to jumps remains excluded");
    for(unsigned id=23;id<=163;++id)check(allowedGroup(id),"weapon actions retain additive assembly sway");
    for(unsigned id=164;id<=167;++id)check(!allowedGroup(id),"native hit/death groups remain excluded");
    Node root,left,right,camera,replacement;
    init(root,"Bip01 NonAccum");init(left,"Bip01 L Clavicle",&root.object);
    init(right,"Bip01 R Clavicle",&root.object);init(camera,"Camera1st",&root.object);
    init(replacement,"replacement",&root.object);
    Object* children[]={&left.object,&right.object,&camera.object};
    root.children=children;root.allocated=root.size=3;
    check(owned(&left.object,&root.object),"current descendant ownership");
    check(!owned(&root.object,&left.object),"ancestor is not owned by child");

    count=0;check(collect(&root.object,-1,0),"valid graph collected");
    int leftIndex=find("Bip01 L Clavicle"),rightIndex=find("Bip01 R Clavicle");
    check(leftIndex>=0&&rightIndex>=0&&find("Camera1st")>=0,"distinct scene branches found");
    if(leftIndex<0||rightIndex<0)return 1;
    auto originalLeft=left.object.world,originalCamera=camera.object.world;
    auto originalLocal=left.object.local;
    saved[leftIndex].corrected.position[0]+=3;
    left.object.world=saved[leftIndex].corrected;
    saved[rightIndex].corrected.position[1]+=4;
    right.object.world=saved[rightIndex].corrected;
    // A later animation/plugin owns this different transform. Do not undo it.
    right.object.world.position[2]+=7;
    auto laterRight=right.object.world;
    restore(root);
    check(!std::memcmp(&left.object.world,&originalLeft,sizeof(Transform)),"our unchanged correction restored");
    check(!std::memcmp(&right.object.world,&laterRight,sizeof(Transform)),"later writer retained");
    check(!std::memcmp(&camera.object.world,&originalCamera,sizeof(Transform)),"camera branch unchanged");
    check(!std::memcmp(&left.object.local,&originalLocal,sizeof(Transform)),"authored local transform unchanged");
    restore(root);
    check(!std::memcmp(&left.object.world,&originalLeft,sizeof(Transform)),"duplicate restoration does not accumulate");

    // Replace a child without deleting its old allocation. Restoration must walk
    // the new graph, not write through the retained old snapshot pointer.
    left.object.world=saved[leftIndex].corrected;
    auto detached=left.object.world;
    children[0]=&replacement.object;
    auto fresh=replacement.object.world;
    restore(root);
    check(!std::memcmp(&left.object.world,&detached,sizeof(Transform)),"detached snapshot pointer never dereferenced for restoration");
    check(!std::memcmp(&replacement.object.world,&fresh,sizeof(Transform)),"replacement child untouched");

    Object* duplicate[]={&right.object,&right.object};root.children=duplicate;root.size=2;
    count=0;check(!collect(&root.object,-1,0),"duplicate node rejected");
    Object* cycle[]={&root.object};root.children=cycle;root.size=1;root.object.parent=&root.object;
    count=0;check(!collect(&root.object,-1,0),"cyclic graph rejected");
    check(!owned(&root.object,&camera.object),"ownership cycle bounded");
    root.object.parent=nullptr;root.children=children;root.size=3;
    replacement.object.world.rotation.m[0][0]=2;
    count=0;check(!collect(&root.object,-1,0),"invalid current rotation rejected");
    std::printf("First-person scene graph: %u failures\n",failures);
    return failures?1:0;
}
