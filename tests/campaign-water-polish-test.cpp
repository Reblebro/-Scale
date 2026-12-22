#include "../src/campaign-sub.hpp"
#include "../src/campaign-swim.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>

int main(){
    constexpr double inf=std::numeric_limits<double>::infinity();
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double giant=std::numeric_limits<double>::max();
    const auto wet=[](Vec){return true;};
    const auto clear=[](Box){return true;};
    const auto path=[](Vec,Vec){return true;};
    const auto sweep=[](Vec,double,int,double distance){
        assert(std::isfinite(distance));return distance;
    };

    const auto bounded=campaign_water::bounded({giant,inf,giant});
    assert(bounded.x>0&&bounded.z>0&&bounded.y==0&&std::abs(length(bounded)-campaign_water::MaxSpeed)<1.e-12);

    // Sample the field independently of movement/collision. The smaller bands
    // should turn neighboring currents without creating sources or sinks.
    constexpr std::uint64_t seed=0x80d75b22d2e4a461ull;
    constexpr double h=.001;
    double maxCurl=0.;
    for(double x=-90.;x<=90.;x+=3.7)for(double z=-90.;z<=90.;z+=2.9){
        const Vec p{x,24.,z};
        const auto sample=[&](Vec at){return campaign_water::current(at,seed);};
        const auto here=sample(p);
        const auto dx=(sample(p+Vec{h,0,0})-sample(p-Vec{h,0,0}))/(2.*h);
        const auto dz=(sample(p+Vec{0,0,h})-sample(p-Vec{0,0,h}))/(2.*h);
        assert(here.y==0.&&length(here)<campaign_water::MaxSpeed);
        assert(std::abs(dx.x+dz.z)<2.e-9);
        assert(length(sample({p.x,10.,p.z})-here*(.48/(1.-.52*(1./15.)*(1./15.)*(3.-2./15.))))<1.e-12);
        maxCurl=std::max(maxCurl,std::abs(dx.z-dz.x));
    }
    assert(maxCurl>.035); // greater than the original long bands alone allow
    assert(campaign_water::current({48.,24.,77.},seed)!=
           campaign_water::current({48.,24.,77.},seed^(std::uint64_t{1}<<63)));
    const auto outer=campaign_water::current({giant,24.,giant},seed);
    assert(campaign_water::finite(outer)&&length(outer)>0.&&length(outer)<campaign_water::MaxSpeed);

    campaign_swim::State q;
    Vec feet{1,2,3}, original=feet;
    const auto step=[&](double dt,Vec controls={},double rise=0.,double fin=1.){
        return campaign_swim::advance(q,feet,1.,1.5,dt,controls,rise,false,1.,wet,sweep,{},fin);
    };
    assert(!step(-.10,{-1,0,0})&&feet==original&&!q.active);
    assert(step(1./60,{nan,0,inf},nan,nan)&&feet==original&&q.velocity==Vec{});
    q.velocity={0,nan,0};
    assert(step(1./60)&&feet==original&&q.velocity==Vec{});
    assert(step(1./60.,{giant,0,giant})&&feet.x>original.x&&feet.z>original.z);
    const Vec beforeStall=feet;
    assert(step(.8,{1,0,0})&&feet.x>beforeStall.x&&feet.x-beforeStall.x<.1);
    int terrainQueries=0;
    const auto countTerrain=[&](Vec p){++terrainQueries;return wet(p);};
    assert(!campaign_swim::advance(q,feet,0.,1.5,.02,{},0.,false,1.,countTerrain,sweep));
    assert(!q.active&&terrainQueries==0);

    using namespace campaign_sub;
    State s;
    s.position=Vec{2048-HullRadius,10.,-2048+HullRadius};
    assert(validRecord(*s.position,0.));
    assert(!validRecord(*s.position+Vec{.0001,0,0},0.));
    std::stringstream encoded;
    encoded<<std::fixed<<std::setprecision(3);
    write(encoded,s);
    assert(encoded.precision()==3&&(encoded.flags()&std::ios::floatfield)==std::ios::fixed);
    std::string key;encoded>>key;
    State restored;
    restored.searchCooldown=2.;restored.boardingFeet={1,2,3};restored.velocity={1,0,0};
    assert(key=="scout1"&&read(encoded,restored));
    assert(restored.position==s.position&&restored.searchCooldown==0.&&restored.boardingFeet==Vec{});
    State precision;
    precision.position=Vec{35.292168367552001,14.085934124156001,-18.590903547844};
    std::stringstream normal;
    normal.precision(4);
    write(normal,precision);normal>>key;
    State rePrecise;
    assert(key=="scout1"&&read(normal,rePrecise)&&rePrecise.position==precision.position);
    assert(!navigable({2047,12,0},wet,clear));
    terrainQueries=0;
    State absent;
    assert(!moor(absent,{0,nan,0},0.,countTerrain,clear,path)&&terrainQueries==0&&!absent.position);

    State craft;
    craft.position=Vec{0,12,0};craft.piloting=true;
    craft.velocity={0,0,nan};
    assert(!exitPoint(craft,wet,path));
    advance(craft,1./60.,1,0,0,0.,wet,clear);
    assert(std::isfinite(craft.position->z)&&craft.position->z<0.);
    State invalidBoost, stock;
    invalidBoost.position=stock.position=Vec{0,12,0};
    invalidBoost.piloting=stock.piloting=true;
    advance(invalidBoost,1./60.,1,0,0,0.,wet,clear,{},nan);
    advance(stock,1./60.,1,0,0,0.,wet,clear);
    assert(invalidBoost.position==stock.position&&invalidBoost.velocity==stock.velocity);
    craft.awaitingWaterCheck=true;
    const auto held=craft.position;
    advance(craft,1./30.,1,0,0,1.5,wet,clear);
    assert(craft.position==held&&!exitPoint(craft,wet,path));

    State slow,quick,reference;
    slow.position=quick.position=reference.position=Vec{0,12,0};
    slow.piloting=quick.piloting=reference.piloting=true;
    for(int i=0;i<30;++i)advance(slow,1./30.,1,0,0,2.,wet,clear);
    for(int i=0;i<120;++i)advance(quick,1./120.,1,0,0,2.,wet,clear);
    for(int i=0;i<1200;++i)advance(reference,1./1200.,1,0,0,2.,wet,clear);
    assert(length(*slow.position-*quick.position)<.001);
    assert(length(*slow.position-*reference.position)<.002);
    // Passive current in a synthetic water block must stop at its open
    // lateral boundary; a deliberate stroke can still leave.
    campaign_swim::State drifting;
    Vec edge{0,2,0};
    const auto pool=[](Vec p){return p.x<.01;};
    const auto east=[](Vec){return Vec{.52,0,0};};
    for(int i=0;i<80;++i)
        assert(campaign_swim::advance(drifting,edge,1.,1.5,1./60.,{},0.,false,1.,pool,sweep,east));
    assert(drifting.active&&edge.x>0&&edge.x<.01);
    assert(campaign_swim::advance(drifting,edge,1.,1.5,1./30.,{1,0,0},0.,false,1.,pool,sweep,east));
    assert(!drifting.active&&edge.x>.01);

    // A diver leaving the underside of suspended water surrenders swim
    // state on the crossing step without handing out a second displacement.
    campaign_swim::State sinking;
    const auto suspended=[](Vec p){return p.y>=2.65;};
    Vec fall{0,2.3,0};
    for(int i=0;i<100;++i){
        assert(campaign_swim::advance(sinking,fall,1.,1.5,1./60.,{},-1.,false,1.,suspended,sweep));
        if(!suspended(fall+Vec{0,1.5*.43,0})){
            assert(!sinking.active);
            break;
        }
    }
    assert(fall.y+1.5*.43<2.65);

    // Completing a diagonal swim step onto a low bank must not apply the
    // second lateral swim axis after feet have already landed on dry terrain.
    campaign_swim::State banking;
    banking.active=true;
    banking.velocity={2,0,2};
    Vec bankFeet{-.01,2,0};
    const auto shore=[](Vec p){return p.x<0;};
    const auto bank=[](Vec p,double,int axis,double d){
        if(axis==0&&d>0&&p.y<2.5&&p.x+d>0.)return -p.x;
        if(axis==1&&d<0&&p.x>=0.&&p.y+d<2.5)return 2.5-p.y;
        return d;
    };
    assert(campaign_swim::advance(banking,bankFeet,1.,1.5,1./30.,{1,0,1},0.,false,1.,shore,bank));
    assert(!banking.active&&bankFeet.x>0.&&bankFeet.y==2.5&&bankFeet.z==0.);

    // A shelf can block every shallow berth while leaving safe water just
    // deeper. Recovery may search those depths, without moving a placed sub.
    State shelf;
    const Vec swimmer{0,5,0};
    const auto belowShelf=[](Vec p){return std::hypot(p.x,p.z)<1.||p.y<4.;};
    assert(moor(shelf,swimmer,0.,belowShelf,clear,path));
    assert(shelf.position&&shelf.position->y<4.&&belowShelf(*shelf.position));
    const Vec stored=*shelf.position;
    assert(moor(shelf,swimmer+Vec{3,0,3},1.,wet,clear,path)&&shelf.position==stored);
    shelf.piloting=true;
    const auto diagonal=[&](Vec p){return p.x-stored.x>2.0&&p.z-stored.z<-2.0;};
    const auto corner=exitPoint(shelf,diagonal,path);
    assert(corner&&length(*corner-stored)>=3.15&&diagonal(*corner));
    const auto blockedDiagonal=[&](Vec,Vec){return false;};
    assert(!exitPoint(shelf,diagonal,blockedDiagonal));
    // A growth step inherits world velocity, not an instant size-factor
    // boost; shrinking the reverse transition must cap body-relative carry.
    campaign_swim::State grown, unchanged;
    grown.active=unchanged.active=true;
    grown.previousSize=unchanged.previousSize=.0625;
    grown.velocity=unchanged.velocity={2.,1.,0};
    Vec grownAt{0,8,0}, microAt=grownAt;
    assert(campaign_swim::advance(grown,grownAt,1.,1.5,1./120.,{},0.,false,1.,wet,sweep));
    assert(campaign_swim::advance(unchanged,microAt,.0625,1.5,1./120.,{},0.,false,.0625,wet,sweep));
    assert(grownAt.x>0&&length(grownAt-microAt)<1.e-12);
    campaign_swim::State shrunk;
    shrunk.active=true;shrunk.previousSize=1.;shrunk.velocity={3.,1.70,0};
    Vec shrunkAt{0,8,0};
    assert(campaign_swim::advance(shrunk,shrunkAt,.015625,1.5,1./120.,{},0.,false,.015625,wet,sweep));
    assert(shrunkAt.x>0&&shrunkAt.x<.0006&&shrunk.velocity.y<=1.75);

    // An open berth directly behind one shoulder used to be skipped by
    // the gap between the lateral and directly-rear search directions.
    const auto trench=[](Vec p){
        const auto h=std::atan2(p.x,-p.z);
        return h>2.18&&h<2.30&&std::hypot(p.x,p.z)<4.2&&p.y<8.;
    };
    State rear;
    assert(moor(rear,{0,5,0},0.,trench,clear,path));
    assert(rear.position&&rear.position->x>2.&&rear.position->z>2.&&trench(*rear.position));
    // A usable surface berth behind the swimmer wins over a deeper
    // forward pocket. A blocked path still allows the deeper fallback.
    const auto mixedBerths=[&](Vec p){
        const auto heading=std::atan2(p.x,-p.z);
        return (heading>2.18&&heading<2.30&&p.y>5.3&&p.y<6.1) ||
               (std::abs(heading)<.1&&p.y>2.9&&p.y<4.3);
    };
    State shallowRear, blockedRear;
    assert(moor(shallowRear,{0,5,0},0.,mixedBerths,clear,path));
    assert(shallowRear.position&&shallowRear.position->y>5.5&&shallowRear.position->z>0.);
    const auto blockRear=[](Vec,Vec p){return p.z<=0.;};
    assert(moor(blockedRear,{0,5,0},0.,mixedBerths,clear,blockRear));
    assert(blockedRear.position&&blockedRear.position->y<4.3&&blockedRear.position->z<0.);
    // Board/exit from the hatch position that actually appears on top of
    // the mesh, not an unobstructed line to the middle of the hull.
    State hatchOnly;
    hatchOnly.position=Vec{0,12,0};
    const auto solidHatch=[](Vec,Vec b){return b.y<12.4;};
    assert(!canBoard(hatchOnly,{1,11,0},solidHatch));
    assert(canBoard(hatchOnly,{1,11,0},[](Vec,Vec b){return b.y>12.4;}));
    hatchOnly.piloting=true;
    const auto overhead=[](Vec a,Vec){return a.y<12.4;};
    assert(!exitPoint(hatchOnly,wet,overhead));
    assert(exitPoint(hatchOnly,wet,[](Vec a,Vec){return a.y>12.4;}));

    // At 45 degrees a nominal 2.25 m side step is still inside the
    // axis-aligned hull corner. Include the swimmer's collision radius.
    hatchOnly.yaw=Pi*.25;
    const Vec center=*hatchOnly.position;
    const auto angledExit=exitPoint(hatchOnly,wet,path);
    assert(angledExit);
    const auto offset=*angledExit-center;
    assert(std::max(std::abs(offset.x),std::abs(offset.z))>HullRadius+.24);

    // A final hull sweep at the wall should use its legal displacement,
    // not throw away an entire high-speed step for a blocked endpoint.
    State edging;
    edging.position=Vec{-.05,12.,0.};
    edging.piloting=true;
    edging.velocity={4.4,0.,0.};
    const auto wall=[](Box b){return b.hi.x<=HullRadius;};
    advance(edging,1./30.,0.,1.,0.,0.,wet,wall);
    assert(edging.position->x>-.001&&edging.position->x<=0.);
    assert(edging.velocity.x==0.&&navigable(*edging.position,wet,wall));
    // A thin suspended sheet wets the hull center but leaves the keel
    // dry, so it must not count as navigable on moving or loaded craft.
    const auto suspendedSheet=[](Vec p){return p.y>11.95&&p.y<12.05;};
    assert(suspendedSheet({0,12,0})&&!navigable({0,12,0},suspendedSheet,clear));
    // A knee-deep sliver cannot toggle between crouched entry and
    // standing swim exit; water deep enough for both still enters.
    campaign_swim::State shallows;
    Vec wader{0,2,0};
    const auto shallowSide=[](Vec p){return p.y<2.63;};
    assert(!campaign_swim::advance(shallows,wader,1.,.91,1./60.,{},0.,false,1.,shallowSide,sweep));
    assert(!shallows.active&&wader.y==2.);
    wader.y=1.96;
    assert(campaign_swim::advance(shallows,wader,1.,.91,1./60.,{},0.,false,1.,shallowSide,sweep));
    assert(campaign_swim::advance(shallows,wader,1.,1.5,1./60.,{},0.,false,1.,shallowSide,sweep));
    assert(shallows.active);
    // A bad axis sample is neutral by itself: the other strafe and
    // throttle inputs still move the swimmer and keep the sub coasting.
    campaign_swim::State badStick;
    Vec strokeAt{0,12,0};
    assert(campaign_swim::advance(badStick,strokeAt,1.,1.5,1./30.,{nan,0,.8},0.,false,1.,wet,sweep));
    assert(strokeAt.x==0.&&strokeAt.z>0.);
    State sampleFail, neutral;
    sampleFail.position=neutral.position=Vec{0,12,0};
    sampleFail.piloting=neutral.piloting=true;
    sampleFail.velocity=neutral.velocity={.25,0,0};
    advance(sampleFail,1./30.,nan,.6,inf,nan,wet,clear,east);
    advance(neutral,1./30.,0.,.6,0.,0.,wet,clear,east);
    assert(sampleFail.position==neutral.position&&sampleFail.velocity==neutral.velocity&&sampleFail.position->x>0.);

    // Endpoint validation alone cannot intercept a launch impulse past a
    // thin wall. Enforce the actual maximum thrust envelope on carryover.
    State badCarry;
    badCarry.position=Vec{0,12,0};badCarry.piloting=true;badCarry.velocity={330.,15.,0.};
    const auto bulkhead=[](Box b){return b.lo.x>=5.1||b.hi.x<=5.;};
    advance(badCarry,1./30.,0.,0.,0.,0.,wet,bulkhead);
    assert(badCarry.position->x>0.&&badCarry.position->x<.2);
    assert(badCarry.position->y>12.&&badCarry.position->y<12.06);
    // Endpoints can both be wet with a refined dry cell in between.
    // Coasting stops before the discontinuity. A stroke that crosses
    // leaves swimming at the first air boundary, not the next pool.
    const auto gap=[](Vec p){return p.x<.015625||p.x>=.03125;};
    assert(gap({0,2,0})&&gap({.08,2,0}));
    campaign_swim::State lateralCoast, lateralStroke;
    lateralCoast.active=lateralStroke.active=true;
    lateralCoast.velocity=lateralStroke.velocity={2.6,0,0};
    Vec coastAt{0,2,0},strokeGapAt=coastAt;
    assert(campaign_swim::advance(lateralCoast,coastAt,1.,1.5,1./30.,{},0.,false,1.,gap,sweep));
    assert(lateralCoast.active&&coastAt.x>.0155&&coastAt.x<.015625);
    assert(campaign_swim::advance(lateralStroke,strokeGapAt,1.,1.5,1./30.,{1,0,0},0.,false,1.,gap,sweep));
    assert(!lateralStroke.active&&strokeGapAt.x>=.015625&&strokeGapAt.x<.0157);

    // Both rise and dive must encounter the first intervening air shelf.
    // Rising parks at its water edge; diving crosses once into air.
    const auto riseGap=[](Vec p){return p.y<2.66||p.y>=2.675625;};
    const auto diveGap=[](Vec p){return p.y<2.61||p.y>=2.625625;};
    campaign_swim::State riseGapState, diveGapState;
    riseGapState.active=diveGapState.active=true;
    riseGapState.velocity={0,1.75,0};diveGapState.velocity={0,-1.75,0};
    Vec riseAt{0,2,0},diveAt=riseAt;
    assert(campaign_swim::advance(riseGapState,riseAt,1.,1.5,1./30.,{},1.,false,1.,riseGap,sweep));
    assert(riseGapState.active&&riseAt.y>2.0149&&riseAt.y<2.015);
    assert(campaign_swim::advance(diveGapState,diveAt,1.,1.5,1./30.,{},-1.,false,1.,diveGap,sweep));
    assert(!diveGapState.active&&diveAt.y<1.980625&&diveAt.y>1.9805);

    // The same discontinuity is unsafe for a piloted scout, even with no
    // solid hull collision on either side.
    State splitPool;
    splitPool.position=Vec{0,12,0};splitPool.piloting=true;splitPool.velocity={4.6,0,0};
    advance(splitPool,1./30.,0.,1.,0.,0.,gap,clear);
    assert(splitPool.position->x>.0155&&splitPool.position->x<.015625&&splitPool.velocity.x==0.);
    std::cout<<"PASS isolated swimmer input, flow, scout boundary, recording, and turn cadence\n";
}
