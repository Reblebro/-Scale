#pragma once
#include "leviathan-flow.hpp"

namespace leviathan {
// Reference open channel: x has prescribed equal inlet/outlet normal flux,
// y/z remain periodic. Outgoing x face at x=S-1 is constrained, inlet is
// external; all other stored faces are free. No atmospheric/free-surface
// boundary, characteristic outlet, solid masks, or arbitrary open advection.
struct WaterChannel {
    static constexpr int N=LocalWater::Count,S=LocalWater::Side;
    using Scalar=WaterFlow::Scalar;
    using Field=WaterFlow::Field;
    struct PressureReport {
        bool accepted{};
        int iterations{};
        double before{},after{},residual{},energyBefore{},energyAfter{};
        double volumeInRate{},volumeOutRate{};
        Vec boundaryImpulse{},momentumResidual{};
    };
    struct TransportReport {
        bool accepted{};
        int substeps{};
        double advancedSeconds{},maxCfl{},maxDiffusion{},massIn{},massOut{};
        Vec momentumIn{},momentumOut{},momentumResidual{};
        double energyIn{},energyOut{},dissipated{},energyResidual{};
    };
    Scalar pressureImpulse{};
    static bool freeFace(int i,int a){return a!=0||i%S!=S-1;}
    static bool valid(const LocalWater& w,double u){
        if(!WaterFlow::valid(w)||!std::isfinite(u)||std::abs(u)>1000||
           !std::isfinite(w.density)||w.density<=0)return false;
        const double expected=w.density*w.cellSize*w.cellSize*w.cellSize;
        if(!std::isfinite(expected)||std::abs(w.cellMass-expected)>1e-12*expected)return false;
        for(int i=S-1;i<N;i+=S)if(w.velocity[i].x!=u)return false;
        return true;
    }
    static Scalar divergence(const Field& v,double u){
        Scalar d{};
        for(int i=0;i<N;++i){
            const double right=i%S==S-1?0.:v[i].x-u;
            const double left=i%S==0?0.:v[i-1].x-u;
            d[i]=right-left;
            for(int a=1;a<3;++a)d[i]+=v[i][a]-v[WaterFlow::neighbor(i,a,-1)][a];
        }
        return d;
    }
    static Scalar laplace(const Scalar& p){
        Scalar ap{};
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(freeFace(i,a)){
            const int j=a==0?i+1:WaterFlow::neighbor(i,a,1);
            const double v=p[i]-p[j];ap[i]+=v;ap[j]-=v;
        }
        return ap;
    }
    struct Account {Vec momentum{};double energy{},mass{};};
    static Account account(const LocalWater& w,double u){
        Account out;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(freeFace(i,a)){
            const double v=w.velocity[i][a]-(a==0?u:0.);
            out.momentum[a]+=w.cellMass*v;
            out.energy+=.5*w.cellMass*v*v;
            out.mass+=w.cellMass;
        }
        return out;
    }
    // Projection in the uniform-throughflow reference frame. The boundary
    // reaction is the sum of the free-face pressure gradient, not a force
    // on a simulated hull. Relative energy is the projected norm; absolute
    // energy can change through the externally maintained throughflow.
    PressureReport project(LocalWater& w,double u,int limit=128,double tolerance=1e-8){
        PressureReport out;
        if(!valid(w,u)||limit<1||limit>256||!std::isfinite(tolerance)||tolerance<=0)return out;
        out.volumeInRate=out.volumeOutRate=std::abs(u)*S*S*w.cellSize*w.cellSize;
        if(!std::isfinite(out.volumeInRate))return out;
        const auto start=account(w,u);out.energyBefore=start.energy;
        auto rhs=divergence(w.velocity,u);out.before=WaterFlow::rms(rhs)/w.cellSize;
        double mean=0;for(double v:rhs)mean+=v/N;
        for(double& v:rhs)v=mean-v;
        Scalar p{},r=rhs,d=r;
        double rr=WaterFlow::inner(r,r);
        for(int k=0;k<limit&&std::sqrt(rr/N)>tolerance*w.cellSize*.5;++k){
            const auto ad=laplace(d);const double den=WaterFlow::inner(d,ad);
            if(!std::isfinite(rr)||!std::isfinite(den)||den<=0)return out;
            const double alpha=rr/den;
            for(int i=0;i<N;++i){p[i]+=alpha*d[i];r[i]-=alpha*ad[i];}
            const double next=WaterFlow::inner(r,r);++out.iterations;
            if(next<=0)break;
            const double beta=next/rr;rr=next;
            for(int i=0;i<N;++i)d[i]=r[i]+beta*d[i];
        }
        double gauge=0;for(double v:p)gauge+=v/N;
        for(double& v:p)v-=gauge;
        auto candidate=w;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)if(freeFace(i,a)){
            const int j=a==0?i+1:WaterFlow::neighbor(i,a,1);
            candidate.velocity[i][a]-=p[j]-p[i];
        }
        if(!valid(candidate,u))return out;
        out.after=WaterFlow::rms(divergence(candidate.velocity,u))/w.cellSize;
        const auto ap=laplace(p);Scalar error{};
        for(int i=0;i<N;++i)error[i]=rhs[i]-ap[i];
        out.residual=WaterFlow::rms(error)/w.cellSize;
        for(int i=0;i<N;i+=S)out.boundaryImpulse.x+=w.cellMass*(p[i]-p[i+S-1]);
        const auto end=account(candidate,u);
        out.energyAfter=end.energy;out.momentumResidual=end.momentum-start.momentum-out.boundaryImpulse;
        const double scale=std::sqrt(2*start.energy)*std::sqrt(start.mass);
        if(!std::isfinite(out.after)||!std::isfinite(out.residual)||!std::isfinite(end.energy)||
           !finite(out.boundaryImpulse)||!finite(out.momentumResidual)||!std::isfinite(scale)||
           out.after>tolerance||out.residual>tolerance||
           end.energy>start.energy+1e-10*std::max(1.,start.energy)||
           length(out.momentumResidual)>1e-10*std::max(1.,scale))return out;
        w.velocity=candidate.velocity;pressureImpulse=p;out.accepted=true;return out;
    }
    // Exact invariant family for this boundary: u_x=U, transverse velocity
    // is a function of x only. Incompressibility holds at every step.
    // Advect with donor-cell inlet/outlet momentum flux, diffuse with
    // zero-gradient end conditions, and report external exchanges explicitly.
    // Refuse arbitrary fields rather than quietly transport a subset of them.
    static TransportReport advanceShear(LocalWater& w,double u,Vec inlet,
                       double dt=Step,double nu=0.,int maxSubsteps=16){
        TransportReport out;
        if(!valid(w,u)||!finite(inlet)||inlet.x!=0||length(inlet)>1000||
           !std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(nu)||nu<0||
           maxSubsteps<1||maxSubsteps>32)return out;
        std::array<Vec,S> profile{};
        for(int x=0;x<S;++x)profile[x]={0,w.velocity[x].y,w.velocity[x].z};
        for(int i=0;i<N;++i)if(w.velocity[i]!=profile[i%S]+Vec{u,0,0})return out;
        const double mass=w.cellMass*S*S,rate=std::abs(u)/w.cellSize,diff=nu/(w.cellSize*w.cellSize);
        if(!std::isfinite(mass)||!std::isfinite(rate)||!std::isfinite(diff))return out;
        const auto start=account(w,u);
        const double maxStep=std::min(rate>0?.79/rate:dt,diff>0?.16/diff:dt);
        const double count=std::ceil(dt/maxStep);
        if(!std::isfinite(count)||count<1||count>maxSubsteps)return out;
        const int steps=int(count);const double h=dt/steps;
        const double alpha=rate*h,beta=diff*h;
        out.maxCfl=alpha;out.maxDiffusion=beta;
        for(int k=0;k<steps;++k){
            const auto old=profile;
            const int downstream=u>=0?S-1:0;
            const double dm=mass*alpha;
            out.massIn+=dm;out.massOut+=dm;
            out.momentumIn+=inlet*dm;out.momentumOut+=old[downstream]*dm;
            out.energyIn+=.5*dm*dot(inlet,inlet);
            out.energyOut+=.5*dm*dot(old[downstream],old[downstream]);
            for(int x=0;x<S;++x){
                const int upstream=x+(u>=0?-1:1);
                const Vec donor=upstream<0||upstream>=S?inlet:old[upstream];
                profile[x]=old[x]+(donor-old[x])*alpha;
            }
            const auto advected=profile;
            for(int x=0;x<S-1;++x){
                const Vec exchange=(advected[x+1]-advected[x])*beta;
                profile[x]+=exchange;profile[x+1]+=exchange*(-1.);
            }
            ++out.substeps;
        }
        auto candidate=w;
        for(int i=0;i<N;++i)candidate.velocity[i]=profile[i%S]+Vec{u,0,0};
        if(!valid(candidate,u))return out;
        const auto end=account(candidate,u);
        out.momentumResidual=end.momentum-start.momentum-out.momentumIn+out.momentumOut;
        const double loss=start.energy+out.energyIn-out.energyOut-end.energy;
        const double scale=std::sqrt(2*(start.energy+out.energyIn))*std::sqrt(start.mass+3*out.massIn);
        if(!std::isfinite(loss)||!std::isfinite(scale)||!finite(out.momentumResidual)||
           !std::isfinite(out.massIn)||!std::isfinite(out.energyOut)||
           length(out.momentumResidual)>1e-10*std::max(1.,scale)||
           loss< -1e-10*std::max(1.,start.energy+out.energyIn))return out;
        out.dissipated=std::max(0.,loss);out.energyResidual=loss-out.dissipated;
        w.velocity=candidate.velocity;out.advancedSeconds=dt;out.accepted=true;return out;
    }
};
}
