#pragma once
#include "keel-survey.hpp"
#include "world-threads.hpp"
#include <istream>
#include <ostream>

namespace keeper_dispatch {
// The journal reads these milestones from the world, not from a second
// mandatory quest state. Previously completed outings count in any order.
enum class Lead { Signal, Wreck, Rubbing, Keel, Refuge, Return, Closed, Unavailable };
enum class Receipt : unsigned { Archive=1, TideChart=2, RepairSupply=4,
    HiddenRoad=8, DeepLantern=16, HabitatSurvey=32, TrenchChart=64, WaystoneRepair=128 };
struct Evidence {
    unsigned hosts{},nested{}; // bit 0 coast, 1 root, 2 waystone
    int gardens{};
    bool wreck{},keel{};
    bool discovered(unsigned mask) const{return (hosts&mask)==mask;}
};
inline constexpr std::array<Receipt,5> Expanded{Receipt::HiddenRoad,Receipt::DeepLantern,
    Receipt::HabitatSurvey,Receipt::TrenchChart,Receipt::WaystoneRepair};
inline constexpr std::array<int,5> ExpandedPay{20,24,10,14,16};
inline constexpr unsigned Coast=1u,Root=2u,Waystone=4u;
inline bool ready(Receipt r,const Evidence& e){
    switch(r){
        case Receipt::HiddenRoad:return e.discovered(Coast|Root|Waystone);
        case Receipt::DeepLantern:return e.wreck&&e.keel&&e.gardens>=2;
        case Receipt::HabitatSurvey:return e.discovered(Root)&&(e.nested&Root)!=0;
        case Receipt::TrenchChart:return e.wreck&&e.keel;
        case Receipt::WaystoneRepair:return e.discovered(Waystone);
        default:return false;
    }
}
inline int payment(Receipt r){
    for(std::size_t i=0;i<Expanded.size();++i)if(Expanded[i]==r)return ExpandedPay[i];
    return 0;
}
inline constexpr int RequiredMarks=2, IronBlocks=3, QuartzBlocks=2;
inline constexpr int ArchivePay=12, TideChartPay=8, RepairSupplyPay=10;
inline constexpr std::array names{"A Light Inland","Tide-pool Survey","Lantern Repair Stock",
    "I. The Hidden Road","II. Lanterns Below","Rootheart Habitat","Echo Trench Chart","Waystone Restoration"};
inline constexpr int Count=int(names.size());

class Log {
    unsigned receipts{};
public:
    bool has(Receipt r) const{return (receipts&unsigned(r))!=0;}
    int clues(const threads::Progress& stories,const keel_survey::Log& keel) const{
        return int(stories.warningRaised())+int(stories.tideLogFiled())+
            int(stories.stage[2]==threads::stories[2].count)+
            int(keel.stage()==keel_survey::Stage::Calibrated)+
            int(stories.stage[3]==threads::stories[3].count);
    }
    Lead next(const threads::Progress& stories,const threads::Sites& sites,const keel_survey::Log& keel) const{
        if(has(Receipt::Archive))return Lead::Closed;
        if(!sites.coast||!sites.refuge)return Lead::Unavailable;
        if(!stories.warningRaised())return Lead::Signal;
        if(!stories.tideLogFiled())return Lead::Wreck;
        if(stories.stage[2]!=threads::stories[2].count)return Lead::Rubbing;
        if(keel.stage()!=keel_survey::Stage::Calibrated)return Lead::Keel;
        if(stories.stage[3]!=threads::stories[3].count)return Lead::Refuge;
        return Lead::Return;
    }
    bool archive(Lead lead,bool atDesk,lifebloom::Progression& wallet){
        if(lead!=Lead::Return||!atDesk||has(Receipt::Archive)||!wallet.earn(ArchivePay))return false;
        receipts|=unsigned(Receipt::Archive);
        return true;
    }
    bool tideChart(int observations,bool atCamp,lifebloom::Progression& wallet){
        if(observations<RequiredMarks||!atCamp||has(Receipt::TideChart)||!wallet.earn(TideChartPay))return false;
        receipts|=unsigned(Receipt::TideChart);
        return true;
    }
    bool repairSupply(bool atCamp,std::int64_t block,std::int64_t& iron,std::int64_t& quartz,lifebloom::Progression& wallet){
        if(!atCamp||has(Receipt::RepairSupply)||block<=0||&iron==&quartz||
           iron/block<IronBlocks||quartz/block<QuartzBlocks||!wallet.earn(RepairSupplyPay))return false;
        // Affordability bounds imply products fit in int64 before subtraction.
        iron-=block*IronBlocks;quartz-=block*QuartzBlocks;
        receipts|=unsigned(Receipt::RepairSupply);
        return true;
    }
    bool compass() const{return has(Receipt::HiddenRoad)&&has(Receipt::DeepLantern);}
    bool file(Receipt r,const Evidence& evidence,bool atCamp,std::int64_t block,
              std::int64_t& copper,std::int64_t& quartz,lifebloom::Progression& wallet){
        const int reward=payment(r);
        if(!atCamp||has(r)||!reward||!ready(r,evidence)||!wallet.canEarn(reward))return false;
        if(r==Receipt::WaystoneRepair&&(block<=0||&copper==&quartz||copper/block<2||quartz/block<1))return false;
        if(!wallet.earn(reward))return false;
        if(r==Receipt::WaystoneRepair){copper-=2*block;quartz-=block;}
        receipts|=unsigned(r);return true;
    }
    void write(std::ostream& out) const{if(receipts)out<<"keeper_dispatch "<<(receipts<=7?1:2)<<" "<<receipts<<'\n';}
    bool read(std::istream& in){
        int schema{};
        unsigned value{};
        if(!(in>>schema>>value)||(schema!=1&&schema!=2)||value==0||value>(schema==1?7u:255u)||(schema==2&&value<=7u))return false;
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        receipts=value;return true;
    }
};
}
