#include "shore-story.hpp"
#include <cassert>
#include <cstring>
#include <iostream>

namespace {
void same(const Geometry& a,const Geometry& b){
    assert(a.points.size()==b.points.size());
    if(!a.points.empty())
        assert(std::memcmp(a.points.data(),b.points.data(),a.points.size()*sizeof(Vertex))==0);
}
World fresh(const std::filesystem::path& data,std::uint64_t seed,Cell tile){
    World world{data};world.setSeed(seed);world.sculptedTerrain=true;world.require(tile.x,tile.z);
    return world;
}
bool contains(const std::vector<shorestory::Place>& props,const shorestory::Place& p){
    return std::any_of(props.begin(),props.end(),[&](const auto& old){return old.key==p.key;});
}
}

int main(int argc,char** argv){
    if(argc!=2){std::cerr<<"expected disposable prepared world data\n";return 2;}
    const std::filesystem::path data=argv[1];
    std::array<unsigned,4> family{};
    int placements=0,invalidate=0,replays=0,seam=0;
    for(unsigned run=0;run<48;++run){
        const std::uint64_t seed=62108432ull+run*624691ull;
        // Choose likely real coastal tiles cheaply using the very same
        // terrain's height oracle, then verify with the actual native World
        // loader and its true terrain/collision/Water cells.
        struct Target{Cell tile;int score;};
        std::array<std::vector<Target>,3> groups;
        for(int z=-6;z<=6;++z)for(int x=-5;x<=5;++x){
            std::array<int,3> scores{};
            for(int iz=0;iz<shorestory::Grid;++iz)for(int ix=0;ix<shorestory::Grid;++ix){
                const auto key=natural::hash(x*shorestory::Grid+ix,z*shorestory::Grid+iz,seed,0x29f71u);
                const double step=32./shorestory::Grid;
                const double wx=32.*x+(ix+.24+.52*shorestory::chance(key,1))*step;
                const double wz=32.*z+(iz+.24+.52*shorestory::chance(key,2))*step;
                const double y=natural::surfaceHeight(wx,wz,seed);
                if(y>=20.2&&y<=22.12&&shorestory::chance(key,4)<=.55)++scores[1];
                if(y>=24.23&&y<=26.14){
                    for(int n=0;n<4;++n){
                        const Vec d=shorestory::polar(shorestory::chance(key,3)*2.*Pi+n*Pi*.5);
                        if(natural::surfaceHeight(wx+d.x*7,wz+d.z*7,seed)<23.)++scores[0];
                    }
                }
                const int lane=natural::trailLane(wx);
                const double edge=std::abs(wx-natural::trailX(lane,wz,seed));
                if(y>=25.0&&edge>=2.88&&edge<=4.55&&shorestory::chance(key,7)<=.46)++scores[2];
            }
            for(unsigned group=0;group<scores.size();++group)
                if(scores[group])groups[group].push_back({{x,0,z},scores[group]});
        }
        // A highly populated wet tile must not crowd out the land lanes.
        unsigned checked=0;
        for(unsigned group=0;group<groups.size();++group){
          auto& targets=groups[group];
          std::stable_sort(targets.begin(),targets.end(),[](Target a,Target b){return a.score>b.score;});
          unsigned attempts=0;
          for(const Target t:targets){
            if(attempts++>=8)break;
            auto world=fresh(data,seed,t.tile);
            const auto props=shorestory::places(world,t.tile.x,t.tile.z,seed);
            using K=shorestory::Kind;
            const auto chosen=std::find_if(props.begin(),props.end(),[&](const auto& p){
                return group==0?(p.kind==K::Boulder||p.kind==K::Driftwood):
                    group==1?p.kind==K::Reef:p.kind==K::Waystone;
            });
            if(chosen==props.end())continue;
            assert(props.size()<=shorestory::MaxPerTile);
            Geometry before,again;
            shorestory::emit(before,world,t.tile.x,t.tile.z,seed);
            shorestory::emit(again,world,t.tile.x,t.tile.z,seed);
            same(before,again);
            assert(world.revision()==0&&world.edits().empty());
            assert(before.points.size()<=shorestory::MaxPerTile*shorestory::MaxVertices);
            for(const auto& p:props){
                assert(shorestory::owns(t.tile.x,t.tile.z,p)&&shorestory::supported(world,p,seed));
                Geometry g;shorestory::emitOne(g,world,p);
                const auto box=shorestory::footprint(p);
                assert(!g.points.empty()&&g.points.size()<=shorestory::MaxVertices);
                unsigned rooted=0,above=0;
                for(const auto& v:g.points){
                    assert(v.x>t.tile.x*32. && v.x<(t.tile.x+1)*32.);
                    assert(v.z>t.tile.z*32. && v.z<(t.tile.z+1)*32.);
                    assert(v.x>box.lo.x-1.e-4&&v.x<box.hi.x+1.e-4&&v.z>box.lo.z-1.e-4&&v.z<box.hi.z+1.e-4);
                    assert(v.y>=box.lo.y-1.e-4&&v.y<=box.hi.y+1.e-4);
                    const double ground=shorestory::roofAt(world,{v.x,v.y,v.z});
                    assert(std::isfinite(ground));
                    rooted+=v.y<=ground+.012;above+=v.y>ground+.045;
                    assert(!natural::trailSurface(v.x,v.z,seed));
                    if(p.kind==shorestory::Kind::Reef)assert(v.y<shore_waterline::SeaY);
                }
                assert(rooted>0&&above>0);
                ++family[std::size_t(p.kind)];++placements;
            }
            if(checked++!=0)break;
            const auto prop=*chosen;
            const auto saveRoot=floorCell(prop.base-Vec{0,.05,0});
            const int tier=1+int(run%FineDepth);
            const int n=subdivisions(tier);
            const auto occupied=world.ray(prop.base+Vec{0,.18,0},{0,-1,0},tier,.95);
            assert(occupied&&occupied->id!=Water);
            assert(world.apply({tier,occupied->cell,Air})<0);
            assert(!contains(shorestory::places(world,t.tile.x,t.tile.z,seed),prop));
            ++invalidate;
            Geometry mined;shorestory::emit(mined,world,t.tile.x,t.tile.z,seed);
            auto resumed=fresh(data,seed,t.tile);
            for(const auto& [_,edits]:world.saveChunks())for(const auto& edit:edits)resumed.restoreEdit(edit);
            Geometry resumedMined;shorestory::emit(resumedMined,resumed,t.tile.x,t.tile.z,seed);
            same(mined,resumedMined);++replays;
            auto built=fresh(data,seed,t.tile);
            const Cell build=floorCell((prop.base+Vec{0,.12,0})*n);
            // Building under water may replace equal material volume, so
            // verify the actual authored fill rather than a positive delta.
            const auto version=built.revision();
            (void)built.apply({tier,build,Timber});
            assert(built.revision()>version&&built.sample(tier,build).id==Timber);
            assert(!contains(shorestory::places(built,t.tile.x,t.tile.z,seed),prop));
            ++invalidate;
            Geometry builtMesh;shorestory::emit(builtMesh,built,t.tile.x,t.tile.z,seed);
            auto resumedBuild=fresh(data,seed,t.tile);
            for(const auto& [_,edits]:built.saveChunks())for(const auto& edit:edits)resumedBuild.restoreEdit(edit);
            Geometry restoredBuild;shorestory::emit(restoredBuild,resumedBuild,t.tile.x,t.tile.z,seed);
            same(builtMesh,restoredBuild);++replays;
            // Stored edits across the seam never own any footprint in this
            // tile. An owner redraw after adjacent edits keeps the props fixed.
            const Cell outside{(t.tile.x+1)*32,saveRoot.y+2,saveRoot.z};
            world.require(t.tile.x+1,t.tile.z);
            (void)world.apply({0,outside,Timber});
            Geometry neighboring;shorestory::emit(neighboring,world,t.tile.x,t.tile.z,seed);
            same(mined,neighboring);++seam;
            break;
          }
        }
        assert(checked>0);
    }
    assert(placements>150&&std::all_of(family.begin(),family.end(),[](unsigned n){return n>0;}));
    assert(invalidate==96&&replays==96&&seam==48);
    std::cout<<"PASS 48 native terrain seeds: "<<placements<<" rooted props, driftwood "<<family[0]
        <<", boulders "<<family[1]<<", reefs "<<family[2]<<", markers "<<family[3]
        <<"; "<<invalidate<<" excavation/build invalidations, "<<replays<<" save-record replays, "
        <<seam<<" adjacent-owner edits; no emitted collision or save records\n";
}
