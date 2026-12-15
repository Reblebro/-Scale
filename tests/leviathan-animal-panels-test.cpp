#include "../src/leviathan-animal-panels.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static LocalWater pool(){return *makeNearSurfaceWater(10.,{-60,-110,-60},20,35);}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum;
}
static void balance(const RigidSwimBody& b,const LocalWater& w,Vec p,Vec l,double e,double loss){
    assert(length(b.body.momentum()+w.momentum()-p)<1e-8*std::max(1.,length(p)));
    assert(length(cross(b.body.position,b.body.momentum())+b.angularMomentum+angularMomentumWater(w)-l)<1e-8*std::max(1.,length(l)));
    assert(std::abs(b.energy()+w.kineticEnergy()-e+loss)<1e-8*std::max(1.,loss));
}
int main(){
    std::cout<<std::setprecision(12);
    // Windward sphere integral at frozen unit slip:
    // Fz=0.5*rho*Cn*U² * integral_hemisphere cos³(theta) dA
    // =0.5*rho*Cn*U²*pi*R²/2. Small dt isolates quadrature error.
    auto w=pool();RigidSwimBody sphere;sphere.body={1000.,4*Pi/3,1.,0.,{0,-40,0},{0,0,1}};
    sphere.inertia={400,400,400};
    constexpr double cn=.2,dt=1e-7;
    auto sr=applyAnimalPanels(sphere,w,2,cn,false,SkinReference::LaminarPlate,20,35,dt);assert(sr.accepted);
    const double expected=.5*w.density*cn*Pi*.5,actual=-sr.normal.bodyImpulse.z/dt;
    assert(std::abs(actual-expected)/expected<.04);
    std::cout<<"W8_SPHERE force_N="<<actual<<" analytic_N="<<expected<<" relative_error="<<std::abs(actual-expected)/expected<<"\n";
    for(auto species:{ReefFish,Leviathan}){
        auto water=pool();DynamicTail a(species,{0,-40,0});
        const double speed=species.length<1?.2:1.;
        const auto mode=species.length<1?SkinReference::LaminarPlate:SkinReference::ITTCTurbulent;
        a.torso.body.velocity=a.tail.body.velocity={0,0,speed};
        const auto old=a;const auto oldWater=water;
        const auto p=a.momentum()+water.momentum(),l=a.angularMomentum()+angularMomentumWater(water);
        const auto e=a.energy()+water.kineticEnergy();
        auto r=applyAnimalPairPanels(a,water,{cn,cn},true,mode,20,35);assert(r);
        double pressureLoss=0,skinLoss=0;
        for(auto x:*r){pressureLoss+=x.normal.dissipated;skinLoss+=x.skin.skinDissipated;}
        assert(pressureLoss>0&&skinLoss>0);
        const double pe=length(a.momentum()+water.momentum()-p),le=length(a.angularMomentum()+angularMomentumWater(water)-l);
        const double ee=a.energy()+water.kineticEnergy()-e+pressureLoss+skinLoss;
        assert(pe<1e-8*std::max(1.,length(p))&&le<1e-8*std::max(1.,length(l)));
        assert(std::abs(ee)<1e-8*std::max(1.,pressureLoss+skinLoss));
        assert(a.torso.body.position==old.torso.body.position&&a.tail.body.position==old.tail.body.position);
        // Same body / same world slip, but rotated geometry. Compare
        // broadside and axial normal load at a fixed small timestep.
        const double len=species.length-old.tailLength;
        auto axial=old.torso,broad=old.torso;auto aw=oldWater,bw=oldWater;
        broad.orientation={0,std::sin(Pi/4),0,std::cos(Pi/4)};
        auto ar=applyAnimalPanels(axial,aw,len,cn,false,mode,20,35,dt);
        auto br=applyAnimalPanels(broad,bw,len,cn,false,mode,20,35,dt);
        assert(ar.accepted&&br.accepted&&-br.normal.bodyImpulse.z>-ar.normal.bodyImpulse.z);
        // Pure rotation of a nonspherical segment generates normal damping.
        auto spin=old.torso;auto sw=oldWater;spin.body.velocity={};
        spin.angularMomentum={0,spin.inertia.y*.2,0};
        auto sp=spin.body.momentum()+sw.momentum(),sl=cross(spin.body.position,spin.body.momentum())+spin.angularMomentum+angularMomentumWater(sw);
        double se=spin.energy()+sw.kineticEnergy(),start=spin.angularMomentum.y;
        auto rr=applyAnimalPanels(spin,sw,len,cn,false,mode,20,35);assert(rr.accepted);
        assert(rr.normal.dissipated>0&&spin.angularMomentum.y<start);
        balance(spin,sw,sp,sl,se,rr.normal.dissipated);
        // Common translation yields zero normal and skin loads.
        auto co=old;auto cw=oldWater;cw.velocity.fill({0,0,speed});
        auto before=cw.velocity;auto cr=applyAnimalPairPanels(co,cw,{cn,cn},true,mode,20,35);
        assert(cr&&same(co.torso,old.torso)&&same(co.tail,old.tail)&&cw.velocity==before);
        auto broken=old;auto bad=oldWater;broken.tail.body.position.y=0;const auto saved=broken;
        assert(!applyAnimalPairPanels(broken,bad,{cn,cn},true,mode,20,35));
        assert(same(broken.torso,saved.torso)&&same(broken.tail,saved.tail)&&bad.velocity==oldWater.velocity);
        std::cout<<"W8_PANELS length="<<species.length<<" axial_N="<<-ar.normal.bodyImpulse.z/dt
          <<" broadside_N="<<-br.normal.bodyImpulse.z/dt<<" normal_dissipated_J="<<pressureLoss
          <<" skin_dissipated_J="<<skinLoss<<" spin_loss_J="<<rr.normal.dissipated
          <<" P_error_Ns="<<pe<<" L_error_Nms="<<le<<" E_error_J="<<ee<<"\n";
    }
    std::cout<<"PASS geometry-derived windward panels and separate skin loads, rotational reaction and rollback\n";
}
