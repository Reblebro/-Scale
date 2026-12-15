#include "../src/leviathan-animal-resistance.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static LocalWater pool(){return *makeNearSurfaceWater(10.,{-60,-110,-60},20,35);}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum;
}
int main(){
    auto sphere=AnimalSurface::from(2,4*Pi/3);assert(sphere);
    assert(std::abs(sphere->area()-4*Pi)<1e-12);
    assert(std::abs(sphere->projected(unit({1,2,3}))-Pi)<1e-12);
    AnimalSurface shape{4,1};assert(std::abs(shape.projected({0,0,1})-Pi)<1e-12);
    assert(std::abs(shape.projected({1,0,0})-4*Pi)<1e-12);
    double sum=0;for(auto s:shape.stations({},.01)){sum+=s.area;assert(std::abs(length(s.normal)-1)<1e-12);}
    assert(std::abs(sum-shape.area())<1e-12*shape.area());
    assert(std::abs(*referenceSkinCf(1e4,SkinReference::LaminarPlate)-.01328)<1e-15);
    assert(std::abs(*referenceSkinCf(1e7,SkinReference::ITTCTurbulent)-.003)<1e-15);
    assert(!referenceSkinCf(8e5,SkinReference::LaminarPlate)&&!referenceSkinCf(8e5,SkinReference::ITTCTurbulent));
    const auto p=*nearSurfaceWater(20,35);
    // Analytic flat plate witness: effective layer reproduces the reference
    // force at initial slip; exact scalar decay includes both partners.
    {
        auto w=pool();RigidSwimBody b;b.body.position={0,-40,0};b.body.velocity={0,0,.2};
        const double re=.2*.5/p.kinematicViscosity,cf=*referenceSkinCf(re,SkinReference::LaminarPlate);
        const double area=.08,layer=2*p.dynamicViscosity/(p.density*cf*.2);
        ShearSurface s{{},{0,1,0},area,1,p.dynamicViscosity,layer};
        const double inv=1/b.body.mass+w.sample(b.body.position)->inverseMass;
        const double expected=.2/inv*(-std::expm1(-.5*p.density*cf*.2*area*inv*Step));
        auto r=applyProfiledSurfaceShear(b,w,20,35,std::span<const ShearSurface>(&s,1));
        assert(r.accepted&&std::abs(-r.bodyImpulse.z-expected)<1e-12*expected);
        std::cout<<"W8_PLATE re="<<re<<" cf="<<cf<<" impulse_Ns="<<expected<<" actual_Ns="<<-r.bodyImpulse.z<<"\n";
    }
    for(auto species:{ReefFish,Leviathan}){
        const auto mode=species.length<1?SkinReference::LaminarPlate:SkinReference::ITTCTurbulent;
        const double speed=species.length<1?.2:1.;
        auto w=pool();DynamicTail animal(species,{0,-40,0});
        animal.torso.body.velocity=animal.tail.body.velocity={0,0,speed};
        auto before=animal;auto initial=w;
        const auto P=animal.momentum()+w.momentum(),L=animal.angularMomentum()+angularMomentumWater(w);
        const auto E=animal.energy()+w.kineticEnergy();
        // Explicit synthetic pressure-only coefficient for this force
        // accounting fixture, not a measured coefficient for either animal.
        auto r=applyAnimalPairResistance(animal,w,{.2,.2},true,mode,20,35);assert(r);
        double form=0,skin=0;for(auto v:*r){form+=v.formDissipated;skin+=v.skinDissipated;assert(v.cf>0);}
        assert(form>0&&skin>0&&animal.energy()<before.energy());
        const double pe=length(animal.momentum()+w.momentum()-P),le=length(animal.angularMomentum()+angularMomentumWater(w)-L);
        const double ee=animal.energy()+w.kineticEnergy()-E+form+skin;
        assert(pe<1e-8*std::max(1.,length(P)));
        assert(le<1e-8*std::max(1.,length(L)));
        assert(std::abs(ee)<1e-8*std::max(1.,form+skin));
        assert(animal.torso.body.position==before.torso.body.position&&animal.tail.body.position==before.tail.body.position);
        auto f=before;auto fw=initial;auto noSkin=applyAnimalPairResistance(f,fw,{.2,.2},false,mode,20,35);assert(noSkin);
        assert(f.energy()>animal.energy());
        auto only=before;auto ow=initial;auto noForm=applyAnimalPairResistance(only,ow,{0,0},true,mode,20,35);assert(noForm);
        assert((*noForm)[0].formDissipated==0&&(*noForm)[1].skinDissipated>0);
        auto crossBody=before.torso;crossBody.body.velocity={speed,0,0};auto cw=initial;
        auto cross=applyAnimalResistance(crossBody,cw,species.length-before.tailLength,.2,false,mode,20,35);assert(cross.accepted);
        assert(cross.projectedArea>(*r)[0].projectedArea);
        // Second segment rejection preserves first segment's staged load.
        auto broken=before;broken.tail.body.position.y=0;const auto orig=broken;auto bw=initial;
        assert(!applyAnimalPairResistance(broken,bw,{.2,.2},true,mode,20,35));
        assert(same(broken.torso,orig.torso)&&same(broken.tail,orig.tail)&&bw.velocity==initial.velocity);
        auto co=before;auto coWater=initial;coWater.velocity.fill({0,0,speed});
        auto calm=applyAnimalPairResistance(co,coWater,{.2,.2},true,mode,20,35);
        assert(calm&&same(co.torso,before.torso)&&same(co.tail,before.tail)&&std::all_of(coWater.velocity.begin(),coWater.velocity.end(),[&](Vec v){return v==Vec{0,0,speed};}));
        std::cout<<std::setprecision(12)<<"W8_RESIST length="<<species.length<<" density="<<p.density
            <<" torso_Re="<<(*r)[0].reynolds<<" torso_Cf="<<(*r)[0].cf<<" torso_wet_m2="<<(*r)[0].wettedArea
            <<" axial_m2="<<(*r)[0].projectedArea<<" cross_m2="<<cross.projectedArea
            <<" form_dissipated_J="<<form<<" skin_dissipated_J="<<skin
            <<" P_error_Ns="<<pe<<" L_error_Nms="<<le<<" E_error_J="<<ee<<"\n";
    }
    std::cout<<"PASS species resistance geometry, reference shear, paired passive exchange and atomic rollback\n";
}
