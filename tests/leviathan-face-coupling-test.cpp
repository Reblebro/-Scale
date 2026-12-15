#include "../src/leviathan-face-coupling.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using FC=FaceCoupling;
static Vec affine(Vec p){
    return {.2+.1*p.x-.03*p.y,.1-.07*p.y+.05*p.z,-.2+.02*p.x+.04*p.z};
}
static void fill(LocalWater& w){
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x)
        for(int a=0;a<3;++a){
            Vec p=w.origin+Vec{x+.5,y+.5,z+.5}*w.cellSize;
            p[a]+=.5*w.cellSize;
            w.velocity[LocalWater::index(x,y,z)][a]=affine(p)[a];
        }
}
static Vec totalL(const LocalWater& w,const RigidSwimBody& b){
    return FC::angularMomentum(w)+cross(b.body.position,b.body.momentum())+b.angularMomentum;
}
int main(){
    std::cout<<std::setprecision(12);
    double error=0,weightError=0,centroidError=0;
    unsigned samples=0;
    for(double dx:{.01,.25,2.}){
        LocalWater w(dx,{-6*dx,-6*dx,-6*dx});fill(w);
        for(int j=0;j<1000;++j){
            const Vec p=w.origin+Vec{1.1+(j%10)*.8,1.3+(j/10%10)*.8,1.2+(j/100)*.8}*dx;
            auto s=FC::sample(w,p);assert(s);++samples;
            error=std::max(error,length(s->velocity-affine(p)));
            for(int a=0;a<3;++a){
                double sum=0,inv=0;Vec center{};
                for(int k=0;k<8;++k){
                    const int i=s->id[a][k];const double f=s->weight[a][k];
                    Vec q=w.origin+Vec{i%12+.5,i/12%12+.5,i/144+.5}*dx;q[a]+=.5*dx;
                    sum+=f;center+=q*f;inv+=f*f/w.cellMass;
                }
                weightError=std::max(weightError,std::abs(sum-1));
                centroidError=std::max(centroidError,length(center-p));
                assert(inv==s->inverseMass[a]);
            }
        }
        assert(!FC::sample(w,w.origin+Vec{.75,3,3}*dx));
    }
    assert(error<1e-12&&centroidError<1e-12&&weightError<1e-12);
    double pError=0,lError=0,eError=0,workError=0;
    unsigned count=0;
    for(double dx:{.25,2.})for(double mass:{8.,80.,2200.})for(int mode:{0,1}){
        LocalWater w(dx,{-6*dx,-6*dx,-6*dx});fill(w);
        RigidSwimBody b;b.body.mass=mass;b.body.position={0,0,0};b.body.velocity={1,.3,-.2};
        const Vec offset{.25*dx,-.4*dx,.2*dx};
        const Vec n=unit(mode?Vec{1,.7,-.5}:Vec{-1,-.3,.2});
        const auto s=FC::sample(w,b.body.position+offset);assert(s);
        const double inv=1./mass+FC::inverseAlong(*s,n)+dot(cross(offset,n),b.inverseInertia(cross(offset,n)));
        const double rel=dot(b.pointVelocity(offset)-s->velocity,n);
        const double budget=mode?.1:0.;
        const Vec p0=w.momentum()+b.body.momentum(),l0=totalL(w,b);
        const double e0=w.kineticEnergy()+b.energy();
        auto r=FC::point(b,w,offset,n,100.,budget);
        assert(r.accepted&&length(r.impulse)>0);
        const double j=length(r.impulse),expected=j*rel+.5*j*j*inv;
        const double delta=w.kineticEnergy()+b.energy()-e0;
        pError=std::max(pError,length(w.momentum()+b.body.momentum()-p0));
        lError=std::max(lError,length(totalL(w,b)-l0));
        eError=std::max(eError,std::abs(delta-expected));
        workError=std::max(workError,std::abs(delta-r.work+r.dissipated));
        if(mode)assert(r.work<=budget+1e-10&&std::abs(r.work-budget)<1e-8);
        else assert(delta<0&&std::abs(dot(b.pointVelocity(offset)-FC::sample(w,b.body.position+offset)->velocity,n))<1e-12);
        const auto field=w.velocity;const auto old=b;
        auto bad=FC::point(b,w,{1e100,0,0},n,1,1);
        assert(!bad.accepted&&w.velocity==field&&b.body.velocity==old.body.velocity&&b.angularMomentum==old.angularMomentum);
        ++count;
    }
    assert(pError<1e-7&&lError<1e-6&&eError<1e-6&&workError<1e-6);
    // Mask-aware canonical primitive and wrapper must agree bit for bit on
    // accepted state, while the wrapper independently verifies actual work.
    LocalWater masked(.25,{-1.5,-1.5,-1.5});fill(masked);
    FaceMask solid{};solid[LocalWater::index(2,2,2)]=true;
    RigidSwimBody original;original.body.position={0,0,0};original.body.velocity={1,.3,-.2};
    auto left=original,right=original;auto wl=masked,wr=masked;
    const Vec offset{.025,-.04,.05},n=unit(Vec{-1,-.3,.2});
    const auto direct=facePointImpulse(left,wl,solid,offset,n,1.,0.);
    const auto checked=FC::point(right,wr,offset,n,1.,0.,solid);
    assert(direct.accepted&&checked.accepted&&direct.impulse==checked.impulse);
    assert(left.body.velocity==right.body.velocity&&left.angularMomentum==right.angularMomentum&&wl.velocity==wr.velocity);
    const auto stencil=FC::sample(wr,right.body.position+offset,solid);assert(stencil);
    int selected=-1;
    for(int i=0;i<8;++i)if(stencil->weight[0][i]>0){selected=stencil->id[0][i];break;}
    assert(selected>=0);solid[selected]=true;
    const auto oldField=wr.velocity;const auto oldBody=right;
    assert(!FC::sample(wr,right.body.position+offset,solid));
    assert(!FC::point(right,wr,offset,n,1.,0.,solid).accepted);
    assert(wr.velocity==oldField&&right.body.velocity==oldBody.body.velocity&&right.angularMomentum==oldBody.angularMomentum);
    // Near a representability limit the actual impulse can round away.
    // The independent ledger must reject rather than claim work was done.
    LocalWater extreme(2.,{-12,-12,-12});extreme.velocity.fill({0,0,0});
    RigidSwimBody heavy;heavy.body.position={0,0,0};heavy.body.mass=1e100;
    heavy.body.velocity={1e100,0,0};
    const auto extremeBefore=extreme.velocity;const auto heavyBefore=heavy;
    const auto raw=facePointImpulse(left,wl,FaceCoupling::Clear,offset,n,0.,0.);
    assert(raw.accepted);
    // A small passive impulse has enormous predicted work on this body but
    // cannot change its represented velocity; staged fluid change is rolled back.
    const auto limit=FC::point(heavy,extreme,{}, {-1,0,0},1.,0.);
    assert(!limit.accepted&&extreme.velocity==extremeBefore&&heavy.body.velocity==heavyBefore.body.velocity);
    std::cout<<"canonical_mask_exchange=1 blocked_stencil_rollback=1 measured_work_rollback=1\n";
    // Actual powered and passive point forces on a shared field, with
    // source-off control and strict periodic pressure reacceptance.
    auto encounter=[](bool sourceOn){
        LocalWater w(.25,{-1.5,-1.5,-1.5});WaterFlow flow;
        RigidSwimBody source,receiver;source.body.mass=8;source.body.position={-.1,0,0};
        receiver.body.position={.1,0,0};receiver.body.mass=80;
        double maxP=0,maxDiv=0;const auto initial=w.momentum()+source.body.momentum()+receiver.body.momentum();
        auto begin=std::chrono::steady_clock::now();
        for(int tick=0;tick<120;++tick){
            auto wc=w;auto sc=source;auto rc=receiver;auto fc=flow;
            auto powered=FC::point(sc,wc,{}, {1,0,0},sourceOn?.01:0.,.2);
            assert(powered.accepted);
            auto passive=FC::point(rc,wc,{}, {-1,0,0},.1,0.);
            assert(passive.accepted);
            auto report=fc.advance(wc,Step,1e-6);
            assert(report.accepted);
            maxDiv=std::max(maxDiv,report.after);
            maxP=std::max(maxP,length(wc.momentum()+sc.body.momentum()+rc.body.momentum()-initial));
            w=wc;source=sc;receiver=rc;flow=fc;
        }
        const double time=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        assert(maxP<1e-7&&maxDiv<=1e-8);
        return std::array<double,4>{receiver.body.velocity.x,maxP,maxDiv,time/120};
    };
    const auto off=encounter(false),on=encounter(true);
    assert(off[0]==0&&on[0]<-1e-8);
    std::cout<<"affine_samples="<<samples<<" max_velocity_error_mps="<<error<<" weight_error="<<weightError
        <<" first_moment_error_m="<<centroidError<<"\n"
        <<"point_cases="<<count<<" P_residual_Ns="<<pError<<" L_residual_Nms="<<lError
        <<" E_residual_J="<<eError<<" work_residual_J="<<workError<<"\n"
        <<"shared_ticks=120 receiver_off="<<off[0]<<" receiver_on="<<on[0]<<" P_residual_Ns="<<on[1]
        <<" max_divergence_per_s="<<on[2]<<" mean_host_ms="<<on[3]<<"\n"
        <<"PASS staggered face sampling, transpose reaction, work bounds and shared pressure field\n";
}
