#pragma once
#include "leviathan-animal-resistance.hpp"
#include "leviathan-normal-panels.hpp"

namespace leviathan {
struct AnimalPanelReport {
    bool accepted{};
    NormalPanelReport normal;
    AnatomyResistanceReport skin;
};
// Alternative full-wet load stage. Cn must be supplied by the caller,
// distinct from inclusive Cd. Never apply legacy COM/form drag in addition.
// No pressure traction, buoyancy, propulsion, or pose advancement here.
inline AnimalPanelReport applyAnimalPanels(RigidSwimBody& body,LocalWater& water,
    double lengthM,double cn,bool skin,SkinReference reference,double t,double salt,double dt=Step){
    AnimalPanelReport out;
    const auto shape=AnimalSurface::from(lengthM,body.body.volume);
    if(!shape||!body.valid()||!std::isfinite(cn)||cn<0||
       !std::isfinite(dt)||dt<=0||dt>Step||
       body.body.position.y+shape->a>=0)return out;
    const auto profile=nearSurfaceWater(t,salt);
    if(!profile||!finite(water.origin)||!std::isfinite(water.cellSize)||water.cellSize<=0||
       water.density!=profile->density||water.cellMass!=profile->density*water.cellSize*water.cellSize*water.cellSize||
       !std::isfinite(water.cellMass)||water.cellMass<=0||!std::isfinite(1./water.cellMass))return out;
    for(Vec v:water.velocity)if(!finite(v))return out;
    auto b=body;auto w=water;
    // Existing analytic geometry and normalized surface quadrature.
    // Unit orientation gives body-local offsets and normals.
    const auto stations=shape->stations({},1.);
    std::array<NormalPanel,64> panels{};
    for(std::size_t i=0;i<stations.size();++i){
        const auto& s=stations[i];
        if(!w.sample(b.body.position+scalevr::rotate(b.orientation,s.offset)))return out;
        panels[i]={s.offset,s.normal,s.area,cn};
    }
    // Establish the reference shear state before the normal loads, not
    // by selecting a different coefficient after seeing the new slip.
    // In this sequential closure skin then normal; force splitting is
    // first-order and uses the same staged fluid.
    if(skin){
        out.skin=applyAnimalResistance(b,w,lengthM,0,true,reference,t,salt,dt);
        if(!out.skin.accepted)return out;
    }
    out.normal=applyNormalPanels(b,w,t,salt,panels,dt);
    if(!out.normal.accepted)return out;
    body=b;water=w;out.accepted=true;return out;
}
inline std::optional<std::array<AnimalPanelReport,2>> applyAnimalPairPanels(
    DynamicTail& animal,LocalWater& water,std::array<double,2> cn,bool skin,
    SkinReference reference,double t,double salt,double dt=Step){
    auto a=animal;auto w=water;
    auto torso=applyAnimalPanels(a.torso,w,a.species.length-a.tailLength,cn[0],skin,reference,t,salt,dt);
    if(!torso.accepted)return {};
    auto tail=applyAnimalPanels(a.tail,w,a.tailLength,cn[1],skin,reference,t,salt,dt);
    if(!tail.accepted)return {};
    animal=a;water=w;return std::array{torso,tail};
}
}
