#include "../src/plugin/terrain_steps.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace fpa;
int main(int argc,char** argv){
 if(argc!=3)return 2;std::ifstream input(argv[1]);std::ofstream output(argv[2]);output<<std::setprecision(10);
 terrain::State state{};double dt;unsigned frame=0;
 while(input>>dt){Vec3 root;int left,right;terrain::Ground g[2];double reach[2];Vec3 pose[21];
  input>>root.x>>root.y>>root.z>>left>>right>>g[0].height>>g[1].height>>reach[0]>>reach[1]>>g[0].ankleClearance>>g[1].ankleClearance;g[0].hit=g[1].hit=true;bool stance[2]={left!=0,right!=0};
  for(auto& p:pose)input>>p.x>>p.y>>p.z;if(!input)return 3;
  const bool reset=frame++==0||dt<0;terrain::adapt(state,pose,root,g,stance,reach,std::abs(dt),reset);
  output<<state.pelvisOffset<<' '<<state.offsets[0]<<' '<<state.offsets[1];
  for(auto p:pose)output<<' '<<p.x<<' '<<p.y<<' '<<p.z;output<<'\n';
 }std::cout<<frame<<" native terrain frames replayed\n";
}
