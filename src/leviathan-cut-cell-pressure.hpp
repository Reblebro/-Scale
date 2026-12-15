#pragma once
#include "leviathan-physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace leviathan {
// Matrix-free, variable-aperture pressure projection for a fixed cut-cell
// geometry. Positive outgoing face DOFs use the geometry's dual masses.
// This is a closed, no-normal-flux projection: dry, unsupported, lateral-wall
// and local-patch boundary faces must already have zero normal velocity.
// It does not advance transport, move the free surface, or remap edited terrain.
class CutCellPressure {
public:
    static constexpr int N=LocalWater::Count;
    static constexpr int S=LocalWater::Side;
    enum class Failure {
        None, InvalidInput, InvalidGeometry, GeometryChanged, ConstrainedFlux,
        IncompatibleComponent, NonConvergent, InvalidCandidate, EnergyIncrease
    };
    struct Report {
        bool accepted{};
        Failure failure=Failure::None;
        int fluidCells{},activeFaces{},components{},iterations{},constrainedFaces{};
        double fluidVolume{},divergenceBefore{},divergenceAfter{},residual{};
        double energyBefore{},energyAfter{};
        Vec momentumBefore{},momentumAfter{},boundaryReaction{};
    };
private:
    struct Edge {int a{},b{},axis{},face{};double area{},mass{},conductance{};};
    static int root(std::array<int,N>& parent,int x){
        int r=x;while(parent[r]!=r)r=parent[r];
        while(parent[x]!=x){const int next=parent[x];parent[x]=r;x=next;}
        return r;
    }
    static double inner(const std::array<double,N>& a,const std::array<double,N>& b,
                        const std::array<bool,N>& anchor,const std::array<int,N>& degree){
        double sum{};
        for(int i=0;i<N;++i)if(degree[i]&&!anchor[i])sum+=a[i]*b[i];
        return sum;
    }
    static double maxDivergence(const std::array<double,N>& flux,
                                const std::array<double,N>& volume){
        double result{};
        for(int i=0;i<N;++i)if(volume[i]>0.)result=std::max(result,std::abs(flux[i]/volume[i]));
        return result;
    }
    template<class Geometry,class IsCurrent>
    Report projectImpl(LocalWater& water,const Geometry& geometry,IsCurrent&& isCurrent,
                       int limit,double tolerance)const{
        Report out;
        if(!water.validMetadata()||limit<1||limit>4096||
           !std::isfinite(tolerance)||tolerance<=0.){
            out.failure=Failure::InvalidInput;return out;
        }
        if(!geometry.matchesField(water)){
            out.failure=Failure::InvalidGeometry;return out;
        }
        if(!isCurrent()){
            out.failure=Failure::GeometryChanged;return out;
        }
        const double h=water.cellSize,h2=h*h,h3=h2*h;
        if(!std::isfinite(h2)||!std::isfinite(h3)||h2<=0.||h3<=0.){
            out.failure=Failure::InvalidGeometry;return out;
        }
        std::array<double,N> volume{},flux{},diagonal{};
        std::array<int,N> parent{},degree{};
        std::array<int,N> rank{};
        std::array<Edge,3*N> edges{};
        int edgeCount=0;
        for(int i=0;i<N;++i){
            parent[i]=i;
            const double v=geometry.cellVolume[i];
            if(!std::isfinite(v)||v<0.||v>h3*(1.+1e-10)){
                out.failure=Failure::InvalidGeometry;return out;
            }
            volume[i]=std::clamp(v,0.,h3);
            if(volume[i]>0.){++out.fluidCells;out.fluidVolume+=volume[i];}
            if(!finite(water.velocity[i])||length(water.velocity[i])>1000.){
                out.failure=Failure::InvalidInput;return out;
            }
        }
        const int stride[3]={1,S,S*S};
        const double areaLimit=h2*(1.+1e-10),massLimit=water.density*h3*(1.+1e-10);
        for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
            const int p[3]={x,y,z};const int i=LocalWater::index(x,y,z);
            for(int axis=0;axis<3;++axis){
                const double velocity=water.velocity[i][axis];
                if(p[axis]==S-1){
                    ++out.constrainedFaces;
                    if(velocity!=0.){out.failure=Failure::ConstrainedFlux;return out;}
                    continue;
                }
                const int j=i+stride[axis];
                const bool supported=volume[i]>0.&&volume[j]>0.;
                const bool open=supported&&geometry.faceOpen(axis,i);
                if(!open){
                    ++out.constrainedFaces;
                    if(velocity!=0.){out.failure=Failure::ConstrainedFlux;return out;}
                    continue;
                }
                const double area=geometry.apertureArea[axis][i];
                const double mass=geometry.dualMass[axis][i];
                const double dual=geometry.dualVolume[axis][i];
                if(!std::isfinite(area)||!std::isfinite(mass)||!std::isfinite(dual)||
                   area<=0.||area>areaLimit||mass<=0.||mass>massLimit||
                   dual<=0.||dual>h3*(1.+1e-10)||
                   std::abs(mass-water.density*dual)>1e-10*std::max(1.,mass)){
                    out.failure=Failure::InvalidGeometry;return out;
                }
                const double conductance=area*area/mass;
                const double faceFlux=area*velocity;
                if(!std::isfinite(conductance)||conductance<=0.||!std::isfinite(faceFlux)){
                    out.failure=Failure::InvalidGeometry;return out;
                }
                if(edgeCount>=3*N){out.failure=Failure::InvalidGeometry;return out;}
                edges[edgeCount++]={i,j,axis,i,area,mass,conductance};
                flux[i]+=faceFlux;flux[j]-=faceFlux;
                diagonal[i]+=conductance;diagonal[j]+=conductance;
                ++degree[i];++degree[j];
                int ra=root(parent,i),rb=root(parent,j);
                if(ra!=rb){
                    if(rank[ra]<rank[rb])std::swap(ra,rb);
                    parent[rb]=ra;if(rank[ra]==rank[rb])++rank[ra];
                }
                ++out.activeFaces;
                out.energyBefore+=.5*mass*velocity*velocity;
                out.momentumBefore[axis]+=mass*velocity;
            }
        }
        if(out.fluidCells==0||!std::isfinite(out.fluidVolume)||out.fluidVolume<=0.){
            out.failure=Failure::InvalidGeometry;return out;
        }
        out.divergenceBefore=maxDivergence(flux,volume);
        if(!std::isfinite(out.divergenceBefore)||!std::isfinite(out.energyBefore)||!finite(out.momentumBefore)){
            out.failure=Failure::InvalidInput;return out;
        }
        if(edgeCount==0){
            out.divergenceAfter=out.divergenceBefore;out.residual=out.divergenceAfter;
            out.energyAfter=out.energyBefore;out.momentumAfter=out.momentumBefore;
            out.accepted=true;return out;
        }
        std::array<int,N> anchorCell{};anchorCell.fill(N);
        std::array<double,N> componentSum{},componentAbs{};
        for(int i=0;i<N;++i)if(degree[i]){
            const int r=root(parent,i);
            anchorCell[r]=std::min(anchorCell[r],i);
            componentSum[r]+=flux[i];componentAbs[r]+=std::abs(flux[i]);
        }
        std::array<bool,N> anchor{};
        for(int i=0;i<N;++i)if(degree[i]){
            const int r=root(parent,i);
            if(anchorCell[r]==i)anchor[i]=true;
        }
        for(int i=0;i<N;++i)if(anchorCell[i]!=N){
            ++out.components;
            const double allowance=512.*std::numeric_limits<double>::epsilon()*
                std::max(componentAbs[i],1e-30);
            if(!std::isfinite(componentSum[i])||std::abs(componentSum[i])>allowance){
                out.failure=Failure::IncompatibleComponent;return out;
            }
        }
        std::array<double,N> pressureImpulse{},residual{},preconditioned{},direction{},applied{};
        for(int i=0;i<N;++i)if(degree[i]&&!anchor[i]){
            if(!std::isfinite(diagonal[i])||diagonal[i]<=0.){
                out.failure=Failure::InvalidGeometry;return out;
            }
            residual[i]=flux[i];
            preconditioned[i]=residual[i]/diagonal[i];
            direction[i]=preconditioned[i];
        }
        auto apply=[&](const std::array<double,N>& in,std::array<double,N>& result){
            result.fill(0.);
            for(int e=0;e<edgeCount;++e){
                const auto& f=edges[e];
                const double value=f.conductance*(in[f.a]-in[f.b]);
                result[f.a]+=value;result[f.b]-=value;
            }
            for(int i=0;i<N;++i)if(anchor[i])result[i]=0.;
        };
        auto residualMaximum=[&](){return maxDivergence(residual,volume);};
        double rz=inner(residual,preconditioned,anchor,degree);
        if(!std::isfinite(rz)||rz<0.){out.failure=Failure::NonConvergent;return out;}
        double maximum=residualMaximum();
        for(int k=0;k<limit&&maximum>tolerance;++k){
            apply(direction,applied);
            const double denominator=inner(direction,applied,anchor,degree);
            if(!std::isfinite(denominator)||denominator<=0.||rz<=0.){
                out.failure=Failure::NonConvergent;return out;
            }
            const double alpha=rz/denominator;
            if(!std::isfinite(alpha)){out.failure=Failure::NonConvergent;return out;}
            for(int i=0;i<N;++i)if(degree[i]&&!anchor[i]){
                pressureImpulse[i]+=alpha*direction[i];
                residual[i]-=alpha*applied[i];
            }
            ++out.iterations;
            maximum=residualMaximum();
            if(maximum<=tolerance)break;
            for(int i=0;i<N;++i)if(degree[i]&&!anchor[i])
                preconditioned[i]=residual[i]/diagonal[i];
            const double nextRz=inner(residual,preconditioned,anchor,degree);
            if(!std::isfinite(nextRz)||nextRz<0.){out.failure=Failure::NonConvergent;return out;}
            if(nextRz==0.){maximum=residualMaximum();break;}
            const double beta=nextRz/rz;
            for(int i=0;i<N;++i)if(degree[i]&&!anchor[i])
                direction[i]=preconditioned[i]+beta*direction[i];
            rz=nextRz;
        }
        if(maximum>tolerance){out.failure=Failure::NonConvergent;return out;}
        auto candidate=water.velocity;
        for(int e=0;e<edgeCount;++e){
            const auto& f=edges[e];
            candidate[f.face][f.axis]-=f.area/f.mass*(pressureImpulse[f.a]-pressureImpulse[f.b]);
            if(!std::isfinite(candidate[f.face][f.axis])){
                out.failure=Failure::InvalidCandidate;return out;
            }
        }
        std::array<double,N> afterFlux{};
        for(int e=0;e<edgeCount;++e){
            const auto& f=edges[e];const double u=candidate[f.face][f.axis];
            const double q=f.area*u;
            afterFlux[f.a]+=q;afterFlux[f.b]-=q;
            out.energyAfter+=.5*f.mass*u*u;
            out.momentumAfter[f.axis]+=f.mass*u;
        }
        out.divergenceAfter=maxDivergence(afterFlux,volume);
        out.residual=out.divergenceAfter;
        out.boundaryReaction=out.momentumBefore-out.momentumAfter;
        const double energyTolerance=1e-10*std::max(1.,out.energyBefore);
        if(!std::isfinite(out.divergenceAfter)||!std::isfinite(out.energyAfter)||
           !finite(out.momentumAfter)||!finite(out.boundaryReaction)){
            out.failure=Failure::InvalidCandidate;return out;
        }
        if(out.divergenceAfter>4.*tolerance||out.divergenceAfter>out.divergenceBefore+1e-12){
            out.failure=Failure::NonConvergent;return out;
        }
        if(out.energyAfter>out.energyBefore+energyTolerance){
            out.failure=Failure::EnergyIncrease;return out;
        }
        if(!isCurrent()){
            out.failure=Failure::GeometryChanged;return out;
        }
        for(int e=0;e<edgeCount;++e){
            const auto& f=edges[e];water.velocity[f.face][f.axis]=candidate[f.face][f.axis];
        }
        out.accepted=true;return out;
    }
public:
    // Use only when the caller already owns a current immutable geometry snapshot.
    template<class Geometry>
    Report project(LocalWater& water,const Geometry& geometry,
                   int limit=1024,double tolerance=1e-8)const{
        return projectImpl(water,geometry,[]{return true;},limit,tolerance);
    }
    // Production overload: revalidate world identity, terrain-page generations,
    // footprint and field transform both before solving and immediately before commit.
    template<class Geometry,class World,class Footprint>
    Report project(LocalWater& water,const Geometry& geometry,const World& world,
                   const Footprint& footprint,Vec worldOffset={},
                   int limit=1024,double tolerance=1e-8)const{
        auto current=[&]{return geometry.matches(world,footprint,water,worldOffset);};
        return projectImpl(water,geometry,current,limit,tolerance);
    }
};
}
