#pragma once
#include "vr-world.hpp"
namespace scalevr {
struct LabMiningStroke {
    std::optional<int> vertex;
    Vec point{};
    std::uint64_t worldGeneration{},loadGeneration{};
    double age{};
    static constexpr double Seconds=.32;
    static std::optional<int> target(const std::optional<SurfaceHit>& hit){
        if(!hit||!LabWorld::interior(hit->point))return {};
        const int x=int(std::lround(hit->point.x))+TerrainRadius,z=int(std::lround(hit->point.z))+TerrainRadius;
        if(x<=0||z<=0||x>=GridSide||z>=GridSide)return {};
        return z*GridStride+x;
    }
    void cancel(){*this={};}
    bool begin(const LabWorld& world,const std::optional<SurfaceHit>& hit){
        cancel();vertex=target(hit);if(!vertex)return false;
        point=hit->point;worldGeneration=world.saveGeneration;loadGeneration=world.loadGeneration;return true;
    }
    int stage()const{return vertex?std::clamp(int(age/Seconds*3.),0,2):-1;}
    bool advance(LabWorld& world,const std::optional<SurfaceHit>& hit,Vec head,double dt,bool held){
        if(!vertex)return false;
        if(!held||target(hit)!=vertex||worldGeneration!=world.saveGeneration||loadGeneration!=world.loadGeneration||
            !std::isfinite(dt)||dt<0.||dt>.15){cancel();return false;}
        age=std::min(Seconds,age+dt);if(age+1.e-10<Seconds)return false;
        const Vec at=point;cancel();return world.edit(at,-1,head);
    }
    // Cracks are sampled against the actual authoritative roof, not a
    // floating flat overlay. At most 48 triangles and three visible stages.
    std::vector<TerrainVertex> cracks(const LabWorld& world)const{
        std::vector<TerrainVertex> out;if(!vertex)return out;
        const int count=2+2*stage();
        auto v=[&](Vec p){p.y=world.height(p).value_or(point.y)+.007;return TerrainVertex{float(p.x),float(p.y),float(p.z),.075f,.055f,.040f};};
        for(int i=0;i<count;++i){
            const double a=i*1.0471975512+ .19;
            const Vec dir{std::cos(a),0,std::sin(a)},side{-dir.z,0,dir.x};
            Vec p=point;
            for(int j=1;j<=4;++j){
                const Vec q=point+dir*(.065*j*(.65+.17*stage()))+side*(.019*std::sin(j*2.41+i));
                const double w=.009*(1.-.15*j);
                const auto a0=v(p-side*w),a1=v(p+side*w),b0=v(q-side*w),b1=v(q+side*w);
                out.insert(out.end(),{a0,b0,b1,a0,b1,a1});p=q;
            }
        }
        return out;
    }
};
}
