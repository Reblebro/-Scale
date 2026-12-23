#include "../src/rifle-modules.hpp"
#include "../src/weapon-pose.hpp"
#include "../src/pulse-vfx.hpp"
#include "../src/rifle-art.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <limits>
int main(){
    using namespace rifle_modules;
    Locker kit;lifebloom::Progression purse;
    assert(kit.visualRecovery()==4.&&kit.pulseCycle(.15,true)==.15&&kit.projection(.015,1.)==1.);
    assert(kit.change(Module::Optic,true,purse)==Result::Credits);
    assert(purse.earn(100));
    for(int i=0;i<Count;++i){
        auto m=Module(i);
        const auto before=purse.balance();assert(!kit.canChange(m,false,purse));
        assert(kit.change(m,false,purse)==Result::CampOnly&&purse.balance()==before);
        assert(kit.change(m,true,purse)==Result::Purchased&&kit.owned(m)&&kit.enabled(m));
        assert(purse.balance()==before-Plans[i].price);
        assert(kit.change(m,true,purse)==Result::Disabled&&!kit.enabled(m)&&kit.owned(m));
        assert(kit.change(m,true,purse)==Result::Enabled&&kit.enabled(m));
        assert(purse.balance()==before-Plans[i].price);
        Geometry art;rifleart::module(art,i);assert(!art.points.empty());
        for(auto v:art.points){
            assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));
            // Optional modules must be physically lit, never giant luminous
            // gemstones near the eye; bounded fit preserves the optic.
            assert(v.id==float(RifleMetalTexture));
            assert(std::abs(v.x)<=.184f&&std::abs(v.y)<=.055f);
            assert(std::max({v.r,v.g,v.b})<.60f);
        }
    }
    assert(kit.projection(1.,1.)==1.&&kit.projection(.015,0.)==1.);
    assert(kit.projection(.015,.5)>1.&&kit.projection(.015,1.)==1.28);
    assert(kit.pulseCycle(.15,false)==.15&&kit.pulseCycle(.15,true)<.15&&kit.pulseCycle(0.,true)==0.);
    for(int hz:{30,60,120}){
        double original=1.,upgraded=1.;
        for(int i=0;i<hz/10;++i){original=weaponpose::recoverVisual(original,1./hz);upgraded=weaponpose::recoverVisual(upgraded,1./hz,kit.visualRecovery());}
        assert(std::abs(original-.60)<1.e-10&&std::abs(upgraded-.45)<1.e-10);
        for(int frame=0;frame<=hz;++frame){
            const double age=double(frame)/hz;
            auto b=pulsefx::cavitation(2,6,.9,.3,age,123,.05);
            if(age<pulsefx::WaterLife)assert(b.visible&&b.along>=.3&&b.along<=.9&&b.radius>0&&b.lift>=0);
            else assert(!b.visible);
            assert(pulsefx::armorFlash(age)>=0&&pulsefx::armorFlash(age)<=1.);
        }
    }
    assert(!pulsefx::cavitation(0,3,.3,.7,0,1,1.).visible);
    assert(!pulsefx::cavitation(0,3,.9,.3,0,1,std::numeric_limits<double>::quiet_NaN()).visible);
    assert(kit.change(Module::Hydro,true,purse)==Result::Disabled);
    std::stringstream saved;kit.write(saved);std::string tag;saved>>tag;
    Locker reopened;assert(tag=="rifle_modules"&&reopened.read(saved)&&reopened.owned(Module::Hydro)&&!reopened.enabled(Module::Hydro));
    for(auto bad:{"1 0 0","1 8 1","1 2 4","1 7 8","2 7 7","1 7 7 trailing"}){
        std::istringstream in(bad);assert(!reopened.read(in)&&reopened.owned(Module::Hydro)&&!reopened.enabled(Module::Hydro));
    }
    std::stringstream old;Locker{}.write(old);assert(old.str().empty());
    std::cout<<"PASS optional module transactions, disabled default, 30/60/120 Hz visual recovery and wet wake, finite art and save validation\n";
}
