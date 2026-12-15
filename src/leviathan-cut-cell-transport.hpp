#pragma once
#include "leviathan-physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace leviathan {
// MAC interpolation adapter for the transport sampler. Geometry supplies the
// world-space area centroid of each dual-boundary patch and its waterToWorld
// translation. Inactive or out-of-patch velocity DOFs contribute zero.
template<class Geometry>
struct MacDualBoundarySampler {
    const LocalWater& water;
    const Geometry& geometry;
    std::optional<double> operator()(int transportedComponent,int normalAxis,
                                     int side,int faceIndex)const{
        if(transportedComponent<0||transportedComponent>=3||normalAxis<0||normalAxis>=3||
           side<0||side>=2||faceIndex<0||faceIndex>=LocalWater::Count)return {};
        const Vec worldPoint=geometry.dualBoundaryCentroid[transportedComponent][normalAxis][side][faceIndex];
        if(!finite(worldPoint)||!finite(geometry.waterToWorld)||!water.validMetadata())return {};
        const Vec point=worldPoint-geometry.waterToWorld;
        const Vec q=(point-water.origin)/water.cellSize;
        double g[3];int lo[3];double fraction[3];
        for(int axis=0;axis<3;++axis){
            g[axis]=q[axis]-(axis==normalAxis?1.:.5);
            if(!std::isfinite(g[axis])||std::abs(g[axis])>100000.)return {};
            lo[axis]=int(std::floor(g[axis]));fraction[axis]=g[axis]-lo[axis];
        }
        double result{};
        for(int mask=0;mask<8;++mask){
            const int x=lo[0]+(mask&1),y=lo[1]+((mask>>1)&1),z=lo[2]+((mask>>2)&1);
            const double weight=((mask&1)?fraction[0]:1.-fraction[0])*
                ((mask&2)?fraction[1]:1.-fraction[1])*((mask&4)?fraction[2]:1.-fraction[2]);
            if(weight<=0.||x<0||x>=LocalWater::Side||y<0||y>=LocalWater::Side||z<0||z>=LocalWater::Side)continue;
            const int i=LocalWater::index(x,y,z);
            if(!geometry.faceOpen(normalAxis,i))continue;
            const double mass=geometry.dualMass[normalAxis][i];
            const double velocity=water.velocity[i][normalAxis];
            if(!std::isfinite(mass)||mass<=0.||!std::isfinite(velocity))return {};
            result+=weight*velocity;
        }
        if(!std::isfinite(result))return {};
        return result;
    }
};

