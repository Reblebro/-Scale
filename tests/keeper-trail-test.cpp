#include "../src/keeper-trail.hpp"
#include <cassert>
#include <iostream>

int main(){
    using keeper_trail::detail::route;
    const auto flat=[](double,double){return 30.;};
    const auto clear=[](Vec){return true;};
    const Vec from{.5,30,.5},to{24.5,30,.5};
    const auto open=route(from,to,flat,clear);
    assert(open.size()>=4);
    for(const auto& post:open){
        assert((post.onward==Vec{1,0,0}));
        assert(std::abs(std::abs(post.foot.z-.5)-.72)<1e-8);
    }
    // A wide strip of sea requires a genuine detour through the north bank.
    const auto water=[](double x,double z){return x>=9&&x<=15&&z>-5.?22.:30.;};
    const auto detour=route(from,to,water,clear);
    assert(!detour.empty());
    bool north=false;
    for(const auto& post:detour){
        assert(water(post.foot.x,post.foot.z)>=24.9);
        if(post.foot.z<-5.)north=true;
    }
    assert(north);
    assert(route(from,to,[](double x,double){return x>=9&&x<=15?22.:30.;},clear).empty());
    assert(route(from,to,[](double x,double){return x>=11?35.:30.;},clear).empty());
    assert(route(from,to,flat,[](Vec p){return p.x<11.||p.x>13.;}).empty());
    assert(route(from,{9e8,30,0},flat,clear).empty());
    assert(route(from,{24.5,30,std::numeric_limits<double>::infinity()},flat,clear).empty());
    const auto sites=threads::layout(62108432);
    const auto seeds=keeper_trail::layout(sites,62108432);
    const auto reload=keeper_trail::layout(sites,62108432);
    assert(seeds.size()>=3&&seeds.size()==reload.size());
    for(std::size_t i=0;i<seeds.size();++i){
        assert(seeds[i].foot==reload[i].foot&&seeds[i].onward==reload[i].onward);
        assert(seeds[i].foot.y>=24.9&&std::abs(length(seeds[i].onward)-1.)<1e-8);
    }
    std::cout<<"PASS keeper trail layout: dry detour, cliff and forest rejection, exact seed repeat\n";
}
