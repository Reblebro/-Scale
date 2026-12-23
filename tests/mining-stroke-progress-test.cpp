#include "mining-stroke.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace miningstroke;
    const Target stone{{2,4,8},0,0,Stone,-1,-1,true};
    auto moved=stone;moved.cell.x++;
    Stroke stroke;assert(stroke.start(stone,{2,4,8},{0,0,1},1.,false));
    assert(!stroke.start(stone,{5,5,5},{0,1,0},1.,false));
    assert(stroke.stage()==0&&!stroke.advance(stroke.seconds*.45,stone));
    assert(stroke.stage()==1&&!stroke.advance(stroke.seconds*.36,stone)&&stroke.stage()==2);
    assert(!stroke.advance(.01,moved)&&!stroke.target);
    for(int hz:{30,60,120})for(int material:{Dirt,Timber,Stone,IronOre,Quartz,SlopedTile}){
        auto next=stone;next.id=material;
        assert(stroke.start(next,{}, {0,1,0},1.,false));
        int commits=0,frames=0;const double time=duration(material,false);
        while(stroke.target&&frames<hz*2){
            ++frames;
            if(stroke.advance(1./hz,next)){++commits;stroke.cancel();}
        }
        assert(commits==1&&frames==int(std::ceil(time*hz-1.e-8)));
    }
    for(int kind=0;kind<5;++kind){
        std::size_t prior=0;
        for(int stage=0;stage<3;++stage){
            Geometry art;crackArt(art,pulsefx::SurfaceKind(kind),stage);
            assert(art.points.size()>prior&&art.points.size()<600);
            prior=art.points.size();
            for(auto v:art.points)assert(v.id==float(FractureTraceTexture)&&std::hypot(v.x,v.y)<.50);
        }
        Geometry dust;dustArt(dust,pulsefx::SurfaceKind(kind));assert(dust.points.size()==6);
    }
    std::cout<<"PASS staged mining: target cancellation, exact one commit at 30/60/120 Hz, material durations and bounded art\n";
}
