// Homestead-only independent witness: exercise actual Area and World overlay APIs.
// This reproduces Game::saveMicro/load record ordering, not the text parser.
#include "../src/micro.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static std::vector<Cell> emptyRoots(const micro::Area& room){
    std::vector<Cell> result;
    for(int y=micro::Height-2;y>=8 && result.size()<4;--y)
        for(int z=3;z<micro::Depth-3 && result.size()<4;++z)
            for(int x=3;x<micro::Width-3 && result.size()<4;++x){
                const Cell c{x,y,z};
                if(room.raw(c)==Air && room.blocks().sample(0,c).amount==0)
                    result.push_back(c);
            }
    require(result.size()==4,"fixture requires four naturally clear cells");
    return result;
}
static void replay(const micro::Area& source,micro::Area& target){
    // These calls intentionally follow the currently shipped tiny / tinyfine /
    // tinyarch ordering. Do not substitute a new serialization implementation.
    for(const auto& [cell,id]:source.edits)target.set(cell,id);
    for(const auto& [chunk,edits]:source.blocks().saveChunks())
        for(const auto& e:edits){
            if(e.level>0)target.setDetail(e.level,e.position,e.id,true,e.surface);
            if(e.architectural)target.setDetail(e.level,e.position,e.id,true,e.surface,true);
        }
}
static void equalCell(const micro::Area& a,const micro::Area& b,Cell c,int tier){
    const auto sa=a.blocks().sample(tier,c),sb=b.blocks().sample(tier,c);
    require(sa.id==sb.id && sa.amount==sb.amount,"material/volume changed during save overlay replay");
    require(a.blocks().composition(tier,c)==b.blocks().composition(tier,c),"mixed-tier composition changed");
    require(a.blocks().architectural({c,tier,sa.id})==
            b.blocks().architectural({c,tier,sb.id}),"architectural ownership marker changed");
}
int main(){
    int cases=0;
    for(auto seed:{1ULL,62108432ULL})for(int family=0;family<2;++family)
        for(int depth:{0,3,6}){
            micro::Area live(family,depth,seed,true),loaded(family,depth,seed,true);
            const auto roots=emptyRoots(live);
            const Cell wall=roots[0],reset=roots[1],fineOnly=roots[2],furnitureCell=roots[3];
            const Cell gap=wall*4+Cell{1,1,1},sibling=wall*4+Cell{2,1,1};
            const Cell inset=gap*4+Cell{2,2,2},gapRemainder=gap*4+Cell{0,0,0};
            require(live.setDetail(0,wall,Timber,false,{},true),"place whole architectural wall");
            require(live.setDetail(1,gap,Air),"carve fine window");
            require(live.setDetail(2,inset,Stone,false,{},true),"install finer window insert");
            require(live.blocks().sample(2,gapRemainder).amount==0,"unfilled window remains air");
            require(live.blocks().sample(1,sibling).amount==volume(1),"untouched wall sibling remains full");
            require(live.setDetail(0,reset,Timber,false,{},true),"place second wall");
            require(live.setDetail(1,reset*4+Cell{1,1,1},Air),"carve second wall");
            require(live.setDetail(0,reset,Clay,false,{},true),"rebuild entire wall at coarse scale");
            require(live.blocks().sample(0,reset).amount==FullVolume,"coarse rebuild replaces old fine gap");
            const Cell deep=fineOnly*subdivisions(FineDepth)+Cell{1,2,3};
            require(live.setDetail(FineDepth,deep,Stone,false,{},true),"place finest-scale architecture");
            require(live.set(furnitureCell,Door),"place legacy realm door");
            require(live.set(furnitureCell,OpenDoor),"open realm door before save");
            replay(live,loaded);
            for(const auto root:roots)equalCell(live,loaded,root,0);
            equalCell(live,loaded,gap,1);equalCell(live,loaded,sibling,1);
            equalCell(live,loaded,inset,2);equalCell(live,loaded,gapRemainder,2);
            equalCell(live,loaded,reset*4+Cell{1,1,1},1);
            equalCell(live,loaded,deep,FineDepth);
            require(loaded.raw(furnitureCell)==OpenDoor,"open furniture state was lost");
            require(loaded.blocks().sample(2,gapRemainder).amount==0,"reloaded window was filled");
            require(loaded.blocks().sample(0,reset).id==Clay,"old child edit survived coarse rebuild");
            micro::Area twice(family,depth,seed,true);replay(loaded,twice);
            equalCell(live,twice,wall,0);equalCell(live,twice,inset,2);
            equalCell(live,twice,gapRemainder,2);equalCell(live,twice,deep,FineDepth);
            require(twice.raw(furnitureCell)==OpenDoor,"second replay lost furniture state");
            ++cases;
            std::cout<<"PASS seed="<<seed<<" family="<<family<<" depth="<<depth<<'\n';
        }
    std::cout<<"PASS "<<cases<<" actual realm overlay round-trip cases (two successive replays each)\n";
}
