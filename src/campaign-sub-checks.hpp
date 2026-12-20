#pragma once
#include "campaign-sub.hpp"
#include "world.hpp"
#include <stdexcept>
#include <sstream>

inline void campaignSubChecks(){
    using namespace campaign_sub;
    const auto check=[](bool yes,const char* why){if(!yes)throw std::runtime_error(why);};
    World basin([](Cell c){
        if(c.y<1 || c.z<=-19 || c.x>=8 || c.x< -8)return int(Stone);
        return c.y<7?int(Water):int(Air);
    });
    const auto wet=[&](Vec p){return basin.waterAt(p);};
    const auto clear=[&](Box b){return !basin.overlaps(b);};
    const auto path=[&](Vec a,Vec b){return !basin.ray(a,unit(b-a),FineDepth,length(b-a));};
    State sub;
    const Vec arrival{.5,5.,-.5};
    check(moor(sub,arrival,0.,wet,clear,path),"cannot place a scout in open water");
    const Vec dock=*sub.position;
    check(navigable(dock,wet,clear)&&!canBoard(sub,arrival,path),"placement or distant boarding guard failed");
    check(!canBoard(sub,dock,[](Vec,Vec){return false;}),"can board through a wall");
    check(canBoard(sub,dock+Vec{1.7,-.9,0},path),"cannot board at the hatch");
    moor(sub,{6,4,-12},1.,wet,clear,path);
    check(*sub.position==dock,"unoccupied scout moved itself");
    sub.piloting=true;
    for(int i=0;i<180;i++)advance(sub,1./120.,1,0,-.7,0.,wet,clear);
    check(sub.position->z<dock.z-1 && sub.position->y<dock.y-.6,"pilot movement did not advance in the water");
    check(!exitPoint(sub,[](Vec){return true;},path),"exited with full thrust");
    for(int i=0;i<2000;i++)advance(sub,1./120.,1,0,-1,0.,wet,clear);
    check(navigable(*sub.position,wet,clear)&&sub.position->z>-19+HullRadius&&
          sub.position->y>1+HullHalfHeight,"pilot crossed a wall/floor");
    for(int i=0;i<720;i++)advance(sub,1./120.,0,0,1,0.,wet,clear);
    check(wet(*sub.position)&&sub.position->y<7.,"sub climbed into dry terrain");
    for(int i=0;i<400;i++)advance(sub,1./120.,0,0,0,1.1,wet,clear);
    check(std::abs(sub.yaw-1.1)<.001,"helm did not follow the player's steering");
    check(!exitPoint(sub,[](Vec){return false;},path),"unusable egress did not keep the player inside");
    const auto exit=exitPoint(sub,[&](Vec p){return !basin.overlaps(p,1.)&&wet(p+Vec{0,.87,0});},path);
    check(exit.has_value() && length(*exit-*sub.position)>HullRadius,"no safe egress returned to swimming");
    const auto tide=[](Vec){return Vec{.52,0,0};};
    State drifting;
    drifting.position=Vec{1,4,-8};
    const auto start=*drifting.position;
    advance(drifting,1./60.,0,0,0,0,wet,clear,tide);
    check(*drifting.position==start,"current moved a parked scout");
    drifting.piloting=true;
    for(int i=0;i<240;++i)advance(drifting,1./120.,0,0,0,0,wet,clear,tide);
    check(drifting.position->x>1.50 && drifting.position->y==start.y &&
          length(drifting.velocity)<.72,"passive drift must be visible but still allow safe egress");
    for(int i=0;i<2400;++i)advance(drifting,1./120.,0,0,0,0,wet,clear,tide);
    check(drifting.position->x<8-HullRadius&&navigable(*drifting.position,wet,clear),
        "current pushed the scout through a solid wall");
    for(int i=0;i<120;++i)advance(drifting,1./120.,0,-.4,0,0,wet,clear,tide);
    check(drifting.position->x<5.25,"scout thrust could not overcome passive flow");
    State baseline,upgraded;
    baseline.position=upgraded.position=Vec{0,4,-8};
    baseline.piloting=upgraded.piloting=true;
    for(int i=0;i<120;++i){
        advance(baseline,1./120.,1,0,0,0,wet,clear,tide,1.);
        advance(upgraded,1./120.,1,0,0,0,wet,clear,tide,1.20);
    }
    check(upgraded.position->z<baseline.position->z-.55&&
          std::abs(upgraded.position->x-baseline.position->x)<1e-10,
        "impeller must boost hull thrust without changing the current");
    check(basin.revision()==0,"scout modified world data");
    std::stringstream saved;
    saved.precision(16);
    write(saved,sub);
    std::string key;saved>>key;
    State restored;
    check(key=="scout1"&&read(saved,restored),"could not parse the optional scout record");
    check(restored.position&&length(*restored.position-*sub.position)<1e-10&&
        std::abs(restored.yaw-sub.yaw)<1e-10&&!restored.piloting&&
        restored.velocity==Vec{}&&restored.awaitingWaterCheck,"saved scout leaked helm state");
    check(!canBoard(restored,*restored.position,path),"unvalidated saved scout was boardable");
    for(const char* bad:{"0 22 nan 0","0 22 0 inf","2047 22 0 0","0 22 0","0 22 0 0 garbage","0 96 0 1"}){
        std::istringstream record(bad);
        State empty;
        check(!read(record,empty)&&!empty.position,"accepted malformed or out-of-bounds scout record");
    }
    std::istringstream duplicate("1 22 1 0");
    check(!read(duplicate,restored)&&length(*restored.position-*sub.position)<1e-10,
        "duplicate scout record unexpectedly replaced the first valid position");

    World puddle([](Cell c){return c.y==4?int(Water):int(Stone);});
    State absent;
    const auto puddleClear=[&](Box b){return !puddle.overlaps(b);};
    check(!moor(absent,{.5,4.,.5},0.,[&](Vec p){return puddle.waterAt(p);},puddleClear,path) &&
        !absent.position,"placed a scout in a shallow puddle");
}
