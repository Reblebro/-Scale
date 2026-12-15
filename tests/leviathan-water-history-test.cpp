#include "../src/leviathan-water-history.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace leviathan;
struct Totals{std::size_t cells{};Vec momentum{};double energy{};};
static Totals totals(const WaterPatchHistory& state){
    Totals t;
    const double m=state.field().cellMass;
    auto add=[&](Vec v){++t.cells;t.momentum+=v*m;t.energy+=.5*m*dot(v,v);};
    for(Vec v:state.field().velocity)add(v);
    for(auto const& [k,v]:state.dormantCells()){
        const auto o=state.latticeOrigin();
        bool overlaps=true;
        for(int a=0;a<3;++a)overlaps=overlaps&&k[a]>=o[a]&&k[a]<o[a]+LocalWater::Side;
        assert(!overlaps); // no duplicate physical ownership
        add(v);
    }
    return t;
}
static bool close(double a,double b){return std::abs(a-b)<=1e-9*std::max({1.,std::abs(a),std::abs(b)});}
static void balance(Totals before,const WaterPatchHistory& state,const WaterPatchHistory::Report& r){
    const auto after=totals(state);
    assert(r.accepted&&r.patch.accepted);
    assert(after.cells==before.cells+r.fresh);
    assert(r.ambientMass==state.field().cellMass*double(r.fresh));
    for(int a=0;a<3;++a)assert(close(after.momentum[a],before.momentum[a]+r.ambientMomentum[a]));
    assert(close(after.energy,before.energy+r.ambientEnergy));
}
static Vec ambient(Vec p){return {p.x*.125,p.y*.25,p.z*.5};}
static void seed(LocalWater& water){
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        water.velocity[LocalWater::index(x,y,z)]=ambient(water.origin+Vec{(x+.5)*water.cellSize,(y+.5)*water.cellSize,(z+.5)*water.cellSize});
}
static bool same(const WaterPatchHistory& a,const WaterPatchHistory& b){
    return a.field().origin==b.field().origin&&a.field().velocity==b.field().velocity&&
        a.latticeOrigin()==b.latticeOrigin()&&a.dormantCells()==b.dormantCells();
}
int main(){
    constexpr int S=LocalWater::Side,plane=S*S;
    LocalWater water;seed(water);
    const Vec pulse{37,-8,19};
    const int first=LocalWater::index(0,5,7);
    water.velocity[first]=pulse;
    WaterPatchHistory state(water,plane);
    int calls=0;
    auto sample=[&](Vec p){++calls;return ambient(p);};
    auto before=totals(state);
    auto outward=state.shift({1,0,0},sample);
    balance(before,state,outward);
    assert(outward.fresh==plane&&outward.restored==0&&outward.dormant==plane&&calls==plane);
    assert(state.dormantCells().at({0,5,7})==pulse);
    // Modify a newly owned cell; its new state must also survive eviction.
    const Vec farPulse{-11,3,7};
    state.field().velocity[LocalWater::index(S-1,4,2)]=farPulse;
    before=totals(state);
    auto inward=state.shift({-1,0,0},sample);
    balance(before,state,inward);
    assert(inward.restored==plane&&inward.fresh==0&&calls==plane);
    assert(state.field().velocity[first]==pulse);
    assert(state.dormantCells().at({S,4,2})==farPulse);
    auto roundTrip=state;
    for(int i=0;i<100;++i){
        before=totals(state);
        auto a=state.shift({1,0,0},sample);balance(before,state,a);
        assert(state.field().velocity[LocalWater::index(S-1,4,2)]==farPulse);
        before=totals(state);
        auto b=state.shift({-1,0,0},sample);balance(before,state,b);
    }
    assert(calls==plane&&same(state,roundTrip));
    // At capacity, another unexplored plane must fail without touching state
    // or calling the external ambient provider.
    auto snapshot=state;
    assert(!state.shift({-1,0,0},sample).accepted&&same(state,snapshot)&&calls==plane);
    assert(!state.shift({S,0,0},sample).accepted&&same(state,snapshot));
    assert(!state.shift({std::numeric_limits<int>::min(),0,0},sample).accepted&&same(state,snapshot));
    auto zero=state.shift({0,0,0},sample);
    assert(zero.accepted&&zero.fresh==0&&zero.restored==0&&same(state,snapshot));
    WaterPatchHistory multi(water,4*LocalWater::Count);
    const std::array<int,3> d{-2,3,-1};
    before=totals(multi);
    auto m1=multi.shift(d,ambient);balance(before,multi,m1);
    assert(m1.fresh==LocalWater::Count-(S-2)*(S-3)*(S-1));
    before=totals(multi);
    auto m2=multi.shift({2,-3,1},ambient);balance(before,multi,m2);
    assert(m2.fresh==0&&m2.restored==m1.fresh&&multi.field().velocity==water.velocity);
    auto old=multi;
    int rejected=0;
    auto bad=multi.shift({0,-1,0},[&](Vec p){
        if(++rejected==3)p.x=std::numeric_limits<double>::quiet_NaN();
        return p;
    });
    assert(!bad.accepted&&rejected==3&&same(multi,old));
    try{multi.shift({0,-1,0},[](Vec)->Vec{throw std::runtime_error("no ambient");});assert(false);}
    catch(const std::runtime_error&){}
    assert(same(multi,old));
    multi.field().origin.x+=1.;
    assert(!multi.shift({1,0,0},ambient).accepted);
    multi=old;multi.field().cellMass*=2.;
    assert(!multi.shift({1,0,0},ambient).accepted);
    std::cout<<"PASS dormant wake restoration, unique lattice ownership, active+dormant mass/momentum/energy, 200 repeat shifts, capacity and transactional rollback\n";
}
