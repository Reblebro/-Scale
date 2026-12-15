#include "../src/leviathan-hull-interest.hpp"
#include "../src/leviathan-water-residency.hpp"
#include "../src/leviathan-sub-contact.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
static Vec affine(Vec p){return {.02*p.z,.01*p.x,-.03*p.x};}
static void fill(LocalWater& w){
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        w.velocity[LocalWater::index(x,y,z)]=affine(w.origin+Vec{x+.5,y+.5,z+.5}*w.cellSize);
}
// Actual verified W11 sphere-plane contact: the COM approaches an
// anchored wall, reverses, and finishes behind its intermediate maximum.
// A center-only endpoint envelope is insufficient even at a fixed dt.
static void reboundSupport(){
    PilotedSub hull;LocalWater water;
    hull.rigid.body.position={8.,-12.,0};
    hull.rigid.body.velocity={400.,0,0};
    hull.rigid.body.drag=0.;
    const auto start=hull;
    const double radius=length(hull.halfExtent);
    // At default patch's right sample edge x=11; set the wall beyond it
    // so the accepted path needs a positive water shift.
    const double impactCenter=9.6;
    HullContactReport report;
    assert(stepHullPlane(hull,water,{},{{-1,0,0},-(impactCenter+radius),0.,1.},report));
    assert(report.hit&&report.contact.accepted);
    const Vec impact=start.rigid.body.position+start.rigid.body.velocity*report.impactTime;
    const std::array<Vec,3> path{start.rigid.body.position,impact,hull.rigid.body.position};
    const auto endpoints=hullWaterInterest(start,path.back());
    const auto full=hullWaterPathInterest(start,path);
    assert(endpoints&&full);
    assert(full->hi.x>endpoints->hi.x+1.);
    const Vec farPoint=impact+Vec{radius,0,0};
    assert(farPoint.x>endpoints->hi.x&&farPoint.x<=full->hi.x+1e-12);
    const auto p=planWaterInterest(water,std::span<const WaterInterestBounds>(&*full,1));
    assert(p.status==WaterInterestStatus::Shift);
    assert(shiftWaterPatch(water,p.cells,[](Vec){return Vec{};}).accepted);
    assert(hullInterestCovered(water,*full)&&water.sample(farPoint));
    std::array<Vec,3> invalid=path;invalid[1].x=std::numeric_limits<double>::quiet_NaN();
    assert(!hullWaterPathInterest(start,invalid));
    invalid=path;invalid[0].x+=1.;
    assert(!hullWaterPathInterest(start,invalid));
    std::array<Vec,1026> tooMany{};
    assert(!sweptShapeWaterInterest(tooMany,radius));
    assert(!sweptShapeWaterInterest(path,std::numeric_limits<double>::infinity()));
    std::cout<<"PASS actual rebound intermediate COM envelope, endpoint omission m="<<full->hi.x-endpoints->hi.x<<"\n";
}
int main(){
    reboundSupport();
    PilotedSub hull;LocalWater field;
    hull.rigid.body.position={10.5,-12,0};
    const Vec end={11.,-12.1,.2};
    const auto bounds=hullWaterInterest(hull,end,.1);
    assert(bounds&&!hullInterestCovered(field,*bounds));
    fill(field);
    const auto p0=field.momentum();const auto e0=field.kineticEnergy();
    const Vec retainedPoint={9.,-12,0};
    const auto retained=field.sample(retainedPoint);assert(retained);
    auto trial=hull;auto originalField=field;
    const PilotCommand command{.5,.5,.5,.1,.1,.1};
    const auto withoutShift=trial.actuate(originalField,command);
    assert(withoutShift.wetThrusters<8);
    const auto plan=planWaterInterest(field,std::span<const WaterInterestBounds>(&*bounds,1));
    assert(plan.status==WaterInterestStatus::Shift&&plan.cells[0]>0);
    const auto shift=shiftWaterPatch(field,plan.cells,affine);
    assert(shift.accepted&&shift.entered==shift.exited&&shift.massIn==shift.massOut);
    assert(hullInterestCovered(field,*bounds));
    assert(planWaterInterest(field,std::span<const WaterInterestBounds>(&*bounds,1)).status==WaterInterestStatus::Ready);
    auto after=field.sample(retainedPoint);assert(after);
    const double interpolationError=length(retained->velocity-after->velocity);
    const double momentumResidual=length(field.momentum()-p0-shift.momentumIn+shift.momentumOut);
    const double energyResidual=std::abs(field.kineticEnergy()-e0-shift.energyIn+shift.energyOut);
    assert(interpolationError<1e-12&&momentumResidual<1e-7&&energyResidual<1e-7);
    // All actual force stations remain sampleable through a range of
    // hull orientations and both explicit COM endpoints after relocation.
    unsigned checked=0;
    for(int i=0;i<72;++i){
        auto actor=hull;const auto angle=i*2*Pi/72;
        actor.rigid.orientation={std::sin(angle/2)/std::sqrt(3.),std::sin(angle/2)/std::sqrt(3.),std::sin(angle/2)/std::sqrt(3.),std::cos(angle/2)};
        for(Vec center:{hull.rigid.body.position,end}){
            actor.rigid.body.position=center;
            const Vec h=actor.halfExtent;
            for(unsigned j=0;j<8;++j){
                Vec corner{j&1?h.x:-h.x,j&2?h.y:-h.y,j&4?h.z:-h.z};
                const Vec p=center+scalevr::rotate(actor.rigid.orientation,corner);
                for(int a=0;a<3;++a)assert(p[a]>=bounds->lo[a]&&p[a]<=bounds->hi[a]);
                assert(field.sample(p));++checked;
            }
            auto water=field;
            const auto report=actor.actuate(water,command);
            // Rotated vertical motors are all physically below the surface.
            assert(report.wetThrusters==8);
        }
    }
    assert(hull.rigid.body.position==Vec(10.5,-12,0));
    auto huge=hullWaterInterest(hull,{200,-12,0});assert(huge);
    assert(planWaterInterest(field,std::span<const WaterInterestBounds>(&*huge,1)).status==WaterInterestStatus::TooLarge);
    assert(!hullWaterInterest(hull,end,-1));
    assert(!hullWaterInterest(hull,{std::numeric_limits<double>::infinity(),0,0}));
    std::cout<<"PASS hull support geometry, lost station prevention, existing planner and relocation, interpolation and flux ledger\n";
    std::cout<<"motors before shift "<<withoutShift.wetThrusters<<"/8, after shift 8/8; "<<checked
       <<" corner checks; interpolation error "<<interpolationError
       <<" m/s, momentum residual "<<momentumResidual<<" N*s, energy residual "<<energyResidual<<" J\n";
}
