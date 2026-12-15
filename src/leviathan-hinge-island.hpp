#pragma once
#include "leviathan-hinge-solve.hpp"

namespace leviathan {
// Fixed-size articulation island. A body occurs once; multiple links refer to
// the same body index. The outer tick owner applies external loads and motors
// once, then solves this island, then advances each body once. No collision
// generation, contact rows, graph discovery, pose corrections or clock here.
struct IslandHinge {std::size_t a{},b{};HingeSolve constraint;};
template<std::size_t M> struct HingeIslandReport {
    HingeStatus status=HingeStatus::Invalid;
    unsigned sweeps{};
    std::array<HingeSolveReport,M> links{};
    double positiveRowEnergy{},kineticChange{};
    bool accepted()const{return status==HingeStatus::Converged;}
};
template<std::size_t N,std::size_t M>
HingeIslandReport<M> solveHingeIsland(std::array<RigidSwimBody,N>& bodies,
    const std::array<IslandHinge,M>& links,double dt=Step,
    double maxPositiveRowEnergy=std::numeric_limits<double>::max()){
    static_assert(N>=2&&N<=32&&M>=1&&M<=64);
    HingeIslandReport<M> report;
    if(!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(maxPositiveRowEnergy)||maxPositiveRowEnergy<0)return report;
    unsigned maxSweeps=64;
    for(std::size_t i=0;i<M;++i){
        const auto& link=links[i];const auto& h=link.constraint;
        if(link.a>=N||link.b>=N||link.a==link.b||h.maxSweeps==0||h.maxSweeps>64||
           !std::isfinite(h.linearTolerance)||h.linearTolerance<0||
           !std::isfinite(h.angularTolerance)||h.angularTolerance<0||
           !std::isfinite(h.maxPositiveRowEnergy)||h.maxPositiveRowEnergy<0||
           h.alignment.axisA!=h.stop.axisA||h.alignment.axisB!=h.stop.axisB)return report;
        for(std::size_t k=0;k<i;++k)
            if((link.a==links[k].a&&link.b==links[k].b)||(link.a==links[k].b&&link.b==links[k].a))return report;
        maxSweeps=std::min(maxSweeps,h.maxSweeps);
    }
    auto energy=[](const auto& a){double e=0;for(const auto& b:a)e+=b.energy();return e;};
    for(const auto& b:bodies)if(!jointBodyValid(b))return report;
    const double before=energy(bodies);
    if(!std::isfinite(before))return report;
    auto trial=bodies;
    for(unsigned pass=0;pass<maxSweeps;++pass){
        for(std::size_t i=0;i<M;++i){
            const auto& link=links[i];const auto& h=link.constraint;
            auto& a=trial[link.a];auto& b=trial[link.b];auto& r=report.links[i];
            auto pin=h.anchor;auto align=h.alignment;auto stop=h.stop;
            if(pass){
                pin.maxImpulse=std::max(0.,pin.maxImpulse-r.anchorImpulse);
                align.maxImpulse=std::max(0.,align.maxImpulse-r.alignmentImpulse);
                stop.maxImpulse=std::max(0.,stop.maxImpulse-r.stopImpulse);
            }
            const auto p=solveAnchor(a,b,pin,dt,1);
            if(!p.accepted)return report;
            const auto q=solveHingeAlignment(a,b,align,dt,1);
            if(!q.accepted)return report;
            const auto s=solveHingeStop(a,b,stop,dt);
            if(!s.accepted)return report;
            ++r.sweeps;
            r.anchorImpulse+=p.impulseUsed;r.alignmentImpulse+=q.impulseUsed;r.stopImpulse+=std::abs(s.angularImpulse);
            const double gain=std::max(0.,p.kineticChange)+std::max(0.,q.kineticChange)+std::max(0.,s.kineticChange);
            r.positiveCorrectionWork+=gain;report.positiveRowEnergy+=gain;
            r.kineticChange+=p.kineticChange+q.kineticChange+s.kineticChange;
            if(!std::isfinite(r.anchorImpulse)||!std::isfinite(r.alignmentImpulse)||!std::isfinite(r.stopImpulse)||
               !std::isfinite(r.positiveCorrectionWork)||!std::isfinite(report.positiveRowEnergy)||
               !std::isfinite(r.kineticChange))return report;
            if(r.positiveCorrectionWork>h.maxPositiveRowEnergy||report.positiveRowEnergy>maxPositiveRowEnergy){
                report.status=HingeStatus::EnergyBudget;return report;
            }
        }
        ++report.sweeps;
        report.kineticChange=energy(trial)-before;
        if(!std::isfinite(report.kineticChange))return report;
        bool all=true;
        // A later joint can invalidate an earlier joint through a shared
        // body. Only accept after checking every link on the same final state.
        for(std::size_t i=0;i<M;++i){
            const auto& link=links[i];const auto& h=link.constraint;auto& r=report.links[i];
            if(!hingeResidual(trial[link.a],trial[link.b],h,dt,r))return report;
            all=all&&r.linearResidual<=h.linearTolerance&&r.alignmentResidual<=h.angularTolerance&&r.stopResidual<=h.angularTolerance;
        }
        if(all){
            bodies=trial;report.status=HingeStatus::Converged;
            for(auto& r:report.links)r.status=HingeStatus::Converged;
            return report;
        }
    }
    report.status=HingeStatus::Unconverged;
    for(auto& r:report.links)r.status=HingeStatus::Unconverged;
    return report;
}
}
