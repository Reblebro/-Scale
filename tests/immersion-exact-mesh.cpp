#include "../src/edited-mesh.hpp"
#include "../src/mesh-faces.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static double top(const Geometry& mesh,Vec p){
    double high=-1;
    for(std::size_t i=0;i<mesh.points.size();i+=3){
        const auto a=mesh.points[i],b=mesh.points[i+1],c=mesh.points[i+2];
        if(a.ny<=0)continue;
        const double det=(double(b.z)-c.z)*(double(a.x)-c.x)+(double(c.x)-b.x)*(double(a.z)-c.z);
        if(std::abs(det)<1e-16)continue;
        const double u=((double(b.z)-c.z)*(p.x-c.x)+(double(c.x)-b.x)*(p.z-c.z))/det;
        const double v=((double(c.z)-a.z)*(p.x-c.x)+(double(a.x)-c.x)*(p.z-c.z))/det;
        if(u>=-1e-8 && v>=-1e-8 && u+v<=1+1e-8)high=std::max(high,u*a.y+v*b.y+(1-u-v)*c.y);
    }
    return high;
}
int main(){
    const int n=subdivisions(FineDepth);const double tiny=1.0/n;
    for(Cell root:{Cell{31,10,31},Cell{-33,10,-33},Cell{2046,10,2046}}){
        World world([](Cell){return int(Air);});world.sculptedTerrain=true;
        require(world.apply({0,root,Stone,{},true})>0,"place physical test root");
        const auto tile=parent(root,32);
        const auto macro=world.meshVersion(tile);
        const auto region=Bounds{root*4,root*4+Cell{4,4,4}};
        const auto before=world.detailVersion(region,1);
        const Cell hole=root*n+Cell{n/2,n-1,n/2};
        const Vec p=(hole.v()/n-root.v())+Vec{tiny/2,0,tiny/2};
        Geometry oldMesh;terrain::editedRoot(oldMesh,world,root,root.v(),{1,1,1},false);
        require(std::abs(top(oldMesh,p)-1)<2e-7,"canonical old surface");
        require(world.apply({FineDepth,hole,Air})<0,"mine actual deep chip");
        require(world.meshVersion(tile)==macro,"macro invalidation must remain separate");
        require(world.exactMeshVersion(tile)==world.revision(),"exact geometry owner not invalidated");
        require(world.detailVersion(region,1)>before,"transition to exact must invalidate coarse stencil");
        if(root.x-tile.x*32==31 && root.z-tile.z*32==31)
            require(world.exactMeshVersion({tile.x+1,0,tile.z+1})==world.revision(),"diagonal exact seam stale");
        Geometry newMesh;terrain::editedRoot(newMesh,world,root,root.v(),{1,1,1},false);
        const double meshHeight=top(newMesh,p);
        require(std::abs(meshHeight-(1-tiny))<2e-7,"microscopic pore absent from actual triangle mesh");
        auto hit=world.ray(root.v()+Vec{p.x,1.01,p.z},{0,-1,0},FineDepth,.02);
        require(hit && std::abs(1.01-hit->distance-meshHeight)<2e-7,"actual ray and generated triangle disagree");
        const auto after=world.detailVersion(region,1);
        require(world.apply({FineDepth,root*n+Cell{n/3,n/3,n/3},Air})<0,"interior edit");
        require(world.detailVersion(region,1)==after,"interior exact edit needlessly dirtied coarse stencil");
        require(world.exactMeshVersion(tile)==world.revision(),"interior exact revision not advanced");
        Geometry flat;terrain::chippedSquare(flat,{},1,3,Stone,{1,1,1},root.v(),true);
        for(const auto& v:flat.points)require(std::abs(v.y-1)<1e-7,"render-only displacement broke collision plane");
    }
    std::cout<<"PASS: actual triangle/ray agreement at deep pores, near/negative/far coordinates; exact tile seams and lower-tier invalidation\n";
}
