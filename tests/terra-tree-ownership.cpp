#include "../src/world.hpp"
#include "../src/arboreal-mesh.hpp"
#include "../src/edited-mesh.hpp"
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){
    World world(std::filesystem::path("unused-modern-archive"));
    world.setSeed(62108432);world.sculptedTerrain=true;world.stream({49,64,88},2);
    const Cell root{49,64,88};
    const int n=subdivisions(FineDepth);
    const int id=world.uneditedTreeMaterial(root);
    require(id==Timber,"frozen natural trunk fixture");
    const auto tile=parent(root,32);
    const auto macro=world.meshVersion(tile);
    const auto before=world.treeVersion(tile);
    auto draw=[&](){
        Geometry shell,sprigs;
        arbor::mesh(shell,sprigs,{root-Cell{2,2,2},root+Cell{3,3,3}},
            [&](Cell p){return world.uneditedTreeMaterial(p);},true);
        return shell;
    };
    const auto first=draw();
    const Cell chip=root*n+Cell{n/2,n-1,n/2};
    require(world.apply({FineDepth,chip,Air})<0,"actual fine tree edit");
    require(world.uneditedTreeMaterial(root)==Air,"root transfers to exact owner");
    require(world.treeVersion(tile)>before,"forest shell revision failed to advance");
    require(world.meshVersion(tile)==macro,"fine edit must not invalidate macro ownership");
    require(world.exactMeshVersion(tile)==world.revision(),"exact owner revision");
    auto second=draw();
    bool different=first.points.size()!=second.points.size();
    if(!different)for(std::size_t i=0;i<first.points.size();++i){
        const auto& a=first.points[i];const auto& b=second.points[i];
        if(a.x!=b.x || a.y!=b.y || a.z!=b.z){different=true;break;}
    }
    require(different,"actual rounded forest mesh responds to owner transfer");
    Geometry exact;terrain::editedRoot(exact,world,root,root.v(),{1,1,1},false);
    require(!exact.points.empty(),"remaining exact timber has geometry");
    require(!world.sample(FineDepth,chip).amount,"removed leaf remains absent");
    const auto version=world.treeVersion(tile);
    require(world.apply({FineDepth,chip+Cell{1,0,0},Air})<0,"second actual edit");
    require(world.treeVersion(tile)==version,"already exact root needlessly rebuilt forest shell");
    std::cout<<"PASS: actual seeded tree owner transition and CPU forest/exact geometry\n";
    // Search actual generated roots at a chunk corner; all four mesh
    // owners sample a diagonal halo. Do not fabricate a natural tree flag.
    bool found=false;
    for(int tz=1;tz<=4 && !found;++tz)for(int tx=0;tx<=3 && !found;++tx){
        world.require(tx,tz);
        for(int lz:{0,31})for(int lx:{0,31})for(int y=25;y<world.heightLimit() && !found;++y){
            Cell p{32*tx+lx,y,32*tz+lz};
            if(world.uneditedTreeMaterial(p)!=Timber)continue;
            const Cell cut=p*n+Cell{n/2,n-1,n/2};
            if(world.apply({FineDepth,cut,Air})>=0)continue;
            for(int dz:{0,lz==0?-1:1})for(int dx:{0,lx==0?-1:1})
                require(world.treeVersion({tx+dx,0,tz+dz})==world.revision(),"tree diagonal owner stale");
            found=true;
        }
    }
    require(found,"seeded corner tree fixture");
    std::cout<<"PASS: natural tree corner invalidates all four dual-stencil tiles\n";
    // A natural root three cells west of x=64 contributes to the east
    // chunk's Ultra collar, although it cannot contribute exact geometry
    // or a coarse tile face there. Test both actual write paths.
    for(int depth:{0,FineDepth}){
        World collar("unused-ultra-collar-archive");collar.setSeed(62108432);collar.sculptedTerrain=true;
        const Cell editRoot{61,31,42},owner{2,0,1};
        collar.stream(editRoot,1);
        const Bounds area{{64,27,38},{70,38,47}};
        require(collar.uneditedTreeMaterial(editRoot)==Timber,"frozen natural collar fixture");
        const auto drawCollar=[&]{
            Geometry shell,sprigs,detail;
            arbor::mesh(shell,sprigs,area,[&](Cell p){return collar.uneditedTreeMaterial(p);},true,&detail,true,
                [&](Vec p)->std::optional<double>{
                    const Cell cell=floorCell(p);
                    if(auto roof=collar.roof(cell))return roof->height(p.x-cell.x,p.z-cell.z);
                    return {};
                });
            return shell;
        };
        const auto cached=drawCollar();
        require(!cached.points.empty(),"frozen east-owner Ultra mesh");
        const auto macroBefore=collar.meshVersion(owner),exactBefore=collar.exactMeshVersion(owner);
        const auto dormantBefore=collar.treeVersion({3,0,1});
        const Cell cut=depth==0?editRoot:editRoot*n+Cell{n/2,n-1,n/2};
        require(collar.apply({depth,cut,Air})<0,"actual collar timber edit");
        require(!collar.sample(depth,cut).amount,"authoritative removed timber stays absent");
        const auto fresh=drawCollar();
        bool differs=cached.points.size()!=fresh.points.size();
        for(std::size_t i=0;i<cached.points.size()&&!differs;++i){
            const auto& a=cached.points[i];const auto& b=fresh.points[i];
            differs=a.x!=b.x||a.y!=b.y||a.z!=b.z||a.nx!=b.nx||a.ny!=b.ny||a.nz!=b.nz;
        }
        require(differs,"real east Ultra mesh depends on non-boundary west root");
        require(collar.treeVersion(owner)==collar.revision(),"east Ultra tree cache left stale by out-of-tile edit");
        require(collar.meshVersion(owner)==macroBefore&&collar.exactMeshVersion(owner)==exactBefore,
                "extended tree dependency must not invalidate other geometry owners");
        require(collar.treeVersion({3,0,1})==dormantBefore,"far tree owner spuriously invalidated");
    }
    std::cout<<"PASS: seeded extended Ultra collar dependency, root and fine edits invalidate only neighboring tree owners\n";
}
