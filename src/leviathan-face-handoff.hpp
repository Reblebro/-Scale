#pragma once
#include "leviathan-flow.hpp"

namespace leviathan {
// Integer overlapping shift for the unmasked, periodic outgoing-face field.
// This is not the cell-centred LocalWater sampler or an open ocean boundary.
// Incoming callback samples a specified component at its physical face center.
// All three component DOF masses are accounted separately; their sum is NOT
// the volume/mass of three physical fluids. No mask, density or actor changes.
struct FaceHandoff {
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    struct Report {
        bool accepted{};
        int retained{},entered{},exited{}; // vector slots; each has 3 face DOFs
        Vec momentumIn{},momentumOut{},momentumResidual{};
        double massInPerComponent{},massOutPerComponent{},energyIn{},energyOut{};
        double projectionLoss{},energyResidual{};
        WaterFlow::Report projection{};
    };
    static bool inside(int x,int y,int z){
        return x>=0&&x<S&&y>=0&&y<S&&z>=0&&z<S;
    }
    static Vec faceCenter(Vec origin,double dx,int x,int y,int z,int component){
        Vec p=origin+Vec{(x+.5)*dx,(y+.5)*dx,(z+.5)*dx};
        p[component]+=.5*dx;return p;
    }
    // On rejection preserve origin, velocity and the preceding pressure
    // potential. No caller-visible partial projection or lost boundary flux.
    template<class Incoming>
    static Report shift(LocalWater& water,WaterFlow& flow,std::array<int,3> cells,
                        Incoming&& incoming,int limit=64,double tolerance=1e-8){
        Report out;
        if(!WaterFlow::valid(water)||!finite(water.origin)||
           !std::isfinite(water.density)||water.density<=0||
           limit<1||limit>128||!std::isfinite(tolerance)||tolerance<=0)return out;
        const double dx=water.cellSize,m=water.cellMass;
        const double expected=water.density*dx*dx*dx;
        if(!std::isfinite(expected)||expected<=0||std::abs(m-expected)/expected>1e-12)return out;
        for(int d:cells)if(d<=-S||d>=S)return out;
        if(cells==std::array<int,3>{})return out; // no transfer requested
        auto next=water;
        for(int a=0;a<3;++a){
            const double delta=double(cells[a])*dx;
            next.origin[a]+=delta;
            const double edge=next.origin[a]+S*dx,prior=next.origin[a]+(S-1)*dx;
            if(!std::isfinite(next.origin[a])||!std::isfinite(edge)||
               std::abs((next.origin[a]-water.origin[a])-delta)>dx*1e-6||
               std::abs((edge-prior)-dx)>dx*1e-6)return out;
        }
        const auto p0=water.momentum();const double e0=water.kineticEnergy();
        if(!finite(p0)||!std::isfinite(e0))return out;
        for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
            const int i=LocalWater::index(x,y,z);
            const int ox=x+cells[0],oy=y+cells[1],oz=z+cells[2];
            if(inside(ox,oy,oz)){
                next.velocity[i]=water.velocity[LocalWater::index(ox,oy,oz)];++out.retained;
            }else{
                Vec v{};
                for(int a=0;a<3;++a){
                    const Vec p=faceCenter(next.origin,dx,x,y,z,a);
                    if(!finite(p))return out;
                    const std::optional<double> value=incoming(p,a);
                    if(!value||!std::isfinite(*value))return out;
                    v[a]=*value;
                }
                next.velocity[i]=v;out.momentumIn+=v*m;out.energyIn+=.5*m*dot(v,v);++out.entered;
            }
            if(!inside(x-cells[0],y-cells[1],z-cells[2])){
                const Vec v=water.velocity[i];
                out.momentumOut+=v*m;out.energyOut+=.5*m*dot(v,v);++out.exited;
            }
        }
        out.massInPerComponent=m*out.entered;out.massOutPerComponent=m*out.exited;
        if(out.entered!=out.exited||out.entered+out.retained!=N||
           !std::isfinite(out.massInPerComponent)||!finite(out.momentumIn)||!finite(out.momentumOut)||
           !std::isfinite(out.energyIn)||!std::isfinite(out.energyOut)||!WaterFlow::valid(next))return out;
        const auto rawP=next.momentum();const double rawE=next.kineticEnergy();
        const double available=e0+out.energyIn;
        const double scale=std::sqrt(2*available)*std::sqrt(double(N)*m);
        const Vec rawResidual=rawP-p0-out.momentumIn+out.momentumOut;
        const double rawEnergyResidual=rawE-e0-out.energyIn+out.energyOut;
        if(!finite(rawResidual)||!std::isfinite(rawEnergyResidual)||!std::isfinite(scale)||
           length(rawResidual)>1e-10*std::max(1.,scale)||
           std::abs(rawEnergyResidual)>1e-10*std::max(1.,available))return out;
        WaterFlow trial;
        out.projection=trial.project(next,limit,tolerance);
        if(!out.projection.accepted||!WaterFlow::valid(next))return out;
        const auto p1=next.momentum();const double e1=next.kineticEnergy();
        out.projectionLoss=rawE-e1;
        out.momentumResidual=p1-p0-out.momentumIn+out.momentumOut;
        out.energyResidual=e1-e0-out.energyIn+out.energyOut+out.projectionLoss;
        if(!finite(out.momentumResidual)||!std::isfinite(out.energyResidual)||
           !std::isfinite(out.projectionLoss)||out.projectionLoss< -1e-10*std::max(1.,rawE)||
           length(out.momentumResidual)>1e-10*std::max(1.,scale)||
           std::abs(out.energyResidual)>1e-10*std::max(1.,available))return out;
        water=next;flow=trial;out.accepted=true;return out;
    }
};
}
