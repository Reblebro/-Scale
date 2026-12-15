#pragma once
#include "leviathan-face-handoff.hpp"
#include "leviathan-swim3d.hpp"
#include "leviathan-face-exchange.hpp"

namespace leviathan {
// W10 owns the mask-aware staggered sampling and reaction primitive.
// W07 supplies the actual measured local energy ledger and an unmasked
// convenience interface. This wrapper never advances a body or pressure.
struct FaceCoupling {
    using Sample=FaceSample;
    inline static constexpr FaceMask Clear{};
    struct Report {
        bool accepted{};
        Vec impulse{};
        double work{},dissipated{},energyResidual{};
    };
    static std::optional<Sample> sample(const LocalWater& w,Vec at,const FaceMask& solid=Clear){
        return sampleFaces(w,solid,at);
    }
    template<class MassModel>
    static std::optional<Sample> sample(const LocalWater& w,Vec at,const FaceMask& solid,
                                        const MassModel& masses){
        if(!masses.matchesField(w))return {};
        auto s=sampleFaces(w,solid,at);if(!s)return {};
        const auto inverse=masses.inverseMass(*s);if(!inverse)return {};
        s->inverseMass=*inverse;return s;
    }
    static double inverseAlong(const Sample& s,Vec unitDirection){
        return dot(s.inverseMass,{unitDirection.x*unitDirection.x,
            unitDirection.y*unitDirection.y,unitDirection.z*unitDirection.z});
    }
    // Actual outgoing-face moment arms, not cell-centred angular momentum.
    // Periodic pressure can exchange angular momentum across the seam.
    static Vec angularMomentum(const LocalWater& w,Vec about={},const FaceMask& solid=Clear){
        Vec L{};
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x)
                    for(int a=0;a<3;++a){
                        const int i=LocalWater::index(x,y,z);
                        if(solid[i]||solid[WaterFlow::neighbor(i,a,1)])continue;
                        Vec p{};p[a]=w.velocity[i][a]*w.cellMass;
                        L+=cross(FaceHandoff::faceCenter(w.origin,w.cellSize,x,y,z,a)-about,p);
                    }
        return L;
    }
    // Geometry-aware counterpart for variable face inertia. The legacy
    // overload above intentionally retains uniform periodic semantics.
    // A geometric provider must validate its field identity and may expose
    // faceOpen() to exclude lateral walls and other constrained DOFs.
    template<class MassModel>
    static std::optional<Vec> angularMomentum(const LocalWater& w,Vec about,
            const FaceMask& solid,const MassModel& masses){
        if(!masses.matchesField(w)||!finite(about))return {};
        Vec L{};
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x){
                    const int i=LocalWater::index(x,y,z);
                    for(int a=0;a<3;++a){
                        if(solid[i]||solid[WaterFlow::neighbor(i,a,1)])continue;
                        if constexpr(requires { masses.faceOpen(a,i); })
                            if(!masses.faceOpen(a,i))continue;
                        const double mass=masses.faceMass(a,i);
                        if(!std::isfinite(mass)||mass<0.)return {};
                        if(mass==0.)continue;
                        const double velocity=w.velocity[i][a];
                        if(!std::isfinite(velocity))return {};
                        Vec momentum{};momentum[a]=mass*velocity;
                        L+=cross(FaceHandoff::faceCenter(w.origin,w.cellSize,x,y,z,a)-about,momentum);
                    }
                }
        if(!finite(L))return {};
        return L;
    }
    // One transactional accounting path for both uniform and cut-face mass.
    template<class MassModel>
    static Report pointWithMass(RigidSwimBody& body,LocalWater& w,Vec offset,Vec direction,
            double requested,double budget,const FaceMask& solid,const MassModel& masses){
        if(!body.valid()||!finite(offset)||!finite(direction)||
           !std::isfinite(requested)||requested<0||!std::isfinite(budget)||budget<0)return {};
        const auto s=sample(w,body.body.position+offset,solid,masses);if(!s)return {};
        const auto previous=body;
        std::array<std::array<double,8>,3> old{};
        for(int a=0;a<3;++a)for(int k=0;k<8;++k)
            if(s->weight[a][k]!=0)old[a][k]=w.velocity[s->id[a][k]][a];
        const auto exchange=facePointImpulseWithMass(body,w,solid,offset,direction,requested,budget,masses);
        if(!exchange.accepted)return {};
        const Vec dv=body.body.velocity-previous.body.velocity;
        const Vec dL=body.angularMomentum-previous.angularMomentum;
        double measured=previous.body.mass*dot(dv,previous.body.velocity+dv*.5)
            +dot(dL,previous.omega()+previous.inverseInertia(dL)*.5);
        for(int a=0;a<3;++a)for(int k=0;k<8;++k){
            if(s->weight[a][k]==0)continue;
            const int id=s->id[a][k];
            const double v=old[a][k],change=w.velocity[id][a]-v;
            measured+=masses.faceMass(a,id)*change*(v+.5*change);
        }
        const double residual=measured-exchange.kineticChange;
        const double tolerance=1e-10*std::max({1.,budget,std::abs(exchange.kineticChange)});
        if(!std::isfinite(measured)||!std::isfinite(residual)||std::abs(residual)>tolerance||
           measured>budget+tolerance){
            for(int a=0;a<3;++a)for(int k=0;k<8;++k)
                if(s->weight[a][k]!=0)w.velocity[s->id[a][k]][a]=old[a][k];
            body=previous;return {};
        }
        return {true,exchange.impulse,std::max(0.,measured),std::max(0.,-measured),residual};
    }
    static Report point(RigidSwimBody& body,LocalWater& w,Vec offset,Vec direction,
                        double requested,double budget,const FaceMask& solid=Clear){
        return pointWithMass(body,w,offset,direction,requested,budget,solid,UniformFaceMass{w.cellMass});
    }
    template<class MassModel>
    static Report point(RigidSwimBody& body,LocalWater& w,Vec offset,Vec direction,
                        double requested,double budget,const FaceMask& solid,const MassModel& masses){
        return pointWithMass(body,w,offset,direction,requested,budget,solid,masses);
    }
};
}
