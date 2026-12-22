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
    assert(itineraries==120);
    std::cout<<"PASS 120 flexible dispatch orders, wallet and stock transactions, and persistence\n";
}
