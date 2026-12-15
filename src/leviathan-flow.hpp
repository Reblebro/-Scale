#pragma once
#include "leviathan-physics.hpp"

namespace leviathan {
// Periodic, constant-density test patch. Component i is the outgoing normal
// flux of its cell on axis i. Existing body sampling remains an approximate
// collocated interpolation; a production MAC coupling requires face sampling.
struct WaterFlow {
    static constexpr int N=LocalWater::Count,S=LocalWater::Side;
    using Scalar=std::array<double,N>;
    using Field=std::array<Vec,N>;
    struct Report {double before{},after{},energyBefore{},energyAfter{};int iterations{};bool accepted{};};
    Scalar pressureImpulse{};
    static int neighbor(int id,int axis,int delta){
        int p[3]={id%S,(id/S)%S,id/(S*S)};
        p[axis]=(p[axis]+delta+S)%S;
        return LocalWater::index(p[0],p[1],p[2]);
    }
    static Scalar divergence(const Field& v){
        Scalar out{};
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)out[i]+=v[i][a]-v[neighbor(i,a,-1)][a];
        return out;
    }
    static double inner(const Scalar& a,const Scalar& b){
        double sum=0;for(int i=0;i<N;++i)sum+=a[i]*b[i];return sum;
    }
    static double rms(const Scalar& a){return std::sqrt(inner(a,a)/N);}
    static Scalar laplacian(const Scalar& p){
        Scalar out{};
        for(int i=0;i<N;++i){
            out[i]=6*p[i];
            for(int a=0;a<3;++a)out[i]-=p[neighbor(i,a,-1)]+p[neighbor(i,a,1)];
        }
        return out;
    }
    static bool valid(const LocalWater& water){
        if(!std::isfinite(water.cellSize)||water.cellSize<=0||!std::isfinite(water.cellMass)||water.cellMass<=0)return false;
        for(Vec v:water.velocity)if(!finite(v)||length(v)>1000.)return false;
        return true;
    }
    // Solve the compatible periodic Poisson system via conjugate gradients.
    // D and G are negative adjoints: pressure does not create net momentum.
    // Reject invalid/non-improving candidates rather than committing them.
    Report project(LocalWater& water,int limit=64,double tolerance=1e-8){
        Report report;
        if(!valid(water)||limit<1||!std::isfinite(tolerance)||tolerance<=0)return report;
        limit=std::min(limit,128);
        auto rhs=divergence(water.velocity);
        report.before=rms(rhs)/water.cellSize;report.energyBefore=water.kineticEnergy();
        double mean=0;for(double v:rhs)mean+=v/N;
        for(double& v:rhs)v=mean-v;
        Scalar p{},r=rhs,d=r;
        double rr=inner(r,r);
        for(int k=0;k<limit&&std::sqrt(rr/N)>tolerance*water.cellSize;++k){
            auto ad=laplacian(d);double denominator=inner(d,ad);
            if(!std::isfinite(denominator)||denominator<=0)break;
            double alpha=rr/denominator;
            for(int i=0;i<N;++i){p[i]+=alpha*d[i];r[i]-=alpha*ad[i];}
            double next=inner(r,r);++report.iterations;
            if(next<=0){rr=0;break;}
            double beta=next/rr;rr=next;
            for(int i=0;i<N;++i)d[i]=r[i]+beta*d[i];
        }
        auto corrected=water.velocity;
        double energy=0;
        for(int i=0;i<N;++i){
            for(int a=0;a<3;++a)corrected[i][a]-=p[neighbor(i,a,1)]-p[i];
            if(!finite(corrected[i]))return report;
            energy+=.5*water.cellMass*dot(corrected[i],corrected[i]);
        }
        report.after=rms(divergence(corrected))/water.cellSize;report.energyAfter=energy;
        if(!std::isfinite(energy)||report.after>report.before+1e-12||
           energy>report.energyBefore+1e-10*std::max(1.,report.energyBefore))return report;
        water.velocity=corrected;pressureImpulse=p;report.accepted=true;return report;
    }
    // Advect momentum with a periodic donor-cell flux. Every flux leaves one
    // cell and enters another. CFL gate prevents an unstable large timestep.
    // Numerical diffusion is intentional; second-order transport is future work.
    bool transport(LocalWater& water,double dt){
        if(!valid(water)||!std::isfinite(dt)||dt<=0||dt>Step)return false;
        const auto old=water.velocity;
        const double ratio=dt/water.cellSize;
        for(int i=0;i<N;++i){
            double outgoing=0;
            for(int a=0;a<3;++a)
                outgoing+=std::max(0.,old[i][a])+std::max(0.,-old[neighbor(i,a,-1)][a]);
            if(outgoing*ratio>.8)return false;
        }
        if(std::all_of(old.begin(),old.end(),[&](Vec v){return v==old[0];}))return true;
        auto next=old;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a){
            int j=neighbor(i,a,1);
            double flux=old[i][a]*ratio;
            Vec momentum=(flux>=0?old[i]:old[j])*flux;
            next[i]+=momentum*(-1.);next[j]+=momentum;
        }
        for(Vec v:next)if(!finite(v))return false;
        water.velocity=next;return true;
    }
    // Transactional substep: no half-applied transport if projection fails.
    bool step(LocalWater& water,double dt=Step,double viscosity=.04){
        if(!valid(water)||!std::isfinite(dt)||dt<=0||dt>Step||
           !std::isfinite(viscosity)||viscosity<0||viscosity>1./6.)return false;
        auto candidate=water;
        WaterFlow trial;
        if(!trial.project(candidate).accepted||!trial.transport(candidate,dt))return false;
        // Periodic diffusion uses the same boundary topology as projection.
        const auto old=candidate.velocity;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a){int j=neighbor(i,a,1);Vec delta=(old[j]-old[i])*viscosity;candidate.velocity[i]+=delta;candidate.velocity[j]+=delta*(-1.);}
        if(!trial.project(candidate).accepted)return false;
        water.velocity=candidate.velocity;pressureImpulse=trial.pressureImpulse;return true;
    }
};
}