// Conservative first-order momentum transport on staggered dual control
// volumes. Geometry must expose six clipped boundary areas per velocity DOF
// as dualBoundaryArea[component][normalAxis][side][faceIndex]. The sampler
// returns optional global positive-axis velocity at that shared patch; both
// sides of an internal patch must agree. An area centroid may be used by the
// sampler for MAC interpolation, but is not required by this operator.
// This is a fixed-geometry, closed-domain operator; it does not move the free
// surface or update the water-volume geometry.
class CutCellTransport {
public:
    static constexpr int N=LocalWater::Count;
    static constexpr int Dofs=3*N;
    static constexpr int MaxEdges=9*N;
    enum class Failure {
        None, InvalidInput, InvalidGeometry, GeometryChanged, InactiveVelocity,
        BoundaryFlux, SharedPatchMismatch, InvalidSampler,
        AdvectingFieldDivergence, CflExceeded, InvalidCandidate,
        MomentumDrift, EnergyIncrease
    };
    struct Report {
        bool accepted{};
        Failure failure=Failure::None;
        int activeDofs{},internalEdges{};
        double maxMassDivergence{},maxCourant{};
        double energyBefore{},energyAfter{};
        Vec momentumBefore{},momentumAfter{};
    };
private:
    struct Edge {int from{},to{};double massFlux{};};
    template<class Geometry,class Sampler,class IsCurrent>
    Report advanceImpl(LocalWater& water,const Geometry& geometry,Sampler&& sampler,
                       IsCurrent&& isCurrent,double dt,double cflLimit,
                       double divergenceTolerance)const{
        Report out;
        if(!water.validMetadata()||!std::isfinite(dt)||dt<=0.||
           !std::isfinite(cflLimit)||cflLimit<=0.||cflLimit>=1.||
           !std::isfinite(divergenceTolerance)||divergenceTolerance<=0.){
            out.failure=Failure::InvalidInput;return out;
        }
        if(!geometry.matchesField(water)){
            out.failure=Failure::InvalidGeometry;return out;
        }
        if(!isCurrent()){
            out.failure=Failure::GeometryChanged;return out;
        }
        const double h2=water.cellSize*water.cellSize;
        if(!std::isfinite(h2)||h2<=0.){out.failure=Failure::InvalidGeometry;return out;}
        std::array<double,Dofs> mass{},massDivergence{},outflow{},momentumDelta{};
        std::array<bool,Dofs> active{};
        std::array<Edge,MaxEdges> edges{};
        int edgeCount=0;
        const int stride[3]={1,LocalWater::Side,LocalWater::Side*LocalWater::Side};
        for(int component=0;component<3;++component){
            for(int i=0;i<N;++i){
                const int d=component*N+i;
                const double velocity=water.velocity[i][component];
                if(!std::isfinite(velocity)||std::abs(velocity)>1000.){
                    out.failure=Failure::InvalidInput;return out;
                }
                active[d]=geometry.faceOpen(component,i);
                if(!active[d]){
                    if(velocity!=0.){out.failure=Failure::InactiveVelocity;return out;}
                    continue;
                }
                const double v=geometry.dualVolume[component][i];
                const double m=geometry.dualMass[component][i];
                const double maxVolume=water.cellSize*water.cellSize*water.cellSize;
                if(!std::isfinite(v)||!std::isfinite(m)||v<=0.||v>maxVolume*(1.+1e-10)||
                   m<=0.||m>water.density*maxVolume*(1.+1e-10)||
                   std::abs(m-water.density*v)>1e-10*std::max(1.,m)){
                    out.failure=Failure::InvalidGeometry;return out;
                }
                mass[d]=m;
                ++out.activeDofs;
                out.energyBefore+=.5*m*velocity*velocity;
                out.momentumBefore[component]+=m*velocity;
            }
        }
        if(out.activeDofs==0||!std::isfinite(out.energyBefore)||!finite(out.momentumBefore)){
            out.failure=Failure::InvalidGeometry;return out;
        }
        const double areaLimit=h2*(1.+1e-10);
        auto sample=[&](int component,int axis,int side,int face,double& velocity){
            const auto value=sampler(component,axis,side,face);
            if(!value||!std::isfinite(*value)||std::abs(*value)>1000.)return false;
            velocity=*value;return true;
        };
        for(int component=0;component<3;++component){
            for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int p[3]={x,y,z};const int i=LocalWater::index(x,y,z);
                    const int di=component*N+i;if(!active[di])continue;
                    for(int axis=0;axis<3;++axis){
                        const double positiveArea=geometry.dualBoundaryArea[component][axis][1][i];
                        const double negativeArea=geometry.dualBoundaryArea[component][axis][0][i];
                        if(!std::isfinite(positiveArea)||!std::isfinite(negativeArea)||
                           positiveArea<0.||negativeArea<0.||positiveArea>areaLimit||negativeArea>areaLimit){
                            out.failure=Failure::InvalidGeometry;return out;
                        }
                        if(p[axis]<LocalWater::Side-1){
                            const int j=i+stride[axis],dj=component*N+j;
                            if(active[dj]){
                                const double opposite=geometry.dualBoundaryArea[component][axis][0][j];
                                if(!std::isfinite(opposite)||opposite<0.||opposite>areaLimit||
                                   std::abs(positiveArea-opposite)>1e-10*std::max(1.,h2)){
                                    out.failure=Failure::SharedPatchMismatch;return out;
                                }
                                if(positiveArea>0.){
                                    double vn0{},vn1{};
                                    if(!sample(component,axis,1,i,vn0)||!sample(component,axis,0,j,vn1)){
                                        out.failure=Failure::InvalidSampler;return out;
                                    }
                                    if(std::abs(vn0-vn1)>1e-10*std::max({1.,std::abs(vn0),std::abs(vn1)})){
                                        out.failure=Failure::SharedPatchMismatch;return out;
                                    }
                                    const double massFlux=water.density*positiveArea*vn0;
                                    if(!std::isfinite(massFlux)){out.failure=Failure::InvalidSampler;return out;}
                                    if(edgeCount>=MaxEdges){out.failure=Failure::InvalidGeometry;return out;}
                                    edges[edgeCount++]={di,dj,massFlux};
                                    massDivergence[di]+=massFlux;massDivergence[dj]-=massFlux;
                                    outflow[di]+=std::max(0.,massFlux);
                                    outflow[dj]+=std::max(0.,-massFlux);
                                    ++out.internalEdges;
                                }
                            }else if(positiveArea>0.){
                                double vn{};
                                if(!sample(component,axis,1,i,vn)){out.failure=Failure::InvalidSampler;return out;}
                                if(std::abs(vn)>1e-12){out.failure=Failure::BoundaryFlux;return out;}
                            }
                        }else if(positiveArea>0.){
                            double vn{};
                            if(!sample(component,axis,1,i,vn)){out.failure=Failure::InvalidSampler;return out;}
                            if(std::abs(vn)>1e-12){out.failure=Failure::BoundaryFlux;return out;}
                        }
                        if(p[axis]>0){
                            const int j=i-stride[axis],dj=component*N+j;
                            if(!active[dj]&&negativeArea>0.){
                                double vn{};
                                if(!sample(component,axis,0,i,vn)){out.failure=Failure::InvalidSampler;return out;}
                                if(std::abs(vn)>1e-12){out.failure=Failure::BoundaryFlux;return out;}
                            }
                        }else if(negativeArea>0.){
                            double vn{};
                            if(!sample(component,axis,0,i,vn)){out.failure=Failure::InvalidSampler;return out;}
                            if(std::abs(vn)>1e-12){out.failure=Failure::BoundaryFlux;return out;}
                        }
                    }
                }
        }
        for(int d=0;d<Dofs;++d)if(active[d]){
            const double divergence=std::abs(massDivergence[d]/mass[d]);
            const double courant=dt*outflow[d]/mass[d];
            if(!std::isfinite(divergence)||!std::isfinite(courant)){
                out.failure=Failure::InvalidCandidate;return out;
            }
            out.maxMassDivergence=std::max(out.maxMassDivergence,divergence);
            out.maxCourant=std::max(out.maxCourant,courant);
        }
        if(out.maxMassDivergence>divergenceTolerance){
            out.failure=Failure::AdvectingFieldDivergence;return out;
        }
        if(out.maxCourant>cflLimit){out.failure=Failure::CflExceeded;return out;}
        auto candidate=water.velocity;
        for(int e=0;e<edgeCount;++e){
            const auto& f=edges[e];
            const int component=f.from/N;
            const double upwind=f.massFlux>=0.?water.velocity[f.from%N][component]:
                water.velocity[f.to%N][component];
            const double momentumFlux=f.massFlux*upwind;
            if(!std::isfinite(momentumFlux)){out.failure=Failure::InvalidCandidate;return out;}
            momentumDelta[f.from]-=dt*momentumFlux;
            momentumDelta[f.to]+=dt*momentumFlux;
        }
        for(int component=0;component<3;++component)for(int i=0;i<N;++i){
            const int d=component*N+i;if(!active[d])continue;
            const double next=(mass[d]*water.velocity[i][component]+momentumDelta[d])/mass[d];
            if(!std::isfinite(next)||std::abs(next)>1000.){
                out.failure=Failure::InvalidCandidate;return out;
            }
            candidate[i][component]=next;
            out.energyAfter+=.5*mass[d]*next*next;
            out.momentumAfter[component]+=mass[d]*next;
        }
        const double energyTolerance=1e-10*std::max(1.,out.energyBefore);
        for(int component=0;component<3;++component){
            const double drift=std::abs(out.momentumAfter[component]-out.momentumBefore[component]);
            const double allowed=1e-10*std::max(1.,std::abs(out.momentumBefore[component]));
            if(!std::isfinite(drift)||drift>allowed){out.failure=Failure::MomentumDrift;return out;}
        }
        if(!std::isfinite(out.energyAfter)||!finite(out.momentumAfter)){
            out.failure=Failure::InvalidCandidate;return out;
        }
        if(out.energyAfter>out.energyBefore+energyTolerance){
            out.failure=Failure::EnergyIncrease;return out;
        }
        if(!isCurrent()){
            out.failure=Failure::GeometryChanged;return out;
        }
        for(int component=0;component<3;++component)for(int i=0;i<N;++i)
            if(active[component*N+i])water.velocity[i][component]=candidate[i][component];
        out.accepted=true;return out;
    }
public:
    // Geometry must already be an immutable, current snapshot.
    template<class Geometry,class Sampler>
    Report advance(LocalWater& water,const Geometry& geometry,Sampler&& sampler,
                   double dt=Step,double cflLimit=.45,double divergenceTolerance=1e-8)const{
        return advanceImpl(water,geometry,std::forward<Sampler>(sampler),[]{return true;},
                           dt,cflLimit,divergenceTolerance);
    }
    // Production overload revalidates world/page identity before and after the
    // candidate calculation, preserving atomic rollback on stale geometry.
    template<class Geometry,class Sampler,class World,class Footprint>
    Report advance(LocalWater& water,const Geometry& geometry,Sampler&& sampler,
                   const World& world,const Footprint& footprint,Vec worldOffset={},
                   double dt=Step,double cflLimit=.45,double divergenceTolerance=1e-8)const{
        auto current=[&]{return geometry.matches(world,footprint,water,worldOffset);};
        return advanceImpl(water,geometry,std::forward<Sampler>(sampler),current,
                           dt,cflLimit,divergenceTolerance);
    }
};
}
