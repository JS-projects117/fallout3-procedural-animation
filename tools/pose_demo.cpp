#include "fpa/body.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace fpa;
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"Usage: fpa_pose_demo output.svg\n";return 1;}
    std::ofstream o(argv[1]);if(!o)return 1;
    o<<"<svg xmlns='http://www.w3.org/2000/svg' width='1000' height='540' viewBox='0 0 1000 540'>"
      <<"<rect width='1000' height='540' fill='#101820'/><g fill='#eef4f8' font-family='sans-serif'>"
      <<"<text x='30' y='40' font-size='24'>Synthetic two-foot reach demonstration</text>"
      <<"<text x='30' y='68' font-size='15'>Portable solver output. Not Fallout footage or in-game validation.</text>";
    std::array<PelvisLeg,2> legs={PelvisLeg{{-.16,.91,0},{-.16,-.06,0},.94,1},PelvisLeg{{.16,.91,0},{.16,.12,0},.94,1}};
    auto p=pelvis(legs,.1);
    for(int panel=0;panel<2;++panel) {
        double center=panel?750:250;
        auto X=[&](double x){return center+x*220;};auto Y=[](double y){return 430-y*220;};
        o<<"<text x='"<<center-150<<"' y='110' font-size='20'>"<<(panel?"Corrected (contact weight 1.0)":"Authored base")<<"</text>";
        o<<"<path d='M "<<center-200<<" "<<Y(-.06)<<" H "<<center<<" V "<<Y(.12)<<" H "<<center+200<<"' fill='none' stroke='#84909a' stroke-width='5'/>";
        for(int k=0;k<2;++k) {
            Vec3 hip=legs[k].hip,ankle={hip.x,0,0};
            auto base=solveTwoBone({hip,ankle,{hip.x+(k? .2:-.2),.5,0},.47,.47});
            if(panel){hip.y+=p.offset;base=solveTwoBone({hip,legs[k].target,{hip.x+(k?.2:-.2),.5,0},.47,.47});}
            o<<"<polyline points='"<<X(hip.x)<<","<<Y(hip.y)<<" "<<X(base.joint.x)<<","<<Y(base.joint.y)<<" "<<X(base.end.x)<<","<<Y(base.end.y)<<"' fill='none' stroke='"<<(panel?"#49d6bb":"#e5ad69")<<"' stroke-width='7'/>";
            for(auto v:{hip,base.joint,base.end})o<<"<circle cx='"<<X(v.x)<<"' cy='"<<Y(v.y)<<"' r='6' fill='#eef4f8'/>";
            o<<"<circle cx='"<<X(legs[k].target.x)<<"' cy='"<<Y(legs[k].target.y)<<"' r='10' fill='none' stroke='#49d6bb'/>";
        }
    }
    o<<"<text x='30' y='500' font-size='16'>Hip offset: "<<std::fixed<<std::setprecision(3)<<p.offset<<" m; conflict: "<<(p.conflict?"yes":"no")<<". Segments: 0.47 m each. Green rings: static anchors.</text></g></svg>";
    return o?0:1;
}
