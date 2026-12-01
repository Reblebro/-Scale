#pragma once
#include "edited-mesh.hpp"
#include <map>
#include <stdexcept>
namespace terrain {
// Experiment only: CPU geometry for a bounded group of authoritative roots.
// Caller binds to one immutable generated neighborhood, resets on generator,
// roof or residency changes. World and publication are main-thread owned;
// this is NOT permission to read World concurrently with edits.
class RootPatchCache {
    struct Entry {std::uint64_t stamp;Geometry geometry;};
    std::map<Cell,Entry> entries;
    std::size_t vertices{};
    std::uint64_t epoch{};
    static constexpr std::size_t MaxRoots=128, MaxVertices=1000000;
    const World* owner{};
    std::optional<std::uint64_t> seed;
    bool sculpted{};
    int lattice{};
public:
    std::size_t rebuilt{},reused{};
    void reset(){entries.clear();vertices=0;owner=nullptr;++epoch;}
    struct Batch {Geometry geometry;std::uint64_t revision{},epoch{};};
    Batch prepare(const World& world,const std::vector<Cell>& roots,Vec origin,Color tint){
        if(owner!=&world || seed!=world.seed || sculpted!=world.sculptedTerrain || lattice!=world.latticeFrom)
            reset();
        owner=&world;seed=world.seed;sculpted=world.sculptedTerrain;lattice=world.latticeFrom;
        // Origin/tint are supplied by the current fixed patch layout. Cached
        // geometry is root-local, so only the translation varies; tint is
        // intentionally fixed here, matching the explicit test workload.
        if(tint.r!=1 || tint.g!=1 || tint.b!=1 || tint.a!=1)throw std::invalid_argument("prototype requires white tint");
        Batch out;out.revision=world.revision();out.epoch=epoch;rebuilt=reused=0;
        for(Cell root:roots){
            const int n=subdivisions(FineDepth);
            const Cell corner=root*n;
            // Conservative existing halo covers root and neighbors sampled
            // by face/shape/roof logic. All fine edits, not only coarse ones.
            const auto stamp=world.detailVersion({corner,corner+Cell{n-1,n-1,n-1}},FineDepth);
            auto it=entries.find(root);
            if(it!=entries.end() && it->second.stamp!=stamp){
                vertices-=it->second.geometry.points.size();entries.erase(it);it=entries.end();
            }
            Geometry scratch;
            const Geometry* patch=nullptr;
            if(it!=entries.end()){++reused;patch=&it->second.geometry;}
            else{
                editedRoot(scratch,world,root,root.v(),tint,!world.sculptedTerrain);
                ++rebuilt;
                if(entries.size()<MaxRoots && vertices+scratch.points.size()<=MaxVertices){
                    vertices+=scratch.points.size();
                    patch=&entries.emplace(root,Entry{stamp,std::move(scratch)}).first->second.geometry;
                }else patch=&scratch;
            }
            const Vec offset=root.v()-origin;
            for(auto v:patch->points){v.x+=float(offset.x);v.y+=float(offset.y);v.z+=float(offset.z);out.geometry.points.push_back(v);}
        }
        return out;
    }
    // A queued batch may be consumed only at the precise revision it was
    // prepared from. In this prototype no actual GL upload is performed.
    bool current(const World& world,const Batch& batch) const {
        return owner==&world && world.revision()==batch.revision && batch.epoch==epoch &&
            seed==world.seed && sculpted==world.sculptedTerrain && lattice==world.latticeFrom;
    }
    std::size_t cachedRoots()const{return entries.size();}
    std::size_t cachedVertices()const{return vertices;}
};
}
