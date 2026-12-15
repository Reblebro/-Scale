#pragma once
#include "world.hpp"
#include "leviathan-swim3d.hpp"
#include <set>
#include <stdexcept>

namespace leviathan::structure {
// SI estimates for the existing terrain IDs, NOT measured game materials.
// Strength is illustrative uniaxial compressive strength, not a fracture law.
// No material/loot IDs or existing inventory units are changed.
struct MaterialLaw {double density,friction,restitution,compressionPa;};
inline std::optional<MaterialLaw> materialLaw(int id){
    switch(id){
        case Grass: case Dirt:return MaterialLaw{1600,.65,.05,1e5};
        case Stone: case CampTile:return MaterialLaw{2600,.65,.10,5e7};
        case CopperOre:return MaterialLaw{3200,.65,.10,3e7};
        case IronOre: case Lodestone:return MaterialLaw{4000,.65,.10,4e7};
        case Coal:return MaterialLaw{1350,.60,.10,1e7};
        case Timber:return MaterialLaw{550,.50,.20,2e7};
        case Leaves:return MaterialLaw{100,.45,.05,1e4};
        case Clay:return MaterialLaw{1700,.60,.05,2e5};
        case Sand:return MaterialLaw{1600,.60,.02,5e4};
        case Quartz:return MaterialLaw{2650,.65,.10,5e7};
        case Water:return MaterialLaw{SeaDensity,0,0,0};
        case Bedrock:return MaterialLaw{2700,.75,.05,1e8};
        default:return {};
    }
}
inline double cubicMetres(MatterVolume amount){
    if(amount<0 || amount>FullVolume)throw std::invalid_argument("root volume");
    return double(amount)/double(FullVolume);
}
inline bool movableMaterial(int id){
    return id>=Grass && id<=Quartz && id!=CampTile;
}
inline bool fullCube(const World& w,Cell p,int id){
    const auto s=w.sample(0,p);
    return s.id==id && s.amount==FullVolume && !w.partition(0,p).divided &&
           !w.leafRoof({p,0,id}) && !w.shapedPiece({p,0,id});
}
inline bool authoredCube(const World& w,Cell p,int id){
    return movableMaterial(id) && w.playerOwned(0,p) &&
           w.architectural({p,0,id}) && fullCube(w,p,id);
}
inline constexpr std::size_t MaxCells=4096, MaxFragments=64;
enum class State {Supported,Unsupported,Deferred};
struct Component {
    std::vector<Cell> cells;
    double massKg{},weightN{};
    // A single vertical stack on a declared support has a 1 m² footprint.
    // No general stress solution, bending or tensile failure is implied.
    std::optional<double> baseCompressionPa;
    State state=State::Deferred;
};
struct Analysis {
    std::uint64_t revision{};
    bool ready=false;
    std::vector<Component> components;
};
inline bool bounded(Bounds r,const World& w){
    const auto x=std::int64_t(r.hi.x)-r.lo.x,y=std::int64_t(r.hi.y)-r.lo.y,z=std::int64_t(r.hi.z)-r.lo.z;
    return x>0 && y>0 && z>0 && x<=64 && y<=64 && z<=64 && x*y*z<=std::int64_t(MaxCells) &&
        r.lo.x>=-2048 && r.hi.x<=2048 && r.lo.z>=-2048 && r.hi.z<=2048 &&
        r.lo.y>=1 && r.hi.y<=w.heightLimit();
}
// Caller supplies collision/occupancy readiness for the *whole* region,
// (not just terrain/render column readiness). Every component touching the region edge or
// unknown/mixed solid contact is deferred unless already anchored.
// Only explicit, independently verified static full-cube anchors carry load.
// This is a connectivity/weight approximation, not a stress or soil solver.
template<class Ready>
Analysis inspect(const World& w,Bounds r,const std::set<Cell>& anchors,Ready&& ready){
    Analysis result;result.revision=w.revision();
    if(!bounded(r,w) || anchors.size()>MaxCells)return result;
    // Physics residency can vary vertically even when a terrain column
    // is loaded. Preflight every cell before sampling any occupancy.
    // At most MaxCells calls; column-only providers may cache their lookup.
    for(int z=r.lo.z;z<r.hi.z;++z)for(int y=r.lo.y;y<r.hi.y;++y)for(int x=r.lo.x;x<r.hi.x;++x)
        if(!ready(Cell{x,y,z}))return result;
    std::map<Cell,int> nodes;
    for(int z=r.lo.z;z<r.hi.z;++z)for(int y=r.lo.y;y<r.hi.y;++y)for(int x=r.lo.x;x<r.hi.x;++x){
        const Cell p{x,y,z};const auto s=w.sample(0,p);
        if(!anchors.contains(p) && authoredCube(w,p,s.id))nodes.emplace(p,s.id);
    }
    std::set<Cell> visited;
    for(const auto& [start,id]:nodes){
        (void)id;
        if(!visited.insert(start).second)continue;
        Component c;c.cells.push_back(start);
        bool anchored=false,uncertain=false,column=true;
        int anchorFaces=0;Cell anchorCell{},bottom=start;
        for(std::size_t i=0;i<c.cells.size();++i){
            const Cell p=c.cells[i];
            c.massKg+=materialLaw(nodes.at(p))->density;
            column&=p.x==start.x && p.z==start.z;
            if(p.y<bottom.y)bottom=p;
            for(const auto direction:Sides){
                const auto n=p+direction;
                if(!r.contains(n)){uncertain=true;continue;}
                if(nodes.contains(n)){
                    if(visited.insert(n).second)c.cells.push_back(n);
                    continue;
                }
                const auto s=w.sample(0,n);
                if(anchors.contains(n) && s.solid() && fullCube(w,n,s.id)){
                    anchored=true;++anchorFaces;anchorCell=n;
                }else if(s.amount && (s.id!=Water || w.partition(0,n).divided))uncertain=true;
            }
        }
        c.weightN=c.massKg*Gravity;
        c.state=anchored?State::Supported:uncertain?State::Deferred:State::Unsupported;
        if(column && !uncertain && anchorFaces==1 && anchorCell==bottom+Cell{0,-1,0})
            c.baseCompressionPa=c.weightN; // 1 square metre
        std::sort(c.cells.begin(),c.cells.end());
        result.components.push_back(std::move(c));
    }
    result.ready=true;return result;
}
struct Fragment {
    Cell source;
    int material;
    MatterVolume matter=FullVolume;
    RigidSwimBody rigid;
    // Collision shape is a 1m cube, not Body::radius()'s sphere.
    // Zero initial velocity/spin: loss of support releases gravitational
    // potential only; no invented fracture impulse or inventory reward.
};
// Isolated reference transaction. No active-fragment serialization yet;
// callers must NOT use on live saved worlds until NEXUS approves ownership.
// Reserve before changing World; the existing World::apply is not exception-
// transactional, so allocation failure inside it remains a kernel dependency.
template<class Ready>
bool detachOne(World& w,Bounds r,const std::set<Cell>& anchors,Ready&& ready,
               std::vector<Fragment>& active){
    if(active.size()>=MaxFragments)return false;
    auto a=inspect(w,r,anchors,ready);
    if(!a.ready || a.revision!=w.revision())return false;
    for(const auto& c:a.components)if(c.state==State::Unsupported){
        const Cell p=c.cells.front();
        const auto s=w.sample(0,p);
        if(!authoredCube(w,p,s.id))return false;
        const auto law=*materialLaw(s.id);
        Fragment f{p,s.id,FullVolume,{}};
        f.rigid.body={law.density,1.,1.,.8,p.v()+Vec{.5,.5,.5},{}};
        const double inertia=law.density/6.; // solid unit cube
        f.rigid.inertia={inertia,inertia,inertia};
        if(!f.rigid.valid())return false;
        active.reserve(active.size()+1);
        if(w.apply({0,p,Air})!=-FullVolume)throw std::logic_error("static material transfer");
        active.push_back(f);return true;
    }
    return false;
}
// Deliberately no scheduler, collision solver, fluid step, rendering or live
// save hook here. W01/W05/W10 own those consumers and active-state lifetime.
}
