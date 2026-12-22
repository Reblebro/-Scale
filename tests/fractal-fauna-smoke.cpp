#include "fractal-fauna.hpp"
#include <iostream>
#include <stdexcept>

int main(){
    using namespace fractal_fauna;
    const auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto neverLit=[](Vec){return false;};
    const auto lit=[](Vec){return true;};
    const auto neverBlocked=[](Box){return true;};
    std::uint64_t poses=0,steps=0;unsigned lamps=0,feet=0;
    for(auto kind:{fractal::Kind::Coast,fractal::Kind::Root,fractal::Kind::Waystone}){
        const auto site=fractal::conform({kind,{12.,0,-11.},77349u},
            [](double x,double z){return 3.2+(x-12.)*.041+(z+11.)*.019;});
        require(bool(site),"court conform failed");
        fractal::Deferred deferred;
        for(unsigned i:{22,44,52,57})deferred.set(i);
        const auto blocker=site->anchor.base+Vec{.049,0.,.059};
        const Box matter{blocker-Vec{.014,.1,.006},blocker+Vec{.015,.12,.006}};
        const auto clear=[&](Box b){return !b.intersects(matter);};
        const auto listener=site->anchor.base+Vec{.25,.017,.28};
        Colony slow,fast;
        double travel=0.;
        for(int n=0;n<720;++n){
            const auto prev=slow.animals;
            steps+=slow.update(&*site,deferred,false,Tick,listener,false,clear,neverLit);
            fast.update(&*site,deferred,false,Tick*.5,listener,false,clear,neverLit);
            fast.update(&*site,deferred,false,Tick*.5,listener,false,clear,neverLit);
            int active=0;
            for(std::size_t i=0;i<Count;++i){
                const auto& a=slow.animals[i];const auto& b=fast.animals[i];
                require(a.alive==b.alive&&a.feet==b.feet&&a.heading==b.heading,
                        "fixed tick changed with render cadence");
                if(!a.alive)continue;
                const auto floor=terrace(*site,a.feet,deferred);
                require(bool(floor),"fauna left admitted terraces");
                Box bnd=hull(a.feet,a.kind);bnd.hi.y+=poseLift(a);
                require(clear(bnd)&&!fractal::overlaps(*site,bnd,false,&deferred),
                        "native prop or host clearance was lost");
                if(a.kind!=Species::Mote)require(
                    std::abs(a.feet.y-fractal::global(*site,site->parts[*floor]).hi.y-.00025)<1e-8,
                    "walker not supported on exact terrace top");
                if(prev[i].alive)travel+=length(a.feet-prev[i].feet);
                ++poses;++active;
            }
            if(n>180)require(active>=4,"colony failed to populate");
        }
        require(travel>.38,"patrol travel ineffective");
        require(std::count_if(slow.animals.begin(),slow.animals.end(),[&](const auto& a){return a.kind==homeSpecies(kind);})==4,
                "habitat-specialist population lost");
        const auto first=std::find_if(slow.animals.begin(),slow.animals.end(),[](const auto& a){return a.alive;});
        require(first!=slow.animals.end(),"no reaction candidate");
        const auto observer=first->feet+Vec{.084,0,.02};
        const auto slot=std::size_t(first-slow.animals.begin());
        auto dark=slow,bright=slow,close=slow;
        dark.update(&*site,deferred,false,Tick,observer,false,clear,neverLit);
        bright.update(&*site,deferred,false,Tick,observer,true,clear,lit);
        close.update(&*site,deferred,false,Tick,first->feet+Vec{.009,0,0},false,clear,neverLit);
        require(dark.animals[slot].alarm==0.&&bright.animals[slot].alarm>=.69,"beam had no reaction");
        require(close.animals[slot].alarm>=.99,"near player had no reaction");++lamps;++feet;
        require(bright.update(&*site,deferred,false,1.,observer,true,neverBlocked,lit)==MaxTicks,
                "stalled frame exceeds fixed simulation budget");
        bright.update(nullptr,deferred,false,Tick,observer,false,clear,neverLit);
        require(!bright.siteID&&std::none_of(bright.animals.begin(),bright.animals.end(),
            [](const auto& a){return a.alive;}),"growth failed to unload all creatures");
    }
    std::cout<<"PASS micro fauna poses="<<poses<<" ticks="<<steps
             <<" lit-cases="<<lamps<<" proximity-cases="<<feet<<"; slope support, props, host obstruction, cadence, capped catch-up, unload\n";
}
