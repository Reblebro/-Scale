#include "../src/leviathan-human-wet-panels.hpp"
#include "../src/leviathan-normal-panels.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static double nearArea(const HumanWetPanels& p){
    double area=0;
    for(size_t i=0;i<p.count;++i){
        assert(std::abs(length(p.panels[i].localNormal)-1)<1e-12);
        assert(p.panels[i].normalArea>0&&p.panels[i].normalArea<=p.panels[i].area+1e-12);
        area+=p.panels[i].area;
    }
    assert(std::abs(area-p.wetArea)<1e-10);
    return area;
}
static Vec approximateProjection(const HumanWetPanels& p,bool vectorArea=false){
    Vec v{};
    for(size_t i=0;i<p.count;++i){
        const auto& a=p.panels[i];const auto n=a.localNormal;
        v+=Vec{std::max(0.,n.x),std::max(0.,n.y),std::max(0.,n.z)}*(vectorArea?a.normalArea:a.area);
    }
    return v;
}
static Vec totalP(const RigidSwimBody& b,const LocalWater& w){return b.body.momentum()+w.momentum();}
static double totalE(const RigidSwimBody& b,const LocalWater& w){return b.energy()+w.kineticEnergy();}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);Swim3D h;
    h.rigid.body.position={0,0,-6};
    HumanMesh triangle;
    triangle.vertices={{{0,-1,0},{0,0,1},0},{{1,-1,0},{0,0,1},0},{{0,1,0},{0,0,1},0}};
    triangle.indices={0,1,2};
    const auto cut=humanWetPanels(triangle,h,area);assert(cut);
    assert(std::abs(cut->meshArea-1)<1e-12&&std::abs(cut->wetArea-.75)<1e-12);
    assert(cut->count==1&&std::abs(cut->panels[0].localOffset.x-7./18)<1e-12);
    assert(std::abs(cut->panels[0].localOffset.y+5./9)<1e-12);
    assert(cut->panels[0].localNormal==(Vec{0,0,1}));
    h.rigid.body.position={3.5,-2,-6};
    auto edge=humanWetPanels(triangle,h,area);assert(edge);
    assert(std::abs(edge->wetArea-.75)<1e-12);
    h.rigid.body.position={0,-2,-6};
    const auto mesh=johnProxy(h.dimensions);
    const auto full=humanWetPanels(mesh,h,area);assert(full&&full->count<=128);
    assert(full->wetArea>1&&std::abs(full->wetArea-full->meshArea)<1e-10);
    assert(length(full->wetAreaVector)<1e-10);
    nearArea(*full);
    const auto approx=approximateProjection(*full);
    // Octant averaging preserves surface area, but NOT directional
    // projected area or quadratic resistance. Quantify, do not hide it.
    const auto exact=full->projectedAxisArea;
    const double error=std::max({std::abs(approx.x/exact.x-1),std::abs(approx.y/exact.y-1),std::abs(approx.z/exact.z-1)});
    assert(exact.y<exact.z&&std::isfinite(error));
    const auto corrected=approximateProjection(*full,true);
    const double correctedError=length(corrected-exact);
    assert(correctedError<1e-10);
    h.rigid.body.position.y=2;
    const auto dry=humanWetPanels(mesh,h,area);assert(dry&&dry->count==0&&dry->wetArea==0);
    double prior=0;
    for(int i=0;i<=20;++i){
        h.rigid.body.position.y=1.2-.12*i;
        auto part=humanWetPanels(mesh,h,area);assert(part);
        assert(part->wetArea>=prior-1e-10&&part->wetArea<=full->wetArea+1e-10);
        nearArea(*part);
        assert(length(approximateProjection(*part,true)-part->projectedAxisArea)<1e-10);
        prior=part->wetArea;
    }
    h.rigid.body.position={0,0,-6};
    const auto partial=humanWetPanels(mesh,h,area);assert(partial&&partial->wetArea>0&&partial->wetArea<full->wetArea);
    h.rigid.orientation={std::sqrt(.5),0,0,std::sqrt(.5)};
    const auto rotated=humanWetPanels(mesh,h,area);assert(rotated&&std::abs(rotated->wetArea-partial->wetArea)>.01);
    h.rigid.orientation={};h.rigid.body.position={0,-2,-6};
    h.joints[0].swing=1.;h.joints[1].swing=1.;
    const auto bent=humanWetPanels(mesh,h,area);assert(bent&&std::abs(bent->wetArea-full->wetArea)<1e-10);
    assert(length(bent->projectedAxisArea-full->projectedAxisArea)>1e-3);
    auto invalid=mesh;invalid.indices[0]=static_cast<std::uint32_t>(mesh.vertices.size());
    assert(!humanWetPanels(invalid,h,area));
    // Unit coefficient is an analytic adapter fixture, not calibrated Cn.
    std::array<NormalPanel,128> loads{};
    for(size_t i=0;i<bent->count;++i){
        const auto& p=bent->panels[i];loads[i]={p.localOffset,p.localNormal,p.normalArea,1.};
    }
    auto b=h.rigid;b.body.velocity={0,0,1};
    auto water=makeNearSurfaceWater(1.5,{-9,-15,-15},20,0);assert(water);
    auto p=totalP(b,*water);double e=totalE(b,*water);
    const auto result=applyNormalPanels(b,*water,20,0,std::span<const NormalPanel>(loads.data(),bent->count));
    assert(result.accepted&&result.applied>0&&result.bodyImpulse.z<0&&result.dissipated>0);
    assert(length(totalP(b,*water)-p)<1e-9&&std::abs(e-totalE(b,*water)-result.dissipated)<1e-9);
    std::cout<<std::setprecision(12)<<"HUMAN_PANELS facets="<<mesh.indices.size()/3
             <<" bins="<<full->count<<" wet_m2="<<full->wetArea<<" partial_m2="<<partial->wetArea
             <<" rotated_partial_m2="<<rotated->wetArea
             <<" exact_projection="<<exact.x<<","<<exact.y<<","<<exact.z
             <<" binned_projection="<<approx.x<<","<<approx.y<<","<<approx.z
             <<" max_projection_relative_error="<<error
             <<" corrected_projection_abs_error_m2="<<correctedError
             <<" normal_impulse_Ns="<<length(result.bodyImpulse)
             <<" momentum_residual_Ns="<<length(totalP(b,*water)-p)<<std::endl;
    std::cout<<"PASS clipped triangle/centroid, footprint, full/dry/partial, articulation, bounded panels and passive SOQA adapter\n";
}
