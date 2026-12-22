#include "../src/ground-detail.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <cstring>
#include <chrono>

int main(){
    using namespace grounddetail;
    // Projection is no longer an extreme wide-angle lens at normal size.
    const double vertical=2.*std::atan(1./SurfaceProjection)*180./Pi;
    const double horizontal=2.*std::atan((16./9.)/SurfaceProjection)*180./Pi;
    assert(vertical>65. && vertical<72.);
    assert(horizontal>96. && horizontal<105.);
    assert(FernHeightMin<FernHeightMax && FernHeightMax<PlayerHeight);
    assert(ShrubHeightMin<ShrubHeightMax && ShrubHeightMax<PlayerHeight);
    World world([](Cell p){return p.y<29 ? int(Grass):int(Air);});
    // Synthetic flat, already-streamed roof: test geometry without 1GB data.
    const int tx=2,tz=1;
    for(int z=tz*32;z<(tz+1)*32;++z)for(int x=tx*32;x<(tx+1)*32;++x){
        TerrainRoof roof;roof.elevation={29,29,29,29};
        world.defineRoof({x,0,z},roof);
    }
    Geometry a,b;
    constexpr std::uint64_t seed=1204286;
    const int first=emit(a,world,tx,tz,seed);
    const int second=emit(b,world,tx,tz,seed);
    assert(first>2 && first<=Grid*Grid && second==first);
    assert(!a.points.empty() && a.points.size()==b.points.size());
    for(std::size_t i=0;i<a.points.size();++i){
        assert(a.points[i].x==b.points[i].x);
        assert(a.points[i].y==b.points[i].y);
        assert(a.points[i].z==b.points[i].z);
        assert(a.points[i].y>28.99f && a.points[i].y<31.5f);
    }
    Geometry fine,repeatFine,fernMesh,shrubMesh;
    assert(emit(fine,world,tx,tz,seed,true)==first);
    assert(emit(repeatFine,world,tx,tz,seed,true)==first);
    assert(fine.points.size()>a.points.size() && repeatFine.points.size()==fine.points.size());
    assert(std::memcmp(fine.points.data(),repeatFine.points.data(),fine.points.size()*sizeof(Vertex))==0);
    bool embedded=false;
    for(const auto& v:fine.points){
        assert(!natural::trailSurface(tx*32.+v.x,tz*32.+v.z,seed));
        embedded|=v.y<29.;
    }
    assert(embedded);
    fineFern(fernMesh,{0,0,0},.75,.50,12345);
    fineShrub(shrubMesh,{0,0,0},1.15,.50,12345);
    assert(fernMesh.points.size()<=9*FernFrondVertexLimit);
    assert(shrubMesh.points.size()<=8*ShrubForkVertexLimit);
    assert(fernMesh.points.front().r!=fernMesh.points.back().r);
    assert(int(shrubMesh.points.front().id)==Timber && int(shrubMesh.points.back().id)==Leaves);
    std::cout<<"Segmented legacy plants: "<<a.points.size()<<" -> "<<fine.points.size()
             <<" vertices at same "<<first<<" plant anchors; no trail overlap\n";
    GraphicsOptions options;
    for(int preset:{0,1,4}){options.preset(preset);assert(detail(options)==Detail::Sparse);}
    options.preset(2);assert(detail(options)==Detail::High);
    options.resolution=200;assert(detail(options)==Detail::High);
    options.preset(3);assert(detail(options)==Detail::Ultra);
    options.resolution=70;assert(detail(options)==Detail::Ultra);
    Geometry sparse,high,ultra,repeated;
    const auto start=std::chrono::steady_clock::now();
    assert(emitFloor(sparse,world,tx,tz,seed,Detail::Sparse)==0 && sparse.points.empty());
    const int dense=emitFloor(high,world,tx,tz,seed,Detail::High);
    const int fuller=emitFloor(ultra,world,tx,tz,seed,Detail::Ultra);
    assert(emitFloor(repeated,world,tx,tz,seed,Detail::Ultra)==fuller);
    assert(dense>first && fuller>=dense*1.5 && fuller<=FloorGrid*FloorGrid);
    assert(high.points.size()<=maxFloorVertices(Detail::High));
    assert(ultra.points.size()<=maxFloorVertices(Detail::Ultra));
    assert(repeated.points.size()==ultra.points.size());
    bool flowers=false,grasses=false,stones=false,straw=false;
    for(std::size_t i=0;i<ultra.points.size();++i){
        const auto& v=ultra.points[i];
        assert(std::memcmp(&v,&repeated.points[i],sizeof(v))==0);
        assert(v.x>=-.55 && v.x<32.55 && v.z>=-.55 && v.z<32.55);
        assert(v.y>=28.96 && v.y<29.78);
        assert(!natural::trailSurface(tx*32.+v.x,tz*32.+v.z,seed));
        grasses|=int(v.id)==Leaves;flowers|=int(v.id)==Enamel;stones|=int(v.id)==Stone;straw|=int(v.id)==Sand;
    }
    assert(grasses&&flowers&&stones&&straw);
    Geometry bent;
    TerrainRoof slope;slope.elevation={.06,.31,.91,.18};
    const auto anchor=[&](Vec p){
        p.y=slope.height(p.x,p.z);
        return BladeSupport{p,slope.normal(p.x,p.z)};
    };
    tuft(bent,{.50,0,.50},12345,1.,1.,{1,0,0},anchor);
    assert(bent.points.size()==48);
    // A bent silhouette takes several distinct normals/sections, not the
    // two triangles meeting at one flat, symmetrical blade cross-section.
    assert(bent.points[3].y!=bent.points[5].y);
    assert(bent.points[0].nx!=bent.points[6].nx);
    const auto point=[](const Vertex& v){return Vec{v.x,v.y,v.z};};
    for(std::size_t i=0;i<bent.points.size();i+=12){
        const auto root=point(bent.points[i]);
        const auto support=anchor(root);
        assert(root.y<support.surface.y-.028);
        const auto lower=length(point(bent.points[i+1])-point(bent.points[i+2]));
        const auto upper=length(point(bent.points[i+7])-point(bent.points[i+8]));
        assert(lower>=BladeWidthMin-1e-6 && lower<=BladeWidthMax+1e-6);
        assert(upper<lower*.49);
        assert(bent.points[i].r<bent.points[i+9].r);
    }
    // Four actual volumetric shapes use a supported local footprint. A
    // blocked sample rejects the entire prop rather than leaving scraps.
    for(auto type:{Litter::Gravel,Litter::Twigs,Litter::Pinecone,Litter::Moss}){
        Geometry litter,again,denied;
        const auto slope=[](Vec p)->std::optional<double>{return 29.+.08*p.x+.11*p.z;};
        const Vec origin{.50,29.,.50};
        assert(litterProp(litter,origin,12345,type,slope)&&litterProp(again,origin,12345,type,slope));
        assert(litter.points.size()>=45&&litter.points.size()<=90&&litter.points.size()==again.points.size());
        assert(std::memcmp(litter.points.data(),again.points.data(),litter.points.size()*sizeof(Vertex))==0);
        bool above=false,resting=false;
        for(const auto& v:litter.points){
            const double h=*slope({v.x,0,v.z});
            const auto lift=v.y-h;
            assert(lift>=-.03&&lift<=.15);
            above|=lift>.02;resting|=lift<.012;
        }
        assert(above&&resting);
        assert(!litterProp(denied,origin,12345,type,[](Vec)->std::optional<double>{return {};}));
        assert(denied.points.empty());
    }
    // High's exact set is present unmodified in Ultra; only extra sites appear.
    std::size_t match=0;
    for(const auto& v:ultra.points)if(match<high.points.size() &&
       std::memcmp(&v,&high.points[match],sizeof(v))==0)++match;
    assert(match==high.points.size());
    // Real winding trail formula on a flat test support at the capture seed
    // and tile. Increased verge density must never put a blade on the path.
    constexpr std::uint64_t trailSeed=62108432;
    World vergeWorld([](Cell p){return p.y<29?int(Grass):int(Air);});
    TerrainRoof vergeRoof;vergeRoof.elevation={29,29,29,29};
    for(int z=32;z<64;++z)for(int x=0;x<32;++x)vergeWorld.defineRoof({x,0,z},vergeRoof);
    for(auto tier:{Detail::High,Detail::Ultra}){
        Geometry verge;
        assert(emitFloor(verge,vergeWorld,0,1,trailSeed,tier)>0);
        int atEdge=0;
        for(const auto& v:verge.points){
            assert(!natural::trailSurface(v.x,32.+v.z,trailSeed));
            if(natural::trailEdge(v.x,32.+v.z,trailSeed)>-1.98)++atEdge;
        }
        assert(atEdge>0);
        std::cout<<"Winding-path verge vertices: "<<atEdge<<" without walking-line intrusion\n";
    }
    World wet([](Cell p){return p.y<24?int(Water):int(Air);});
    TerrainRoof bed;bed.elevation={23,23,23,23};
    for(int z=tz*32;z<(tz+1)*32;++z)for(int x=tx*32;x<(tx+1)*32;++x)wet.defineRoof({x,0,z},bed);
    Geometry noWaterCover;
    assert(emitFloor(noWaterCover,wet,tx,tz,seed,Detail::Ultra)==0 && noWaterCover.points.empty());
    std::cout<<"Forest floor: High "<<dense<<" sites / "<<high.points.size()
             <<" vertices; Ultra "<<fuller<<" sites / "<<ultra.points.size()
             <<" vertices; same placements at common sites; Low/Pace use original layer only; "
             <<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()
             <<" us aggregate fixture time.\n";
    std::cout<<"Human-scale groundcover: "<<first<<" rooted plants, deterministic positions, "
             <<vertical<<" degree vertical projection passed\n";
}
