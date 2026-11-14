#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/plugin/pose_capture.cpp"
#include <cassert>
#include <string>
namespace fpa::binding {bool findOwner(void*,Owner&) noexcept{return false;}}
namespace {unsigned calls=0;void __fastcall fakePass(Object* o,void*,UpdateData*,unsigned){++calls;o->world.p[0]+=1;}}
int main(){
    Transform t{};for(int i=0;i<3;i++)t.rotation.m[i][i]=1;t.scale=1;t.p[0]=70;t.p[1]=140;t.p[2]=210;
    assert(validTransform(t));auto before=t;
    FILE* f=tmpfile();assert(f);writeTransform(f,t,{.5,1.,-1.});fputc('\n',f);quoted(f,"Bone\"\\\n");fflush(f);rewind(f);
    char data[1024]{};assert(fread(data,1,sizeof(data)-1,f)>0);fclose(f);
    assert(strstr(data,"[0.5000000,2.0000000,-1.0000000]"));
    assert(strstr(data,"[0.00000000,0.00000000,-0.00000000,1.00000000]")||strstr(data,"[0.00000000,0.00000000,0.00000000,1.00000000]"));
    assert(strstr(data,"Bone\\\"\\\\\\u000a"));assert(!memcmp(&before,&t,sizeof(t)));
    Object node{};node.name="Other node";node.world=t;node.local=t;UpdateData update{};
    previous[0]=reinterpret_cast<Pass>(&fakePass);
    dispatch(0,&node,&update,0);assert(calls==1&&node.world.p[0]==71);
    assert(!memcmp(&node.local,&t,sizeof(t)));assert(node.world.scale==t.scale);
    update.parallel=true;dispatch(0,&node,&update,0);assert(calls==2&&node.world.p[0]==72);
    t.p[0]=NAN;assert(!validTransform(t));
    PluginInfo info{};assert(!FOSEPlugin_Query(nullptr,&info));
    puts("pose capture coordinate conversion, escaping and read-only hook chaining passed");
}
