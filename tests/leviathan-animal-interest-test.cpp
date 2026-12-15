#include "../src/leviathan-animal-interest.hpp"
#include "../src/leviathan-face-handoff.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static bool inside(Vec p,const WaterInterestBounds& b){
    for(int i=0;i<3;++i)if(p[i]<b.lo[i]-1e-10||p[i]>b.hi[i]+1e-10)return false;
    return true;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
      a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
int main(){
    unsigned points=0;
    for(auto species:{ReefFish,Leviathan}){
        DynamicTail a(species,{0,-40,0});
        // Rebound path deliberately includes a vertex outside the endpoint span.
        const std::array<Vec,3> torso{a.torso.body.position,a.torso.body.position+Vec{3,0,2},a.torso.body.position+Vec{1,0,1}};
        const std::array<Vec,3> tail{a.tail.body.position,a.tail.body.position+Vec{2,0,3},a.tail.body.position+Vec{1,0,1}};
        auto bound=animalWaterInterest(a,torso,tail,.25,.125);assert(bound);
        for(int segment=0;segment<2;++segment){
            const auto& path=segment?tail:torso;
            const auto& body=segment?a.tail:a.torso;
            const double axis=(segment?a.tailLength:species.length-a.tailLength)*.5;
            const double minor=std::sqrt(3*body.body.volume/(4*Pi*axis));
            for(Vec center:path)for(int k=0;k<24;++k){
                const double t=k*Pi/12;
                const Vec n=unit({std::cos(t),.7,std::sin(t)});
                const Orientation q{n.x*std::sin(t/2),n.y*std::sin(t/2),n.z*std::sin(t/2),std::cos(t/2)};
                for(int u=0;u<=8;++u)for(int v=0;v<16;++v){
                    const double theta=u*Pi/8,phi=v*Pi/8;
                    Vec p{minor*std::sin(theta)*std::cos(phi),minor*std::sin(theta)*std::sin(phi),axis*std::cos(theta)};
                    assert(inside(center+scalevr::rotate(q,p),*bound));
                    ++points;
                }
            }
        }
    }
    LocalWater water(10.,{-60,-110,-60});WaterFlow flow;
    water.velocity.fill({.1,0,0});
    DynamicTail animal(Leviathan,{0,-40,37});
    const auto initial=animal;
    const auto center=animal.center();
    assert(water.sample(center));
    auto centerOnly=planWaterInterest(water,std::array{WaterInterestBounds{center,center}});
    assert(centerOnly.status==WaterInterestStatus::Ready);
    auto b=animalWaterInterest(animal,{},{});assert(b);
    assert(!animalInterestCovered(water,*b));
    auto plan=planWaterInterest(water,std::array{*b});
    assert(plan.status==WaterInterestStatus::Shift);
    // Actual distal fin is initially outside the legacy sampling interval.
    const Vec fin=animal.tail.body.position+Vec{0,0,animal.tailLength*.5};
    assert(!water.sample(fin));
    const auto before=water;const auto oldFlow=flow;
    auto bad=FaceHandoff::shift(water,flow,plan.cells,[](Vec,int)->std::optional<double>{return {};});
    assert(!bad.accepted&&water.origin==before.origin&&water.velocity==before.velocity);
    assert(flow.pressureImpulse==oldFlow.pressureImpulse);
    assert(same(animal.torso,initial.torso)&&same(animal.tail,initial.tail));
    auto shift=FaceHandoff::shift(water,flow,plan.cells,[](Vec,int component)->std::optional<double>{return component==0?.1:0.;});
    assert(shift.accepted&&animalInterestCovered(water,*b)&&water.sample(fin));
    assert(length(water.sample(fin)->velocity-Vec{.1,0,0})<1e-12);
    assert(same(animal.torso,initial.torso)&&same(animal.tail,initial.tail));
    const auto invalid=animalWaterInterest(animal,{}, {},-1.);
    assert(!invalid);
    auto huge=animalWaterInterest(animal,{}, {},1000.);assert(huge);
    assert(planWaterInterest(water,std::array{*huge}).status==WaterInterestStatus::TooLarge);
    // Validate actual force sampling and one accepted anatomical tick after relocation.
    const auto tick=animal.step(water,{1,0});assert(tick.accepted);
    std::cout<<std::setprecision(12)<<"W8_INTEREST surface_points="<<points<<" shift="<<plan.cells[0]<<","<<plan.cells[1]<<","<<plan.cells[2]
       <<" retained="<<shift.retained<<" entered="<<shift.entered<<" momentum_residual_Ns="<<length(shift.momentumResidual)
       <<" energy_residual_J="<<shift.energyResidual<<" divergence_per_s="<<shift.projection.after
       <<" fin_sample_restored=1 rejected_handoff_unchanged=1 actual_tick_accepted=1\n";
}
