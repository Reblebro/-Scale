#pragma once
#include "leviathan-animal-resistance.hpp"
#include "leviathan-normal-panels.hpp"

namespace leviathan {
// Gauss-Legendre 16-point axial quadrature x 8 azimuths. Concentrates
// samples near the poles of elongated anatomy; uses Dipper's existing
// 128-panel limit. The skin reference retains its previous 64 stations.
inline std::array<NormalPanel,128> animalNormalPanels(const AnimalSurface& shape,double cn){
    constexpr std::array<double,8> nodes{.09501250983763744,.2816035507792589,
        .4580167776572274,.6178762444026438,.755404408355003,.8656312023878318,
        .9445750230732326,.9894009349916499};
    constexpr std::array<double,8> weights{.1894506104550685,.1826034150449236,
        .16915651939500254,.14959598881657673,.12462897125553387,.09515851168249278,
        .06225352393864789,.027152459411754095};
    std::array<NormalPanel,128> panels{};
    double total=0;std::size_t k=0;
    for(int sign:{-1,1})for(std::size_t i=0;i<nodes.size();++i){
        const double u=sign*nodes[i],r=shape.b*std::sqrt(1-u*u);
        const double area=shape.b*std::sqrt(shape.a*shape.a*(1-u*u)+shape.b*shape.b*u*u)*weights[i]*Pi/4;
        for(int j=0;j<8;++j){
            const double phi=(j+.5)*Pi/4;
            Vec p{r*std::cos(phi),r*std::sin(phi),shape.a*u};
            Vec n=unit({p.x/(shape.b*shape.b),p.y/(shape.b*shape.b),p.z/(shape.a*shape.a)});
            panels[k++]={p,n,area,cn};total+=area;
        }
    }
    for(auto& p:panels)p.wettedArea*=shape.area()/total;
    return panels;
}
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
    const auto panels=animalNormalPanels(*shape,cn);
    for(const auto& p:panels)
        if(!w.sample(b.body.position+scalevr::rotate(b.orientation,p.localOffset)))return out;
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
