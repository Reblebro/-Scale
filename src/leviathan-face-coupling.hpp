#pragma once
#include <limits>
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
    template<class MassModel>
    static bool geometricDofAvailable(const LocalWater& water,const FaceMask& solid,
            const MassModel& masses,int component,int id){
        if(id<0||id>=LocalWater::Count||solid[id]||solid[WaterFlow::neighbor(id,component,1)]||
           !masses.faceOpen(component,id))return false;
        const double mass=masses.faceMass(component,id);
        return std::isfinite(mass)&&mass>0.&&std::isfinite(water.velocity[id][component]);
    }
    template<class MassModel>
    static Vec centroidInFieldCells(const MassModel& masses,int component,int id){
        return (masses.dualVolumeCentroid[component][id]-masses.waterToWorld-
                masses.fieldOrigin)/masses.cellSize;
    }
    static bool solveMoment3(double a[3][4],double out[3]){
        for(int c=0;c<3;++c){
            int pivot=c;
            for(int r=c+1;r<3;++r)if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
            if(std::abs(a[pivot][c])<1e-12)return false;
            if(pivot!=c)for(int k=c;k<4;++k)std::swap(a[pivot][k],a[c][k]);
            const double d=a[c][c];
            for(int k=c;k<4;++k)a[c][k]/=d;
            for(int r=0;r<3;++r)if(r!=c){
                const double f=a[r][c];
                for(int k=c;k<4;++k)a[r][k]-=f*a[c][k];
            }
        }
        for(int i=0;i<3;++i){out[i]=a[i][3];if(!std::isfinite(out[i]))return false;}
        return true;
    }
    template<class MassModel>
    static bool centroidAlreadyMatches(const Sample& sample,const LocalWater& water,Vec contact,
            const FaceMask& solid,const MassModel& masses,int component){
        const int b1=(component+1)%3,b2=(component+2)%3;
        const Vec target=(contact-masses.fieldOrigin)/masses.cellSize;
        double sum=0.,m1=0.,m2=0.;
        for(int k=0;k<8;++k){
            const double w=sample.weight[component][k];
            if(!std::isfinite(w)||w<0.)return false;
            if(w==0.)continue;
            const int id=sample.id[component][k];
            if(!geometricDofAvailable(water,solid,masses,component,id))return false;
            const Vec r=centroidInFieldCells(masses,component,id);
            sum+=w;m1+=w*r[b1];m2+=w*r[b2];
        }
        return std::abs(sum-1.)<=1e-12&&std::abs(m1-target[b1])<=1e-11&&
               std::abs(m2-target[b2])<=1e-11;
    }
    template<class MassModel>
    static bool centroidMomentWeights(const Sample& sample,const LocalWater& water,Vec contact,
            const FaceMask& solid,const MassModel& masses,int component,
            std::array<double,8>& result){
        std::array<int,8> available{};int count=0;
        for(int k=0;k<8;++k){
            const int id=sample.id[component][k];
            if(geometricDofAvailable(water,solid,masses,component,id))available[count++]=k;
        }
        if(count<3)return false;
        const int b1=(component+1)%3,b2=(component+2)%3;
        const Vec target=(contact-masses.fieldOrigin)/masses.cellSize;
        const double tolerance=1e-10*std::max({1.,std::abs(target[b1]),std::abs(target[b2])});
        double bestCost=std::numeric_limits<double>::infinity();
        bool found=false;result.fill(0.);
        for(int ia=0;ia<count;++ia)for(int ib=ia+1;ib<count;++ib)for(int ic=ib+1;ic<count;++ic){
            const int k[3]={available[ia],available[ib],available[ic]};
            double matrix[3][4]{};
            for(int n=0;n<3;++n){
                const Vec r=centroidInFieldCells(masses,component,sample.id[component][k[n]]);
                matrix[0][n]=1.;matrix[1][n]=r[b1];matrix[2][n]=r[b2];
            }
            matrix[0][3]=1.;matrix[1][3]=target[b1];matrix[2][3]=target[b2];
            double w[3]{};if(!solveMoment3(matrix,w))continue;
            bool nonnegative=true;
            for(double& value:w){
                if(value< -1e-11||value>1.+1e-11){nonnegative=false;break;}
                if(value<0.)value=0.;
            }
            if(!nonnegative)continue;
            std::array<double,8> candidate{};
            for(int n=0;n<3;++n)candidate[k[n]]=w[n];
            double sum=0.;int largest=0;
            for(int q=0;q<8;++q){sum+=candidate[q];if(candidate[q]>candidate[largest])largest=q;}
            if(!std::isfinite(sum)||sum<=0.||std::abs(sum-1.)>1e-10)continue;
            candidate[largest]+=1.-sum;
            if(candidate[largest]<0.)continue;
            double m1=0.,m2=0.,cost=0.;
            for(int q=0;q<8;++q){
                const int id=sample.id[component][q];
                const Vec r=centroidInFieldCells(masses,component,id);
                m1+=candidate[q]*r[b1];m2+=candidate[q]*r[b2];
                const double delta=candidate[q]-sample.weight[component][q];
                cost+=delta*delta;
            }
            if(std::abs(m1-target[b1])>tolerance||std::abs(m2-target[b2])>tolerance)continue;
            if(cost<bestCost){bestCost=cost;result=candidate;found=true;}
        }
        return found;
    }
    template<class MassModel>
    static bool prepareGeometricSample(Sample& sample,const LocalWater& water,Vec contact,
            const FaceMask& solid,const MassModel& masses){
        for(int a=0;a<3;++a){
            if(!centroidAlreadyMatches(sample,water,contact,solid,masses,a)){
                std::array<double,8> weights{};
                if(!centroidMomentWeights(sample,water,contact,solid,masses,a,weights))return false;
                sample.weight[a]=weights;
            }
            double sum=0.,velocity=0.;
            for(int k=0;k<8;++k){
                const double w=sample.weight[a][k];
                if(!std::isfinite(w)||w<0.)return false;
                if(w==0.)continue;
                const int id=sample.id[a][k];
                if(!geometricDofAvailable(water,solid,masses,a,id))return false;
                sum+=w;velocity+=w*water.velocity[id][a];
            }
            if(std::abs(sum-1.)>1e-12||!std::isfinite(velocity))return false;
            sample.velocity[a]=velocity;
        }
        return finite(sample.velocity);
    }
    static std::optional<Sample> sample(const LocalWater& w,Vec at,const FaceMask& solid=Clear){
        return sampleFaces(w,solid,at);
    }
    template<class MassModel>
    static std::optional<Sample> sample(const LocalWater& w,Vec at,const FaceMask& solid,
                                        const MassModel& masses){
        if(!masses.matchesField(w))return {};
        if constexpr(requires { masses.dualVolumeCentroid[0][0];masses.waterToWorld;
                                masses.fieldOrigin;masses.cellSize;masses.faceOpen(0,0); }){
            auto s=faceStencil(w,at);
            if(!s||!prepareGeometricSample(*s,w,at,solid,masses))return {};
            const auto inverse=masses.inverseMass(*s);if(!inverse)return {};
            s->inverseMass=*inverse;return s;
        }else{
            auto s=sampleFaces(w,solid,at);if(!s)return {};
            const auto inverse=masses.inverseMass(*s);if(!inverse)return {};
            s->inverseMass=*inverse;return s;
        }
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
                        Vec arm=FaceHandoff::faceCenter(w.origin,w.cellSize,x,y,z,a)-about;
                        if constexpr(requires { masses.dualVolumeCentroid[0][0];masses.waterToWorld; })
                            arm=masses.dualVolumeCentroid[a][i]-masses.waterToWorld-about;
                        L+=cross(arm,momentum);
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
        const auto exchange=facePointImpulseWithSample(body,w,solid,offset,direction,requested,budget,masses,*s);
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
