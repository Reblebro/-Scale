#pragma once
#include "leviathan-hinge-island.hpp"
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// Caller-supplied, fixed-pose, perfectly inelastic contact island.
// The sentinel N denotes stationary environment; no contact generation,
// positional repair, restitution, force staging or advancement is performed.
// Frictionless only: the existing single-point Coulomb row is not yet a
// globally accumulated multi-contact friction solver.
struct IslandContact {
    std::size_t a{},b{};
    ContactPoint contact;
    double maxImpulse=100.;
};
struct IslandContactReport {
    double impulse{},normalResidual{},complementarityResidual{},kineticChange{};
    Vec anchorReaction{},anchorAngularReaction{};
};
enum class MixedIslandStatus {Invalid,Unconverged,ImpulseBudget,EnergyBudget,Converged};
struct MixedIslandLimits {
    unsigned maxPasses=64,maxHingeSweeps=2048;
    double contactTolerance=1e-6;
    double maxPositiveRowEnergy=std::numeric_limits<double>::max();
};
template<std::size_t H,std::size_t C> struct MixedIslandReport {
    MixedIslandStatus status=MixedIslandStatus::Invalid;
    unsigned passes{},hingeSweeps{};
    std::array<HingeSolveReport,H> hinges{};
    std::array<IslandContactReport,C> contacts{};
    double positiveRowEnergy{},contactKineticChange{},kineticChange{};
    Vec anchorReaction{},anchorAngularReaction{};
    bool accepted()const{return status==MixedIslandStatus::Converged;}
};
template<std::size_t N,std::size_t H,std::size_t C>
MixedIslandReport<H,C> solveMixedIsland(std::array<RigidSwimBody,N>& bodies,
    const std::array<IslandHinge,H>& hinges,const std::array<IslandContact,C>& contacts,
    const MixedIslandLimits& limits={},double dt=Step){
    static_assert(N>=2&&N<=32&&H>=1&&H<=64&&C>=1&&C<=64);
    MixedIslandReport<H,C> r;
    if(!std::isfinite(dt)||dt<=0||dt>Step||limits.maxPasses==0||limits.maxPasses>128||
       limits.maxHingeSweeps==0||limits.maxHingeSweeps>8192||
       !std::isfinite(limits.contactTolerance)||limits.contactTolerance<0||
       !std::isfinite(limits.maxPositiveRowEnergy)||limits.maxPositiveRowEnergy<0)return r;
    for(std::size_t i=0;i<C;++i){
        const auto& c=contacts[i];
        if(c.a>=N||c.b>N||c.a==c.b||!finite(c.contact.point)||!finite(c.contact.normal)||
           !std::isfinite(length(c.contact.normal))||length(c.contact.normal)<1e-12||
           !std::isfinite(c.contact.separation)||c.contact.friction!=0||c.contact.restitution!=0||
           !std::isfinite(c.maxImpulse)||c.maxImpulse<0)return r;
        for(std::size_t k=0;k<i;++k){
            const auto& d=contacts[k];
            if(((c.a==d.a&&c.b==d.b)||(c.a==d.b&&c.b==d.a))&&c.contact.point==d.contact.point)return r;
        }
    }
    auto energy=[](const auto& array){double e=0;for(const auto& b:array)e+=b.energy();return e;};
    for(const auto& b:bodies)if(!jointBodyValid(b))return r;
    const double initial=energy(bodies);
    if(!std::isfinite(initial))return r;
    auto trial=bodies;
    for(unsigned pass=0;pass<limits.maxPasses;++pass){
        if(r.hingeSweeps>=limits.maxHingeSweeps){r.status=MixedIslandStatus::Unconverged;return r;}
        auto remaining=hinges;
        for(std::size_t i=0;i<H;++i){
            auto& h=remaining[i].constraint;
            const auto& used=r.hinges[i];
            h.maxSweeps=std::min(h.maxSweeps,limits.maxHingeSweeps-r.hingeSweeps);
            if(pass){
                h.anchor.maxImpulse=std::max(0.,h.anchor.maxImpulse-used.anchorImpulse);
                h.alignment.maxImpulse=std::max(0.,h.alignment.maxImpulse-used.alignmentImpulse);
                h.stop.maxImpulse=std::max(0.,h.stop.maxImpulse-used.stopImpulse);
                h.maxPositiveRowEnergy=std::max(0.,h.maxPositiveRowEnergy-used.positiveCorrectionWork);
            }
        }
        const auto solved=solveHingeIsland(trial,remaining,dt,std::max(0.,limits.maxPositiveRowEnergy-r.positiveRowEnergy));
        r.hingeSweeps+=solved.sweeps;
        if(!solved.accepted()){
            r.status=solved.status==HingeStatus::EnergyBudget?MixedIslandStatus::EnergyBudget:
                solved.status==HingeStatus::Unconverged?MixedIslandStatus::Unconverged:MixedIslandStatus::Invalid;
            return r;
        }
        for(std::size_t i=0;i<H;++i){
            auto& u=r.hinges[i];const auto& v=solved.links[i];
            u.sweeps+=v.sweeps;u.anchorImpulse+=v.anchorImpulse;u.alignmentImpulse+=v.alignmentImpulse;
            u.stopImpulse+=v.stopImpulse;u.positiveCorrectionWork+=v.positiveCorrectionWork;u.kineticChange+=v.kineticChange;
        }
        r.positiveRowEnergy+=solved.positiveRowEnergy;
        for(std::size_t i=0;i<C;++i){
            const auto& c=contacts[i];auto& u=r.contacts[i];
            auto z=solveContact(trial[c.a],c.b==N?nullptr:&trial[c.b],c.contact);
            if(!z.accepted)return r;
            u.impulse+=z.normalImpulse;
            if(!std::isfinite(u.impulse)||u.impulse>c.maxImpulse){
                r.status=MixedIslandStatus::ImpulseBudget;return r;
            }
            u.kineticChange+=z.kineticChange;r.contactKineticChange+=z.kineticChange;
            r.positiveRowEnergy+=std::max(0.,z.kineticChange);
            u.anchorReaction+=z.anchorReaction;u.anchorAngularReaction+=cross(c.contact.point,z.anchorReaction);
            r.anchorReaction+=z.anchorReaction;r.anchorAngularReaction+=cross(c.contact.point,z.anchorReaction);
        }
        ++r.passes;
        r.kineticChange=energy(trial)-initial;
        if(!std::isfinite(r.kineticChange)||!std::isfinite(r.positiveRowEnergy)||
           !std::isfinite(r.contactKineticChange)||!finite(r.anchorReaction)||!finite(r.anchorAngularReaction))return r;
        if(r.positiveRowEnergy>limits.maxPositiveRowEnergy){r.status=MixedIslandStatus::EnergyBudget;return r;}
        bool all=true;
        // Final checks are simultaneous, after every contact has run.
        for(std::size_t i=0;i<H;++i){
            const auto& l=hinges[i];const auto& h=l.constraint;auto& u=r.hinges[i];
            if(!hingeResidual(trial[l.a],trial[l.b],h,dt,u))return r;
            all=all&&u.linearResidual<=h.linearTolerance&&u.alignmentResidual<=h.angularTolerance&&u.stopResidual<=h.angularTolerance;
        }
        for(std::size_t i=0;i<C;++i){
            const auto& c=contacts[i];const auto& a=trial[c.a];
            Vec relative=(c.b==N?Vec{}:trial[c.b].pointVelocity(c.contact.point-trial[c.b].body.position))-
                a.pointVelocity(c.contact.point-a.body.position);
            double vn=dot(relative,unit(c.contact.normal));
            if(!std::isfinite(vn))return r;
            r.contacts[i].normalResidual=c.contact.separation<=0?std::max(0.,-vn):0.;
            // With a nonzero accumulated normal impulse, an inelastic
            // contact also needs near-zero separation velocity. The existing
            // one-way impulse row cannot release prior impulses. Reject an
            // unresolved coupled active set rather than accept overconstraint.
            r.contacts[i].complementarityResidual=c.contact.separation<=0&&r.contacts[i].impulse>0?std::abs(vn):0.;
            all=all&&r.contacts[i].normalResidual<=limits.contactTolerance&&
                r.contacts[i].complementarityResidual<=limits.contactTolerance;
        }
        if(all){bodies=trial;r.status=MixedIslandStatus::Converged;
            for(auto& u:r.hinges)u.status=HingeStatus::Converged;
            return r;
        }
    }
    r.status=MixedIslandStatus::Unconverged;return r;
}
}
