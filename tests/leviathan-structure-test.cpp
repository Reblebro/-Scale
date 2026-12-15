#include "../src/leviathan-structure.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static void near(double x,double y,double tolerance,const char* why){
    require(std::isfinite(x)&&std::abs(x-y)<=tolerance,why);
}
static int groundMaterial(Cell p){
    return p.y==5 || (p.y==10&&p.z==0&&(p.x==0||p.x==3))?Stone:Air;
}
int main(){
    // Predeclared analytic tolerances: kg 1e-9, N/Pa 1e-8, m 2e-7 for
    // static contact (World sweep skin 1e-7), m/s 1e-9 at rest.
    for(int id=Grass;id<=Bedrock;++id){
        auto law=materialLaw(id);
        require(law && std::isfinite(law->density) && law->density>0 &&
            law->friction>=0 && law->restitution>=0 && law->restitution<=1 &&
            law->compressionPa>=0,"invalid SI material law");
    }
    require(!materialLaw(Air)&&!materialLaw(Door),"non-terrain IDs have no invented solid properties");
    for(int tier=0;tier<=FineDepth;++tier)
        near(cubicMetres(volume(tier)),std::pow(4.,-3*tier),1e-18,"SI volume mapping");
    World w(groundMaterial);
    Bounds region{{-2,7,-2},{6,15,3}};
    const std::set<Cell> anchors{{0,10,0},{3,10,0}};
    auto ready=[](Cell){return true;}; // analytic generated world, no missing tiles
    std::vector<Fragment> fragments;
    for(int x=0;x<4;++x)require(w.apply({0,{x,11,0},Timber,{},true})==FullVolume,"build beam");
    const auto before=w.revision();
    auto a=inspect(w,region,anchors,ready);
    require(a.ready && a.components.size()==1 && a.components[0].state==State::Supported,"anchored beam");
    near(a.components[0].massKg,2200,1e-9,"beam mass");
    near(a.components[0].weightN,21582,1e-8,"beam weight");
    require(!detachOne(w,region,anchors,ready,fragments)&&w.revision()==before,"stable construction unchanged");
    auto missing=[](Cell p){return p.x!=2;};
    require(!inspect(w,region,anchors,missing).ready && !detachOne(w,region,anchors,missing,fragments),"unready region must not fail");
    require(w.apply({0,{0,10,0},Air})==-FullVolume,"excavate first support");
    require(inspect(w,region,anchors,ready).components[0].state==State::Supported,"remaining support retains component");
    require(w.apply({0,{3,10,0},Air})==-FullVolume,"excavate last support");
    auto failed=inspect(w,region,anchors,ready);
    require(failed.components[0].state==State::Unsupported,"support loss detected");
    // 3D physics residency is independent of render/column residency. Missing
    // upper occupancy must reject before any transfer from the canonical World.
    const auto unsupportedRevision=w.revision();
    auto missingUpper=[](Cell p){return p!=Cell{1,12,0};};
    require(!inspect(w,region,anchors,missingUpper).ready,
            "upper-layer collision readiness must be checked");
    require(!detachOne(w,region,anchors,missingUpper,fragments)&&
            fragments.empty()&&w.revision()==unsupportedRevision,
            "unready 3D occupancy preserves every authored block");
    require(inspect(w,{{0,10,0},{4,12,1}},anchors,ready).components[0].state==State::Deferred,"edge truncated graph cannot collapse");
    // Unknown mixed-solid attachment defers, even if the authored neighbors are unsupported.
    require(w.apply({1,Cell{1,11,1}*4,Stone,{},true})==volume(1),"fine attachment");
    require(inspect(w,region,anchors,ready).components[0].state==State::Deferred,"mixed-scale neighbor protects structure");
    require(w.apply({1,Cell{1,11,1}*4,Air})==-volume(1),"clear test attachment");
    for(int x=0;x<4;++x){
        require(detachOne(w,region,anchors,ready,fragments),"detach one validated unsupported block");
        MatterVolume total=0;double mass=0;
        for(int i=0;i<4;++i){
            auto s=w.sample(0,{i,11,0});total+=s.amount;
            if(s.amount)mass+=cubicMetres(s.amount)*550;
        }
        for(const auto& f:fragments){
            total+=f.matter;mass+=f.rigid.body.mass;
            require(f.rigid.valid()&&f.rigid.body.velocity==Vec{}&&f.rigid.angularMomentum==Vec{},"zero fracture impulse");
            near(f.rigid.inertia.x,550./6.,1e-10,"unit cube inertia");
        }
        require(total==4*FullVolume,"exact material conservation after every transfer");
        near(mass,2200,1e-9,"mass conservation");
    }
    require(!detachOne(w,region,anchors,ready,fragments),"no duplicate transfer");
    // Actual existing desktop World sweep and existing RigidSwimBody advance.
    // Restricted reference contact: only vertical translation of disjoint,
    // unrotated unit cubes, perfectly inelastic floor, no new contact engine.
    double maxFloorError=0,maxRestSpeed=0,maxFreeFallError=0;
    double maxEnergyResidual=0;
    for(auto& f:fragments){
        const double initialY=f.rigid.body.position.y;
        double contactLoss=0,impactSpeed=0;
        int ticks=0;
        for(;ticks<240;++ticks){
            auto& b=f.rigid.body;
            const Vec feet=b.position-Vec{0,.5,0};
            b.velocity.y-=Gravity*Step;
            const double wanted=b.velocity.y*Step;
            const double allowed=w.sweep(feet,1./.48,1,wanted,.48);
            if(allowed>wanted+1e-12){
                impactSpeed=std::abs(b.velocity.y);
                contactLoss=.5*b.mass*impactSpeed*impactSpeed;
                b.velocity.y=allowed/Step;f.rigid.advance(Step);b.velocity.y=0;
                break;
            }
            f.rigid.advance(Step);
            const double t=(ticks+1)*Step;
            const double analyticY=initialY-.5*Gravity*t*t;
            // Semi-implicit Euler's known position error at fixed dt.
            near(b.position.y,analyticY-.5*Gravity*t*Step,1e-10,"free-fall reference integration");
            maxFreeFallError=std::max(maxFreeFallError,std::abs(b.position.y-analyticY));
        }
        require(ticks<240,"floor reached");
        auto& b=f.rigid.body;
        maxFloorError=std::max(maxFloorError,std::abs(b.position.y-6.5));
        maxRestSpeed=std::max(maxRestSpeed,length(b.velocity));
        const double potentialLoss=b.mass*Gravity*(initialY-b.position.y);
        maxEnergyResidual=std::max(maxEnergyResidual,std::abs(potentialLoss-contactLoss));
        // One crossing tick plus the semi-implicit Euler energy drift.
        require(std::abs(potentialLoss-contactLoss)<=2*b.mass*Gravity*impactSpeed*Step+1e-6,
                "contact energy discrepancy within fixed-step discretization bound");
        near(b.position.y,6.5,2e-7,"floor nonpenetration");
        near(length(b.velocity),0,1e-9,"inelastic rest");
        require(!w.overlaps(b.position-Vec{0,.5,0},1./.48,.48),"no static terrain overlap");
        // Controlled reference-only settlement: exactly aligned cube, clear
        // destination; moving state is not yet a supported campaign format.
        const Cell settled{f.source.x,6,f.source.z};
        require(w.apply({0,settled,f.material,{},true})==f.matter,"settle same material");
        f.matter=0; // consume dynamic ownership immediately, no loot
    }
    fragments.clear();
    // Existing world journal restores the static settled structure and Air.
    World restored(groundMaterial);
    for(const auto& [tile,edits]:w.saveChunks())
        for(const auto& edit:edits)restored.restoreEdit(edit);
    MatterVolume restoredMass=0;
    for(int x=0;x<4;++x){
        require(restored.sample(0,{x,11,0}).amount==0 && restored.playerOwned(0,{x,11,0}),"source air persists");
        auto s=restored.sample(0,{x,6,0});
        require(s.id==Timber&&restored.architectural({{x,6,0},0,Timber}),"settled material persists");
        restoredMass+=s.amount;
    }
    require(restoredMass==4*FullVolume,"restored static volume exact");
    require(restored.sample(0,{0,10,0}).amount==0&&restored.sample(0,{3,10,0}).amount==0,"excavation persists");
    World stack([](Cell p){return p==Cell{0,10,0}?Stone:Air;});
    for(int y=11;y<=12;++y)stack.apply({0,{0,y,0},Timber,{},true});
    auto column=inspect(stack,region,{{0,10,0}},ready);
    require(column.components.size()==1 && column.components[0].baseCompressionPa.has_value(),"vertical stack load available");
    near(*column.components[0].baseCompressionPa,10791,1e-8,"analytic base load/area");
    std::cout<<std::setprecision(12)
        <<"PASS structural support loss, bounded deferral, exact mass/material transfer, dry collision, settled journal replay\n"
        <<"beam_mass_kg=2200 beam_weight_N=21582 stack_base_compression_Pa="<<*column.components[0].baseCompressionPa
        <<" material_residual_units=0 mass_residual_kg=0 max_floor_error_m="<<maxFloorError
        <<" max_rest_speed_mps="<<maxRestSpeed<<" max_analytic_freefall_error_m="<<maxFreeFallError
        <<" max_discrete_contact_energy_residual_J="<<maxEnergyResidual<<"\n";
}
