#include "../src/leviathan-face-tail-loads.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static LocalWater pool(){return LocalWater(10.,{-60,-110,-60});}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
      a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static Vec faceL(const LocalWater& w){
    Vec l{};
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x)for(int a=0;a<3;++a){
            const int i=LocalWater::index(x,y,z);
            Vec p=w.origin+Vec{(x+.5)*w.cellSize,(y+.5)*w.cellSize,(z+.5)*w.cellSize};
            p[a]+=.5*w.cellSize;
            Vec m{};m[a]=w.velocity[i][a]*w.cellMass;l+=cross(p,m);
        }
    return l;
}
int main(){
    FaceMask open{};
    for(auto species:{ReefFish,Leviathan}){
        auto water=pool();DynamicTail a(species,{0,-40,0});
        const auto p0=a.momentum()+water.momentum(),l0=a.angularMomentum()+faceL(water);
        const double e0=a.energy()+water.kineticEnergy();
        double work=0,gain=0,j=0,pe=0,le=0;
        for(int i=0;i<240;++i){
            auto r=a.stepWithLoads(water,{1,.8},FaceTailLoads{open});
            if(!r.accepted){std::cerr<<"W8_FACE_REJECT length="<<species.length<<" tick="<<i<<std::endl;std::abort();}
            work+=r.motorWork+r.thrustWork;gain+=r.constraintGain;j+=r.thrustImpulse;
            pe=std::max(pe,length(a.momentum()+water.momentum()-p0));
            le=std::max(le,length(a.angularMomentum()+faceL(water)-l0));
        }
        const double ee=a.energy()+water.kineticEnergy()-e0-work-gain;
        assert(j>0&&a.center().z<0);
        assert(pe<1e-7*std::max(1.,j)&&le<1e-7*std::max(1.,j*species.length));
        assert(ee<1e-7*std::max(1.,work+gain));
        // Real default caller and explicit default policy must agree.
        auto legacy=DynamicTail(species,{0,-40,0}),explicitDefault=legacy;
        auto lw=pool(),ew=lw;
        for(int i=0;i<240;++i){
            const auto x=legacy.step(lw,{1,.8}),y=explicitDefault.stepWithLoads(ew,{1,.8},LegacyTailLoads{});
            assert(x.accepted&&y.accepted&&x.thrustImpulse==y.thrustImpulse&&x.thrustWork==y.thrustWork);
        }
        assert(same(legacy.torso,explicitDefault.torso)&&same(legacy.tail,explicitDefault.tail)&&lw.velocity==ew.velocity);
        // Idle in uniform water may be dragged but cannot inject work.
        auto drift=DynamicTail(species,{0,-40,0});auto dw=pool();dw.velocity.fill({.3,0,0});
        for(int i=0;i<120;++i){
            auto r=drift.stepWithLoads(dw,{0,0},FaceTailLoads{open});
            assert(r.accepted&&r.motorWork==0&&r.thrustWork==0&&r.thrustImpulse==0);
        }
        assert(drift.center().x>0);
        // Full accepted active control, then reject a blocked center
        // stencil after the internal motor has been staged.
        auto original=a;auto originalWater=water;
        auto ok=a;auto ow=water;auto pass=ok.stepWithLoads(ow,{1,.8},FaceTailLoads{open});assert(pass.accepted);
        FaceMask blocked;blocked.fill(true);
        const auto reject=a.stepWithLoads(water,{1,.8},FaceTailLoads{blocked});
        assert(!reject.accepted&&same(a.torso,original.torso)&&same(a.tail,original.tail)&&
            a.phase==original.phase&&water.velocity==originalWater.velocity);
        std::cout<<std::setprecision(12)<<"W8_FACE length="<<species.length<<" travel_m="<<-a.center().z
            <<" thrust_Ns="<<j<<" work_J="<<work<<" P_residual_Ns="<<pe<<" face_L_residual_Nms="<<le
            <<" energy_upper_error_J="<<ee<<" default_exact=1 blocked_rollback=1\n";
    }
    // Choose an actual occupied cell which blocks the torso stencil while
    // leaving the active tail fin stencil available. The motor and positive
    // tail impulse must be staged before the late drag failure.
    auto w=pool();DynamicTail a(Leviathan,{0,-40,0});
    const auto start=a;const auto field=w.velocity;
    const Vec fin=a.tail.body.position+Vec{0,0,a.tailLength*.5};
    FaceMask late{};bool found=false;
    for(int i=0;i<LocalWater::Count&&!found;++i){
        late.fill(false);late[i]=true;
        found=bool(sampleFaces(w,late,fin))&&!sampleFaces(w,late,a.torso.body.position);
    }
    assert(found);
    auto control=a;auto cw=w;auto pass=control.stepWithLoads(cw,{1,0},FaceTailLoads{open});
    assert(pass.accepted&&pass.thrustImpulse>0);
    auto reject=a.stepWithLoads(w,{1,0},FaceTailLoads{late});
    assert(!reject.accepted&&reject.thrustImpulse>0);
    assert(same(a.torso,start.torso)&&same(a.tail,start.tail)&&a.phase==start.phase&&w.velocity==field);
    std::cout<<"W8_LATE_MASK staged_thrust_Ns="<<reject.thrustImpulse<<" committed=0 unchanged=1"<<std::endl;
    std::cout<<"PASS matched staggered thrust and passive drag consumer with untouched default\n";
}
