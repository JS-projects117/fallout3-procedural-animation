#include "../src/plugin/rotation_bridge.hpp"
#include "fpa/locomotion.hpp"
#include <cstdio>
#include <cstdlib>
using namespace fpa;
int main() {
    for(int axis=0;axis<3;++axis)for(int degree=-180;degree<=180;++degree) {
        double angle=degree*.017453292519943295;
        Vec3 a{};if(axis==0)a.x=angle;if(axis==1)a.y=angle;if(axis==2)a.z=angle;
        Quat native=rotationExp(a);
        probe::Matrix m{};
        for(int c=0;c<3;++c){Vec3 v{};if(c==0)v.x=1;if(c==1)v.y=1;if(c==2)v.z=1;auto r=rotate(native,v);m.m[0][c]=float(r.x);m.m[1][c]=float(r.y);m.m[2][c]=float(r.z);}
        auto core=runtime::rotation(m);
        for(Vec3 v:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}}) {
            auto expected=rotate(native,v);expected={expected.x,expected.z,-expected.y};
            auto actual=rotate(core,{v.x,v.z,-v.y});
            if(length(actual-expected)>1e-6){std::fprintf(stderr,"Rotation basis failed axis=%d degree=%d\n",axis,degree);return 1;}
        }
    }
    std::puts("Engine/core rotation bridge: all axes, including 180-degree branches, passed");
}
