#pragma once
#include "leviathan-flow.hpp"

namespace leviathan {
// Single prescribed, rigid translating obstacle in the Lab 2 periodic patch.
// A blocked face uses the obstacle's normal speed, and pressure modifies only
// fluid-to-fluid faces. No free surface, moving-mask remap, or force feedback.
class SolidWater {
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    using Scalar=std::array<double,N>;
    using Field=std::array<Vec,N>;
    std::array<bool,N> solid_{};
    Vec speed_{};
    double fluidRms(const Scalar& p)const{
        double q=0;int n=0;
        for(int i=0;i<N;++i)if(!solid_[i]){q+=p[i]*p[i];++n;}
        return n?std::sqrt(q/n):0.;
    }
    Scalar fluidDivergence(const Field& u)const{
        auto d=WaterFlow::divergence(u);
        for(int i=0;i<N;++i)if(solid_[i])d[i]=0.;
        return d;
    }
    Scalar laplace(const Scalar& p)const{
        Scalar v{};
        for(int i=0;i<N;++i)if(!solid_[i])
            for(int axis=0;axis<3;++axis)for(int dir:{-1,1}){
                const int j=WaterFlow::neighbor(i,axis,dir);
                if(!solid_[j])v[i]+=p[i]-p[j];
            }
        return v;
    }
public:
    struct Report {double before{},after{},wallError{};int iterations{};bool accepted{};};
    // Integer half-open bounds in the existing local patch.
    bool setBox(std::array<int,3> lo,std::array<int,3> hi,Vec velocity){
        if(!finite(velocity)||length(velocity)>1000.)return false;
        for(int a=0;a<3;++a)if(lo[a]<0||hi[a]>S||lo[a]>=hi[a])return false;
        if((hi[0]-lo[0])*(hi[1]-lo[1])*(hi[2]-lo[2])>=N)return false;
        solid_.fill(false);speed_=velocity;
        for(int z=lo[2];z<hi[2];++z)for(int y=lo[1];y<hi[1];++y)for(int x=lo[0];x<hi[0];++x)
            solid_[LocalWater::index(x,y,z)]=true;
        return true;
    }
    Report project(LocalWater& water,int limit=160,double tolerance=1e-8)const{
        Report out;
        if(!WaterFlow::valid(water)||limit<1||!std::isfinite(tolerance)||tolerance<=0.)return out;
        limit=std::min(limit,256);
        auto next=water.velocity;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a){
            const int j=WaterFlow::neighbor(i,a,1);
            if(solid_[i]||solid_[j])next[i][a]=solid_[i]!=solid_[j]?speed_[a]:0.;
        }
        auto rhs=fluidDivergence(next);
        out.before=fluidRms(rhs)/water.cellSize;
        for(double& v:rhs)v=-v;
        Scalar p{},r=rhs,d=r;
        double rr=WaterFlow::inner(r,r);
        for(int k=0;k<limit&&fluidRms(r)>tolerance*water.cellSize;++k){
            const auto ad=laplace(d);
            const double denom=WaterFlow::inner(d,ad);
            if(!std::isfinite(denom)||denom<=0.)break;
            const double alpha=rr/denom;
            for(int i=0;i<N;++i){p[i]+=alpha*d[i];r[i]-=alpha*ad[i];}
            const double nextRR=WaterFlow::inner(r,r);
            ++out.iterations;
            if(nextRR<=0.)break;
            const double beta=nextRR/rr;rr=nextRR;
            for(int i=0;i<N;++i)d[i]=r[i]+beta*d[i];
        }
        for(int i=0;i<N;++i){
            for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(!solid_[i]&&!solid_[j])next[i][a]-=p[j]-p[i];
                else if(solid_[i]!=solid_[j])out.wallError=std::max(out.wallError,std::abs(next[i][a]-speed_[a]));
            }
            if(!finite(next[i]))return out;
        }
        out.after=fluidRms(fluidDivergence(next))/water.cellSize;
        if(!std::isfinite(out.after)||out.after>std::max(3.*tolerance,out.before*.01))return out;
        water.velocity=next;
        out.accepted=true;
        return out;
    }
};
}
