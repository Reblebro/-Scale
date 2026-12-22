#include "../src/arboreal-mesh.hpp"
#include "../src/natural-world.hpp"
#include <cassert>
#include <iostream>
#include <cstring>
#include <map>
#include <set>
#include <unordered_set>

// CPU-only test of the exact tree vertex stream (no OpenGL needed).
void Geometry::triangle(Vec a,Vec b,Vec c,int id,Color color,float){
    const Vec n=unit(cross(b-a,c-a));
    if(length(n)<1e-9)return;
    for(Vec p:{a,b,c})points.push_back({float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),0,0,float(id),color.r,color.g,color.b});
}
using Triangle=std::array<std::array<int,7>,3>;
std::multiset<Triangle> triangles(const Geometry& g,Cell origin){
    std::multiset<Triangle> result;
    for(std::size_t i=0;i<g.points.size();i+=3){
        Triangle face{};
        for(int j=0;j<3;++j){const auto& v=g.points[i+j];
            face[j]={int(std::lround((v.x+origin.x)*10000)),int(std::lround((v.y+origin.y)*10000)),int(std::lround((v.z+origin.z)*10000)),
                     int(std::lround(v.nx*10000)),int(std::lround(v.ny*10000)),int(std::lround(v.nz*10000)),int(v.id)};
            assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));
            assert(std::abs(length({v.nx,v.ny,v.nz})-1.0)<1e-4);
        }
        std::sort(face.begin(),face.end());result.insert(face);
    }
    return result;
}
int main(){
    // Rounded tree meshes may cross tile boundaries but must be identical
    // to the mesh generated in one larger tile, including shading and sprigs.
    const auto sample=[](Cell p){const Vec d=p.v()-Vec{7.2,8.1,6.8};
        return dot(d,d)<25?(p.y<7?Timber:Leaves):Air;};
    Geometry whole,wholeLeaves,lhs,lhsLeaves,rhs,rhsLeaves;
    arbor::mesh(whole,wholeLeaves,{{0,0,0},{16,16,16}},sample,true);
    arbor::mesh(lhs,lhsLeaves,{{0,0,0},{8,16,16}},sample,true);
    arbor::mesh(rhs,rhsLeaves,{{8,0,0},{16,16,16}},sample,true);
    const auto right=triangles(rhs,{8,0,0});auto merged=triangles(lhs,{});
    merged.insert(right.begin(),right.end());assert(merged==triangles(whole,{}));
    const auto leavesRight=triangles(rhsLeaves,{8,0,0});auto leavesMerged=triangles(lhsLeaves,{});
    leavesMerged.insert(leavesRight.begin(),leavesRight.end());assert(leavesMerged==triangles(wholeLeaves,{}));
    assert(!whole.points.empty() && !wholeLeaves.points.empty());
    assert(!arbor::richFoliage(0)&&!arbor::richFoliage(1)&&!arbor::richFoliage(2)&&arbor::richFoliage(3));
    assert(arbor::crownTier(2)==0&&arbor::crownTier(3)==3&&arbor::crownTier(4)==4);
    // Use a connected trunk and crown crossing the test tile boundary.
    const auto tree=[](Cell p){
        if(p.y>=1&&p.y<=8&&std::abs(p.x-8)<=1&&std::abs(p.z-7)<=1)return int(Timber);
        if(p.y>=6&&length(p.v()-Vec{8.,8.5,7.})<4.)return int(Leaves);
        return int(Air);
    };
    Geometry low,lowSprigs,high,highSprigs,flourish,repeat,repeatSprigs;
    const Bounds site{{0,0,0},{16,16,16}};
    arbor::mesh(low,lowSprigs,site,tree,true);
    arbor::mesh(high,highSprigs,site,tree,true,&flourish,true);
    arbor::mesh(repeat,repeatSprigs,site,tree,true);
    const auto same=[](const Geometry& a,const Geometry& b){
        return a.points.size()==b.points.size()&&
            std::memcmp(a.points.data(),b.points.data(),a.points.size()*sizeof(Vertex))==0;
    };
    assert(same(low,repeat)&&same(lowSprigs,repeatSprigs));
    assert(!same(low,high)); // shell geometry, not just tinted leaves
    assert(std::any_of(high.points.begin(),high.points.end(),[](const Vertex& v){return v.id==float(Timber)+.5f;}));
    assert(std::none_of(low.points.begin(),low.points.end(),[](const Vertex& v){return v.id==float(Timber)+.5f;}));
    assert(highSprigs.points.size()+flourish.points.size()<=3*lowSprigs.points.size());
    // A clean block has no corners for the test to misinterpret: Ultra's
    // opaque core retreats by two cells, but actual cards occupy the shell
    // space that was removed. The immutable raw voxel sampler is shared.
    Geometry bookBlock,bookSprigs,bookCore,bookCards,bookTips;
    const auto leafBlock=[](Cell p){
        return p.x>=2&&p.x<10&&p.y>=2&&p.y<10&&p.z>=2&&p.z<10?int(Leaves):int(Air);
    };
    arbor::mesh(bookBlock,bookSprigs,site,leafBlock,true);
    arbor::mesh(bookCore,bookCards,site,leafBlock,true,&bookTips,true);
    const auto minX=[](const Geometry& g){
        return std::min_element(g.points.begin(),g.points.end(),[](const Vertex& a,const Vertex& b){
            return a.x<b.x;
        })->x;
    };
    assert(!bookCore.points.empty()&&!bookCards.points.empty());
    assert(minX(bookBlock)==2.f&&minX(bookCore)>=4.f&&minX(bookCards)<3.f);
    assert(!flourish.points.empty()&&flourish.points.size()<=2*lowSprigs.points.size());
    assert(std::all_of(flourish.points.begin(),flourish.points.end(),
        [](const Vertex& p){return int(p.id)==Leaves;}));
    const auto lowerWood=[](const Geometry& g){
        Geometry result;for(const auto& v:g.points)if(v.id==float(Timber)&&v.y<5)result.points.push_back(v);
        return result;
    };
    const auto lowWood=lowerWood(low),highWood=lowerWood(high);
    assert(lowWood.points.size()==highWood.points.size());
    for(std::size_t i=0;i<lowWood.points.size();++i){
        const auto& a=lowWood.points[i];const auto& b=highWood.points[i];
        assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.id==b.id); // same authoritative silhouette
    }
    std::map<std::array<float,3>,std::array<float,3>> sharedBark;
    for(const auto& v:highWood.points){
        const std::array<float,3> key{v.x,v.y,v.z},normal{v.nx,v.ny,v.nz};
        const auto [it,inserted]=sharedBark.emplace(key,normal);
        if(!inserted)assert(it->second==normal); // no face-dependent shading step
    }
    assert(std::any_of(highSprigs.points.begin(),highSprigs.points.end(),[](const Vertex& v){return v.id==float(Leaves)+.5f;}));
    int visibleBranchRays=0,visibleSkyRays=0;
    // A high view must reveal actual branch triangles previously hidden by
    // foliage (not merely reshade them). Include opaque exterior sprigs.
    const auto ray=[](const Geometry& g,Vec eye,Vec dir,double& near,int& material){
        for(std::size_t i=0;i<g.points.size();i+=3){
            const auto point=[&](int j){const auto& v=g.points[i+j];return Vec{v.x,v.y,v.z};};
            const auto a=point(0),u=point(1)-a,v=point(2)-a,p=cross(dir,v);
            const double d=dot(u,p);if(std::abs(d)<1.e-9)continue;
            const Vec t=eye-a,q=cross(t,u);const double f=dot(t,p)/d,h=dot(dir,q)/d,r=dot(v,q)/d;
            if(f>=0&&h>=0&&f+h<=1&&r>=0&&r<near){near=r;material=int(g.points[i].id);}
        }
    };
    for(int direction=0;direction<4;++direction)for(int a=0;a<32;++a)for(int b=0;b<32;++b){
        const double t=a*.25+4.,y=b*.17+4.;
        const Vec eye=direction<2?Vec{direction==0?-2.:18.,y,t}:Vec{t,y,direction==2?-2.:18.};
        const Vec dir=direction<2?Vec{direction==0?1.:-1.,0,0}:Vec{0,0,direction==2?1.:-1.};
        double l=100.,h=100.;int lm=Air,hm=Air;
        ray(low,eye,dir,l,lm);ray(lowSprigs,eye,dir,l,lm);
        ray(high,eye,dir,h,hm);ray(highSprigs,eye,dir,h,hm);ray(flourish,eye,dir,h,hm);
        if(lm==Leaves&&hm==Timber)++visibleBranchRays;
        if(lm==Leaves&&hm==Air)++visibleSkyRays;
    }
    assert(visibleBranchRays>=20&&visibleSkyRays>=20);
    Geometry loHigh,loSprigs,loDetail,hiHigh,hiSprigs,hiDetail;
    arbor::mesh(loHigh,loSprigs,{{0,0,0},{8,16,16}},tree,true,&loDetail,true);
    arbor::mesh(hiHigh,hiSprigs,{{8,0,0},{16,16,16}},tree,true,&hiDetail,true);
    const auto seam=[&](const Geometry& lhs,const Geometry& rhs,const Geometry& joined){
        auto leftFaces=triangles(lhs,{});const auto rightFaces=triangles(rhs,{8,0,0});
        leftFaces.insert(rightFaces.begin(),rightFaces.end());return leftFaces==triangles(joined,{});
    };
    assert(seam(loHigh,hiHigh,high)&&seam(loSprigs,hiSprigs,highSprigs)&&seam(loDetail,hiDetail,flourish));
    Geometry minedHigh,minedSprigs,minedFlourish;
    arbor::mesh(minedHigh,minedSprigs,site,[&](Cell p){return p.x<8?tree(p):int(Air);},true,&minedFlourish,true);
    for(const auto& v:minedHigh.points)assert(v.x<=8.00001f);
    std::cout<<"PASS deterministic Low tree streams, split-tile open shell, Ultra mining, no root debris, "
             <<visibleBranchRays<<" canopy rays newly seeing timber, "<<visibleSkyRays<<" newly seeing sky\n";

    // Render-only rounding of a steep collar and sloping, ground-following
    // ribs. Deliberately put the bore and a buttress across a tile boundary.
    {
        const Bounds bounds{{0,0,0},{16,11,16}};
        const auto roof=[](Vec p){return std::optional<double>{2.5+.04*(p.x-8.)+.06*(p.z-7.)};};
        const auto buttress=[&](Cell p){
            if(p.y<1||p.y>7)return int(Air);
            const double x=p.x-8.,z=p.z-7.,h=p.y-2.;
            if(std::hypot(x,z)<=1.5+2.25*std::exp(-std::max(0.,h)*1.05))return int(Timber);
            if(x>=0.&&x<=6.&&std::abs(z)<1.4-.11*x&&std::abs(p.y+.5-*roof(p.v()))<.65)return int(Timber);
            return int(Air);
        };
        Geometry plain,plainLeaves,plainDetail,rounded,roundedLeaves,roundedDetail;
        arbor::mesh(plain,plainLeaves,bounds,buttress,true,&plainDetail);
        arbor::mesh(rounded,roundedLeaves,bounds,buttress,true,&roundedDetail,false,roof);
        assert(rounded.points.size()>plain.points.size());
        assert(rounded.points.size()<=4*plain.points.size());
        assert(roundedDetail.points.empty()&&roundedLeaves.points.empty());
        Geometry proxy,proxyRoof,unusedA,unusedB;
        arbor::mesh(proxy,unusedA,bounds,buttress,true);
        arbor::mesh(proxyRoof,unusedB,bounds,buttress,true,nullptr,false,roof);
        assert(same(proxy,proxyRoof));
        Geometry l,r,ls,rs,ld,rd;
        arbor::mesh(l,ls,{{0,0,0},{8,11,16}},buttress,true,&ld,false,roof);
        arbor::mesh(r,rs,{{8,0,0},{16,11,16}},buttress,true,&rd,false,roof);
        assert(seam(l,r,rounded));
        // Ultra adds a second visual relaxation pass without adding more
        // cuts per input triangle. Split owners must recreate exact faces
        // and edit cuts still must not sprout detached rounded tissue.
        Geometry ultra,ultraLeaves,ultraTips,ul,ur,uls,urs,ult,urt;
        arbor::mesh(ultra,ultraLeaves,bounds,buttress,true,&ultraTips,true,roof);
        arbor::mesh(ul,uls,{{0,0,0},{8,11,16}},buttress,true,&ult,true,roof);
        arbor::mesh(ur,urs,{{8,0,0},{16,11,16}},buttress,true,&urt,true,roof);
        assert(!same(ultra,rounded)&&seam(ul,ur,ultra));
        assert(ultra.points.size()<=4*plain.points.size());
        assert(ultraLeaves.points.empty()&&ultraTips.points.empty());
        Geometry uMined,uMinedLeaves,uMinedTips;
        arbor::mesh(uMined,uMinedLeaves,bounds,[&](Cell p){return p.x<8?buttress(p):int(Air);},
                    true,&uMinedTips,true,roof);
        for(const auto& v:uMined.points)assert(v.x<=8.16f);
        for(double h:{-2.75,-1.75,.9,6.30}){
            const double a=arbor::ultraRootSurfaceWeight({0,h-.001,0},0.);
            const double b=arbor::ultraRootSurfaceWeight({0,h+.001,0},0.);
            assert(std::abs(b-a)<1.e-6);
        }
        std::cout<<"PASS second-pass Ultra collar: "<<ultra.points.size()/3
                 <<" owned triangles; exact seams, continuous fade, authoritative edit cut\n";
        Geometry mined,ms,md;
        arbor::mesh(mined,ms,bounds,[&](Cell p){return p.x<8?buttress(p):int(Air);},true,&md,false,roof);
        for(const auto& v:mined.points)assert(v.x<=8.16f);
        const Vec a{0,2,0},b{1,1.75,0},na{0,1,0},nb=unit(Vec{1,1,0});
        const Vec midpoint=arbor::rootEdgePoint(a,b,na,nb,1.,1.);
        assert(length(midpoint-arbor::rootEdgePoint(b,a,nb,na,1.,1.))<1.e-10);
        assert(length(midpoint-(a+b)*.5)>.10&&length(midpoint-(a+b)*.5)<=.16);
        assert(length(arbor::rootEdgePoint(a,b,na,nb,1.,0.)-(a+b)*.5)<1.e-10);
        std::cout<<"PASS rounded collar "<<plain.points.size()/3<<" -> "<<rounded.points.size()/3
                 <<" owned triangles; seams, edit cut and shared bounded edge displacement\n";
    }
    // Closed manifold for a simple rounded volume, no exposed cube corners.
    using Point=std::array<int,3>;std::map<std::pair<Point,Point>,int> edges;
    bool rounded=false;
    for(std::size_t i=0;i<whole.points.size();i+=3){
        Point a[3];for(int j=0;j<3;++j){const auto& p=whole.points[i+j];a[j]={int(std::lround(p.x*10000)),int(std::lround(p.y*10000)),int(std::lround(p.z*10000))};rounded|=(a[j][0]%10000!=0 && a[j][1]%10000!=0);}
        for(int j=0;j<3;++j){auto u=a[j],v=a[(j+1)%3];if(v<u)std::swap(u,v);++edges[{u,v}];}
    }
    assert(rounded);for(const auto& [edge,count]:edges)assert(count==2);
    // Mining removes material from the new mesh; it is not a decorative tree
    // that ignores the source occupancy.
    Geometry mined,unused;arbor::mesh(mined,unused,{{0,0,0},{16,16,16}},[&](Cell p){return p.x>=7?int(Air):int(sample(p));},false);
    for(const auto& v:mined.points)assert(v.x<=7.00001f);
    // Every generated branch and leaf cell in this seed's sample must be
    // reachable from the trunk through face-adjacent matter (no floating crowns).
    int tested=0;
    for(std::uint64_t seed:{62108432ULL,1ULL,987654321ULL,0xabcdef1234567890ULL})
      for(int z=-10;z<10;++z)for(int x=-10;x<10;++x)if(auto t=natural::treeAtGrid(x,z,seed)){
        std::unordered_set<Cell,CellHash> cells;const int r=natural::TreeReach;
        const Bounds area{{t->x-r,t->base-4,t->z-r},{t->x+r+1,ForestWorldHeight-1,t->z+r+1}};
        natural::rasterTree(*t,area,[&](int x,int y,int z,int){cells.insert({x,y,z});});
        // Sample the independent point-query API too, including empty cells.
        for(int k=0;k<200;++k){
            const auto h=mix(t->key+unsigned(k));
            const Cell c{t->x+int(h%73)-36,t->base+int((h>>8)%unsigned(t->height+5))-3,t->z+int((h>>16)%73)-36};
            assert(cells.contains(c)==bool(natural::treeMatter(*t,c.x,c.y,c.z)));
        }
        std::vector<Cell> queue{{t->x,t->base,t->z}};assert(cells.erase(queue.front()));
        for(std::size_t i=0;i<queue.size();++i)for(auto d:Sides){auto p=queue[i]+d;if(cells.erase(p))queue.push_back(p);}
        assert(cells.empty());++tested;
    }
    assert(tested>200);
    std::cout<<"PASS: rounded watertight test volume, tile-identical geometry and normals, leaf sprigs, mining response, "<<tested<<" connected trees\n";
}
