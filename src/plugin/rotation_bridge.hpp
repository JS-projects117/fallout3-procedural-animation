#pragma once
#include <algorithm>
#include "probe_math.hpp"
#include "fpa/body.hpp"
namespace fpa::runtime {
// Engine matrix -> core quaternion. C:(x,y,z)->(x,z,-y) is a proper rotation.
inline Quat rotation(const probe::Matrix& m) {
    Quat q; double trace=m.m[0][0]+m.m[1][1]+m.m[2][2];
    if(trace>0) {
        double s=2*std::sqrt(trace+1);q={s*.25,(m.m[2][1]-m.m[1][2])/s,(m.m[0][2]-m.m[2][0])/s,(m.m[1][0]-m.m[0][1])/s};
    } else {
        int i=0;if(m.m[1][1]>m.m[0][0])i=1;if(m.m[2][2]>m.m[i][i])i=2;
        int j=(i+1)%3,k=(i+2)%3;
        double s=2*std::sqrt(std::max(0.,1.+m.m[i][i]-m.m[j][j]-m.m[k][k]));
        if(s<1e-10)return {};
        double v[3]{};v[i]=s*.25;v[j]=(m.m[i][j]+m.m[j][i])/s;v[k]=(m.m[i][k]+m.m[k][i])/s;
        q={(m.m[k][j]-m.m[j][k])/s,v[0],v[1],v[2]};
    }
    return normalize({q.w,q.x,q.z,-q.y});
}
}
