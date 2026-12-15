#pragma once
#include "leviathan-physics.hpp"
#include "leviathan-water-residency.hpp"
#include <cstdint>
#include <map>
#include <utility>

namespace leviathan {
// Owns one active cell-centred patch and a bounded set of dormant cells.
// This is residency, NOT time evolution of dormant water or a free surface.
// Each lattice cell is owned by exactly one of active/dormant/ambient.
// No silent eviction: exhaustion rejects the entire relocation.
class WaterPatchHistory {
public:
    using Key=std::array<std::int64_t,3>;
    struct Report {
        WaterPatchShift<Vec> patch{};
        std::size_t restored{},fresh{},dormant{};
        double ambientMass{},ambientEnergy{};
        Vec ambientMomentum{};
        bool accepted{};
    };
    explicit WaterPatchHistory(LocalWater water,std::size_t capacity)
        :active_(std::move(water)),expected_(active_.origin),h_(active_.cellSize),
         mass_(active_.cellMass),density_(active_.density),capacity_(capacity){}
    const LocalWater& field()const{return active_;}
    // Only velocities may be changed by the owning solver. Relocation checks
    // geometry/mass metadata to prevent accidental stale-coordinate ownership.
    LocalWater& field(){return active_;}
    std::size_t dormantCount()const{return dormant_.size();}
    const std::map<Key,Vec>& dormantCells()const{return dormant_;}
    const Key& latticeOrigin()const{return offset_;}
    template<class Ambient>
    Report shift(std::array<int,3> delta,Ambient&& ambient){
        constexpr int S=LocalWater::Side;
        if(active_.origin!=expected_||active_.cellSize!=h_||
           active_.cellMass!=mass_||active_.density!=density_||
           !std::isfinite(h_)||h_<=0||!std::isfinite(mass_)||mass_<=0||
           !std::isfinite(density_)||density_<=0)return {};
        Key target=offset_;
        Vec newOrigin=expected_;
        for(int a=0;a<3;++a){
            if(delta[a]<=-S||delta[a]>=S)return {};
            target[a]+=delta[a];
            // Keep integer coordinate arithmetic and world conversions bounded.
            if(target[a]<-1000000000LL||target[a]>1000000000LL)return {};
            newOrigin[a]+=double(delta[a])*h_;
        }
        auto inside=[](int x,int y,int z){return x>=0&&x<S&&y>=0&&y<S&&z>=0&&z<S;};
        auto key=[](Key origin,int x,int y,int z){return Key{origin[0]+x,origin[1]+y,origin[2]+z};};
        // Identify returning cells before reserving storage. Only genuinely
        // new coordinates increase the total number of owned cells.
        std::size_t incoming=0,returning=0;
        for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
            if(inside(x+delta[0],y+delta[1],z+delta[2]))continue;
            ++incoming;
            if(dormant_.contains(key(target,x,y,z)))++returning;
        }
        if(dormant_.size()>capacity_||incoming-returning>capacity_-dormant_.size())return {};
        auto cache=dormant_;
        auto candidate=active_;
        Report result;
        bool valid=true;
        result.patch=shiftWaterPatch(candidate,delta,[&](Vec p){
            int ijk[3]{};
            for(int a=0;a<3;++a){
                const double q=(p[a]-newOrigin[a])/h_-.5;
                if(!std::isfinite(q)||q<-.000001||q>double(S-1)+.000001){valid=false;return Vec{};}
                ijk[a]=int(std::round(q));
                if(std::abs(q-ijk[a])>1e-6){valid=false;return Vec{};}
            }
            auto k=key(target,ijk[0],ijk[1],ijk[2]);
            if(auto it=cache.find(k);it!=cache.end()){
                const Vec v=it->second;
                cache.erase(it);++result.restored;return v;
            }
            const Vec v=ambient(p);
            ++result.fresh;
            result.ambientMomentum+=v*mass_;
            result.ambientEnergy+=.5*mass_*dot(v,v);
            if(!finite(v)||!finite(result.ambientMomentum)||!std::isfinite(result.ambientEnergy))valid=false;
            return v;
        });
        if(!result.patch.accepted||!valid||result.restored!=returning||
           result.fresh!=incoming-returning)return {};
        for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
            if(inside(x-delta[0],y-delta[1],z-delta[2]))continue;
            auto [it,inserted]=cache.emplace(key(offset_,x,y,z),active_.velocity[LocalWater::index(x,y,z)]);
            (void)it;
            if(!inserted)return {};
        }
        result.ambientMass=mass_*double(result.fresh);
        if(!std::isfinite(result.ambientMass)||cache.size()>capacity_||
           cache.size()!=dormant_.size()+result.fresh)return {};
        // The ambient callback must be a pure sampling function; its external
        // side effects cannot be rolled back. Internal state is transactional.
        active_=candidate;dormant_.swap(cache);expected_=candidate.origin;offset_=target;
        result.dormant=dormant_.size();result.accepted=true;
        return result;
    }
private:
    LocalWater active_;
    Vec expected_;
    double h_,mass_,density_;
    std::size_t capacity_;
    Key offset_{};
    std::map<Key,Vec> dormant_;
};
}
