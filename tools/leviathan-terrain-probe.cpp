// Standalone optional terrain probe consumer; avoid conflicting interactive tank edits.
#include "../src/leviathan-terrain-probe.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
using namespace leviathan;
static bool end(std::istringstream& in){in>>std::ws;return in.eof();}
int main(){
    scalevr::LabWorld world(true);
    auto s=TerrainWaterProbe::seeded(world);
    if(!s){std::cout<<"TERRAIN unavailable: no supported wholly-wet probe patch\n";return 2;}
    Vec input{};
    auto show=[&]{
        const auto p=s->probe.body.position,v=s->probe.body.velocity;
        std::cout<<std::setprecision(12)<<"TERRAIN ticks="<<s->clock.ticks()
            <<" discarded="<<s->clock.discardedTicks()<<" wet_cells="<<s->wetCells
            <<" position="<<p.x<<' '<<p.y<<' '<<p.z<<" velocity="<<v.x<<' '<<v.y<<' '<<v.z
            <<" work_J="<<s->work<<" divergence="<<s->peakDivergence
            <<" reject="<<static_cast<int>(s->lastReject)<<"\n";
    };
    std::cout<<"!Scale terrain-water probe: canonical seeded terrain, sealed wholly-wet voxel approximation.\n"
             <<"Commands: thrust <x> <y> <z> (norm <= 1), run <1..80>, coast, status, reset, quit.\n";
    show();std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line);std::string cmd;if(!(in>>cmd))continue;
        if(cmd=="quit"&&end(in))return 0;
        if(cmd=="status"&&end(in)){show();continue;}
        if(cmd=="coast"&&end(in)){input={};std::cout<<"OK coast\n";continue;}
        if(cmd=="reset"&&end(in)){s=TerrainWaterProbe::seeded(world);if(!s)return 2;input={};show();continue;}
        if(cmd=="thrust"){
            Vec v;if(in>>v.x>>v.y>>v.z&&end(in)&&finite(v)&&length(v)<=1.){
                input=v;std::cout<<"OK thrust\n";continue;
            }
        }else if(cmd=="run"){
            int n;if(in>>n&&end(in)&&n>=1&&n<=80){
                unsigned accepted=0;bool stopped=false;
                for(int i=0;i<n;++i){
                    const auto r=s->advance(world,std::chrono::milliseconds(25),input);
                    accepted+=unsigned(r.stepped);
                    if(r.rejected||r.discarded){stopped=true;break;}
                }
                std::cout<<"RUN accepted="<<accepted<<" stopped="<<stopped<<"\n";show();continue;
            }
        }
        std::cout<<"INVALID (state and controls unchanged)\n";
    }
    return 0;
}
