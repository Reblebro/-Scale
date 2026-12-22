#include "../src/settlement.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <queue>
#include <utility>

// Header-only deterministic geometry check, safe on Linux and Windows.
int main(){
    constexpr std::array<std::uint64_t,5> seeds{
        1,62108432,98234712,0x12345678u,0xfedeaf51u
    };
    constexpr double cell=settlement::Fortress::cell;
    using settlement::Fortress;
    using settlement::Territories;
    // Large-scale views must never draw the finest-tier fortress ornaments;
    // they otherwise persist as skeletal geometry when scaling up one tier.
    static_assert(settlement::showFineFortressTrim(8.,FineDepth));
    static_assert(!settlement::showFineFortressTrim(7.,FineDepth-1));
    static_assert(!settlement::showFineFortressTrim(6.,FineDepth-2));
    static_assert(!settlement::showFineFortressTrim(8.,FineDepth-1));
    // No unsupported synthetic Plank/RoofTile IDs: World::apply only accepts
    // fine-scale terrain IDs through Bedrock.
    for(int district=1;district<=2;++district){
        const int village=district;
        for(int z=0;z<Territories::outpostDepth;++z)
            for(int x=0;x<Territories::outpostWidth;++x){
                const int floor=Territories::villageMaterial(village,x,0,z);
                assert(floor!=Air && floor>=Grass && floor<=Bedrock);
                for(int y=1;y<Territories::outpostHeight;++y){
                    const int id=Territories::villageMaterial(village,x,y,z);
                    assert(id>=Air && id<=Bedrock);
                }
            }
        if(district==1){
            for(int z=9;z<=14;++z)for(int x=22;x<=23;++x)
                for(int y=1;y<=4;++y)
                    assert(Territories::villageMaterial(village,x,y,z)==Air);
        }else{
            for(int x=9;x<=14;++x)for(int z=0;z<=1;++z)
                for(int y=1;y<=4;++y)
                    assert(Territories::villageMaterial(village,x,y,z)==Air);
        }
    }
    // Widen the actual city boundary, NOT just the decorative wall mesh.
    // The original player-sized homes remain in a compact quarter, while
    // outer ramparts stand farther to the east and north.
    static_assert(Fortress::width==56 && Fortress::depth==50);
    for(int z=35;z<Fortress::depth-2;++z)for(int x=17;x<=22;++x)
        assert(Fortress::material(x,0,z)!=Air); // avenue to moved gate
    for(int x=40;x<Fortress::width-2;++x)
        for(int z=13;z<=28;++z){
            assert(Fortress::material(x,0,z)==Grass ||
                   Fortress::material(x,0,z)==Clay);
            for(int y=1;y<=3;++y)
                assert(Fortress::material(x,y,z)==Air);
        }
    for(int y=1;y<=7;++y){
        assert(Fortress::material(20,y,Fortress::depth-1)==Air);
        assert(Fortress::material(0,y,16)==Air);
    }
    assert(Fortress::material(Fortress::width-1,4,17)==Stone);
    assert(Fortress::material(40,4,17)==Air);
    // Keep a proper outer courtyard around the compact inhabited district.
    // These are clear, playable spaces measured in physical fine cells.
    static_assert(Fortress::width-2-36>=16); // keep to east curtain wall
    static_assert(Fortress::depth-2-
                  (Fortress::cityHouses[1].z+Fortress::cityHouses[1].depth)>=18);
    // Both outpost layouts must be internally navigable, not just visually
    // ornate. Their old watchtower "embrasures" were one leaf high, leaving
    // sealed tower rooms. The south-gate type also had a trapped service alley.
    constexpr int ow=Territories::outpostWidth,od=Territories::outpostDepth;
    for(int district=1;district<=2;++district){
        const auto openCell=[&](int x,int z){
            if(x<2 || x>=ow-2 || z<2 || z>=od-2)return false;
            if(Territories::villageMaterial(district,x,0,z)==Air)return false;
            for(int y=1;y<=3;++y)
                if(Territories::villageMaterial(district,x,y,z)!=Air)return false;
            return true;
        };
        const int sx=district==1?21:11,sz=district==1?11:2;
        assert(openCell(sx,sz));
        std::array<std::array<bool,od>,ow> visited{};
        std::queue<std::pair<int,int>> pending;
        pending.push({sx,sz});
        visited[sx][sz]=true;
        std::size_t connected=0,walkable=0;
        while(!pending.empty()){
            const auto [x,z]=pending.front();pending.pop();++connected;
            for(const auto& [dx,dz]:{std::pair{1,0},std::pair{-1,0},
                                    std::pair{0,1},std::pair{0,-1}}){
                const int nx=x+dx,nz=z+dz;
                if(nx<0 || nx>=ow || nz<0 || nz>=od || visited[nx][nz] ||
                   !openCell(nx,nz))continue;
                visited[nx][nz]=true;pending.push({nx,nz});
            }
        }
        for(int x=2;x<ow-2;++x)for(int z=2;z<od-2;++z)
            if(openCell(x,z)){++walkable;assert(visited[x][z]);}
        assert(connected==walkable && walkable>290);
        assert(visited[5][17] && visited[18][17]); // both guardrooms
        assert(visited[17][2]); // the previously trapped guardhouse passage
        for(int y=1;y<=3;++y){
            assert(Territories::villageMaterial(district,8,y,17)==Air);
            assert(Territories::villageMaterial(district,15,y,17)==Air);
            for(int x:{17,18})
                assert(Territories::villageMaterial(district,x,y,3)==Air);
            for(int z=0;z<od;++z){
                assert(Territories::villageMaterial(district,0,y,z)!=Air);
                const bool eastGate=district==1&&z>=9&&z<=14;
                assert((Territories::villageMaterial(district,ow-1,y,z)==Air)==eastGate);
            }
            for(int x=0;x<ow;++x){
                assert(Territories::villageMaterial(district,x,y,od-1)!=Air);
                const bool southGate=district==2&&x>=9&&x<=14;
                assert((Territories::villageMaterial(district,x,y,0)==Air)==southGate);
            }
        }
    }
    // Bastion guardrooms and the eastern watch alley used to be isolated:
    // each had a physical roof, but no opening through its five-cell shell.
    // Verify *all* walkable courtyard cells share one connected component.
    static_assert(Fortress::bastionDoor(8,4));
    static_assert(Fortress::bastionDoor(Fortress::width-9,Fortress::depth-5));
    static_assert(Fortress::bastionDoor(4,Fortress::depth-9));
    static_assert(Fortress::bastionDoor(Fortress::width-3,8));
    static_assert(!Fortress::bastionDoor(0,16));
    constexpr int cityWidth=Fortress::width, cityDepth=Fortress::depth;
    std::array<std::array<bool,cityDepth>,cityWidth> reached{};
    std::queue<std::pair<int,int>> open;
    assert(Fortress::walkableCityCell(20,17));
    open.push({20,17});
    reached[20][17]=true;
    std::size_t connected=0;
    while(!open.empty()){
        const auto [x,z]=open.front();open.pop();
        ++connected;
        for(const auto& [dx,dz]:{std::pair{1,0},std::pair{-1,0},
                               std::pair{0,1},std::pair{0,-1}}){
            const int nx=x+dx,nz=z+dz;
            if(nx<0 || nx>=cityWidth || nz<0 || nz>=cityDepth ||
               reached[nx][nz] || !Fortress::walkableCityCell(nx,nz))continue;
            reached[nx][nz]=true;
            open.push({nx,nz});
        }
    }
    std::size_t walkable=0;
    for(int x=2;x<cityWidth-2;++x)for(int z=2;z<cityDepth-2;++z)
        if(Fortress::walkableCityCell(x,z)){
            ++walkable;
            assert(reached[x][z]); // no trapped guards or sealed inner rooms
        }
    assert(connected==walkable && connected>=800);
    for(const auto& [x,z]:{std::pair{4,4},std::pair{35,4},
                          std::pair{4,Fortress::depth-5},
                          std::pair{Fortress::width-5,Fortress::depth-5},
                          std::pair{18,8},std::pair{12,26},
                          std::pair{30,17},std::pair{Fortress::width-4,17}}){
        assert(Fortress::walkableCityCell(x,z));
        assert(reached[x][z]);
    }
    // Internal guardroom entries keep three leaves of headroom, with a
    // solid supported stone lintel. The city's outer skin remains intact.
    for(int x=7;x<=9;++x)for(int y=1;y<=3;++y)
        assert(Fortress::material(x,y,4)==Air);
    for(int z:{4,Fortress::depth-5})
        for(int x=Fortress::width-10;x<=Fortress::width-8;++x)
        for(int y=1;y<=3;++y)
            assert(Fortress::material(x,y,z)==Air);
    for(int z=Fortress::depth-10;z<=Fortress::depth-8;++z)
        for(int y=1;y<=3;++y)
        assert(Fortress::material(4,y,z)==Air);
    for(int z:{7,8,9,Fortress::depth-10,Fortress::depth-9,Fortress::depth-8})
        for(int y=1;y<=3;++y)
            assert(Fortress::material(Fortress::width-3,y,z)==Air);
    for(int z=0;z<cityDepth;++z)for(int y=1;y<=3;++y){
        assert(Fortress::material(0,y,z)==
               (Fortress::westGate(0,z)?Air:Stone));
        assert(Fortress::material(cityWidth-1,y,z)!=Air);
    }
    for(int x=0;x<cityWidth;++x)for(int y=1;y<=3;++y){
        assert(Fortress::material(x,y,0)!=Air);
        assert(Fortress::material(x,y,cityDepth-1)==
               (Fortress::northGate(x,cityDepth-1)?Air:Stone));
    }
    // Player height at the last shrink tier is 1.5 fine-world cells.
    // These are genuinely taller architecture blocks, not mesh-only art.
    static_assert(Fortress::height==23);
    static_assert(Territories::outpostHeight==18);
    for(int z:{7,10,23,27})for(int y=9;y<=13;++y)
        assert(Fortress::material(0,y,z)!=Air); // fifteen-leaf rampart
    for(int z=13;z<=20;++z)
        assert(Fortress::material(0,7,z)==Air); // full-width grand gate
    for(int z:{4,Fortress::depth-5})for(int x:{4,Fortress::width-5}){
        assert(Fortress::turret(x,z));
        assert(Fortress::material(x,16,z)==Stone);
        assert(Fortress::material(x,17,z)==Stone);
    }
    // Wide Nordic halls provide four unobstructed entrance leaves, enough
    // for the player and 1.45-leaf goblin guard model.
    for(const auto& house:Fortress::cityHouses){
        assert(house.width>=8);
        const int a=house.x+house.width/2;
        const int z=house.doorNorth?house.z+house.depth-1:house.z;
        for(int x:{a-1,a})for(int y=1;y<=4;++y)
            assert(Fortress::material(x,y,z)==Air);
        for(int z0=house.z;z0<house.z+house.depth;++z0)
            for(int x=house.x;x<house.x+house.width;++x)
                assert(Fortress::material(x,9,z0)==Timber);
    }
    // City expansion occupies existing blueprint cells. Forge and guildhall
    // have solid walls and roof tiers, real openings and unobstructed plazas.
    static_assert(Fortress::cityHouses.size()==2);
    for(const auto& house:Fortress::cityHouses){
        // New upper-storey side windows are real holes beneath continuous
        // supported timber roof bearers, not painted glass over solid stone.
        for(int x:{house.x,house.x+house.width-1})
            for(int z:{house.z+2,house.z+house.depth-3}){
                for(int y:{5,6})assert(Fortress::material(x,y,z)==Air);
                assert(Fortress::material(x,8,z)==Timber);
            }
        const int center=house.x+house.width/2;
        const int face=house.doorNorth?house.z+house.depth-1:house.z;
        for(int y=1;y<=3;++y){
            assert(Fortress::material(center,y,face)==Air);
            assert(Fortress::material(center-1,y,face)==Air);
        }
        for(int z=house.z;z<house.z+house.depth;++z)
            for(int x=house.x;x<house.x+house.width;++x){
                assert(Fortress::material(x,9,z)==Timber);
                if(x==house.x||x==house.x+house.width-1||
                   z==house.z||z==house.z+house.depth-1){
                    // Solid timber lintels are installed above the door.
                    assert(Fortress::material(x,8,z)!=Air);
                }
            }
    }
    // The first city expansion must not strand guards in newly erected
    // masonry. Existing patrol destinations are relative to the city chest.
    constexpr std::array<Vec,16> patrolPosts{{
        {-3,0,2},{-5,0,5},{0,0,7},{3,0,7},
        {2,0,-1},{-2,0,-1},{-4,0,-2},{1,0,4},
        {-6,0,9},{4,0,10},{-7,0,0},{6,0,2},
        {-1,0,11},{5,0,-3},{-3,0,10},{0,0,-3}
    }};
    // Two chests can be in range, but only the actual aim ray is eligible.
    const std::array<Vec,3> chests{{{1.,0,1.9},{0.,0,2.1},{0.,0,1.2}}};
    const auto chestAt=[&](int i){return chests[i];};
    assert(settlement::aimedChest({0,.3,0},{0,0,1},1.,4.,2,chestAt)==1);
    assert(settlement::aimedChest({0,.3,0},{0,0,1},1.,4.,3,chestAt)==2);
    assert(settlement::aimedChest({0,.3,0},{0,0,1},1.,4.,1,chestAt)==-1);
    assert(settlement::aimedChest({0,.3,0},{0,0,1},1.,4.,0,chestAt)==-1);
    assert(settlement::aimedChest({0,.3,0},{0,0,1},1.,.8,3,chestAt)==-1);
    const std::uint64_t patrolSeed=62108432;
    for(int village=0;village<3;++village)for(int role=0;role<3;++role){
        const Vec actual=Territories::local(village,Territories::spawn(village,role,patrolSeed),patrolSeed);
        assert(village?Territories::walkableOutpostPatrolPoint(village,actual.x,actual.z):
            Fortress::walkablePatrolPoint(actual.x,actual.z));
    }
    const Vec citadelOrigin=Fortress::origin(patrolSeed);
    int redirected=0,centered=0;
    for(const Vec shift:patrolPosts){
        const Vec wanted=citadelOrigin+Vec{20+shift.x,1,17+shift.z}*cell;
        const Vec safe=Fortress::patrolTarget(wanted,citadelOrigin);
        const Vec local=(safe-citadelOrigin)/cell;
        assert(Fortress::walkableCityCell(int(std::floor(local.x)),
                                          int(std::floor(local.z))));
        assert(Fortress::walkablePatrolPoint(local.x,local.z));
        assert(safe.y==wanted.y);
        const Vec original=(wanted-citadelOrigin)/cell;
        if(Fortress::walkableCityCell(int(std::floor(original.x)),int(std::floor(original.z))) &&
           !Fortress::walkablePatrolPoint(original.x,original.z)){
            assert(std::abs(std::fmod(local.x,1.)-.5)<1e-6);
            assert(std::abs(std::fmod(local.z,1.)-.5)<1e-6);
            ++centered;
        }
        if(std::hypot(safe.x-wanted.x,safe.z-wanted.z)>.01*cell)++redirected;
    }
    assert(redirected>=1); // keep wall at (25,14) cannot be a patrol goal
    assert(centered>=2); // two authored boundary goals touched adjacent masonry
    for(int village:{1,2}){
        const Vec center=Territories::chest(village,patrolSeed);
        int revised=0;
        for(const Vec shift:patrolPosts){
            const Vec wanted=center+shift*cell;
            const Vec safe=Territories::patrolTarget(wanted,village,patrolSeed);
            const Vec local=Territories::local(village,safe,patrolSeed);
            assert(Territories::walkableOutpostPatrolPoint(village,local.x,local.z));
            assert(safe.y==wanted.y);
            revised+=safe!=wanted;
        }
        assert(revised>=6); // tower/palisade and guardhouse posts were embedded
        const Vec exterior=Territories::point(village,-3,1,-2,patrolSeed);
        assert(Territories::patrolTarget(exterior,village,patrolSeed)==exterior);
    }

    // Existing two house interiors remain accessible through real doors.
    for(const auto& house:Fortress::cityHouses){
        const Vec desired=Fortress::point(house.x+house.width/2.,1,
                                          house.z+house.depth/2.,patrolSeed);
        const Vec chest=Fortress::point(20,1,17,patrolSeed);
        const Vec via=Fortress::passage(chest,desired,patrolSeed);
        const Vec route=(via-citadelOrigin)/cell;
        assert(std::hypot(via.x-desired.x,via.z-desired.z)>1.5*cell);
        assert(route.x>house.x && route.x<house.x+house.width);
        assert(house.doorNorth?route.z>house.z+house.depth:
                               route.z<house.z);
        const Vec near=Fortress::point(route.x,1,route.z,patrolSeed);
        const Vec inside=Fortress::passage(near,desired,patrolSeed);
        const Vec inner=(inside-citadelOrigin)/cell;
        assert(house.doorNorth?inner.z<house.z+house.depth:
                               inner.z>house.z);
    }
    for(int z=19;z<=23;++z)for(int x=12;x<=13;++x)
        assert(Fortress::material(x,0,z)!=Air);
    for(int z=11;z<=19;++z)for(int x=17;x<=18;++x)
        assert(Fortress::material(x,0,z)!=Air);
    // Market roofs are substantial, supported structures, but every stall
    // has a head-clear public approach and an unobstructed road connection.
    static_assert(Fortress::cityStalls.size()==2);
    for(const auto& stall:Fortress::cityStalls){
        const int front=stall.facesNorth?stall.z+stall.depth-1:stall.z;
        const int behind=stall.facesNorth?stall.z:stall.z+stall.depth-1;
        for(int x=stall.x;x<stall.x+stall.width;++x){
            for(int z=stall.z;z<stall.z+stall.depth;++z){
                assert(Fortress::material(x,5,z)==Timber);
                const bool corner=(x==stall.x||x==stall.x+stall.width-1) &&
                                  (z==stall.z||z==stall.z+stall.depth-1);
                if(corner)for(int y=1;y<=3;++y)
                    assert(Fortress::material(x,y,z)==Timber);
            }
        }
        for(int x=stall.x+1;x<stall.x+stall.width-1;++x)
            for(int y=1;y<=3;++y)
                assert(Fortress::material(x,y,front)==Air);
        for(int x=stall.x+1;x<stall.x+stall.width-1;++x)
            assert(Fortress::material(x,1,behind)==Stone);
    }
    for(int z=15;z<=19;++z)for(int x=2;x<=23;++x)
        for(int y=1;y<=3;++y)
            assert(Fortress::material(x,y,z)==Air);
    for(int z=20;z<Fortress::depth;++z)for(int x=19;x<=21;++x)
        for(int y=1;y<=3;++y)
            assert(Fortress::material(x,y,z)==Air);
    // Sparse upper air is scanned rather than charged as a physical edit.
    // This budget is shared with the live construction loop, and every
    // position must be visited exactly once in stable blueprint order.
    for(int village=0;village<3;++village){
        const bool major=village==0;
        const int w=major?Fortress::width:Territories::outpostWidth;
        const int d=major?Fortress::depth:Territories::outpostDepth;
        const int h=major?Fortress::height:Territories::outpostHeight;
        const std::size_t rows=h+4,total=std::size_t(w)*d*rows;
        std::size_t cursor=0,oldRounds=(total+7)/8,newRounds=0;
        while(cursor<total){
            settlement::ConstructionBudget budget(8);
            while(cursor<total && budget.hasCapacity()){
                const int y=int(cursor%rows)-4;
                const std::size_t column=cursor/rows;
                const int x=int(column%w),z=int(column/w);
                const int material=y<0?Stone:major?Fortress::material(x,y,z):
                                      Territories::villageMaterial(village,x,y,z);
                budget.visit(material!=Air);
                ++cursor;
            }
            assert(budget.scanned<=32 && budget.edits<=8);
            assert(budget.scanned>=budget.edits);
            ++newRounds;
        }
        assert(cursor==total);
        assert(newRounds<oldRounds); // sparse districts require fewer stages
    }
    // Roads only begin when both their own capital and linked outpost
    // have completed their physical foundations, regardless of build order.
    constexpr std::array<int,Territories::VillageCount> construction{
        2,1,0, 5,4,3, 8,7,6, 11,10,9
    };
    for(int road=0;road<8;++road){
        assert(!Territories::readyRoad(road,construction,2));
        assert(Territories::readyRoad(road,construction,12));
        const int village=Territories::roadVillage(road);
        const int capital=Territories::faction(village)*Territories::VillagesPerFaction;
        int villageSeen=-1,capitalSeen=-1;
        for(int i=0;i<Territories::VillageCount;++i){
            if(construction[i]==village)villageSeen=i;
            if(construction[i]==capital)capitalSeen=i;
        }
        const int ready=std::max(villageSeen,capitalSeen)+1;
        assert(!Territories::readyRoad(road,construction,ready-1));
        assert(Territories::readyRoad(road,construction,ready));
        assert(Territories::roadVillage(road)!=capital);
    }
    assert(!Territories::readyRoad(-1,construction,12));
    assert(!Territories::readyRoad(8,construction,12));
    assert(Fortress::material(0,3,16)==Air); // open west portal
    assert(Fortress::material(20,4,Fortress::depth-1)==Air); // open north portal
    // An arch must stay passable while its heavy masonry sits on a real
    // continuous lintel, not isolated floating battlement blocks.
    for(int z=13;z<=20;++z)for(int x:{0,1})
        for(int y=8;y<=10;++y)
            assert(Fortress::material(x,y,z)!=Air);
    for(int x=17;x<=23;++x)
        for(int z:{Fortress::depth-2,Fortress::depth-1})
        for(int y=8;y<=10;++y)
            assert(Fortress::material(x,y,z)!=Air);
    for(int z=0;z<Fortress::depth;++z)
        for(int x=0;x<Fortress::width;++x){
            const bool wall=x<2 || x>=Fortress::width-2 ||
                            z<2 || z>=Fortress::depth-2;
            if(wall && Fortress::material(x,11,z)==Stone)
                assert(Fortress::material(x,10,z)!=Air);
            if(Fortress::material(x,18,z)==Stone &&
               Fortress::turret(x,z))
                assert(Fortress::material(x,17,z)==Stone);
        }
    // Taller outposts have a continuous load-bearing timber attic,
    // above real defensive walls and eight-leaf, two-player-clear gates.
    for(int district=1;district<=2;++district){
        for(int x=14;x<=21;++x)for(int z=3;z<=10;++z)
            assert(Territories::villageMaterial(district,x,10,z)==Timber);
        for(int cx:{5,18})
            assert(Territories::villageMaterial(district,cx,10,17)==Timber);
    }
    assert(Fortress::material(4,16,4)==Stone); // bastion remains intact

    // Simulate real settlement staging from several arrival positions.
    // The first road in each clan must be eligible after its first two
    // locations, instead of waiting for unrelated factions to finish.
    for(auto seed:seeds){
        const Vec focus{9.0,0,-7.0};
        for(int arrival=0;arrival<Territories::VillageCount;++arrival){
            const Vec eye=Territories::chest(arrival,seed,focus);
            const auto plan=Territories::constructionOrder(eye,seed,focus);
            std::array<bool,Territories::VillageCount> seen{};
            for(int i=0;i<Territories::VillageCount;++i){
                assert(plan[i]>=0 && plan[i]<Territories::VillageCount);
                assert(!seen[plan[i]]);seen[plan[i]]=true;
            }
            assert(plan[0]==arrival); // nearest site must be playable first
            for(int group=0;group<Territories::Factions;++group){
                const int first=group*Territories::VillagesPerFaction;
                const int faction=Territories::faction(plan[first]);
                assert(Territories::faction(plan[first+1])==faction);
                assert(Territories::faction(plan[first+2])==faction);
                assert(plan[first]==faction*3 || plan[first+1]==faction*3);
                const int village=plan[first]==faction*3?plan[first+1]:plan[first];
                const int road=2*faction+Territories::district(village)-1;
                assert(!Territories::readyRoad(road,plan,first+1));
                assert(Territories::readyRoad(road,plan,first+2));
            }
        }
    }
    // Compare the old distance-only schedule across a grid of viewpoints:
    // paired-first never delays the first physical road, and significantly
    // advances it near the boundaries between rival clan territories.
    {
        const std::uint64_t seed=62108432;
        const Vec focus{9,0,-7};
        const auto firstReadyStage=[](const std::array<int,Territories::VillageCount>& order){
            for(int stage=1;stage<=Territories::VillageCount;++stage)
                for(int road=0;road<8;++road)
                    if(Territories::readyRoad(road,order,stage))return stage;
            return Territories::VillageCount+1;
        };
        int earlier=0;
        for(int dz=-5;dz<=5;++dz)for(int dx=-5;dx<=5;++dx){
            const Vec eye=focus+Vec{dx*70*cell,0,dz*70*cell};
            std::array<int,Territories::VillageCount> old{{0,1,2,3,4,5,6,7,8,9,10,11}};
            std::sort(old.begin(),old.end(),[&](int a,int b){
                const Vec pa=Territories::chest(a,seed,focus),
                          pb=Territories::chest(b,seed,focus);
                const double da=std::hypot(pa.x-eye.x,pa.z-eye.z),
                             db=std::hypot(pb.x-eye.x,pb.z-eye.z);
                return da==db?a<b:da<db;
            });
            const auto newer=Territories::constructionOrder(eye,seed,focus);
            const int before=firstReadyStage(old),after=firstReadyStage(newer);
            assert(after<=before);
            if(after<before)++earlier;
        }
        assert(earlier>0);
    }
    for(auto seed:seeds){
        for(int village=0;village<Territories::VillageCount;++village){
            const auto position=Territories::origin(village,seed);
            const int w=Territories::district(village)==0?Fortress::width:
                         Territories::outpostWidth;
            const int d=Territories::district(village)==0?Fortress::depth:
                         Territories::outpostDepth;
            double high=-1e100;
            for(double dx:{0.,double(w)*cell})
                for(double dz:{0.,double(d)*cell})
                    high=std::max(high,Territories::terrainY(
                        position.x+dx,position.z+dz,seed));
            // Foundations are installed just above the actual local ground,
            // even at outposts hundreds of fine cells from the capital.
            assert(position.y+cell*.01>=high+2*cell);
            assert(position.y-high<15*cell);
            if(Territories::district(village)==0)continue;
            const int region=Territories::district(village);
            const int capital=Territories::faction(village)*Territories::VillagesPerFaction;
            const auto begin=Territories::roadPoint(village,0.,seed);
            const auto end=Territories::roadPoint(village,1.,seed);
            const auto localStart=Territories::local(village,begin,seed);
            const auto localEnd=Territories::local(capital,end,seed);
            if(region==1){
                assert(std::abs(localStart.x-24.5)<1e-4);
                assert(std::abs(localStart.z-11.5)<1e-4);
                assert(std::abs(localEnd.x+.5)<1e-4);
                assert(std::abs(localEnd.z-16.5)<1e-4);
            }else{
                assert(std::abs(localStart.x-12.)<1e-4);
                assert(std::abs(localStart.z+.5)<1e-4);
                assert(std::abs(localEnd.x-20.)<1e-4);
                assert(std::abs(localEnd.z-(Fortress::depth-.5))<1e-4);
            }
            auto previous=begin;
            for(int i=0;i<=260;++i){
                const double t=i/260.;
                const auto road=Territories::roadPoint(village,t,seed);
                const double ground=Territories::terrainY(road.x,road.z,seed);
                assert(std::isfinite(road.y));
                assert(road.y>=ground-cell*.05);
                assert(road.y-ground<16*cell);
                if(i>0){
                    const double gap=std::hypot(road.x-previous.x,road.z-previous.z);
                    assert(gap<4*cell);
                    // Distinct samples of one physical road column may not
                    // disagree about pavement height; an upper Dirt cell
                    // would otherwise obstruct the lower one's headroom.
                    const bool sameColumn=
                        std::floor(road.x/cell)==std::floor(previous.x/cell) &&
                        std::floor(road.z/cell)==std::floor(previous.z/cell);
                    if(sameColumn)assert(std::abs(road.y-previous.y)<.01*cell);
                }
                previous=road;
            }
        }
    }
    std::cout<<"PASS goblin terrain elevations, 12 fortress sites, walkable gates, "
                "roofed towers, ground-following faction roads\n";
}
