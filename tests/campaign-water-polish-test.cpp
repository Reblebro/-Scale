#include "../src/campaign-sub.hpp"
#include "../src/campaign-swim.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>

int main(){
    constexpr double inf=std::numeric_limits<double>::infinity();
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double giant=std::numeric_limits<double>::max();
    const auto wet=[](Vec){return true;};
    const auto clear=[](Box){return true;};
    const auto path=[](Vec,Vec){return true;};
    const auto sweep=[](Vec,double,int,double distance){
        assert(std::isfinite(distance));return distance;
    };

    const auto bounded=campaign_water::bounded({giant,inf,giant});
    assert(bounded.x>0&&bounded.z>0&&bounded.y==0&&std::abs(length(bounded)-campaign_water::MaxSpeed)<1.e-12);

    campaign_swim::State q;
    Vec feet{1,2,3}, original=feet;
    const auto step=[&](double dt,Vec controls={},double rise=0.,double fin=1.){
        return campaign_swim::advance(q,feet,1.,1.5,dt,controls,rise,false,1.,wet,sweep,{},fin);
    };
    assert(!step(-.10,{-1,0,0})&&feet==original&&!q.active);
    assert(step(1./60,{nan,0,inf},nan,nan)&&feet==original&&q.velocity==Vec{});
    q.velocity={0,nan,0};
    assert(step(1./60)&&feet==original&&q.velocity==Vec{});
    assert(step(1./60.,{giant,0,giant})&&feet.x>original.x&&feet.z>original.z);
    const Vec beforeStall=feet;
    assert(step(.8,{1,0,0})&&feet.x>beforeStall.x&&feet.x-beforeStall.x<.1);
    int terrainQueries=0;
    const auto countTerrain=[&](Vec p){++terrainQueries;return wet(p);};
    assert(!campaign_swim::advance(q,feet,0.,1.5,.02,{},0.,false,1.,countTerrain,sweep));
    assert(!q.active&&terrainQueries==0);

    using namespace campaign_sub;
    State s;
    s.position=Vec{2048-HullRadius,10.,-2048+HullRadius};
    assert(validRecord(*s.position,0.));
    assert(!validRecord(*s.position+Vec{.0001,0,0},0.));
    std::stringstream encoded;
    encoded<<std::fixed<<std::setprecision(3);
    write(encoded,s);
    assert(encoded.precision()==3&&(encoded.flags()&std::ios::floatfield)==std::ios::fixed);
    std::string key;encoded>>key;
    State restored;
    restored.searchCooldown=2.;restored.boardingFeet={1,2,3};restored.velocity={1,0,0};
    assert(key=="scout1"&&read(encoded,restored));
    assert(restored.position==s.position&&restored.searchCooldown==0.&&restored.boardingFeet==Vec{});
    State precision;
    precision.position=Vec{35.292168367552001,14.085934124156001,-18.590903547844};
    std::stringstream normal;
    normal.precision(4);
    write(normal,precision);normal>>key;
    State rePrecise;
    assert(key=="scout1"&&read(normal,rePrecise)&&rePrecise.position==precision.position);
    assert(!navigable({2047,12,0},wet,clear));
    terrainQueries=0;
    State absent;
    assert(!moor(absent,{0,nan,0},0.,countTerrain,clear,path)&&terrainQueries==0&&!absent.position);

    State craft;
    craft.position=Vec{0,12,0};craft.piloting=true;
    craft.velocity={0,0,nan};
    assert(!exitPoint(craft,wet,path));
    advance(craft,1./60.,1,0,0,0.,wet,clear);
    assert(std::isfinite(craft.position->z)&&craft.position->z<0.);
    State invalidBoost, stock;
    invalidBoost.position=stock.position=Vec{0,12,0};
    invalidBoost.piloting=stock.piloting=true;
    advance(invalidBoost,1./60.,1,0,0,0.,wet,clear,{},nan);
    advance(stock,1./60.,1,0,0,0.,wet,clear);
    assert(invalidBoost.position==stock.position&&invalidBoost.velocity==stock.velocity);
    craft.awaitingWaterCheck=true;
    const auto held=craft.position;
    advance(craft,1./30.,1,0,0,1.5,wet,clear);
    assert(craft.position==held&&!exitPoint(craft,wet,path));

    State slow,quick,reference;
    slow.position=quick.position=reference.position=Vec{0,12,0};
    slow.piloting=quick.piloting=reference.piloting=true;
    for(int i=0;i<30;++i)advance(slow,1./30.,1,0,0,2.,wet,clear);
    for(int i=0;i<120;++i)advance(quick,1./120.,1,0,0,2.,wet,clear);
    for(int i=0;i<1200;++i)advance(reference,1./1200.,1,0,0,2.,wet,clear);
    assert(length(*slow.position-*quick.position)<.001);
    assert(length(*slow.position-*reference.position)<.002);
    std::cout<<"PASS isolated swimmer input, flow, scout boundary, recording, and turn cadence\n";
}
