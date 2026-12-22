#include "../src/world-threads.hpp"
#include "../src/field-kits.hpp"
#include <cassert>
#include <sstream>
#include <iostream>
#include <limits>

int main(){
    const std::uint64_t seed=62108432;
    const auto sites=threads::layout(seed);
    assert(sites.coast);
    const auto same=threads::layout(seed);
    assert(sites.at(threads::Place::Sounding).x==same.at(threads::Place::Sounding).x);
    const auto other=threads::layout(seed+1);
    assert(sites.at(threads::Place::Ridge).x!=other.at(threads::Place::Ridge).x ||
        sites.at(threads::Place::Ridge).z!=other.at(threads::Place::Ridge).z);
    int coastCount=0, refugeCount=0;
    for(std::uint64_t i=0;i<36;++i){
        const auto s=threads::layout(seed+i);
        if(s.refuge){
            ++refugeCount;
            using enum threads::Place;
            const auto a=s.at(Refuge),b=s.at(Crown);
            assert(a.y>=25.25 && b.y>=25.25 && std::hypot(a.x-b.x,a.z-b.z)>=16.);
            threads::detail::TimberAt trees(seed+i);
            assert(!trees.blocks(a+Vec{0,1.05,0})&&!trees.blocks(b+Vec{0,1.05,0}));
        }
        if(!s.coast)continue;
        ++coastCount;
        const auto wet=s.at(threads::Place::Sounding),dry=s.at(threads::Place::Shore);
        assert(natural::surfaceHeight(wet.x,wet.z,seed+i)==s.wreckBed && s.wreckBed<wet.y && s.wreckBed>=17.5);
        assert(dry.y>24.5 && std::hypot(wet.x-dry.x,wet.z-dry.z)<145.);
    }
    assert(coastCount>=32 && refugeCount>=32);
    assert(sites.refuge&&same.at(threads::Place::Refuge)==sites.at(threads::Place::Refuge));
    // These seeds put the previous head-height cabinet anchor inside timber;
    // a stable quest location must be discoverable rather than hide in a trunk.
    for(const auto blockedSeed:{62108437u,62108440u,62108448u,62108456u,62108463u,62108470u,62108473u,62108531u}){
        using enum threads::Place;
        const auto chosen=threads::layout(blockedSeed);
        const auto reload=threads::layout(blockedSeed);
        threads::detail::TimberAt wood(blockedSeed);
        assert(chosen.coast);
        for(auto station:{Ridge,Shore}){
            const auto point=chosen.at(station);
            assert(point==reload.at(station)&&!wood.blocks(point+Vec{0,1.05,0}));
        }
        assert(!wood.blocks(chosen.at(Notch)+Vec{0,.145,0}));
    }
    using threads::detail::firmGround;
    const auto raisedCorners=[](double x,double z){return x==0.&&z==0.?25.:27.;};
    assert(!firmGround({0,25,0},raisedCorners,.95));
    const auto wetCell=[](double,double){return 21.95;};
    const auto buriedCorner=[](double x,double z){return x==1.&&z==1.?22.10:21.95;};
    assert(threads::detail::recorderVoxelWet(.5,.5,wetCell));
    assert(!threads::detail::recorderVoxelWet(.5,.5,buriedCorner));
    const auto twoBasins=[](double x,double z){
        if(std::abs(z-.5)>4.)return 30.;
        if(std::abs(x-60.5)<=4.||std::abs(x-204.5)<=4.)return 20.;
        if(std::abs(x-218.5)<=4.)return 25.5;
        return 30.;
    };
    const auto paired=threads::detail::findCoast(twoBasins,[](Vec){return true;});
    assert(paired&&paired->wreck.x==204.5&&paired->station.x>=215.5);
    for(std::uint64_t i=0;i<64;++i){
        using enum threads::Place;
        const auto s=threads::layout(seed+i);
        auto a=s.at(Glade), b=s.at(Notch);
        double previous=a.y;
        for(int j=1;j<=12;++j){
            const auto q=a+(b-a)*(double(j)/12.);
            const auto y=natural::surfaceHeight(q.x,q.z,seed+i);
            assert(y>25. && std::abs(y-previous)<.25);
            previous=y;
        }
    }
    lifebloom::Progression wallet;
    threads::Progress p;
    assert(!p.anyComplete());
    const auto contact=[&](threads::Place place,double size,bool diving){
        return threads::Contact{sites.at(place),size,true,!diving,diving,false};
    };
    const auto visit=[&](threads::Place place,double size=1.,bool diving=false){
        return threads::observe(p,sites,contact(place,size,diving),wallet);
    };
    auto air=contact(threads::Place::Ridge,1.,false);
    air.flying=true;
    assert(threads::observe(p,sites,air,wallet).moved==0);
    air.flying=false;air.surface=false;
    assert(threads::observe(p,sites,air,wallet).moved==0);
    // Side stories can be finished first, without ever pinning a quest.
    assert(visit(threads::Place::Glade).moved==4);
    assert(visit(threads::Place::Notch).moved==0);
    assert(visit(threads::Place::Notch,.25).moved==0);
    const auto readNotch=[&](double size,bool diving=false){
        using enum threads::Place;
        return threads::observe(p,sites,contact(Notch,size,diving),wallet,Notch);
    };
    assert(readNotch(1.).moved==0);
    assert(readNotch(.25,true).moved==0);
    assert(readNotch(.25).moved==4);
    assert(readNotch(.25).moved==0);
    assert(visit(threads::Place::Glade,.5).moved==0);
    assert(visit(threads::Place::Glade).paid==4);
    assert(visit(threads::Place::Glade).paid==0);
    assert(p.stage[0]==0 && p.stage[2]==3 && wallet.balance()==18);
    assert(visit(threads::Place::Sounding).moved==0);
    const auto recover=[&](threads::Contact c){
        return threads::observe(p,sites,c,wallet,threads::Place::Sounding);
    };
    assert(visit(threads::Place::Sounding,1.,true).moved==0);
    assert(recover(contact(threads::Place::Sounding,1.,false)).moved==0);
    assert(recover(contact(threads::Place::Sounding,.25,true)).moved==0);
    auto distant=contact(threads::Place::Sounding,1.,true);distant.feet.x+=4;
    assert(recover(distant).moved==0);
    assert(recover(contact(threads::Place::Sounding,1.,true)).moved==2);
    assert(recover(contact(threads::Place::Sounding,1.,true)).moved==0);
    assert(visit(threads::Place::Shore).moved==2);
    assert(visit(threads::Place::Camp).paid==0);
    using threads::Place;
    assert(threads::observe(p,sites,contact(Place::TideDesk,1.,false),wallet,Place::Camp).moved==0);
    assert(threads::observe(p,sites,contact(Place::TideDesk,.25,false),wallet,Place::TideDesk).moved==0);
    assert(threads::observe(p,sites,contact(Place::TideDesk,1.,false),wallet,Place::TideDesk).paid==2);
    assert(p.tideLogFiled());
    assert(threads::observe(p,sites,contact(Place::TideDesk,1.,false),wallet,Place::TideDesk).paid==0);
    assert(p.stage[0]==0 && wallet.balance()==36);
    using enum threads::Place;
    assert(threads::signalStation(p)==Ridge);
    assert(visit(Ridge).moved==0 && visit(Shore).moved==0);
    const auto activate=[&](threads::Place site,threads::Contact c){
        return threads::observe(p,sites,c,wallet,site);
    };
    assert(activate(Shore,contact(Shore,1.,false)).moved==0);
    assert(activate(Camp,contact(Camp,1.,false)).moved==0 && !p.warningRaised());
    assert(activate(Ridge,contact(Camp,1.,false)).moved==0);
    assert(activate(Ridge,contact(Ridge,.25,false)).moved==0);
    assert(activate(Ridge,contact(Ridge,1.,true)).moved==0);
    assert(activate(Ridge,contact(Ridge,1.,false)).moved==1);
    assert(threads::signalStation(p)==Shore);
    assert(activate(Ridge,contact(Ridge,1.,false)).moved==0);
    assert(visit(Shore).moved==0);
    assert(activate(Shore,contact(Shore,1.,false)).moved==1);
    assert(threads::signalStation(p)==Camp && !p.warningRaised());
    assert(visit(Camp).paid==0 && p.stage[0]==2);
    // The visible beacon is three metres east of Base Camp. An approach
    // 2.75 m east of the beacon can reach its handle from outside the
    // base's old 5.5 m radius. A far-side request cannot skip that range.
    auto farSide=contact(Camp,1.,false);farSide.feet.x-=3.;
    auto eastPath=contact(Camp,1.,false);eastPath.feet.x+=5.75;
    auto raised=activate(Camp,eastPath);
    assert(raised.moved==1 && raised.paid==1 && p.warningRaised());
    assert(activate(Camp,contact(Camp,1.,false)).paid==0);
    assert(!threads::signalStation(p));
    threads::Progress outOfReach;
    outOfReach.stage[0]=2;
    assert(threads::observe(outOfReach,sites,farSide,wallet,Camp).moved==0);
    assert(wallet.balance()==54);
    // Pin a still-active story separately from the completed journey above.
    p.stage[1]=2;
    p.paid&=~2u;
    p.tracking=1;
    std::ostringstream state;threads::write(state,p);
    std::istringstream in(state.str().substr(std::string_view("world_threads ").size()));
    threads::Progress copy;
    assert(threads::read(in,copy) && p.stage==copy.stage && p.paid==copy.paid && p.tracking==copy.tracking);
    // Old completed tide logs still display at the chart desk without a second payout.
    std::istringstream oldLog("1 1 2 0 3 0");
    threads::Progress filed;
    assert(threads::read(oldLog,filed)&&filed.tideLogFiled()&&filed.claimed(1)&&filed.tracking==-1);
    // Older builds had an automatic notch visit. Saved stages remain valid.
    std::istringstream oldNotch("1 2 0 0 0 2");
    threads::Progress carried;
    assert(threads::read(oldNotch,carried) && carried.stage[2]==2);
    lifebloom::Progression carriedWallet;
    assert(threads::observe(carried,sites,contact(Glade,1.,false),carriedWallet).paid==4);
    assert(carriedWallet.balance()==18);
    std::istringstream bad("1 1 7 0 1 3");assert(!threads::read(bad,copy) && copy.stage==p.stage);
    std::istringstream future("2 -1 0 0 0 0");assert(!threads::read(future,copy));
    std::istringstream extra("1 -1 0 0 0 0 x");assert(!threads::read(extra,copy));
    // Full wallets leave the payout pending rather than losing or duplicating it.
    threads::Progress cap; cap.stage[0]=2;cap.tracking=0;
    lifebloom::Progression full;
    assert(full.earn(lifebloom::Progression::MaxCredits));
    auto end=threads::observe(cap,sites,contact(Camp,1.,false),full,Camp);
    assert(end.moved==1 && end.paid==0 && !cap.claimed(0) && cap.warningRaised() && cap.tracking==-1);
    assert(cap.anyComplete()&&!cap.claimed(0));
    fieldkit::Locker locker;
    assert(locker.buy(fieldkit::Kit::Fin,true,cap.anyComplete(),full)==fieldkit::Purchase::Installed);
    assert(threads::observe(cap,sites,contact(threads::Place::Camp,1.,false),full).paid==1);
    assert(full.balance()==lifebloom::Progression::MaxCredits);
    assert(threads::observe(cap,sites,contact(threads::Place::Camp,1.,false),full).paid==0);
    // Both final activities can coexist; the desk cannot raise the warning.
    threads::Progress concurrent;
    concurrent.stage[0]=concurrent.stage[1]=2;
    lifebloom::Progression purse;
    assert(purse.earn(lifebloom::Progression::MaxCredits));
    const auto file=threads::observe(concurrent,sites,contact(TideDesk,1.,false),purse,TideDesk);
    assert(file.moved==2 && file.paid==0 && concurrent.tideLogFiled() && !concurrent.warningRaised());
    assert(purse.spend(18));
    assert(threads::observe(concurrent,sites,contact(Camp,1.,false),purse).paid==2);
    assert(threads::observe(concurrent,sites,contact(Camp,1.,false),purse).paid==0);
    // Keep claims across a world with no current sounding. A paid receipt
    // is never minted a second time; earned-but-pending credit remains earned.
    threads::Sites inland=sites;
    inland.coast=false;
    threads::Progress pending;
    std::istringstream oldPending("1 -0 -0 -0 3 -0");
    assert(threads::read(oldPending,pending)&&pending.tracking==0&&pending.tideLogFiled());
    lifebloom::Progression pendingWallet;
    const auto pendingDone=threads::observe(pending,inland,contact(Camp,1.,false),pendingWallet);
    assert(pendingDone.moved==0&&pendingDone.paid==2&&pendingWallet.balance()==18);
    assert(threads::observe(pending,inland,contact(Camp,1.,false),pendingWallet).paid==0);
    std::ostringstream canonical;
    threads::write(canonical,pending);
    assert(canonical.str()=="world_threads 1 0 2 0 3 0\n");
    // The land story neither needs a coast nor a completed main mission.
    auto land=sites;land.coast=false;
    threads::Progress refuge;
    lifebloom::Progression trailWallet;
    const auto handle=[&](Place site,std::optional<Place> object={}){
        return threads::observe(refuge,land,contact(site,1.,false),trailWallet,object);
    };
    assert(!handle(Crown,Crown).moved);
    assert(handle(Refuge).moved==8 && refuge.stage[0]==0);
    assert(!handle(Crown).moved && handle(Crown,Crown).moved==8);
    assert(!handle(Refuge).moved && handle(Refuge,Refuge).paid==8);
    assert(!handle(Refuge,Refuge).paid && trailWallet.balance()==24);
    std::ostringstream state2;
    threads::write(state2,refuge);
    assert(state2.str()=="world_threads 2 -1 8 0 0 0 3\n");
    std::istringstream saved(state2.str().substr(std::string_view("world_threads ").size()));
    threads::Progress restored;
    assert(threads::read(saved,restored)&&restored.claimed(3)&&restored.stage[3]==3);
    std::istringstream falseReceipt("2 -1 8 0 0 0 2");
    assert(!threads::read(falseReceipt,restored) && restored.stage[3]==3);
    land.refuge=false;refuge={};
    assert(!handle(Refuge).moved);
    const double nan=std::numeric_limits<double>::quiet_NaN();
    auto invalid=sites;
    invalid.point[static_cast<std::size_t>(Ridge)].y=nan;
    threads::Progress unavailable;
    lifebloom::Progression fresh;
    assert(!threads::observe(unavailable,invalid,contact(Ridge,1.,false),fresh,Ridge).moved);
    assert(!p.claimed(-1)&&!p.claimed(99));
    std::cout<<"PASS 36 coast searches, 64 dry Small Road routes, optional quest order, explicit interactions, existing saves and exact wallet receipts\n";
}
