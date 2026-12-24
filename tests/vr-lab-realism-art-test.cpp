#include "quest-lab-art.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    LabWorld world(true);QuestWitnessArt art;
    assert(art.build(world)&&art.ready&&art.body.size()>1000&&art.head.size()>10000&&!art.mantle.empty());
    const auto anchor=art.anchor;
    const auto q1=art.eyeOrientation(0,{0,2,-7}),q2=art.eyeOrientation(0,{2,2,-7});
    assert(length(rotate(q1,{0,0,1})-rotate(q2,{0,0,1}))>.01&&art.anchor==anchor);
    for(int species=0;species<3;++species){
        const auto s=static_cast<fractal_fauna::Species>(species);
        auto first=questFaunaMesh(s,0);auto next=questFaunaMesh(s,2);
        assert(first.size()==next.size()&&first.size()>500&&first.size()<=10200);
        bool different=false;for(std::size_t i=0;i<first.size();++i)different|=first[i].x!=next[i].x||first[i].y!=next[i].y||first[i].z!=next[i].z;
        assert(different);
        const auto shadow=questFaunaShadow(s,0);
        assert(shadow.size()==108u*(species==0?7:species==1?9:1));
        bool invisibleEdge=false,visibleCore=false;
        for(const auto& v:shadow){assert(v.y==0&&std::hypot(v.x,v.z)<.0041&&v.r>=0&&v.r<=.83);
            invisibleEdge|=v.r==0;visibleCore|=v.r>.2f;}
        assert(invisibleEdge&&visibleCore);
    }
    assert(art.build(world)&&art.anchor==anchor);
    for(unsigned i=0;i<QuestMiniatureLocations.size();++i){
        auto site=fractal::conform({fractal::Kind(i),QuestMiniatureLocations[i],8265+i},[&](double x,double z){return world.height({x,0,z}).value_or(-999.);});
        assert(site);
        {
            const Box tile=fractal::global(*site,site->parts[0]);
            const Vec center{(tile.lo.x+tile.hi.x)*.5,tile.hi.y+.00025,(tile.lo.z+tile.hi.z)*.5};
            fractal::Deferred deferred;
            const auto support=fractal_fauna_art::shadowGround(*site,deferred,center);
            assert(support&&std::abs(*support-tile.hi.y-.000035)<1e-9);
            assert(!fractal_fauna_art::shadowGround(*site,deferred,{tile.lo.x+.0002,center.y,center.z}));
            deferred.set(0);
            assert(!fractal_fauna_art::shadowGround(*site,deferred,center));
        }
        FractalResidence residence;residence.admit(*site);residence.parentActive=true;
        fractal_fauna::Colony colony;
        const Vec player=site->anchor.base+Vec{0,.02,.29};
        for(int tick=0;tick<240;++tick)updateQuestFauna(colony,world,residence,player,1./30.);
        unsigned count=0;
        for(const auto& animal:colony.animals)if(animal.alive){
            assert(!fractal::overlaps(*site,fractal_fauna::hull(animal.feet,animal.kind),false,&residence.parentDeferred));++count;
        }
        assert(count>=3);
        residence.childActive=true;updateQuestFauna(colony,world,residence,player,1./30.);assert(!colony.siteID);
    }
    std::cout<<"PASS Quest shared Witness mesh and independent gaze; shared three-species eight-pose mesh cache; macro anchor stable\n";
}
