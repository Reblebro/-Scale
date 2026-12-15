#pragma once
#include "vr-water-cells.hpp"
#include "leviathan-terrain-water-mask.hpp"
#include "leviathan-stationary-water.hpp"

namespace leviathan {
// Transaction adapter over W03 geometry and W10 stationary field advance.
// Only wholly wet, stationary interior cells are admitted; the artificial
// lid and shell are not real terrain. No new mask or pressure algorithm,
// no dynamic remap, actor advancement, or clock ownership.
class CanonicalWetDomain {
public:
    using Kind=scalevr::WaterCellKind;
    using Mask=MaskedTransport::Mask;
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    enum class Status {Invalid,NoWetSupport,GeometryChanged,Boundary,Pressure,Transport,Accounting,Accepted};
    struct GeometryReport {
        Status status=Status::Invalid;
        unsigned wet{},solid{},dry{},mixed{},unavailable{},shellWet{},admitted{},interiorWetExcluded{};
        std::array<unsigned,3> freeFaces{};
        double admittedVolume{};
    };
    struct Report {
        Status status=Status::Invalid;
        SolidWater::Report before{},after{};
        MaskedTransport::Report transport{};
        Vec wallImpulse{},momentumResidual{};
        double energyBefore{},energyAfter{},pressureLoss{},transportLoss{},advancedSeconds{};
    };
private:
    bool ready_{};
    TerrainWaterMask admitted_{};
    scalevr::WetFootprint footprint_{};
    // World mutation epochs let a fixed domain avoid rebuilding its full
    // terrain mask every 120Hz tick. Any authoritative edit/load forces a
    // fresh mask comparison before the next field commit.
    mutable std::uint64_t saveGeneration_{},loadGeneration_{};
    Vec waterOrigin_{};
    double waterCellSize_{},waterDensity_{},waterCellMass_{};
    SolidWater pressure_;
    static bool shell(int i){
        const int x=i%S,y=i/S%S,z=i/(S*S);
        return x==0||x==S-1||y==0||y==S-1||z==0||z==S-1;
    }
    bool zeroConstrained(const LocalWater& w)const{
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)
            if(!MaskedTransport::freeFace(admitted_.solid,i,a)&&w.velocity[i][a]!=0.)return false;
        return true;
    }
public:
    bool ready()const{return ready_;}
    const Mask& excluded()const{return admitted_.solid;}
    MaskedTransport::Account account(const LocalWater& w)const{
        return MaskedTransport::account(w,admitted_.solid,{});
    }
    // Authoritative world generations invalidate the fixed mask. Unchanged
    // epochs avoid a full 27^3 terrain reclassification on every 120Hz tick.
    bool geometryCurrent(const scalevr::LabWorld& world,const LocalWater& water)const{
        if(!ready_||!WaterFlow::valid(water)||water.origin!=waterOrigin_||
           water.cellSize!=waterCellSize_||water.density!=waterDensity_||water.cellMass!=waterCellMass_)return false;
        if(world.saveGeneration==saveGeneration_&&world.loadGeneration==loadGeneration_)return true;
        const auto mask=terrainWaterMask(world,footprint_,water,admitted_.waterToWorld);
        if(!mask||!terrainMaskUnchanged(admitted_,*mask))return false;
        saveGeneration_=world.saveGeneration;loadGeneration_=world.loadGeneration;return true;
    }
    // Do not silently initialize an already populated field or overwrite an
    // accepted domain. W02 supplies separate counts; W03 owns admission.
    GeometryReport initialize(const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
                              const LocalWater& water,Vec worldOffset={}){
        GeometryReport out;
        if(ready_||!WaterFlow::valid(water)||
           !std::all_of(water.velocity.begin(),water.velocity.end(),[](Vec v){return v==Vec{};}))return out;
        const auto g=scalevr::classifyWaterCells(world,footprint,water,worldOffset);
        if(!g.valid)return out;
        out.wet=g.count(Kind::Wet);out.solid=g.count(Kind::Solid);out.dry=g.count(Kind::Dry);
        out.mixed=g.count(Kind::Mixed);out.unavailable=g.count(Kind::Unavailable);
        if(out.unavailable)return out;
        const auto mask=terrainWaterMask(world,footprint,water,worldOffset);
        if(!mask)return out;
        for(int i=0;i<N;++i){
            if(g.cells[i]==Kind::Wet&&shell(i))++out.shellWet;
            if(!mask->solid[i]&&(shell(i)||g.cells[i]!=Kind::Wet))return out;
        }
        out.admitted=mask->fluid;
        if(out.admitted+out.shellWet>out.wet)return out;
        out.interiorWetExcluded=out.wet-out.shellWet-out.admitted;
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)
            if(MaskedTransport::freeFace(mask->solid,i,a))++out.freeFaces[a];
        out.admittedVolume=mask->admittedVolume;
        SolidWater pressure;
        if(!std::isfinite(out.admittedVolume)||out.admittedVolume<=0||
           std::any_of(out.freeFaces.begin(),out.freeFaces.end(),[](unsigned n){return n==0;})||
           !pressure.setStationaryMask(mask->solid)){
            out.status=Status::NoWetSupport;return out;
        }
        admitted_=*mask;footprint_=footprint;pressure_=pressure;
        waterOrigin_=water.origin;waterCellSize_=water.cellSize;waterDensity_=water.density;waterCellMass_=water.cellMass;
        saveGeneration_=world.saveGeneration;loadGeneration_=world.loadGeneration;ready_=true;
        out.status=Status::Accepted;return out;
    }
    // The caller must keep body/clock/region state on the same outer trial.
    // W03 recomputes exact current occupancy rather than trusting a stale
    // save generation; the W10 update is invoked only if that mask matches.
    Report advance(const scalevr::LabWorld& world,LocalWater& water,double dt=Step,
                   double nu=0.,int pressureLimit=192,int graphLimit=192,double tolerance=1e-8)const{
        Report out;
        if(!ready_||!WaterFlow::valid(water)||!std::isfinite(dt)||dt<=0||dt>Step||
           !std::isfinite(nu)||nu<0||pressureLimit<1||pressureLimit>256||graphLimit<1||
           graphLimit>256||!std::isfinite(tolerance)||tolerance<=0)return out;
        if(!geometryCurrent(world,water)){out.status=Status::GeometryChanged;return out;}
        if(!zeroConstrained(water)){out.status=Status::Boundary;return out;}
        auto w=water;
        const auto step=advanceStationaryWater(pressure_,w,dt,nu,pressureLimit,graphLimit,16,tolerance);
        out.before=step.initial.projection;out.after=step.final.projection;out.transport=step.transport;
        if(!step.accepted){
            out.status=!step.initial.accepted?Status::Pressure:
                       !step.transport.accepted?Status::Transport:
                       !step.final.accepted?Status::Pressure:Status::Accounting;
            return out;
        }
        // W10's anchor impulse is on terrain; negate for the water ledger.
        // It is measured momentum exchange, not independent face traction.
        out.wallImpulse=step.anchorImpulse*(-1.);
        out.momentumResidual=step.momentumResidual;
        out.energyBefore=step.energyBefore;out.energyAfter=step.energyAfter;
        out.pressureLoss=step.initial.energyBefore-step.initial.energyAfter+
                         step.final.energyBefore-step.final.energyAfter;
        out.transportLoss=step.transport.relativeEnergyBefore-step.transport.relativeEnergyAfter;
        if(!zeroConstrained(w)||!std::isfinite(out.pressureLoss)||!std::isfinite(out.transportLoss)){
            out.status=Status::Accounting;return out;
        }
        water=w;out.advancedSeconds=dt;out.status=Status::Accepted;return out;
    }
};
}
