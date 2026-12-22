#pragma once
#include "campaign-swim.hpp"
#include "movement.hpp"
#include "shore-waterline.hpp"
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
    // The ocean plane is world-sized, but a surfaced player's immersion
    // is body-sized. Test the actual campaign step budget against authoritative
    // voxel water and swept body collision at every supported field tier.
    constexpr double sea=shore_waterline::WaterCell+1.;
    World oceanBank([](Cell c){
        if(c.y<sea-3 || (c.z>=4 && c.y<sea+3) || (c.x>=4 && c.y<sea))return int(Stone);
        return c.y<sea?int(Water):int(Air);
    });
    for(int tier=0;tier<=FineDepth;++tier){
        const double size=mobility::tierSize(tier);
        const double height=std::clamp(1.0001/subdivisions(tier),size*.32,size*1.35);
        const auto oceanMove=[&](State& s,Vec& at,Vec direction,double rise){
            return campaign_swim::advance(s,at,size,PlayerHeight,1./30.,direction,rise,false,height,
                [&](Vec pos){return oceanBank.waterAt(pos);},
                [&](Vec pos,double hull,int axis,double distance){return oceanBank.sweep(pos,hull,axis,distance);});
        };
        Vec landing{4.-size*.27,sea-size*1.2,.5};State landingSwimmer;
        // Before surfacing, the bank lies above reach. A forward stroke may
        // hit the wall but cannot give out a free climb from the bottom.
        for(int i=0;i<24;++i)check(oceanMove(landingSwimmer,landing,{1,0,0},0.),
            "The ocean-bank approach must remain a swim step.");
        check(landingSwimmer.active&&landing.y==sea-size*1.2&&!oceanBank.overlaps(landing,size),
            "Do not climb a bank above the current step budget.");
        for(int i=0;i<96&&landingSwimmer.active;++i){
            check(oceanMove(landingSwimmer,landing,{1,0,0},1.),"Swim must own the bank-exit step.");
            check(!oceanBank.overlaps(landing,size),"A bank exit must never cross solid terrain.");
        }
        check(!landingSwimmer.active&&landing.y>=sea&&landing.x>4.-size*.24,
            "A surfaced swimmer must take a low sea-level bank at each scale.");
        Vec cliff{.5,sea-size*1.2,4.-size*.27};State wallSwimmer;
        for(int i=0;i<96;++i)check(oceanMove(wallSwimmer,cliff,{0,0,1},1.),
            "Rising against a high cliff must not leave swimming.");
        check(wallSwimmer.active&&cliff.y<sea&&cliff.z<4.-size*.24&&!oceanBank.overlaps(cliff,size),
            "Surfacing cannot auto-climb a tall cliff.");
    }
    p={.5,3.1,.5}; Vec q=p;
    State b;swimmer.reset();
    for(int i=0;i<120;++i)move(swimmer,p,{.5,0,.2},-.1,1./120.);
    for(int i=0;i<30;++i)move(b,q,{.5,0,.2},-.1,1./30.);
    check(length(p-q)<1e-9,"Unobstructed stroke integration must agree at 30 and 120 Hz.");
    // A uniform current uses the same exact velocity response as strokes.
    const auto east=[](Vec){return Vec{.45,0,0};};
    const auto drift=[&](State& s,Vec& at,double dt,double size,Vec wish={}){
        return campaign_swim::advance(s,at,size,PlayerHeight,dt,wish,0.,false,size,
            wet,[&](Vec pos,double body,int axis,double d){return coast.sweep(pos,body,axis,d);},east);
    };
    State slow,fast; Vec slowP{.5,3.1,.5},fastP=slowP;
    for(int i=0;i<30;++i) check(drift(slow,slowP,1./30.,1.),"current left swimmable water");
    for(int i=0;i<120;++i) check(drift(fast,fastP,1./120.,1.),"current left swimmable water");
    check(slowP.x>.85 && length(slowP-fastP)<1e-9,"passive drift must agree at 30 and 120 Hz");
    for(int i=0;i<720;++i)drift(fast,fastP,1./120.,1.);
    check(fast.active && fastP.y==3.1 && !coast.overlaps(fastP,1.),
        "idle current must not climb the bank or pierce solids");
    for(int i=0;i<120;++i)drift(fast,fastP,1./120.,1.,{-1,0,0});
    check(fastP.x<2.4,"the player must be able to swim against the current");
    State tiny; Vec micro{.5,3.1,.5};
    for(int i=0;i<120;++i)drift(tiny,micro,1./120.,.015625);
    check(micro.x>.5 && micro.x<.55,"microscopic drift must stay bounded in body lengths");
    check(!drift(fast,land,1./120.,1.)&&land==Vec{5.5,5.01,.5},"current applied to dry feet");
    for(int x=-2048;x<=2048;x+=97)for(int z=-2048;z<=2048;z+=131){
        const Vec at{double(x),24,double(z)};
        const auto a=campaign_water::current(at,62108432),b=campaign_water::current(at+Vec{.001,0,0},62108432);
        check(a.y==0 && length(a)<=campaign_water::MaxSpeed+1e-12 && length(a-b)<.001 &&
            length(campaign_water::current({at.x,10,at.z},62108432))<=length(a)+1e-12,
            "current must be bounded, horizontally continuous and weaker at depth");
    }
    const auto validFlow=campaign_water::current({47,24,73},62108432);
    check(validFlow!=campaign_water::current({47,24,73},62108433),"different seeds should vary the flow field");
    check(campaign_water::bounded({INFINITY,0,0})==Vec{},"invalid flow must not propagate");
    State stockFin,betterFin;
    Vec stockPath{.5,3.25,.5},betterPath=stockPath;
    const auto swimThrust=[&](State& s,Vec& p,double power,Vec dir){
        return campaign_swim::advance(s,p,1.,PlayerHeight,1./120.,dir,0.,false,1.,
            wet,[&](Vec at,double size,int axis,double d){return coast.sweep(at,size,axis,d);},east,power);
    };
    for(int i=0;i<120;++i){swimThrust(stockFin,stockPath,1.,{0,0,-1});swimThrust(betterFin,betterPath,1.25,{0,0,-1});}
    check(betterPath.z<stockPath.z-.45&&std::abs(betterPath.x-stockPath.x)<1e-10,
        "fins boost real stroke, not shared current drift");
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
