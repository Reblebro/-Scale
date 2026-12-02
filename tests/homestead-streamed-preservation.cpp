// Independent Homestead witness against production World, not a mock.
// Native procedural tiles require no archive because modern terrain is seeded.
#include "../src/world.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static void full(const World& w,int tier,Cell p,int id){
    const auto s=w.sample(tier,p);
    require(s.id==id && s.amount==volume(tier),"full authored material changed");
}
static void empty(const World& w,int tier,Cell p){
    require(w.sample(tier,p).amount==0,"authored removal was regenerated");
}
static Cell timber(World& w){
    for(int tz=-2;tz<=2;++tz)for(int tx=-2;tx<=2;++tx){
        w.require(tx,tz);
        for(int z=tz*32;z<(tz+1)*32;++z)
            for(int x=tx*32;x<(tx+1)*32;++x)
                for(int y=1;y<ForestWorldHeight-1;++y){
                    const Cell p{x,y,z};
                    if(w.uneditedTreeMaterial(p)==Timber &&
                       w.sample(0,p).amount==FullVolume)return p;
                }
    }
    throw std::runtime_error("seeded fixture has no full natural timber");
}
int main(){
    for(const std::uint64_t seed:{62108432ULL,8420ULL}){
        World live(std::filesystem::path("unused-modern-archive"));
        live.setSeed(seed);live.sculptedTerrain=true;
        live.stream({0,94,0},1);
        const Cell tree=timber(live);
        const Cell left{-1,94,0},right{0,94,0},mixed{0,94,1};
        const Cell gap=left*4+Cell{3,1,1};
        const Cell insert=gap*4+Cell{1,1,1};
        const Cell window=gap*4+Cell{0,0,0};
        const Cell owned=mixed*4+Cell{1,1,1},neighbor=mixed*4+Cell{2,1,1};
        // Test a real procedural tree removal, not an artificial journal edit.
        require(live.apply({0,tree,Air})<0,"mine generated timber");
        for(auto root:{left,right,mixed})empty(live,0,root);
        require(live.apply({0,left,Timber,{},true})>0,"build seam wall");
        require(live.apply({0,right,Stone,{},true})>0,"build neighboring tile wall");
        require(live.apply({1,gap,Air})<0,"excavate wall");
        require(live.apply({2,insert,Clay,{},true})>0,"build finer insert");
        // A player removes a previously generated cell. Its saved Air must
        // still own the cell before the procedural source is recreated.
        require(live.apply({1,owned,Stone,{},true},false)>0,"procedural foundation");
        require(live.apply({1,owned,Air})<0,"remove procedural foundation");
        const auto verify=[&](const World& w){
            empty(w,0,tree);empty(w,2,window);empty(w,1,owned);
            full(w,2,insert,Clay);full(w,0,right,Stone);full(w,1,left*4+Cell{2,1,1},Timber);
            require(w.uneditedTreeMaterial(tree)==Air,"removed timber reappeared in living-tree mesh");
            require(w.architectural({right,0,Stone}) && w.architectural({insert,2,Clay}),"architectural flags lost");
            require(w.playerOwned(0,tree) && w.playerOwned(1,owned) &&
                    w.playerOwned(2,window) && !w.playerOwned(1,neighbor),"incorrect mixed-scale ownership");
        };
        const auto regenerate=[&](World& w){
            w.apply({0,tree,Timber,{},true},false);
            w.apply({0,left,Stone,{},true},false);
            w.apply({0,right,Air},false);
            w.apply({0,mixed,Stone,{},true},false);
            verify(w);
            full(w,1,neighbor,Stone);
        };
        verify(live);
        for(bool interactive:{false,true}){
            const Cell far{320,94,320};
            if(interactive)live.streamInteractive(far,1,{1,0,1});
            else live.stream(far,1);
            require(!live.tileReady(-1,0) && !live.tileReady(0,0),"edited seam tiles were not evicted");
            const Cell treeTile=parent(tree,32);
            require(!live.tileReady(treeTile.x,treeTile.z),"edited natural tree tile was not evicted");
            if(interactive)live.streamInteractive({0,94,0},1,{-1,0,-1});
            else live.stream({0,94,0},1);
            live.require(treeTile.x,treeTile.z);
            require(live.tileReady(-1,0) && live.tileReady(0,0),"edited seam tiles were not reloaded");
            regenerate(live);
        }
        const auto journal=live.saveChunks();
        World restored(std::filesystem::path("unused-modern-archive"));
        restored.setSeed(seed);restored.sculptedTerrain=true;
        for(const auto& [tile,records]:journal)
            for(const auto& edit:records)restored.restoreEdit(edit);
        // This fresh world has not yet received any generated foundations.
        require(restored.playerOwned(1,owned),"no-op Air replay lost authority");
        restored.stream({320,94,320},1);
        restored.streamInteractive({0,94,0},1,{-1,0,-1});
        const Cell treeTile=parent(tree,32);restored.require(treeTile.x,treeTile.z);
        regenerate(restored);
        require(restored.edits().size()<=live.edits().size(),"procedural replay polluted player journal");
        std::cout<<"PASS seed="<<seed<<" actual synchronous + interactive eviction/reload, natural timber removal, seam architecture, mixed-scale and explicit Air replay\n";
    }
}
