#pragma once

#include "natural-world.hpp"
#include <array>
#include <istream>
#include <optional>
#include <ostream>
#include <string_view>

namespace lantern_gardens {
inline constexpr std::array<std::string_view,3> Names{"Glass Bells","Copper Fans","Moon Filaments"};
inline constexpr int Count=int(Names.size());
inline constexpr double Reach=3.4,DrawRange=30.,Surface=24.;
using Sites=std::array<std::optional<Vec>,Count>;
inline Sites layout(Vec wreck,std::uint64_t seed){
    Sites sites{};
    if(!std::isfinite(wreck.x)||!std::isfinite(wreck.z))return sites;
    const auto initial=natural::hash(9,27,seed,0x7abc1u);
    const double phase=(initial&255u)*2.*Pi/256.;
    const auto height=[&](double x,double z){return natural::surfaceHeight(x,z,seed);};
    const auto wetColumn=[&](double x,double y,double z){
        // Match the base world's water cells: a partial seabed voxel is
        // solid/air, not water, until above the highest of its four corners.
        const double cx=std::floor(x),cz=std::floor(z);
        const double roof=std::max({height(cx,cz),height(cx+1,cz),
                                    height(cx,cz+1),height(cx+1,cz+1)});
        return y<Surface&&std::floor(y)>=std::ceil(roof);
    };
    for(int species=0;species<Count;++species){
        for(double radius:{12.,16.,20.,24.,29.,34.,40.}){
            for(int n=0;n<24;++n){
                const double angle=phase+(species*8+n)*Pi/12.;
                const double x=std::floor(wreck.x+std::sin(angle)*radius)+.5;
                const double z=std::floor(wreck.z+std::cos(angle)*radius)+.5;
                const double y=height(x,z);
                if(y<16.5||y>21.65||!wetColumn(x,y+.78,z))continue;
                bool clear=true;
                for(Vec d:{Vec{.7,.67,0},Vec{-.7,.67,0},Vec{0,.67,.7},Vec{0,.67,-.7}})
                    if(!wetColumn(x+d.x,y+d.y,z+d.z)){clear=false;break;}
                if(!clear)continue;
                for(const auto& p:sites)
                    if(p&&std::hypot(x-p->x,z-p->z)<8.){clear=false;break;}
                for(const auto d:{Vec{1.8,0,0},Vec{-1.8,0,0},Vec{0,0,1.8},Vec{0,0,-1.8}}){
                    const double side=height(x+d.x,z+d.z);
                    if(side>22.0||std::abs(side-y)>.75){clear=false;break;}
                }
                if(clear){sites[species]=Vec{x,y,z};break;}
            }
            if(sites[species])break;
        }
    }
    return sites;
}
inline float light(int id,double seconds,double swimmerDistance,bool swimming){
    const double phase=std::isfinite(seconds)?std::fmod(seconds,12.):0.;
    const double nearby=swimming&&std::isfinite(swimmerDistance)?
        std::clamp(1.-swimmerDistance/8.,0.,1.):0.;
    return float(.42+.17*std::sin(phase*2.*Pi/3.+id*1.3)+1.1*nearby);
}
class Log {
    unsigned found{};
public:
    bool seen(int id) const {return id>=0&&id<Count&&(found&(1u<<unsigned(id)));}
    bool observe(int id){
        if(id<0||id>=Count||seen(id))return false;
        found|=1u<<unsigned(id);
        return true;
    }
    void write(std::ostream& out) const {
        if(found)out<<"reef_field_log 1 "<<found<<'\n';
    }
    bool read(std::istream& in){
        int version{};
        unsigned mask{};
        if(!(in>>version>>mask)||version!=1||mask>=(1u<<Count))return false;
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        found=mask;
        return true;
    }
};
}
