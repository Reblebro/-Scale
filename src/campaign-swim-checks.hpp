#pragma once
#include "campaign-swim.hpp"
#include "world.hpp"
#include "natural-world.hpp"
#include <stdexcept>

inline void campaignSwimChecks(){
    using campaign_swim::State;
    auto check=[](bool ok,const char* message){
        if(!ok)throw std::runtime_error(message);
    };
    World coast([](Cell c){
        if(c.y<2 || (c.x>=4 && c.y<5) || (c.z>=4 && c.y<9))return int(Stone);
        return c.x<4 && c.y<5?int(Water):int(Air);
    });
    auto wet=[&](Vec p){return coast.waterAt(p);};
    auto move=[&](State& s,Vec& p,Vec direction={},double rise=0.,double dt=1./60.,double size=1.){
        return campaign_swim::advance(s,p,size,PlayerHeight,dt,direction,rise,false,size,
            wet,[&](Vec at,double body,int axis,double distance){return coast.sweep(at,body,axis,distance);});
    };
    check(wet({.5,4.99,.5}) && !wet({.5,5,.5}) && !wet({4.5,4.99,.5}),"Water lookup must follow the world's water and solid tiles.");
    const auto originalRevision=coast.revision();
    Vec land{5.5,5.01,.5};
    State swimmer;
    check(!move(swimmer,land,{1,0,0},1.) && land==(Vec{5.5,5.01,.5}),"Dry movement must remain with the existing ground solver.");
    Vec p{1.4,3.8,.5};
    for(int i=0;i<60;++i)check(move(swimmer,p,{},-1.),"A held dive must stay in the swimming state.");
    check(p.y<2.5 && !coast.overlaps(p,1.),"Dive must descend without passing through the seabed.");
    for(int i=0;i<160;++i)check(move(swimmer,p,{},1.),"Holding rise must not oscillate at the surface.");
    check(p.y>4.3 && p.y<4.36 && !wet(p+Vec{0,EyeHeight,0}),"Rise must surface the camera without launching the player above water.");
    // Remain at the same height after releasing the rise button.
    const double surface=p.y;
    for(int i=0;i<20;++i)move(swimmer,p);
    check(std::abs(p.y-surface)<.001,"Surface should settle without input.");
    for(int i=0;i<160 && swimmer.active;++i)move(swimmer,p,{1,0,0});
    check(!swimmer.active && p.x>3.6 && p.y>=5. && !coast.overlaps(p,1.),"Swimmer must step onto a low solid bank without teleporting.");
    p={1.4,3.8,2.8};swimmer.reset();
    for(int i=0;i<180;++i)move(swimmer,p,{0,0,1});
    check(swimmer.active && p.z<4. && !coast.overlaps(p,1.),"An underwater wall cannot become an automatic step.");
    p={.5,3.1,.5}; Vec q=p;
    State b;swimmer.reset();
    for(int i=0;i<120;++i)move(swimmer,p,{.5,0,.2},-.1,1./120.);
    for(int i=0;i<30;++i)move(b,q,{.5,0,.2},-.1,1./30.);
    check(length(p-q)<1e-9,"Unobstructed stroke integration must agree at 30 and 120 Hz.");
    check(coast.edits().empty() && originalRevision==coast.revision(),"Swimming and water probes must not edit terrain.");
    World refined([](Cell){return int(Air);});
    refined.restoreEdit({1,Cell{1,5,1},Water});
    check(refined.waterAt({.3,1.3,.3}) && !refined.waterAt({.1,1.3,.3}),"Refined water must not flood empty sibling cells.");
    constexpr std::uint64_t seed=62108432;
    World seeded(std::filesystem::path{});
    seeded.setSeed(seed);seeded.sculptedTerrain=true;
    std::optional<Cell> ocean;
    for(int z=-768;z<=768 && !ocean;z+=16)for(int x=-768;x<=768 && !ocean;x+=16){
        if(std::max({natural::surfaceHeight(x,z,seed),natural::surfaceHeight(x+1,z,seed),
            natural::surfaceHeight(x,z+1,seed),natural::surfaceHeight(x+1,z+1,seed)})<20.)
            ocean=Cell{x,22,z};
    }
    check(ocean.has_value(),"Canonical seed must provide a deep water column.");
    seeded.stream(*ocean,0);
    Vec active=ocean->v()+Vec{.5,0,.5};State seededSwimmer;
    const auto depth=active.y;
    for(int i=0;i<48;++i)
        check(campaign_swim::advance(seededSwimmer,active,1.,PlayerHeight,1./60.,
            {},-1.,false,1.,[&](Vec at){return seeded.waterAt(at);},
            [&](Vec at,double body,int axis,double amount){return seeded.sweep(at,body,axis,amount);}),
            "The actual seeded world must stay in swimming mode during a dive.");
    check(active.y<depth-.5 && !seeded.overlaps(active,1.),"Seeded dive must descend and respect terrain.");
}
