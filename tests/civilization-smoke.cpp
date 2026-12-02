#include "../src/civilization.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool pass,const char* text){if(!pass)throw std::runtime_error(text);}
int main(){
    using namespace civilization;
    int cases=0;
    for(double cell:{1.,.25,1./65536.}){
        check(guardEncounterScale(cell,cell),"same-scale guardian denied");
        check(guardEncounterScale(.5*cell,cell)&&guardEncounterScale(2.*cell,cell),"guard boundary denied");
        check(!guardEncounterScale(.24*cell,cell)&&!guardEncounterScale(4.*cell,cell),"cross-scale guardian admitted");
    }
    check(!guardEncounterScale(1.,1./65536.),"macro creature hunts micro guard");
    check(!guardEncounterScale(0.,0.),"zero guard scale admitted");
    for(int role=0;role<3;++role){
        const auto& o=offer(role);
        std::array<std::int64_t,ItemLimit> bag{};
        int trust=0;
        greet(trust);greet(trust);check(trust==1,"repeated greeting inflated reputation");
        check(exchange(bag,role,trust)==Exchange::Insufficient && trust==1,"free reward");
        bag[o.input]=o.cost*FullBlock;
        bag[o.output]=InventoryLimit;
        const auto full=bag;
        check(exchange(bag,role,trust)==Exchange::Full && bag==full && trust==1,"full inventory lost payment");
        bag[o.output]=0;
        check(exchange(bag,role,trust)==Exchange::Done,"valid trade failed");
        check(bag[o.input]==0 && bag[o.output]==o.quantity*FullBlock && trust==3,"unbalanced trade");
        const auto empty=bag;
        check(exchange(bag,role,trust)==Exchange::Insufficient && bag==empty,"duplicate reward");
        for(int i=0;i<100;++i){
            bag[o.input]=o.cost*FullBlock;
            check(exchange(bag,role,trust)==Exchange::Done,"repeated funded exchange failed");
            check(bag[o.input]==0 && trust<=100,"balance/reputation bounds");
            ++cases;
        }
        check(trust==100,"trust cap not reached");
        for(int i=0;i<1000;++i)for(bool night:{false,true}){
            check(patrolPost(role,i,night)>=0 && patrolPost(role,i,night)<16,"invalid route");
            check(restDuration(role,i,night)>0,"invalid rest");
            ++cases;
        }
    }
    for(bool armed:{false,true})for(int health:{0,25,109,110})for(bool defending:{false,true})for(double attack:{-1.,0.,.5}){
        check(peaceful(armed,health,defending,attack)==(!armed&&health==110&&!defending&&attack<0),"unsafe peaceful eligibility");
        ++cases;
    }
    std::cout<<"PASS: "<<cases<<" civilization scenarios; atomic trade, capped reputation, schedules and combat precedence\n";
}
