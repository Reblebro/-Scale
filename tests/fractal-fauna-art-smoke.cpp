#include "fractal-fauna-art.hpp"
#include "fractal-fauna.hpp"
#include <iostream>
#include <stdexcept>

int main(){
    using namespace fractal_fauna;
    const auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    std::array<std::size_t,3> counts{};
    std::array<double,3> signature{};
    bool changed[3]{};
    for(std::size_t frame=0;frame<fractal_fauna_art::GaitFrames;++frame){
    const double phase=2.*Pi*double(frame)/fractal_fauna_art::GaitFrames;
    std::array<Geometry,3> models;
    fractal_fauna_art::springtail(models[0],phase);
    fractal_fauna_art::tideMite(models[1],phase);
    fractal_fauna_art::mote(models[2],phase);
    for(std::size_t i=0;i<models.size();++i){
        const auto kind=static_cast<Species>(i);
        const auto& vertices=models[i].points;
        require(vertices.size()>=500&&vertices.size()<=10200,"cached animal exceeds art triangle budget");
        int emitters=0;
        double sum=0.;
        for(const auto& p:vertices){
            require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z),"nonfinite mm pose");
            require(std::abs(length({p.nx,p.ny,p.nz})-1.)<1e-4,"invalid geometric normal");
            for(double pitch:{-.24,0.,.24}){
                if(i<2&&pitch!=0)continue;
                const double y=std::cos(pitch)*p.y+std::sin(pitch)*p.z;
                const double z=-std::sin(pitch)*p.y+std::cos(pitch)*p.z;
                require(std::hypot(p.x,z)<=halfWidth(kind)&&y>=-.00001&&y<=height(kind),
                        "rendered animal escapes existing motion hull");
            }
            emitters+=p.id==float(Lamp);
            sum+=p.y+double(p.z)*p.z;
        }
        require(emitters>=20&&emitters<int(vertices.size()/12),"localized emitter detail missing or floods coat");
        Geometry footprint;fractal_fauna_art::contactShadow(footprint,kind,phase);
        require(footprint.points.size()==6*(i==0?7:i==1?9:1),"unexpected body/foot contact patch count");
        for(const auto& v:footprint.points)require(v.id==float(FractalContactTexture)&&v.y==0&&
            std::hypot(v.x,v.z)<.0041&&v.r>=0&&v.r<=.83&&v.u>=0&&v.u<=1&&v.v>=0&&v.v<=1,"contact patch leaves support");
        if(frame==0){counts[i]=vertices.size();signature[i]=sum;}
        else {require(counts[i]==vertices.size(),"gait topology changed");changed[i]=changed[i]||std::abs(signature[i]-sum)>1.e-6;}

        std::cout<<"FAUNA ART species "<<i<<" triangles "<<vertices.size()/3
                 <<" emissive vertices "<<emitters<<" mm envelope verified\n";
    }
    }
    for(bool moved:changed)require(moved,"articulation did not move across eight phases");
    std::cout<<"PASS 24 cached gait envelopes and distinct moving poses\n";
}
