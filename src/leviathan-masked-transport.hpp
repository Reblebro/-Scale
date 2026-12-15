#pragma once
#include "leviathan-flow.hpp"

namespace leviathan {
// Fixed periodic occupancy, free face velocity DOFs only, as in Aegis's
// coupled projection. A boundary face is a constraint, not a fluid mass.
// This is a reduced-order dual-grid transport operator: no cut-cell volumes,
// moving-mask remap, wall shear, free surface, or open boundary. Pressure and
// rigid-body reactions are owned by the coupled projector, not this operator.
struct MaskedTransport {
    using Mask=std::array<bool,LocalWater::Count>;
    using Field=WaterFlow::Field;
    using Scalar=WaterFlow::Scalar;
    static constexpr int N=LocalWater::Count;
    enum class Failure {None,InvalidInput,WallMismatch,GraphResidual,Budget,InvalidState,Accounting};
    struct Report {
        bool accepted{};
        Failure failure=Failure::None;
        int substeps{},graphIterations{};
        double advancedSeconds{},maxCfl{},maxDiffusion{},graphDivergence{};
        double relativeEnergyBefore{},relativeEnergyAfter{};
        Vec momentumResidual{};
    };
    static int neighbor(int i,int a,int d=1){return WaterFlow::neighbor(i,a,d);}
    static bool freeFace(const Mask& m,int i,int c){return !m[i]&&!m[neighbor(i,c)];}
    static bool edge(const Mask& m,int i,int a,int c){
        return freeFace(m,i,c)&&freeFace(m,neighbor(i,a),c);
    }
    static bool wallCompatible(const LocalWater& w,const Mask& m,Vec frame){
        for(int i=0;i<N;++i)for(int c=0;c<3;++c)
            if(m[i]!=m[neighbor(i,c)] && w.velocity[i][c]!=frame[c])return false;
        return true;
    }
    struct Account{Vec momentum{};double energy{},mass{};};
    static Account account(const LocalWater& w,const Mask& m,Vec frame){
        Account out;
        for(int i=0;i<N;++i)for(int c=0;c<3;++c)if(freeFace(m,i,c)){
            const double v=w.velocity[i][c]-frame[c];
            out.momentum[c]+=w.cellMass*v;
            out.energy+=.5*w.cellMass*v*v;
            out.mass+=w.cellMass;
        }
        return out;
    }
    // On the component's dual grid, average adjoining primal face velocities.
    // Near a mask, removing dual edges can break discrete continuity even if
    // primal divergence is zero. Balance these transport fluxes on the actual
    // free-face graph; this graph potential is NOT physical pressure.
    // Each connected graph component has zero-sum RHS by edge construction.
    static bool balance(const LocalWater& w,const Mask& m,Vec frame,int c,
                        Field& q,int limit,double tolerance,Report& report){
        q={};
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(edge(m,i,a,c)){
            q[i][a]=.5*(w.velocity[i][a]+w.velocity[neighbor(i,c)][a])-frame[a];
        }
        auto rhs=WaterFlow::divergence(q);
        for(double& v:rhs)v=-v;
        auto apply=[&](const Scalar& p){
            Scalar ap{};
            for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(edge(m,i,a,c)){
                const int j=neighbor(i,a);const double d=p[i]-p[j];
                ap[i]+=d;ap[j]-=d;
            }
            return ap;
        };
        auto norm=[&](const Scalar& p){
            double sum=0;int count=0;
            for(int i=0;i<N;++i)if(freeFace(m,i,c)){sum+=p[i]*p[i];++count;}
            return count?std::sqrt(sum/count):0.;
        };
        Scalar p{},r=rhs,d=r;
        double rr=WaterFlow::inner(r,r);
        for(int k=0;k<limit&&norm(r)>tolerance*w.cellSize*.5;++k){
            const auto ad=apply(d);const double denom=WaterFlow::inner(d,ad);
            if(!std::isfinite(rr)||!std::isfinite(denom)||denom<=0)return false;
            const double alpha=rr/denom;
            for(int i=0;i<N;++i){p[i]+=alpha*d[i];r[i]-=alpha*ad[i];}
            const double next=WaterFlow::inner(r,r);++report.graphIterations;
            if(next<=0)break;
            const double beta=next/rr;rr=next;
            for(int i=0;i<N;++i)d[i]=r[i]+beta*d[i];
        }
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(edge(m,i,a,c))
            q[i][a]-=p[neighbor(i,a)]-p[i];
        const double residual=norm(WaterFlow::divergence(q))/w.cellSize;
        report.graphDivergence=std::max(report.graphDivergence,residual);
        if(!std::isfinite(residual)||residual>tolerance)return false;
        for(Vec v:q)if(!finite(v))return false;
        return true;
    }
    static double outgoingRate(const Field& q,double dx){
        double largest=0;
        for(int i=0;i<N;++i){
            double sum=0;
            for(int a=0;a<3;++a)
                sum+=std::max(0.,q[i][a])+std::max(0.,-q[neighbor(i,a,-1)][a]);
            largest=std::max(largest,sum/dx);
        }
        return largest;
    }
    // Transport relative velocity in a fixed translating coordinate frame.
    // Each edge transfers an equal and opposite scalar momentum contribution.
    // Boundary and solid-only faces are never written. On rejection the
    // entire field is unchanged; caller must also transact body/projector.
    static Report advance(LocalWater& water,const Mask& mask,Vec frame={},
                          double dt=Step,double nu=0.,int maxSubsteps=16,
                          int graphLimit=192,double tolerance=1e-8){
        Report out;
        if(!WaterFlow::valid(water)||!finite(frame)||length(frame)>1000||
           !std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(nu)||nu<0||
           maxSubsteps<1||maxSubsteps>32||graphLimit<1||graphLimit>256||
           !std::isfinite(tolerance)||tolerance<=0||
           std::all_of(mask.begin(),mask.end(),[](bool v){return v;})){
            out.failure=Failure::InvalidInput;return out;
        }
        if(!wallCompatible(water,mask,frame)){out.failure=Failure::WallMismatch;return out;}
        const double diffRate=nu/(water.cellSize*water.cellSize);
        if(!std::isfinite(diffRate)){out.failure=Failure::InvalidInput;return out;}
        auto candidate=water;
        const auto before=account(candidate,mask,frame);
        out.relativeEnergyBefore=before.energy;
        if(!finite(before.momentum)||!std::isfinite(before.energy)||!std::isfinite(before.mass)){
            out.failure=Failure::InvalidState;return out;
        }
        double elapsed=0;
        while(elapsed<dt){
            if(out.substeps>=maxSubsteps){out.failure=Failure::Budget;return out;}
            std::array<Field,3> flux{};
            double rate=0;
            for(int c=0;c<3;++c){
                if(!balance(candidate,mask,frame,c,flux[c],graphLimit,tolerance,out)){
                    out.failure=Failure::GraphResidual;return out;
                }
                rate=std::max(rate,outgoingRate(flux[c],candidate.cellSize));
            }
            const double remaining=dt-elapsed;
            const double h=std::min({remaining,rate>0?.79/rate:remaining,diffRate>0?.16/diffRate:remaining});
            if(!std::isfinite(h)||h<=0||elapsed+h<=elapsed){out.failure=Failure::Budget;return out;}
            ++out.substeps;
            out.maxCfl=std::max(out.maxCfl,rate*h);
            out.maxDiffusion=std::max(out.maxDiffusion,diffRate*h);
            const auto old=candidate.velocity;
            for(int c=0;c<3;++c)for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(edge(mask,i,a,c)){
                const int j=neighbor(i,a);
                const double f=flux[c][i][a]*h/candidate.cellSize;
                const double transfer=f*(old[f>=0?i:j][c]-frame[c]);
                candidate.velocity[i][c]-=transfer;
                candidate.velocity[j][c]+=transfer;
            }
            if(diffRate>0){
                const auto advected=candidate.velocity;
                for(int c=0;c<3;++c)for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(edge(mask,i,a,c)){
                    const int j=neighbor(i,a);
                    const double transfer=(advected[j][c]-advected[i][c])*diffRate*h;
                    candidate.velocity[i][c]+=transfer;
                    candidate.velocity[j][c]-=transfer;
                }
            }
            if(!WaterFlow::valid(candidate)){out.failure=Failure::InvalidState;return out;}
            elapsed=h==remaining?dt:elapsed+h;
        }
        const auto after=account(candidate,mask,frame);
        out.relativeEnergyAfter=after.energy;out.momentumResidual=after.momentum-before.momentum;
        const double scale=std::sqrt(2*before.energy)*std::sqrt(before.mass);
        if(!finite(out.momentumResidual)||!std::isfinite(after.energy)||!std::isfinite(scale)||
           length(out.momentumResidual)>1e-10*std::max(1.,scale)||
           after.energy>before.energy+1e-9*std::max(1.,before.energy)){
            out.failure=Failure::Accounting;return out;
        }
        water.velocity=candidate.velocity;out.accepted=true;out.advancedSeconds=dt;return out;
    }
};
}
