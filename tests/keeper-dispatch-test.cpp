#include "../src/keeper-dispatch.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <sstream>

int main(){
    using namespace keeper_dispatch;
    threads::Sites sites;sites.coast=sites.refuge=true;
    std::array order{0,1,2,3,4};
    int itineraries=0;
    do{
        threads::Progress progress;
        keel_survey::Log keel;
        Log notes;
        const auto first=notes.next(progress,sites,keel);
        assert(first==Lead::Signal);
        lifebloom::Progression purse;
        assert(!notes.archive(first,true,purse));
        int clues=0;
        assert(notes.clues(progress,keel)==0);
        for(int step:order){
            if(step<4)progress.stage[step]=threads::stories[step].count;
            else assert(keel.open(true)&&keel.take()&&keel.file());
            assert(notes.clues(progress,keel)==++clues);
        }
        assert(notes.next(progress,sites,keel)==Lead::Return);
        assert(!notes.archive(Lead::Return,false,purse)&&purse.balance()==0);
        assert(notes.archive(Lead::Return,true,purse)&&!notes.archive(Lead::Return,true,purse));
        assert(notes.next(progress,sites,keel)==Lead::Closed&&purse.balance()==ArchivePay);
        ++itineraries;
    }while(std::next_permutation(order.begin(),order.end()));
    Log jobs;
    lifebloom::Progression purse;
    assert(jobs.next({},threads::Sites{},keel_survey::Log{})==Lead::Unavailable);
    assert(!jobs.tideChart(1,true,purse)&&!jobs.tideChart(2,false,purse));
    constexpr std::int64_t block=1<<24;
    std::int64_t iron=3*block-1,quartz=2*block;
    assert(!jobs.repairSupply(true,block,iron,quartz,purse));
    ++iron;
    assert(!jobs.repairSupply(false,block,iron,quartz,purse));
    assert(!jobs.repairSupply(true,block,iron,iron,purse));
    assert(purse.earn(lifebloom::Progression::MaxCredits));
    assert(!jobs.archive(Lead::Return,true,purse)&&!jobs.tideChart(2,true,purse));
    assert(!jobs.repairSupply(true,block,iron,quartz,purse)&&iron==3*block&&quartz==2*block);
    assert(purse.spend(100));
    assert(jobs.tideChart(2,true,purse)&&!jobs.tideChart(3,true,purse));
    assert(jobs.repairSupply(true,block,iron,quartz,purse)&&iron==0&&quartz==0);
    assert(purse.balance()==lifebloom::Progression::MaxCredits-100+TideChartPay+RepairSupplyPay);
    std::stringstream saved;std::string key;
    jobs.write(saved);saved>>key;
    Log replay;
    assert(key=="keeper_dispatch"&&replay.read(saved));
    assert(replay.has(Receipt::TideChart)&&replay.has(Receipt::RepairSupply)&&!replay.has(Receipt::Archive));
    for(auto bad:{"2 3","1 8","1 0","1 4 trailing","1 -1"}){
        std::istringstream in(bad);
        assert(!replay.read(in)&&replay.has(Receipt::TideChart));
    }
    assert(!replay.tideChart(2,true,purse));
    std::stringstream old;Log{}.write(old);
    assert(old.str().empty());
    // Every discovery order is valid, including discovery before selecting
    // any dispatch. Each contract pays exactly once and never mandates another.
    std::array<int,7> discoveries{0,1,2,3,4,5,6};
    int expandedOrders=0;
    do{
        Evidence e;Log l;lifebloom::Progression balance;
        std::int64_t copper=2*block,crystal=block;
        for(int d:discoveries){
            if(d<3)e.hosts|=1u<<d;
            else if(d==3)e.nested|=Root;
            else if(d==4)e.wreck=true;
            else if(d==5)e.keel=true;
            else e.gardens=2;
            for(auto r:Expanded){
                assert(!l.file(r,e,false,block,copper,crystal,balance));
                if(ready(r,e)&&!l.has(r))assert(l.file(r,e,true,block,copper,crystal,balance));
                else assert(!l.file(r,e,true,block,copper,crystal,balance));
            }
        }
        assert(l.compass()&&copper==0&&crystal==0&&balance.balance()==84);
        std::stringstream serialized;l.write(serialized);serialized>>key;
        Log reopened;assert(key=="keeper_dispatch"&&reopened.read(serialized)&&reopened.compass());
        for(auto r:Expanded)assert(reopened.has(r)&&!reopened.file(r,e,true,block,copper,crystal,balance));
        ++expandedOrders;
    }while(std::next_permutation(discoveries.begin(),discoveries.end()));
    assert(expandedOrders==5040);
    {Log old;std::istringstream in("1 7");assert(old.read(in)&&old.has(Receipt::Archive)&&!old.compass());
        for(auto bad:{"1 8","2 256","2 0","3 8","2 8 trailing"}){std::istringstream b(bad);assert(!old.read(b)&&old.has(Receipt::Archive));}}
    {Log l;Evidence e{7,7,2,true,true};lifebloom::Progression bank;std::int64_t copper=2*block,crystal=block;
        assert(bank.earn(lifebloom::Progression::MaxCredits));
        assert(!l.file(Receipt::WaystoneRepair,e,true,block,copper,crystal,bank)&&copper==2*block&&crystal==block);
        assert(bank.spend(100));
        assert(!l.file(Receipt::WaystoneRepair,e,true,block,copper,copper,bank));
        --copper;assert(!l.file(Receipt::WaystoneRepair,e,true,block,copper,crystal,bank)&&crystal==block);}
    std::cout<<"PASS 5040 expansion discovery orders, 5 optional payouts, compass, stock and v1/v2 migrations\n";
    assert(itineraries==120);
    std::cout<<"PASS 120 flexible dispatch orders, wallet and stock transactions, and persistence\n";
}
