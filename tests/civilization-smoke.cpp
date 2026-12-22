#include "../src/civilization.hpp"
#include "../src/goblin-perception.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool pass,const char* text){if(!pass)throw std::runtime_error(text);}
int main(){
    using namespace civilization;
    int cases=0;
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
    {
        bool defending=false;
        double grace=0.;
        check(!defenseUpdate(defending,grace,.1,false,true)&&!defending,"distant alarm locked trade");
        check(!defenseUpdate(defending,grace,.1,true,false)&&!defending,"sight without cause triggered defense");
        check(defenseUpdate(defending,grace,.1,true,true)&&defending,"nearby confirmed alarm did not trigger");
        check(defenseUpdate(defending,grace,.1,true,false)&&defending,"local defender dropped its guard in encounter");
        check(!defenseUpdate(defending,grace,.1,false,true)&&defending,"defender pursued out-of-range Witness");
        check(!peaceful(false,110,defending,-1.),"guard accepted trade during stand-down");
        check(!defenseUpdate(defending,grace,.5,false,true)&&!defending&&peaceful(false,110,defending,-1.),
              "distant Witness left permanent unavailability");
        cases+=7;
    }
    {
        bool alert=false;
        double quiet=0.;
        check(chestAlert(alert,quiet,10.,false,.05)==ChestAlert::Entered,"chest alert not entered");
        check(chestAlert(alert,quiet,10.,false,.05)==ChestAlert::Unchanged,"nearby visitor repeatedly reentered alert");
        check(chestAlert(alert,quiet,17.,false,4.)==ChestAlert::Unchanged,"stand-down ended early");
        check(chestAlert(alert,quiet,14.,false,3.)==ChestAlert::Unchanged&&quiet==0.,"middle range retained stale quiet time");
        check(chestAlert(alert,quiet,17.,false,3.)==ChestAlert::Unchanged&&alert,"nonconsecutive quiet cleared alert");
        check(chestAlert(alert,quiet,17.,true,3.)==ChestAlert::Unchanged&&quiet==0.,"fighting advanced stand-down");
        check(chestAlert(alert,quiet,17.,false,6.)==ChestAlert::Cleared&&!alert,"full continuous quiet did not clear alert");
        cases+=7;
    }
    {
        double blocked=0.;
        check(!obstructionStep(blocked,.75,false,false),"detour fired before the blocked window");
        check(obstructionStep(blocked,.05,false,false),"stalled guard never requested sidestep");
        check(!obstructionStep(blocked,1.3,false,true),"duplicate detour replaced a committed sidestep");
        check(obstructionStep(blocked,.55,false,false)&&!patrolStalled(blocked),"stale detour could not retry");
        check(!obstructionStep(blocked,.3,false,true)&&patrolStalled(blocked),
              "failed detours prevented selecting a different patrol post");
        check(!obstructionStep(blocked,.05,true,true)&&blocked==0.&&!patrolStalled(blocked),
              "successful ground movement didn't reset the obstruction clock");
        cases+=6;
    }
    check(socialPrompt("Sentinel",false,true,false,"Circle")=="Goblin Sentinel | Circle Greet",
          "gamepad name not used for guardian greeting");
    check(socialPrompt("Merchant",false,true,true,"F")=="Goblin Merchant | F Trade",
          "remapped input not used for merchant trade");
    check(socialPrompt("Forager",true,true,false,"E")=="Goblin Forager | Holster",
          "armed prompt offers trade");
    check(socialPrompt("Sentinel",false,false,true,"E")=="Goblin Sentinel | Unavailable",
          "unavailable guardian still advertised trade");
    check(coolSuspicion(1.,8.)==0. && std::abs(coolSuspicion(.7,2.)-.4)<1e-10,
          "offscreen suspicion failed to decay at the active rate");
    cases+=5;
    using goblinperception::canSeeDirection;
    check(canSeeDirection({0.,.3,1.},0.,0.),"forward target unseen");
    check(!canSeeDirection({0.,0.,-1.},0.,0.),"rear target seen");
    check(!canSeeDirection({1.,0.,0.},0.,0.),"side target seen without head turn");
    check(canSeeDirection({1.,0.,0.},0.,.95),"head turn did not expose flank");
    check(!canSeeDirection({0.,1.,0.},0.,0.),"directly overhead target seen");
    check(canSeeDirection({0.,0.,1.},2*Pi,0.),"yaw wrap changed visibility");
    for(double sign:{-1.,1.}){
        const double at51=sign*51.*Pi/180.,at53=sign*53.*Pi/180.;
        check(canSeeDirection({std::sin(at51),0.,std::cos(at51)},0.,0.),"inside cone rejected");
        check(!canSeeDirection({std::sin(at53),0.,std::cos(at53)},0.,0.),"outside cone accepted");
    }
    cases+=10;
    for(double scale:{.02,1.,8.}){
        const Vec eyes{0.,scale,0.};
        bool blocked=false;
        int rays=0;
        const auto occluded=[&](Vec origin,Vec direction,double reach){
            ++rays;
            check(length(origin-eyes)<1e-8,"ray starts outside eye position");
            check(std::abs(length(direction)-1.)<1e-8,"sight ray is not normalized");
            check(std::abs(reach-3.84*scale)<1e-8,"sight ray endpoint not scale-aware");
            return blocked;
        };
        check(!goblinperception::sees(eyes,eyes+Vec{0.,0.,-4.*scale},0.,0.,scale,occluded)&&rays==0,
              "behind-head target unnecessarily raycast");
        check(!goblinperception::sees(eyes,eyes+Vec{0.,0.,.005*scale},0.,0.,scale,occluded)&&rays==0,
              "near-zero ray attempted");
        check(goblinperception::sees(eyes,eyes+Vec{0.,0.,4.*scale},0.,0.,scale,occluded)&&rays==1,
              "visible target not acquired");
        blocked=true;
        check(!goblinperception::sees(eyes,eyes+Vec{0.,0.,4.*scale},0.,0.,scale,occluded)&&rays==2,
              "occluded target acquired");
        cases+=4;
    }
    {
        const Vec eyes{0.,1.,0.};
        int rays=0;
        double reach=0.;
        const auto blocked=[&](Vec,Vec,double d){++rays;reach=d;return d>.04;};
        check(!goblinperception::sees(eyes,eyes+Vec{0.,0.,.08},0.,0.,1.,blocked) &&
              rays==1 && reach>.04,"nearby wall ignored by a zero-length eye ray");
        check(!goblinperception::sees(eyes,eyes+Vec{0.,2.,.30},0.,0.,1.,blocked) && rays==1,
              "guard raycast to almost vertical rooftop target");
        check(!goblinperception::sees(eyes,eyes+Vec{0.,-2.,.30},0.,0.,1.,blocked) && rays==1,
              "guard raycast to almost vertical cellar target");
        const auto noBlock=[&](Vec,Vec,double){++rays;return false;};
        check(goblinperception::sees(eyes,eyes+Vec{0.,2.,3.},0.,0.,1.,noBlock) && rays==2,
              "guard cannot see ordinary uphill approaches");
        cases+=4;
    }
    {
        goblinperception::VisitorNotice glance;
        const auto visible=[](){return true;};
        const Vec visitor{1,0,2};
        glance.update(1.,0,true,visitor,visible);
        check(glance.pausing(1.),"first eligible sentinel glance did not stop");
        glance.update(1.03,0,false,visitor,visible);
        check(!glance.pausing(1.03) && !glance.watching(1.03),"left range but was still watched");
        glance.update(1.10,0,true,visitor,visible);
        check(glance.watching(1.10) && !glance.pausing(1.10),"boundary return froze the sentinel again");
        glance.update(2.5,0,false,visitor,visible);
        glance.update(2.55,0,true,visitor,visible);
        check(glance.pausing(2.55),"later sentinel reacquisition never paused again");
        cases+=4;
    }
    for(int role=0;role<3;++role){
        goblinperception::VisitorNotice glance;
        int rayCalls=0;
        bool see=false;
        const auto visible=[&](){++rayCalls;return see;};
        const Vec first{1,0,2},hidden{2,0,1};
        glance.update(1.,role,true,first,visible);
        check(!glance.watching(1.),"occluded visitor got noticed");
        glance.update(1.01,role,true,first,visible);
        check(rayCalls==1,"neutral glances raycast every frame");
        see=true;
        glance.update(1.25,role,true,first,visible);
        check(glance.watching(1.25) && glance.lastSeen==first,"visible visitor not remembered");
        check(glance.pausing(1.25)==(role==0),"wrong role paused to look");
        glance.update(1.50,role,true,first,visible);
        check(!glance.pausing(1.55),"repeated observation extended the pause");
        see=false;
        glance.update(1.75,role,true,hidden,visible);
        check(glance.lastSeen==first,"loss of visibility tracked unseen visitor");
        check(glance.watching(2.20)==(role==1),"role-specific patience not respected");
        check(!glance.watching(2.60),"visitor attention did not expire");
        glance.update(1.80,role,false,hidden,visible);
        check(!glance.watching(1.8) && !glance.pausing(1.8),"ineligible visitor state not cleared");
        cases+=9;
    }
    double previousPeak=-1.;
    for(int hz:{30,60,120}){
        double b=0.;
        for(int i=0;i<hz/3;++i)b=goblinperception::braceStep(b,1./hz,true);
        check(b>.98 && b<1.,"brace did not rise smoothly within the limit");
        if(previousPeak>=0.)check(std::abs(b-previousPeak)<1e-12,"brace depends on simulation cadence");
        previousPeak=b;
        for(int i=0;i<hz/2;++i)b=goblinperception::braceStep(b,1./hz,false);
        check(b>=0. && b<.02,"brace did not release with lost sight");
        cases+=3;
    }
    std::cout<<"PASS: "<<cases<<" civilization scenarios; atomic trade, capped reputation, schedules, combat precedence and directional sight\n";
}
