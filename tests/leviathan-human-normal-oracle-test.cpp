#include "../src/leviathan-human-normal-oracle.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static bool close(Vec a,Vec b,double eps=1e-10){return length(a-b)<eps;}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);Swim3D human;
    human.rigid.body.position={0,0,-6};
    HumanMesh triangle;
    triangle.vertices={{{0,-1,0},{0,0,1},0},{{1,-1,0},{0,0,1},0},{{0,1,0},{0,0,1},0}};
    triangle.indices={0,1,2};
    auto o=humanNormalOracle(triangle,human,area,{0,0,2});assert(o);
    // 3/4 m2 clipped triangle, +Z normal, centroid (7/18,-5/9,0).
    assert(close(o->facets.force,{0,0,-3}));
    assert(close(o->facets.torque,{5./3,7./6,0}));
    assert(std::abs(o->facets.dragPower-6)<1e-12);
    assert(close(o->facets.force,o->panels.force)&&close(o->facets.torque,o->panels.torque));
    auto lee=humanNormalOracle(triangle,human,area,{0,0,-2});assert(lee);
    assert(lee->facets.force==Vec{}&&lee->facets.torque==Vec{}&&lee->facets.dragPower==0);
    const auto mesh=johnProxy(human.dimensions);
    double maxForce=0,maxPower=0,maxTorque=0,maxParallel=0,meanForce=0;
    unsigned cases=0,zeroReference=0,missingPanel=0,missingConditioned=0;
    double conditionedForce=0,conditionedPower=0,conditionedTorque=0;
    for(int pose=0;pose<3;++pose){
        human.rigid.body.position={0,pose==2?0.:-2.,-6};
        human.rigid.orientation=pose==2?Orientation{std::sqrt(.5),0,0,std::sqrt(.5)}:Orientation{};
        human.joints[0].swing=pose==1?1.:0.;
        human.joints[1].swing=pose==1?.3:0.;
        for(int i=0;i<64;++i){
            // Deterministic equal-area sphere directions.
            double y=1.-2.*(i+.5)/64.,r=std::sqrt(1-y*y),a=2.39996322972865332*i;
            Vec u{r*std::cos(a),y,r*std::sin(a)};
            auto v=humanNormalOracle(mesh,human,area,u);assert(v);
            NormalWrenchFactor sum;
            for(const auto& b:v->bins){sum.force+=b.force;sum.torque+=b.torque;sum.dragPower+=b.dragPower;}
            assert(close(sum.force,v->facets.force)&&close(sum.torque,v->facets.torque));
            assert(std::abs(sum.dragPower-v->facets.dragPower)<1e-10);
            assert(v->facets.dragPower>=0&&v->panels.dragPower>=0);
            if(v->facets.dragPower<=1e-14||v->panels.dragPower<=1e-14){
                std::cout<<"ZERO_CASE pose="<<pose<<" direction="<<i<<" wet="<<v->geometry.wetArea
                         <<" facet_power="<<v->facets.dragPower<<" panel_power="<<v->panels.dragPower<<std::endl;
            }
            assert(std::abs(dot(v->facets.force,u)+v->facets.dragPower)<1e-10);
            assert(std::abs(dot(v->panels.force,u)+v->panels.dragPower)<1e-10);
            if(v->facets.dragPower<=1e-14){++zeroReference;continue;}
            if(v->panels.dragPower<=1e-14)++missingPanel;
            if(v->conditioned.dragPower<=1e-14)++missingConditioned;
            conditionedForce=std::max(conditionedForce,length(v->conditioned.force-v->facets.force)/length(v->facets.force));
            conditionedPower=std::max(conditionedPower,std::abs(v->conditioned.dragPower/v->facets.dragPower-1));
            conditionedTorque=std::max(conditionedTorque,length(v->conditioned.torque-v->facets.torque));
            assert(v->equivalentCount<=128);
            assert(std::abs(dot(v->conditioned.force,u)+v->conditioned.dragPower)<1e-10);
            const double error=length(v->panels.force-v->facets.force)/length(v->facets.force);
            maxForce=std::max(maxForce,error);meanForce+=error;
            maxPower=std::max(maxPower,std::abs(v->panels.dragPower/v->facets.dragPower-1));
            maxTorque=std::max(maxTorque,length(v->panels.torque-v->facets.torque));
            maxParallel=std::max(maxParallel,v->maxBinParallelMoment);
            ++cases;
        }
    }
    assert(cases+zeroReference==192&&cases>0&&std::isfinite(maxForce)&&std::isfinite(maxTorque));
    // A diagnostic gate: exact geometry does NOT establish exact nonlinear forces.
    assert(maxForce>1e-3&&maxParallel>1e-8&&missingPanel==7);
    assert(missingConditioned==0&&conditionedForce<1e-9&&conditionedPower<1e-9);
    auto a=humanNormalOracle(mesh,human,area,{1,2,3});auto b=humanNormalOracle(mesh,human,area,{2,4,6});
    assert(a&&b&&close(b->facets.force,a->facets.force*4)&&close(b->facets.torque,a->facets.torque*4));
    assert(std::abs(b->facets.dragPower-a->facets.dragPower*8)<1e-9);
    human.rigid.body.position.y=2;
    auto dry=humanNormalOracle(mesh,human,area,{1,2,3});assert(dry&&dry->facets.force==Vec{}&&dry->facets.torque==Vec{});
    std::cout<<std::setprecision(12)<<"NORMAL_ORACLE cases="<<cases<<" mean_force_relative_error="<<meanForce/cases
             <<" zero_reference_cases="<<zeroReference<<" missing_panel_cases="<<missingPanel
             <<" max_force_relative_error="<<maxForce<<" max_power_relative_error="<<maxPower
             <<" max_torque_factor_error="<<maxTorque<<" max_irreducible_bin_moment_factor="<<maxParallel
             <<" conditioned_force_relative_error="<<conditionedForce<<" conditioned_power_relative_error="<<conditionedPower
             <<" conditioned_torque_factor_error="<<conditionedTorque<<" conditioned_missing_cases="<<missingConditioned<<"\n";
    std::cout<<"PASS exact clipped facet force/torque, bin ledger, passive power identity, quadratic/cubic scaling, dry/lee controls\n";
}
