#pragma once
#include "leviathan-face-handoff.hpp"
#include "leviathan-swim3d.hpp"

namespace leviathan {
// Opt-in coupling for the outgoing-face field, NOT a reinterpretation of
// existing collocated actors. Three scalar stencils share one world point.
// No interpolation across the periodic seam or through a solid mask.
struct FaceCoupling {
    using Mask=std::array<bool,LocalWater::Count>;
    static bool freeFace(const Mask* solid,int i,int axis){
        return !solid||(!(*solid)[i]&&!(*solid)[WaterFlow::neighbor(i,axis,1)]);
    }
    struct Component {
        std::array<int,8> id{};
        std::array<double,8> weight{};
    };
    struct Sample {
        std::array<Component,3> component{};
        Vec velocity{},inverseMass{};
    };
    struct Report {
        bool accepted{};
        Vec impulse{};
        double work{},dissipated{},energyResidual{};
    };
    // Metadata and stencil only; whole-field validity belongs to the outer
    // accepted tick. This avoids an O(N) scan per limb or hull station.
    static bool geometry(const LocalWater& w){
        if(!finite(w.origin)||!std::isfinite(w.cellSize)||w.cellSize<=0||
           !std::isfinite(w.density)||w.density<=0||!std::isfinite(w.cellMass)||w.cellMass<=0||
           !std::isfinite(1./w.cellSize)||!std::isfinite(1./w.cellMass))return false;
        const double m=w.density*w.cellSize*w.cellSize*w.cellSize;
        return std::isfinite(m)&&m>0&&std::abs(w.cellMass/m-1.)<=8*std::numeric_limits<double>::epsilon();
    }
    static std::optional<Sample> sample(const LocalWater& w,Vec at,const Mask* solid=nullptr){
        if(!geometry(w)||!finite(at))return {};
        const Vec q=(at-w.origin)/w.cellSize-Vec{.5,.5,.5};
        if(!finite(q))return {};
        Sample s;
        for(int a=0;a<3;++a){
            Vec f=q;f[a]-=.5;
            int lo[3];double t[3];
            for(int d=0;d<3;++d){
                if(f[d]<0||f[d]>LocalWater::Side-1)return {};
                lo[d]=std::min(int(std::floor(f[d])),LocalWater::Side-2);
                t[d]=f[d]-lo[d];
            }
            auto& st=s.component[a];
            for(int j=0;j<8;++j){
                const int x=j&1,y=(j>>1)&1,z=(j>>2)&1;
                const int i=LocalWater::index(lo[0]+x,lo[1]+y,lo[2]+z);
                const double k=(x?t[0]:1-t[0])*(y?t[1]:1-t[1])*(z?t[2]:1-t[2]);
                st.id[j]=i;st.weight[j]=k;
                // Zero support has no velocity read, reaction or mask dependency.
                if(k==0.)continue;
                if(!freeFace(solid,i,a)||!std::isfinite(w.velocity[i][a]))return {};
                s.velocity[a]+=w.velocity[i][a]*k;
                s.inverseMass[a]+=k*k/w.cellMass;
            }
            if(!std::isfinite(s.inverseMass[a])||s.inverseMass[a]<=0)return {};
        }
        if(!finite(s.velocity))return {};
        return s;
    }
    static double inverseAlong(const Sample& s,Vec unitDirection){
        return dot(s.inverseMass,{unitDirection.x*unitDirection.x,
            unitDirection.y*unitDirection.y,unitDirection.z*unitDirection.z});
    }
    // Report fluid spin/orbital momentum about a common world origin using
    // actual face locations. Periodic projection may exchange angular
    // momentum through the seam; this is an impulse-local ledger only.
    static Vec angularMomentum(const LocalWater& w,Vec about={},const Mask* solid=nullptr){
        Vec L{};
        for(int z=0;z<LocalWater::Side;++z)
            for(int y=0;y<LocalWater::Side;++y)
                for(int x=0;x<LocalWater::Side;++x)
                    for(int a=0;a<3;++a){
                        const int i=LocalWater::index(x,y,z);
                        if(!freeFace(solid,i,a))continue;
                        Vec p{};p[a]=w.velocity[i][a]*w.cellMass;
                        L+=cross(FaceHandoff::faceCenter(w.origin,w.cellSize,x,y,z,a)-about,p);
                    }
        return L;
    }
    // The same interpolation weights are transposed into the reaction.
    // This preserves the first spatial moment component by component.
    // No position or tick advancement; pressure follows in the outer
    // transaction. Staged 24 scalar updates, no full-field copy per impulse.
    static Report point(RigidSwimBody& body,LocalWater& w,Vec offset,Vec direction,
                        double requested,double budget,const Mask* solid=nullptr){
        Report out;
        if(!body.valid()||!finite(offset)||!finite(direction)||
           !std::isfinite(requested)||requested<0||!std::isfinite(budget)||budget<0||
           !std::isfinite(1./body.body.mass))return out;
        const auto s=sample(w,body.body.position+offset,solid);if(!s)return out;
        const double speed=length(direction);
        if(!std::isfinite(speed)||speed<1e-12)return out;
        const Vec n=direction/speed,torque=cross(offset,n);
        const double inverse=1./body.body.mass+inverseAlong(*s,n)+dot(torque,body.inverseInertia(torque));
        const double rel=dot(body.pointVelocity(offset)-s->velocity,n);
        if(!std::isfinite(inverse)||inverse<=0||!std::isfinite(rel))return out;
        double j=0;
        if(budget==0)j=std::min(requested,std::max(0.,-rel/inverse));
        else{
            const double disc=std::hypot(rel,std::sqrt(2*inverse*budget));
            if(!std::isfinite(disc))return out;
            const double cap=rel>=0?2*budget/(disc+rel):(disc-rel)/inverse;
            j=std::min(requested,cap);
        }
        if(!std::isfinite(j)||j<0)return out;
        if(j==0){out.accepted=true;return out;}
        const Vec impulse=n*j;
        auto trial=body;
        trial.body.velocity+=impulse/body.body.mass;
        trial.angularMomentum+=cross(offset,impulse);
        if(!trial.valid()||!finite(impulse))return out;
        const double e0=body.energy(),e1=trial.energy();
        double delta=e1-e0;
        double scale=std::abs(e0)+std::abs(e1);
        std::array<std::array<double,8>,3> next{};
        for(int a=0;a<3;++a)for(int k=0;k<8;++k){
            const auto& st=s->component[a];
            if(st.weight[k]==0.)continue;
            const double old=w.velocity[st.id[k]][a];
            const double change=-impulse[a]*st.weight[k]/w.cellMass;
            const double v=old+change;
            if(!std::isfinite(v)||!std::isfinite(change))return out;
            next[a][k]=v;
            // Account for the stored velocity increment, including rounding.
            const double actual=v-old;
            delta+=w.cellMass*actual*(old+.5*actual);
            scale+=.5*w.cellMass*(old*old+v*v);
        }
        const double expected=j*rel+.5*j*j*inverse;
        out.energyResidual=delta-expected;
        if(!std::isfinite(delta)||!std::isfinite(expected)||!std::isfinite(scale)||
           std::abs(out.energyResidual)>1e-10*std::max(1.,scale)||
           delta>budget+1e-10*std::max(1.,scale))return {};
        out.work=std::max(0.,delta);out.dissipated=std::max(0.,-delta);
        for(int a=0;a<3;++a)for(int k=0;k<8;++k)
            if(s->component[a].weight[k]!=0.)w.velocity[s->component[a].id[k]][a]=next[a][k];
        body=trial;out.impulse=impulse;out.accepted=true;return out;
    }
};
}
