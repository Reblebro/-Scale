#pragma once
#include "leviathan-flow.hpp"
#include <utility>

namespace leviathan {
// Single prescribed, rigid translating obstacle in the Lab 2 periodic patch.
// A blocked face uses the obstacle's normal speed, and pressure modifies only
// fluid-to-fluid faces. Optional fixed-mask dynamic projection below.
// No free surface; discrete interior box remap below.
class SolidWater {
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    using Scalar=std::array<double,N>;
    using Field=std::array<Vec,N>;
    std::array<bool,N> solid_{};
    Vec speed_{};
    bool stationary_{};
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
        solid_.fill(false);speed_=velocity;stationary_=false;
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
        // Fixed stationary topology: preserve the original axis/direction
        // accumulation order, but do not reconstruct periodic coordinates
        // or test occupancy on each pressure iteration.
        struct Neighbors {std::array<int,6> id{};unsigned count{};};
        std::array<Neighbors,N> graph{};
        if(stationary_)for(int i=0;i<N;++i)if(!solid_[i]){
            auto& c=graph[i];
            for(int axis=0;axis<3;++axis)for(int dir:{-1,1}){
                const int j=WaterFlow::neighbor(i,axis,dir);
                if(!solid_[j])c.id[c.count++]=j;
            }
        }
        auto apply=[&](const Scalar& p){
            if(!stationary_)return laplace(p);
            Scalar result{};
            for(int i=0;i<N;++i){
                const auto& c=graph[i];
                for(unsigned k=0;k<c.count;++k)result[i]+=p[i]-p[c.id[k]];
            }
            return result;
        };
        Scalar p{},r=rhs,d=r;
        double rr=WaterFlow::inner(r,r);
        for(int k=0;k<limit&&fluidRms(r)>tolerance*water.cellSize;++k){
            const auto ad=apply(d);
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
        if(!std::isfinite(out.after)||out.after>(stationary_?tolerance:std::max(3.*tolerance,out.before*.01)))return out;
        water.velocity=next;
        out.accepted=true;
        return out;
    }
    // Closed stationary terrain domain. Free cells must not connect through
    // a periodic seam. This is a stair-step impermeable boundary, NOT a
    // cut-cell or atmospheric free-surface pressure condition.
    bool setStationaryMask(const std::array<bool,N>& mask){
        bool free=false;
        for(int i=0;i<N;++i)if(!mask[i]){
            const int p[3]={i%S,i/S%S,i/(S*S)};
            for(int a=0;a<3;++a){
                const int j=WaterFlow::neighbor(i,a,1);
                if(!mask[j]){
                    if(p[a]==S-1)return false;
                    free=true;
                }
            }
        }
        if(!free)return false;
        solid_=mask;speed_={};stationary_=true;return true;
    }
    bool stationary()const{return stationary_;}
    struct StaticReport {
        Report projection{};
        Vec anchorImpulse{};
        double energyBefore{},energyAfter{};
        bool accepted{};
    };
    // Dynamic pressure only; external anchor takes the opposite momentum
    // change. No fluid mass is assigned to constrained face slots.
    StaticReport projectStationary(LocalWater& water,int limit=256,double tolerance=1e-8)const{
        StaticReport out;
        if(!stationary_||!WaterFlow::valid(water)||limit<1||limit>256||
           !std::isfinite(tolerance)||tolerance<=0.)return out;
        auto account=[&](const Field& f){
            Vec p{};double e=0.;
            for(int i=0;i<N;++i)for(int a=0;a<3;++a)
                if(!solid_[i]&&!solid_[WaterFlow::neighbor(i,a,1)]){
                    p[a]+=water.cellMass*f[i][a];
                    e+=.5*water.cellMass*f[i][a]*f[i][a];
                }
            return std::pair{p,e};
        };
        auto trial=water;
        const auto [p0,e0]=account(water.velocity);out.energyBefore=e0;
        if(!finite(p0)||!std::isfinite(e0))return out;
        out.projection=project(trial,limit,tolerance*.1);
        if(!out.projection.accepted||out.projection.after>tolerance||
           out.projection.wallError!=0.||!WaterFlow::valid(trial))return out;
        const auto [p1,e1]=account(trial.velocity);out.energyAfter=e1;
        out.anchorImpulse=p0-p1;
        if(!finite(out.anchorImpulse)||!std::isfinite(e1)||
           e1>e0+1e-10*std::max(1.,e0))return out;
        water=trial;out.accepted=true;return out;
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
        if(stationary_ || !body.valid() || !WaterFlow::valid(water) || length(body.velocity)>1000. ||
           limit<1 || !std::isfinite(tolerance) || tolerance<=0. ||
           !std::any_of(solid_.begin(),solid_.end(),[](bool v){return v;}))return out;
        const double ratio=water.cellMass/body.mass;
        if(!std::isfinite(ratio)||ratio<=0.)return out;
        limit=std::min(limit,256);
        // Build the fluid graph and signed wall coupling once per fixed mask.
        // Opposing blocked faces on the same axis couple to the same body
        // DOF with opposite signs. Cancel them per cell before accumulating
        // pressure: a one-cell-wide passage must not kick a light body from
        // floating-point summation noise.
        struct CellNeighbors {std::array<int,6> ids{};int count{};};
        struct Boundary {int fluid,axis;bool negative;};
        std::array<CellNeighbors,N> neighbors{};
        std::array<Boundary,3*N> boundaries{};int boundaryCount=0;
        for(int i=0;i<N;++i)if(!solid_[i])for(int a=0;a<3;++a){
            int sign=0;
            for(int dir:{-1,1}){
                const int j=WaterFlow::neighbor(i,a,dir);
                if(solid_[j])sign+=dir;
                else {auto& c=neighbors[i];c.ids[c.count++]=j;}
            }
            if(sign)boundaries[boundaryCount++]={i,a,sign<0};
        }
        auto reaction=[&](const Scalar& p){
            Vec v{};
            for(int k=0;k<boundaryCount;++k){const auto& f=boundaries[k];v[f.axis]+=f.negative?-p[f.fluid]:p[f.fluid];}
            return v;
        };
        auto apply=[&](const Scalar& p){
            Scalar v{};
            for(int i=0;i<N;++i){const auto& c=neighbors[i];for(int k=0;k<c.count;++k)v[i]+=p[i]-p[c.ids[k]];}
            const Vec q=reaction(p)*ratio;
            for(int k=0;k<boundaryCount;++k){const auto& f=boundaries[k];if(f.negative)v[f.fluid]-=q[f.axis];else v[f.fluid]+=q[f.axis];}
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
    // Occupancy is read-only to the transport owner; boundary values are
    // constrained velocities, not free fluid momentum degrees of freedom.
    const std::array<bool,N>& solidMask()const{return solid_;}
    struct RemapReport {
        int covered{},uncovered{}; std::array<int,3> transferred{};
        double volume{},remapMomentumResidual{},remapEnergyResidual{};
        CoupledReport pressure{}; bool accepted{};
    };
    // One-cell axial translation of an interior, grid-aligned box. On each
    // swept line, pair disappearing and newly opened free faces by order.
    // This equal-mass permutation preserves component momentum and energy
    // before projection; it approximates displacement, not local advection.
    // Pose/tick ownership stays with the caller; no angular or work model.
    RemapReport translateAndProject(LocalWater& water,Body& body,int axis,int direction,
                                    int limit=256,double tolerance=1e-8){
        RemapReport out;
        if(stationary_||axis<0||axis>=3||(direction!=1&&direction!=-1)||!body.valid()||
           !WaterFlow::valid(water)||!std::isfinite(water.origin.x)||
           !std::isfinite(water.origin.y)||!std::isfinite(water.origin.z))return out;
        auto trial=*this; trial.solid_.fill(false);
        int count=0;
        for(int i=0;i<N;++i)if(solid_[i]){
            int p[3]={i%S,i/S%S,i/(S*S)};
            // Avoid periodic-seam geometry and ambiguous swept ownership.
            for(int a=0;a<3;++a)if(p[a]<1||p[a]>=S-1)return out;
            p[axis]+=direction;
            if(p[axis]<1||p[axis]>=S-1)return out;
            trial.solid_[LocalWater::index(p[0],p[1],p[2])]=true;++count;
        }
        if(count==0)return out;
        for(int i=0;i<N;++i){out.covered+=!solid_[i]&&trial.solid_[i];out.uncovered+=solid_[i]&&!trial.solid_[i];}
        if(out.covered!=out.uncovered||out.covered==0)return out;
        out.volume=out.covered*water.cellSize*water.cellSize*water.cellSize;
        if(!std::isfinite(out.volume)||out.volume<=0.)return out;
        const auto freeFace=[](const std::array<bool,N>& mask,int i,int a){
            return !mask[i]&&!mask[WaterFlow::neighbor(i,a,1)];
        };
        auto next=water;
        const int u=(axis+1)%3,v=(axis+2)%3;
        for(int a=0;a<3;++a)for(int j=0;j<S;++j)for(int k=0;k<S;++k){
            std::array<int,S> lost{},opened{};int nl=0,no=0;
            for(int t=0;t<S;++t){
                int p[3]{};p[axis]=t;p[u]=j;p[v]=k;
                const int i=LocalWater::index(p[0],p[1],p[2]);
                const bool old=freeFace(solid_,i,a),now=freeFace(trial.solid_,i,a);
                if(old&&!now)lost[nl++]=i;
                if(!old&&now)opened[no++]=i;
            }
            if(nl!=no)return out;
            for(int t=0;t<nl;++t)next.velocity[opened[t]][a]=water.velocity[lost[t]][a];
            out.transferred[a]+=nl;
        }
        auto account=[&](const Field& f,const std::array<bool,N>& mask){
            Vec p{};double e=0.;
            for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(freeFace(mask,i,a)){
                p[a]+=water.cellMass*f[i][a];e+=.5*water.cellMass*f[i][a]*f[i][a];
            }
            return std::pair{p,e};
        };
        const auto [p0,e0]=account(water.velocity,solid_);
        const auto [p1,e1]=account(next.velocity,trial.solid_);
        out.remapMomentumResidual=length(p1-p0);out.remapEnergyResidual=std::abs(e1-e0);
        const double scale=std::sqrt(2.*e0)*std::sqrt(3.*N*water.cellMass);
        if(!finite(p0)||!finite(p1)||!std::isfinite(e0)||!std::isfinite(e1)||!std::isfinite(scale)||
           !std::isfinite(out.remapMomentumResidual)||!std::isfinite(out.remapEnergyResidual)||
           out.remapMomentumResidual>1e-10*std::max(1.,scale)||out.remapEnergyResidual>1e-10*std::max(1.,e0))return out;
        // Never feed stale solid slots into the solver's validation or state.
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(!freeFace(trial.solid_,i,a)){
            const int j=WaterFlow::neighbor(i,a,1);
            next.velocity[i][a]=trial.solid_[i]!=trial.solid_[j]?body.velocity[a]:0.;
        }
        auto candidate=body;
        out.pressure=trial.projectCoupled(next,candidate,limit,tolerance);
        if(!out.pressure.accepted||out.pressure.after>tolerance)return out;
        *this=trial;water=next;body=candidate;out.accepted=true;return out;
    }
};
}
