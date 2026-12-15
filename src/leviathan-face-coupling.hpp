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
        if constexpr(requires { masses.dualVolumeCentroid[0][0];masses.waterToWorld;
                                masses.fieldOrigin;masses.cellSize; }){
            const Vec centroid=masses.dualVolumeCentroid[component][id];
            const Vec local=(centroid-masses.waterToWorld-masses.fieldOrigin)/masses.cellSize;
            if(!finite(centroid)||!finite(local))return false;
        }
        const double mass=masses.faceMass(component,id);
        return std::isfinite(mass)&&mass>0.&&std::isfinite(water.velocity[id][component]);
    }
    template<class MassModel>
    static Vec centroidInFieldCells(const MassModel& masses,int component,int id){
        return (masses.dualVolumeCentroid[component][id]-masses.waterToWorld-
                masses.fieldOrigin)/masses.cellSize;
    }
    static bool solveMoment4(double a[4][5],double out[4]){
        for(int c=0;c<4;++c){
            int pivot=c;
            for(int r=c+1;r<4;++r)if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
            if(std::abs(a[pivot][c])<1e-12)return false;
            if(pivot!=c)for(int k=c;k<5;++k)std::swap(a[pivot][k],a[c][k]);
            const double d=a[c][c];
            for(int k=c;k<5;++k)a[c][k]/=d;
            for(int r=0;r<4;++r)if(r!=c){
                const double f=a[r][c];
                for(int k=c;k<5;++k)a[r][k]-=f*a[c][k];
            }
        }
        for(int i=0;i<4;++i){out[i]=a[i][4];if(!std::isfinite(out[i]))return false;}
        return true;
    }
    static bool solveMomentSubset(const std::array<Vec,4>& p,int count,Vec target,
            double tolerance,std::array<double,4>& weights){
        weights.fill(0.);
        if(count<1||count>4||!finite(target)||!std::isfinite(tolerance)||tolerance<0.)return false;
        for(int i=0;i<count;++i)if(!finite(p[i]))return false;
        if(count==1){
            if(length(p[0]-target)>tolerance)return false;
            weights[0]=1.;return true;
        }
        if(count==2){
            const Vec d=p[1]-p[0],v=target-p[0];
            const double dd=dot(d,d);
            if(!std::isfinite(dd)||dd<=1e-14)return false;
            const double t=dot(v,d)/dd;
            if(!std::isfinite(t)||length(p[0]+d*t-target)>tolerance)return false;
            weights[0]=1.-t;weights[1]=t;return true;
        }
        if(count==3){
            const Vec d1=p[1]-p[0],d2=p[2]-p[0],v=target-p[0];
            const double aa=dot(d1,d1),ab=dot(d1,d2),bb=dot(d2,d2);
            const double det=aa*bb-ab*ab;
            if(!std::isfinite(det)||det<=1e-14)return false;
            const double va=dot(v,d1),vb=dot(v,d2);
            const double u=(va*bb-vb*ab)/det;
            const double q=(vb*aa-va*ab)/det;
            if(!std::isfinite(u)||!std::isfinite(q)||
               length(p[0]+d1*u+d2*q-target)>tolerance)return false;
            weights[0]=1.-u-q;weights[1]=u;weights[2]=q;return true;
        }
        if(count==4){
            double matrix[4][5]{};
            for(int n=0;n<4;++n){
                matrix[0][n]=1.;matrix[1][n]=p[n].x;
                matrix[2][n]=p[n].y;matrix[3][n]=p[n].z;
            }
            matrix[0][4]=1.;matrix[1][4]=target.x;
            matrix[2][4]=target.y;matrix[3][4]=target.z;
            return solveMoment4(matrix,weights.data());
        }
        return false;
    }
    template<class MassModel>
    static bool centroidAlreadyMatches(const Sample& sample,const LocalWater& water,Vec contact,
            const FaceMask& solid,const MassModel& masses,int component){
        const Vec target=(contact-masses.fieldOrigin)/masses.cellSize;
        if(!finite(target))return false;
        Vec moment{};double sum=0.;
        for(int k=0;k<8;++k){
            const double w=sample.weight[component][k];
            if(!std::isfinite(w)||w<0.)return false;
            if(w==0.)continue;
            const int id=sample.id[component][k];
            if(!geometricDofAvailable(water,solid,masses,component,id))return false;
            moment+=centroidInFieldCells(masses,component,id)*w;sum+=w;
        }
        const double tolerance=1e-11*std::max({1.,std::abs(target.x),std::abs(target.y),std::abs(target.z)});
        const double residual=length(moment-target);
        return finite(moment)&&std::isfinite(sum)&&std::abs(sum-1.)<=1e-12&&
               std::isfinite(residual)&&residual<=tolerance;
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
        if(count==0)return false;
        const Vec target=(contact-masses.fieldOrigin)/masses.cellSize;
        if(!finite(target))return false;
        const double tolerance=1e-10*std::max({1.,std::abs(target.x),std::abs(target.y),std::abs(target.z)});
        if(!std::isfinite(tolerance))return false;
        double bestCost=std::numeric_limits<double>::infinity();
        bool found=false;result.fill(0.);
        auto consider=[&](const std::array<int,4>& subset,int n){
            std::array<Vec,4> points{};std::array<double,4> local{};
            for(int j=0;j<n;++j)
                points[j]=centroidInFieldCells(masses,component,sample.id[component][available[subset[j]]]);
            if(!solveMomentSubset(points,n,target,tolerance,local))return;
            for(int j=0;j<n;++j)
                if(!std::isfinite(local[j])||local[j]< -1e-11||local[j]>1.+1e-11)return;
            std::array<double,8> candidate{};
            for(int j=0;j<n;++j)candidate[available[subset[j]]]=std::max(0.,local[j]);
            double sum=0.;int largest=0;
            for(int q=0;q<8;++q){sum+=candidate[q];if(candidate[q]>candidate[largest])largest=q;}
            if(!std::isfinite(sum)||sum<=0.||std::abs(sum-1.)>1e-10)return;
            candidate[largest]+=1.-sum;
            if(candidate[largest]<0.)return;
            Vec moment{};double cost=0.;
            for(int q=0;q<8;++q){
                const double weight=candidate[q];
                const double delta=weight-sample.weight[component][q];
                cost+=delta*delta;
                if(weight==0.)continue;
                const int id=sample.id[component][q];
                if(!geometricDofAvailable(water,solid,masses,component,id))return;
                const Vec centroid=centroidInFieldCells(masses,component,id);
                if(!finite(centroid))return;
                moment+=centroid*weight;
            }
            const double residual=length(moment-target);
            if(!finite(moment)||!std::isfinite(residual)||residual>tolerance||!std::isfinite(cost))return;
            if(cost<bestCost){bestCost=cost;result=candidate;found=true;}
        };
        for(int a=0;a<count;++a)consider({a,0,0,0},1);
        for(int a=0;a<count;++a)for(int b=a+1;b<count;++b)consider({a,b,0,0},2);
        for(int a=0;a<count;++a)for(int b=a+1;b<count;++b)for(int c=b+1;c<count;++c)
            consider({a,b,c,0},3);
        for(int a=0;a<count;++a)for(int b=a+1;b<count;++b)
            for(int c=b+1;c<count;++c)for(int d=c+1;d<count;++d)
                consider({a,b,c,d},4);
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
