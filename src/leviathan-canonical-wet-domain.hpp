#pragma once
#include "vr-water-cells.hpp"
#include "leviathan-solid-water.hpp"
#include "leviathan-masked-transport.hpp"
#include "leviathan-face-coupling.hpp"

namespace leviathan {
// Deliberately closed, stationary, wholly-wet-cell reference. Mixed cells
// and the free surface are excluded under a rigid-lid approximation, NOT
// interpreted as real solid matter. The artificial outer shell prohibits
// periodic seam transport. No moving mask, open boundary, or cut-cell
// volume solver. Never reinitialize a populated field after a world edit.
class CanonicalWetDomain {
public:
    using Kind=scalevr::WaterCellKind;
    using Mask=MaskedTransport::Mask;
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    enum class Status {Invalid,NoWetSupport,GeometryChanged,Boundary,Pressure,Transport,Accounting,Accepted};
    struct GeometryReport {
        Status status=Status::Invalid;
        unsigned wet{},solid{},dry{},mixed{},unavailable{},shellWet{},admitted{};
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
    scalevr::WaterCellGeometry geometry_{};
    Mask excluded_{};
    Vec origin_{},offset_{};
    double cell_{},density_{},mass_{};
    scalevr::WetFootprint footprint_{};
    SolidWater pressure_;
    static bool shell(int i){
        const int x=i%S,y=i/S%S,z=i/(S*S);
        return x==0||x==S-1||y==0||y==S-1||z==0||z==S-1;
    }
    bool sameGrid(const LocalWater& w)const{
        return w.validMetadata()&&w.origin==origin_&&w.cellSize==cell_&&w.density==density_&&w.cellMass==mass_;
    }
    bool zeroConstrained(const LocalWater& w)const{
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)
            if(!MaskedTransport::freeFace(excluded_,i,a)&&w.velocity[i][a]!=0.)return false;
        return true;
    }
public:
    bool ready()const{return ready_;}
    const Mask& excluded()const{return excluded_;}
    MaskedTransport::Account account(const LocalWater& w)const{
        return MaskedTransport::account(w,excluded_,{});
    }
    // Initialization is from rest only. A failed setup never changes an
    // existing domain or the caller's water. Missing geometry is not dry.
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
        Mask mask{};
        for(int i=0;i<N;++i){
            const bool wet=g.cells[i]==Kind::Wet;
            if(wet&&shell(i))++out.shellWet;
            mask[i]=!wet||shell(i);
            if(!mask[i])++out.admitted;
        }
        for(int i=0;i<N;++i)for(int a=0;a<3;++a)
            if(MaskedTransport::freeFace(mask,i,a))++out.freeFaces[a];
        out.admittedVolume=out.admitted*water.cellSize*water.cellSize*water.cellSize;
        if(!std::isfinite(out.admittedVolume)||out.admittedVolume<=0||
           std::any_of(out.freeFaces.begin(),out.freeFaces.end(),[](unsigned n){return n==0;})){
            out.status=Status::NoWetSupport;return out;
        }
        SolidWater pressure;
        if(!pressure.setStaticMask(mask))return out;
        geometry_=g;excluded_=mask;origin_=water.origin;offset_=worldOffset;cell_=water.cellSize;
        density_=water.density;mass_=water.cellMass;footprint_=footprint;pressure_=pressure;ready_=true;
        out.status=Status::Accepted;return out;
    }
    // Caller stages bodies and world ownership separately; this function
    // commits only the supplied water trial after both pressure solves and
    // transport. No callback/tick/pose ownership. Reclassify the actual
    // canonical world each time; future generation caches need W02 review.
    Report advance(const scalevr::LabWorld& world,LocalWater& water,double dt=Step,
                   double nu=0.,int pressureLimit=192,int graphLimit=192,double tolerance=1e-8)const{
        Report out;
        if(!ready_||!sameGrid(water)||!WaterFlow::valid(water)||
           !std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(nu)||nu<0||
           pressureLimit<1||pressureLimit>256||graphLimit<1||graphLimit>256||
           !std::isfinite(tolerance)||tolerance<=0)return out;
        const auto g=scalevr::classifyWaterCells(world,footprint_,water,offset_);
        if(!g.valid||g.cells!=geometry_.cells){out.status=Status::GeometryChanged;return out;}
        if(!zeroConstrained(water)){out.status=Status::Boundary;return out;}
        auto w=water;
        const auto start=account(w);out.energyBefore=start.energy;
        auto stage=[&](SolidWater::Report& p){
            const auto before=account(w);
            p=pressure_.project(w,pressureLimit,tolerance*.5);
            if(!p.accepted||p.after>tolerance||p.wallError!=0||!zeroConstrained(w)||!WaterFlow::valid(w))return false;
            const auto after=account(w);
            const double scale=std::sqrt(2*before.energy)*std::sqrt(before.mass);
            if(!std::isfinite(scale)||!std::isfinite(after.energy)||
               after.energy>before.energy+1e-10*std::max(1.,before.energy)||
               length(after.momentum-before.momentum-p.wallImpulse)>1e-10*std::max(1.,scale))return false;
            out.wallImpulse+=p.wallImpulse;out.pressureLoss+=before.energy-after.energy;return true;
        };
        if(!stage(out.before)){out.status=Status::Pressure;return out;}
        out.transport=MaskedTransport::advance(w,excluded_,{},dt,nu,16,graphLimit,tolerance);
        if(!out.transport.accepted||!zeroConstrained(w)){out.status=Status::Transport;return out;}
        out.transportLoss=out.transport.relativeEnergyBefore-out.transport.relativeEnergyAfter;
        if(!stage(out.after)){out.status=Status::Pressure;return out;}
        const auto end=account(w);out.energyAfter=end.energy;
        out.momentumResidual=end.momentum-start.momentum-out.wallImpulse;
        const double scale=std::sqrt(2*start.energy)*std::sqrt(start.mass);
        if(!finite(out.momentumResidual)||!std::isfinite(scale)||!std::isfinite(out.energyAfter)||
           length(out.momentumResidual)>1e-9*std::max(1.,scale)||
           end.energy>start.energy+1e-9*std::max(1.,start.energy)){
            out.status=Status::Accounting;return out;
        }
        water=w;out.advancedSeconds=dt;out.status=Status::Accepted;return out;
    }
};
}
