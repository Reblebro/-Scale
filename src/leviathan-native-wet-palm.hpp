#pragma once
#include "vr-water-cut-geometry.hpp"
#include "leviathan-canonical-wet-domain.hpp"
#include <cstdint>

namespace leviathan {
// Native tracked-swimmer admission over the SAME LocalWater field used by
// the player. W02 supplies exact cut volumes/traces, W03 the authoritative
// whole-wet mask, W07 the transaction, W10 the face sampler and pressure.
// Partial cells remain excluded: no fictitious full-cell mass is assigned.
class NativeWetPalmField {
public:
    enum class Status {Uninitialized,Ready,InvalidGeometry,MaskMismatch,NoWetSupport,
                       GridChanged,GeometryChanged};
    struct Report {
        Status status=Status::Uninitialized;
        unsigned wholeWet{},partial{},freeFacesX{},freeFacesY{},freeFacesZ{},samplePoints{};
        double admittedVolume{};
    };
private:
    CanonicalWetDomain domain_{};
    FaceMask blocked_{};
    bool attempted_{},ready_{},invalidated_{};
    const scalevr::LabWorld* world_{};
    std::uint64_t saveGeneration_{},loadGeneration_{};
    scalevr::WetFootprint footprint_{};
    Vec offset_{},origin_{};
    double cellSize_{},density_{},cellMass_{};
    Report last_{};
    static bool same(const scalevr::WetFootprint& a,const scalevr::WetFootprint& b){
        return a.minX==b.minX&&a.maxX==b.maxX&&a.minZ==b.minZ&&
               a.maxZ==b.maxZ&&a.surface==b.surface;
    }
    static bool wholeWet(const scalevr::WetMeasure& q,double h){
        const double v=h*h*h,a=h*h;
        if(!q.valid||std::abs(q.volume-v)>1e-10*std::max(1.,v))return false;
        for(double face:q.face)if(std::abs(face-a)>1e-10*std::max(1.,a))return false;
        return true;
    }
    Report inspect(const scalevr::LabWorld& world,const scalevr::WetFootprint& wet,
                   const LocalWater& water,Vec offset)const{
        Report out;out.status=Status::InvalidGeometry;
        const auto cut=scalevr::measureWetGrid(world,wet,water,offset);
        const auto canonical=terrainWaterMask(world,wet,water,offset);
        if(!cut.valid||!canonical)return out;
        FaceMask derived{};
        const double h=water.cellSize;
        for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int i=LocalWater::index(x,y,z);
                const bool shell=x==0||y==0||z==0||x==LocalWater::Side-1||
                                 y==LocalWater::Side-1||z==LocalWater::Side-1;
                const bool full=wholeWet(cut.cells[i],h);
                derived[i]=shell||!full;
                if(full)++out.wholeWet;
                else if(cut.cells[i].volume>1e-12)++out.partial;
                out.admittedVolume+=cut.cells[i].volume;
            }
        if(derived!=canonical->solid){out.status=Status::MaskMismatch;return out;}
        if(ready_&&derived!=domain_.excluded()){out.status=Status::GeometryChanged;return out;}
        for(int i=0;i<LocalWater::Count;++i){
            if(MaskedTransport::freeFace(derived,i,0))++out.freeFacesX;
            if(MaskedTransport::freeFace(derived,i,1))++out.freeFacesY;
            if(MaskedTransport::freeFace(derived,i,2))++out.freeFacesZ;
        }
        for(int z=1;z<LocalWater::Side-1;++z)
            for(int y=1;y<LocalWater::Side-1;++y)
                for(int x=1;x<LocalWater::Side-1;++x){
                    const Vec p=water.origin+Vec{x+.5,y+.5,z+.5}*h;
                    if(FaceCoupling::sample(water,p,derived))++out.samplePoints;
                }
        out.status=(out.freeFacesX&&out.freeFacesY&&out.freeFacesZ&&out.samplePoints)
            ?Status::Ready:Status::NoWetSupport;
        return out;
    }
public:
    bool ready()const{return ready_&&!invalidated_;}
    bool invalidated()const{return invalidated_;}
    const FaceMask& mask()const{return ready()?domain_.excluded():blocked_;}
    const Report& report()const{return last_;}
    void reset(){
        domain_=CanonicalWetDomain{};blocked_.fill(true);
        attempted_=ready_=invalidated_=false;last_={};world_=nullptr;
        saveGeneration_=loadGeneration_=0;cellSize_=density_=cellMass_=0.;
        origin_={};offset_={};footprint_={};
    }
    Report prepare(const scalevr::LabWorld& world,const scalevr::WetFootprint& wet,
                   const LocalWater& water,Vec offset){
        if(invalidated_){last_.status=Status::GeometryChanged;return last_;}
        if(ready_){
            if(world_!=&world||!same(wet,footprint_)||offset!=offset_||water.origin!=origin_||
               water.cellSize!=cellSize_||water.density!=density_||water.cellMass!=cellMass_){
                invalidated_=true;ready_=false;last_.status=Status::GridChanged;return last_;
            }
            if(world.saveGeneration==saveGeneration_&&world.loadGeneration==loadGeneration_)
                return last_;
            last_=inspect(world,wet,water,offset);
            if(last_.status!=Status::Ready){invalidated_=true;ready_=false;last_.status=Status::GeometryChanged;return last_;}
            saveGeneration_=world.saveGeneration;loadGeneration_=world.loadGeneration;
            return last_;
        }
        if(attempted_&&world_==&world&&world.saveGeneration==saveGeneration_&&world.loadGeneration==loadGeneration_)
            return last_;
        attempted_=true;world_=&world;blocked_.fill(true);
        last_=inspect(world,wet,water,offset);
        if(last_.status!=Status::Ready){
            saveGeneration_=world.saveGeneration;loadGeneration_=world.loadGeneration;
            return last_;
        }
        const auto admitted=domain_.initialize(world,wet,water,offset);
        if(admitted.status!=CanonicalWetDomain::Status::Accepted||
           domain_.excluded()!=terrainWaterMask(world,wet,water,offset)->solid){
            domain_=CanonicalWetDomain{};last_.status=Status::NoWetSupport;return last_;
        }
        footprint_=wet;offset_=offset;origin_=water.origin;
        cellSize_=water.cellSize;density_=water.density;cellMass_=water.cellMass;
        saveGeneration_=world.saveGeneration;loadGeneration_=world.loadGeneration;
        ready_=true;last_.status=Status::Ready;return last_;
    }
    bool admitSweep(const scalevr::LabWorld& world,Vec from,Vec to,
                    const LocalWater& water)const{
        if(!ready()||!finite(from)||!finite(to))return false;
        const double distance=length(to-from);
        if(!std::isfinite(distance)||distance>.25)return false;
        constexpr double radius=.05,spacing=.025;
        const unsigned steps=std::max(1u,static_cast<unsigned>(std::ceil(distance/spacing)));
        if(steps>32)return false;
        for(unsigned i=0;i<=steps;++i){
            const Vec p=from+(to-from)*(double(i)/steps);
            const Box palm{p-Vec{radius,radius,radius},p+Vec{radius,radius,radius}};
            const auto wet=scalevr::measureWetBox(world,footprint_,palm);
            if(!wet.valid||wet.volume<=1e-12)return false;
            if(!FaceCoupling::sample(water,p-offset_,domain_.excluded()))return false;
        }
        return true;
    }
    MaskedTransport::Account domainAccount(const LocalWater& water)const{return domain_.account(water);}
    CanonicalWetDomain::Report advance(const scalevr::LabWorld& world,LocalWater& water)const{
        if(!ready())return {};
        return domain_.advance(world,water,Step,1.05e-6);
    }
};
}
