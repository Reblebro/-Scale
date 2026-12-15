#pragma once
#include "leviathan-flow.hpp"
#include <utility>

namespace leviathan {
// Single prescribed, rigid translating obstacle in the Lab 2 periodic patch.
// A blocked face uses the obstacle's normal speed, and pressure modifies only
// fluid-to-fluid faces. Optional fixed-mask dynamic projection below.
// No free surface or moving-mask remap.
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
    // Dynamic translation on a FIXED mask: free face DOFs carry rho*h^3
    // mass; boundary faces are constraints, not additional water mass.
    // Solve D M^-1 D^T jointly with the three body velocity DOFs.
    // No position advancement, remap, rotation, hydrostatics or drag here.
    struct CoupledReport {
        double before{},after{},energyBefore{},energyAfter{},momentumResidual{};
        Vec bodyImpulse{}; int iterations{}; bool accepted{};
    };
    CoupledReport projectCoupled(LocalWater& water, Body& body, int limit=256,
                                 double tolerance=1e-8) {
        CoupledReport out;
        if(!body.valid() || !WaterFlow::valid(water) || length(body.velocity)>1000. ||
           limit<1 || !std::isfinite(tolerance) || tolerance<=0. ||
           !std::any_of(solid_.begin(),solid_.end(),[](bool v){return v;}))return out;
        const double ratio=water.cellMass/body.mass;
        if(!std::isfinite(ratio)||ratio<=0.)return out;
        limit=std::min(limit,256);
        auto reaction=[&](const Scalar& p){
            Vec v{};
            for(int i=0;i<N;++i)for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(solid_[i]!=solid_[j])v[a]+=solid_[i]?-p[j]:p[i];
            }
            return v;
        };
        auto apply=[&](const Scalar& p){
            auto v=laplace(p); const Vec q=reaction(p)*ratio;
            for(int i=0;i<N;++i)for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(solid_[i]!=solid_[j]){
                    if(solid_[i])v[j]-=q[a]; else v[i]+=q[a];
                }
            }
            return v;
        };
        auto account=[&](const Field& u,Vec speed){
            Vec p=speed*body.mass; double e=.5*body.mass*dot(speed,speed);
            for(int i=0;i<N;++i)for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(!solid_[i]&&!solid_[j]){
                    p[a]+=water.cellMass*u[i][a];
                    e+=.5*water.cellMass*u[i][a]*u[i][a];
                }
            }
            return std::pair{p,e};
        };
        auto next=water.velocity;
        const auto [p0,e0]=account(next,body.velocity); out.energyBefore=e0;
        if(!finite(p0)||!std::isfinite(e0))return out;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a){
            const int j=WaterFlow::neighbor(i,a,1);
            if(solid_[i]||solid_[j])next[i][a]=solid_[i]!=solid_[j]?body.velocity[a]:0.;
        }
        // Solve in the body's translating frame. Uniform translation cancels
        // before divergence assembly instead of relying on subtraction of
        // separately accumulated absolute fluxes. Use a stricter internal
        // residual to keep the summed pressure reaction accurate.
        Field relative{};
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)
            if(!solid_[i]&&!solid_[WaterFlow::neighbor(i,a,1)])relative[i][a]=next[i][a]-body.velocity[a];
        auto rhs=fluidDivergence(relative); out.before=fluidRms(rhs)/water.cellSize;
        for(double& v:rhs)v=-v;
        Scalar p{},r=rhs,d=r; double rr=WaterFlow::inner(r,r);
        const double solveTolerance=.01*tolerance*water.cellSize;
        for(int k=0;k<limit&&fluidRms(r)>solveTolerance;++k){
            const auto ad=apply(d); const double denom=WaterFlow::inner(d,ad);
            if(!std::isfinite(denom)||denom<=0.||!std::isfinite(rr))break;
            const double alpha=rr/denom;
            for(int i=0;i<N;++i){p[i]+=alpha*d[i];r[i]-=alpha*ad[i];}
            const double n=WaterFlow::inner(r,r); ++out.iterations;
            if(n<=0.)break;
            const double beta=n/rr;rr=n;
            for(int i=0;i<N;++i)d[i]=r[i]+beta*d[i];
        }
        const Vec impulse=reaction(p)*water.cellMass;
        const Vec speed=body.velocity+impulse/body.mass;
        if(!finite(impulse)||!finite(speed)||length(speed)>1000.)return out;
        for(int i=0;i<N;++i){
            for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(!solid_[i]&&!solid_[j])next[i][a]+=p[i]-p[j];
                else if(solid_[i]!=solid_[j])next[i][a]=speed[a];
            }
            if(!finite(next[i])||length(next[i])>1000.)return out;
        }
        out.after=fluidRms(fluidDivergence(next))/water.cellSize;
        const auto [p1,e1]=account(next,speed); out.energyAfter=e1;
        out.momentumResidual=length(p1-p0);
        // Momentum tolerance scales with total available momentum (Cauchy).
        const double scale=std::sqrt(2.*e0)*std::sqrt(body.mass+3.*N*water.cellMass);
        if(!std::isfinite(out.after)||out.after>3.*tolerance||!std::isfinite(e1)||
           !std::isfinite(scale)||!std::isfinite(out.momentumResidual)||
           e1>e0+1e-10*std::max(1.,e0)||out.momentumResidual>1e-10*std::max(1.,scale))return out;
        water.velocity=next;body.velocity=speed;speed_=speed;
        out.bodyImpulse=impulse;out.accepted=true;return out;
    }
};
}
