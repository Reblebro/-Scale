#pragma once

#include "math.hpp"
#include "world.hpp"
#include "natural-world.hpp"
#include "goblin-perception.hpp"
#include "goblin-social.hpp"

class Geometry;

namespace settlement {
inline constexpr double GuardScale=1.45;
inline double chestHit(Vec origin,Vec ray,Vec center,double scale,double reach){
    return rayBox(origin,ray,center-Vec{.42,0,.30}*scale,
        center+Vec{.42,.62,.30}*scale,reach);
}
template<class Center>
int aimedChest(Vec origin,Vec ray,double scale,double reach,int count,const Center& center){
    int chosen=-1;
    for(int i=0;i<count;++i){
        const double hit=chestHit(origin,ray,center(i),scale,reach);
        if(hit<reach){chosen=i;reach=hit;}
    }
    return chosen;
}

// Full decorative micro-fortress meshes belong to the finest world tier.
// At the next larger tier, the coarse world is a different LOD: showing
// tiny battlements and banners there creates ghost-like fragments.
constexpr bool showFineFortressTrim(double zoom,int precision){
    return precision==FineDepth && zoom>=FineDepth-0.5;
}
struct Site { Vec chest,guard; const char* name; };
inline constexpr Site Surface{{15.5,29,0.5},{11.3,29,2.5},"Reedwatch fortress"};
inline constexpr Site Pocket{{38.5,5,16.5},{30.5,5,17.5},"Thimble camp"};
inline constexpr Site Vault{{42.5,2,35.5},{34.5,2,23.5},"Buried Goblin Hold"};

inline const Site* site(int layer){
    if(layer<0)return &Surface;
    if(layer==0 || layer==2 || layer==5)return &Pocket;
    // The old pocket-sized goblin keep no longer occupies the deepest realm.
    // Its goblin stronghold now has a physical overworld footprint.
    return nullptr;
}

template<class Write>
void surfaceColumn(int x,int z,Write write){
    if(x<9 || x>18 || z<-3 || z>5)return;
    write(28,Stone);
    for(int y=29;y<=35;y++)write(y,Air);
    const bool gate=(x==9 && (z==1 || z==2)) || (z==5 && (x==12 || x==13));
    if((x==9 || x==18 || z==-3 || z==5) && !gate){
        write(29,Timber);
        if((x+z)%3==0)write(30,Timber);
    }
    if(x>=14 && x<=16 && z>=-2 && z<=2){
        write(32,Clay);
        if(x==16 && z%2==0){write(29,Timber);write(30,Timber);write(31,Timber);}
    }
}

template<class Write>
void hiddenSite(int layer,Write write){
    if(!site(layer) || layer<0)return;
    for(int z=12;z<=22;z++)for(int x=27;x<=43;x++){
        write(Cell{x,4,z},Stone);
        for(int y=5;y<=13;y++)write(Cell{x,y,z},Air);
        const bool gate=z>=15 && z<=18 && (x==28 || x==42);
        if((x==28 || x==42 || z==12 || z==22) && !gate){
            write(Cell{x,5,z},Timber);
            if((x+z)%3==0)write(Cell{x,6,z},Timber);
        }
        if(x>=37 && x<=41 && z>=13 && z<=19){
            write(Cell{x,8,z},Clay);
            if(x==41 && z%2==0)for(int y=5;y<=7;y++)write(Cell{x,y,z},Timber);
        }
    }
}


// Empty upper-air cells should not consume the same build budget as physical
// voxel writes. Cap both actual edit attempts AND read-only scanning so a
// sparse district can become visible sooner without a large single-frame scan.
// No-op checks still occur: occupied terrain/tree matter must be cleared.
struct ConstructionBudget {
    std::size_t scanned{}, edits{};
    std::size_t maxEdits, maxScanned;
    explicit ConstructionBudget(std::size_t cells)
        :maxEdits(std::max<std::size_t>(1,cells)),
         maxScanned(maxEdits*4){}
    bool hasCapacity() const {return scanned<maxScanned && edits<maxEdits;}
    void visit(bool needsEdit){++scanned;if(needsEdit)++edits;}
};

// Reedwatch Citadel is built in the *eighth* surface subdivision, not in
// the surface's metre-sized terrain and not in a separate portal dimension.
// One citadel unit is precisely one world leaf at FineDepth.
struct Fortress {
    static constexpr int width=56,depth=50,height=23;
    static constexpr int floorY=0;
    static constexpr double cell=1.0/subdivisions(FineDepth);
    static constexpr double x0=14.5,z0=2.5;
    static Vec uncachedOrigin(std::uint64_t seed){
        // The streaming surface is a pair of triangles over sampled corner
        // elevations, not the continuous height function between corners.
        // Match its float-quantized vertex heights exactly, then take the
        // highest point under the miniature keep's entire footprint.
        TerrainRoof roof;
        roof.elevation={{
            float(natural::surfaceHeight(14,2,seed)),
            float(natural::surfaceHeight(15,2,seed)),
            float(natural::surfaceHeight(15,3,seed)),
            float(natural::surfaceHeight(14,3,seed))}};
        double high=-1e20;
        for(double dx:{0.,width*cell})for(double dz:{0.,depth*cell})
            high=std::max(high,roof.height(.5+dx,.5+dz));
        // Two leaves of clearance plus a four-leaf foundation, so neither
        // triangulation rounding nor minute slopes can bury the gateway.
        return {x0,std::ceil(high/cell+2.)*cell,z0};
    }
    static Vec origin(std::uint64_t seed){
#ifdef SCALE_HORIZON_UNCACHED
        return uncachedOrigin(seed);
#else
        struct Entry {std::uint64_t seed{};Vec point{};bool valid=false;};
        static thread_local Entry cache;
        if(!cache.valid || cache.seed!=seed)cache={seed,uncachedOrigin(seed),true};
        return cache.point;
#endif
    }
    static Vec point(double x,double y,double z,std::uint64_t seed){
        return origin(seed)+Vec{x*cell,y*cell,z*cell};
    }
    static Vec local(Vec p,std::uint64_t seed){return (p-origin(seed))/cell;}
    static bool interior(Vec p,std::uint64_t seed){
        const Vec q=local(p,seed);
        return q.x>1.8 && q.x<width-1.8 && q.z>1.8 && q.z<depth-1.8;
    }
    static bool westGate(int x,int z){return x<=1 && z>=13 && z<=20;}
    static bool northGate(int x,int z){return z>=depth-2 && x>=17 && x<=23;}
    static bool keep(int x,int z){return x>=25 && x<=36 && z>=8 && z<=26;}
    static bool door(int x,int z){return x<=26 && z>=15 && z<=19;}
    // Each bastion has a hollow guardroom and a five-cell masonry shell.
    // Open ONLY inward-facing three-leaf passages: two southern entries,
    // the northwest stair corridor, northeast entry, and doors into the
    // previously isolated east watch alley behind the keep.
    // None of these cuts reach either outer defensive wall.
    static constexpr bool bastionDoor(int x,int z){
        // Bastion guardroom access follows the expanded outer defenses.
        const int east=width-5,north=depth-5;
        return (z==4 && ((x>=7&&x<=9)||(x>=east-5&&x<=east-3))) ||
               (z==north && x>=east-5&&x<=east-3) ||
               (x==4 && z>=north-5&&z<=north-3) ||
               (x==width-3 && ((z>=7&&z<=9)||(z>=north-5&&z<=north-3)));
    }
    static bool turret(int x,int z){
        for(int cx:{4,width-5})for(int cz:{4,depth-5}){
            const int dx=std::abs(x-cx),dz=std::abs(z-cz);
            if(std::max(dx,dz)<=5 && dx+dz<=8)return true;
        }
        return false;
    }
    // The first permanent goblin-city district grows INSIDE the citadel's
    // original footprint. It adds real, collidable buildings without another
    // terrain pass or any extra synchronous voxel placements.
    struct CityHouse {int x,z,width,depth;bool doorNorth,forge;};
    static constexpr std::array<CityHouse,2> cityHouses{{
        {14,5,9,7,true,true},   // stone forge by the southern inner yard
        {10,23,8,7,false,false} // timber guildhall facing the northern plaza
    }};
    static constexpr bool cityHouseContains(CityHouse h,int x,int z){
        return x>=h.x && x<h.x+h.width && z>=h.z && z<h.z+h.depth;
    }
    static constexpr int cityHouseMaterial(CityHouse h,int x,int y,int z){
        const int rx=x-h.x,rz=z-h.z;
        const bool edge=rx==0||rx==h.width-1||rz==0||rz==h.depth-1;
        const bool door=(rx==h.width/2-1||rx==h.width/2) &&
                        (h.doorNorth?rz==h.depth-1:rz==0);
        // Player-proportioned, taller Nordic stone-and-timber city halls.
        if(edge && y<=8){
            if(door && y<=4)return Air;
            // Real upper-storey windows, aligned with the facade's frames.
            if((rx==0 || rx==h.width-1) &&
               (rz==2 || rz==h.depth-3) && (y==5 || y==6))return Air; // player-safe four-leaf entry
            if(y==6 && rx!=0 && rx!=h.width-1 &&
               rz==h.depth-1 && !h.doorNorth && rx%3==0)return Air;
            if(y==8)return Timber; // physical roof-bearing wall beam
            return y<=4?(y==2&&(x+z)%4==0?Clay:Stone):Timber;
        }
        if(y==9)return Timber; // complete attic ceiling
        if(y==10 && rx>=1&&rx<h.width-1 && rz>=1&&rz<h.depth-1)
            return h.forge?Clay:Timber;
        if(y==11 && rx==h.width/2 && rz>=2 && rz<h.depth-2)return Timber;
        if(h.forge && rx==h.width-2 && rz==2 && y>=11&&y<=14)
            return Stone; // supported stone flue
        // A wall-mounted furnace rather than a loose obstruction in the aisle.
        if(h.forge && rx==1 && rz>=2&&rz<=3 && y==1)return Stone;
        if(h.forge && rx==1 && rz==2 && y==2)return Quartz;
        return Air;
    }
    // The market belongs to the same physical citadel blueprint as its forge
    // and guildhall. Both stalls open toward the central east-west avenue.
    // No separate, high-cost World::apply construction pass is needed.
    struct CityStall {int x,z,width,depth;bool facesNorth;};
    static constexpr std::array<CityStall,2> cityStalls{{
        {11,12,5,3,true}, // forge-side cloth and metal merchant
        {5,20,5,3,false} // western produce and timber merchant
    }};
    static constexpr bool cityStallContains(CityStall s,int x,int z){
        return x>=s.x && x<s.x+s.width && z>=s.z && z<s.z+s.depth;
    }
    static constexpr int cityStallMaterial(CityStall s,int x,int y,int z){
        const int rx=x-s.x,rz=z-s.z;
        const bool corner=(rx==0||rx==s.width-1) && (rz==0||rz==s.depth-1);
        // Four real posts and a continuous supported roof. The front is
        // completely open at head height, so patrons can approach the stall.
        if(corner && y>=1 && y<=4)return Timber;
        if(y==5)return Timber;
        if(y==6 && rx==s.width/2)return Clay; // attached roof ridge
        // Counters are on the REAR wall, leaving the avenue-facing aisle free.
        if(y==1 && rz==(s.facesNorth?0:s.depth-1) &&
           rx>=1 && rx<s.width-1)return Stone;
        return Air;
    }
    static int material(int x,int y,int z){
        if(x<0 || x>=width || z<0 || z>=depth || y<0 || y>=height)return Air;
        // Individually laid courtyard stones and a contrasting central road.
        if(y==0){
            // Keep the original tightly knit buildings, but make the outer
            // courtyard generous. A paved northern processional avenue and
            // eastern promenade connect the relocated perimeter.
            const bool northAvenue=x>=17 && x<=22 && z>=19;
            const bool eastPromenade=x>=19 && x<=width-3 && z>=30 && z<=33;
            if((x>=2 && x<=23 && z>=15 && z<=19) ||
               northAvenue || eastPromenade)
                return (x%4==0 && z%3==0)?Clay:Stone;
            // Garden ground in the new ward adds breathing room and contrast
            // without extra structures, collision meshes or generation passes.
            if(x>=40 || z>=34)
                return (x*13+z*7)%11==0?Clay:Grass;
            // Two narrow guild/forge access lanes link the public boulevard
            // to real doorway cells. They remain flush with the main paving.
            const bool guildWalk=(x>=12 && x<=13 && z>=19 && z<=23);
            const bool forgeWalk=(x>=17 && x<=18 && z>=11 && z<=19);
            if(guildWalk || forgeWalk)return (x+z)%4==0?Clay:Stone;
            // Slate-and-clay paving links the market and guild quarter to
            // the two real gates without blocking any street traffic.
            const bool marketSquare=(x>=5 && x<=17 && z>=11 && z<=14) ||
                                   (x>=5 && x<=17 && z>=20 && z<=23);
            if(marketSquare)return (x+z)%3==0?Clay:Stone;
            return ((x/3+z/3)%7==0)?Clay:Stone;
        }
        const bool wall=(x<2||x>=width-2||z<2||z>=depth-2);
        const bool entry=westGate(x,z)||northGate(x,z);
        // Each entrance has a real 6-cell-tall walkable arch, arch voussoirs,
        // a contrasting keystone and machicolation above its lintel.
        if(wall){
            if(entry){
                if(y<=7)return Air; // taller but unobstructed official gates
                if(y<=13)return y==8 && (x+z)%3==0?Clay:Stone;
            }else if(y<=13){
                if(y==4 && (x+z)%11==0)return Clay;
                return (y==8 || y==12) && (x+z)%6==0?Timber:Stone;
            }
            if(y==14)return Stone; // real supported curtain wall-walk
            if(y==15 && (x+z)%3==0)return Stone; // crown merlons
        }
        // Heavy octagonal corner bastions: hollow interiors, stepped caps,
        // crenellated upper rings and narrow defensive arrow slits.
        if(turret(x,z)){
            // No ghost guardrooms: openings are actual Air matter, not
            // decorative decals pretending a solid wall is a doorway.
            if(y>=1 && y<=3 && bastionDoor(x,z))return Air;
            const int dx=std::min(std::abs(x-4),std::abs(x-(width-5)));
            const int dz=std::min(std::abs(z-4),std::abs(z-(depth-5)));
            const bool ring=(dx>=3||dz>=3||dx+dz>=6);
            if(y<=15 && ring){
                if(y==5 && dx==4 && dz<=1)return Air;
                return (y%5==0 && (x+z)%3==0)?Clay:Stone;
            }
            if(y==16)return Stone;
            if(y==17)return Stone; // continuous support for parapet
            if(y==18 && ring && (x+z)%6==0)return Stone;
        }
        // Two-level stone keep with projecting corner piers, a reachable
        // western entry, mullioned windows, and a tiered dark roof.
        if(keep(x,z)){
            const bool edge=x<=26||x>=35||z<=9||z>=25;
            const bool window=(y==8 || y==9) &&
                ((x==35 && (z==13||z==21)) || (z==25 && (x==29||x==33)));
            if(edge && y<=14){
                if(door(x,z) && y<=7)return Air;
                if(window)return Air;
                if(y==3 && (x+z)%5==0)return Clay;
                return Stone;
            }
            if(y==15 || (y==16 && x>=27 && x<=34 && z>=10 && z<=24))return Timber;
            if(y==17 && x>=28 && x<=33 && z>=11 && z<=23)return Timber;
            if(y==18 && x>=29 && x<=32 && z>=13 && z<=21)return Clay;
            if((x==27||x==34) && (z==10||z==24) && y<=16)return Stone;
        }
        for(const auto& house:cityHouses)if(cityHouseContains(house,x,z))
            return cityHouseMaterial(house,x,y,z);
        for(const auto& stall:cityStalls)if(cityStallContains(stall,x,z))
            return cityStallMaterial(stall,x,y,z);
        // Pillared covered walkways and iron-bearing ornament at the gate.
        if((x==11||x==14||x==18) && (z==5||z==28)){
            if(y<=4)return (y==4)?Clay:Timber;
        }
        if((x==4 || x==7) && (z==11 || z==22) && y<=4)
            return y==4?Quartz:Timber;
        if((x==3||x==6) && z==13 && y<=3)return Timber;
        return Air;
    }
    // Patrol points are authored independently of newer city buildings.
    // Never send a guard to stand inside a wall or unsupported courtyard.
    static bool walkableCityCell(int x,int z){
        if(x<2 || x>=width-2 || z<2 || z>=depth-2 || material(x,0,z)==Air)
            return false;
        for(int y=1;y<=3;++y)if(material(x,y,z)!=Air)return false;
        return true;
    }
    static bool walkablePatrolPoint(double x,double z){
        // Same horizontal footprint as World::playerBox at the guard's scale.
        constexpr double radius=GuardScale*.24;
        for(int cx=int(std::floor(x-radius));cx<=int(std::floor(x+radius));++cx)
            for(int cz=int(std::floor(z-radius));cz<=int(std::floor(z+radius));++cz)
                if(!walkableCityCell(cx,cz))return false;
        return true;
    }
    static Vec patrolTarget(Vec requested,Vec anchor){
        const Vec q=(requested-anchor)/cell;
        const int x=int(std::floor(q.x)),z=int(std::floor(q.z));
        if(x<2 || x>=width-2 || z<2 || z>=depth-2 ||
           walkablePatrolPoint(q.x,q.z))return requested;
        // Two authored goals lie on boundaries: their open own cell was not
        // enough when the guard's body also touched the neighboring wall.
        if(walkableCityCell(x,z))
            return {anchor.x+(x+.5)*cell,requested.y,anchor.z+(z+.5)*cell};
        // Deterministic, bounded correction keeps old patrol routes playable
        // as city blocks are added. This executes only when choosing a NEW
        // patrol goal, never on every rendered frame.
        for(int radius=1;radius<=6;++radius){
            int bestX=-1,bestZ=-1;
            double best=1e100;
            for(int dz=-radius;dz<=radius;++dz)for(int dx=-radius;dx<=radius;++dx){
                if(std::max(std::abs(dx),std::abs(dz))!=radius)continue;
                if(!walkableCityCell(x+dx,z+dz))continue;
                const double distance=(x+dx+.5-q.x)*(x+dx+.5-q.x)+
                                      (z+dz+.5-q.z)*(z+dz+.5-q.z);
                if(distance<best){best=distance;bestX=x+dx;bestZ=z+dz;}
            }
            if(bestX>=0)return {anchor.x+(bestX+.5)*cell,requested.y,
                                anchor.z+(bestZ+.5)*cell};
        }
        return requested;
    }
    static Vec passage(Vec from,Vec target,std::uint64_t seed){
        Vec f=local(from,seed),t=local(target,seed);
        // Do not direct a far-away, metre-scale predator to a microscopic fort.
        if(std::hypot(f.x-20.,f.z-17.)>95 ||
           std::hypot(t.x-20.,t.z-17.)>95)return target;
        const auto within=[](Vec p){return p.x>2 && p.x<width-2 && p.z>2 && p.z<depth-2;};
        const bool a=within(f),b=within(t);
        const auto inKeep=[](Vec p){return p.x>26 && p.x<35 && p.z>9 && p.z<25;};
        if(a && b && inKeep(f)!=inKeep(t)){
            const Vec enter{24,1,17};
            if(inKeep(f))return point(f.x<28.5?24:28,1,17,seed);
            return point(std::hypot(f.x-enter.x,f.z-enter.z)>2?24:28,1,17,seed);
        }
        if(a && b){
            // City houses have solid physical walls. Direct patrol vectors
            // cannot cross them: route through each building's REAL doorway.
            // This also lets future guards visit the guildhall and forge.
            for(const auto& house:cityHouses){
                const auto inside=[&](Vec p){
                    return p.x>=house.x+1 && p.x<house.x+house.width-1 &&
                           p.z>=house.z+1 && p.z<house.z+house.depth-1;
                };
                const bool sourceInside=inside(f),goalInside=inside(t);
                if(sourceInside==goalInside)continue;
                const double cx=house.x+house.width/2.;
                const Vec insideDoor{cx,1,house.doorNorth?
                    house.z+house.depth-1.7:house.z+1.7};
                const Vec outsideDoor{cx,1,house.doorNorth?
                    house.z+house.depth+.65:house.z-1.65};
                if(goalInside){
                    if(std::hypot(f.x-outsideDoor.x,f.z-outsideDoor.z)>1.5)
                        return point(outsideDoor.x,1,outsideDoor.z,seed);
                    return point(insideDoor.x,1,insideDoor.z,seed);
                }
                if(std::hypot(f.x-insideDoor.x,f.z-insideDoor.z)>1.5)
                    return point(insideDoor.x,1,insideDoor.z,seed);
                return point(outsideDoor.x,1,outsideDoor.z,seed);
            }
        }
        if(a==b)return target;
        const Vec west{.5,1,16.5},north{20,1,depth-1.5};
        const auto cost=[&](Vec g){return std::hypot(f.x-g.x,f.z-g.z)+
                    .55*std::hypot(t.x-g.x,t.z-g.z);};
        const bool useWest=cost(west)<cost(north);
        Vec before=useWest?Vec{a?4.0:-2.8,1,16.5}:Vec{20,1,a?depth-4.:depth+2.8};
        if(std::hypot(f.x-before.x,f.z-before.z)>1.5)return point(before.x,before.y,before.z,seed);
        const Vec after=useWest?Vec{a?-2.8:4.0,1,16.5}:Vec{20,1,a?depth+2.8:depth-4.};
        return point(after.x,after.y,after.z,seed);
    }
    static void install(World& world,std::uint64_t seed);
};

// Surface-goblin geography: four rival factions, each with a citadel and
// two villages. The roads form separate same-faction components by design.
// Coordinates are stable for a world seed and never depend on spawn order.
struct Territories {
    static constexpr int Factions=4, VillagesPerFaction=3, VillageCount=12;
    static constexpr int outpostWidth=24,outpostDepth=23,outpostHeight=18;
    // Runtime focus is explicit and belongs to the Game instance. No global
    // player-following origin, shared mutable world state or unstable RNG.
    static constexpr Vec NoFocus{1e99,0,0};
    static bool localRegion(Vec focus){return focus.x<1e90;}
    static double terrainY(double x,double z,std::uint64_t seed){
        const int ix=int(std::floor(x)),iz=int(std::floor(z));
        const auto build=[&](){
            TerrainRoof roof;
            roof.elevation={{float(natural::surfaceHeight(ix,iz,seed)),
            float(natural::surfaceHeight(ix+1,iz,seed)),
            float(natural::surfaceHeight(ix+1,iz+1,seed)),
            float(natural::surfaceHeight(ix,iz+1,seed))}};
            return roof;
        };
#ifdef SCALE_HORIZON_UNCACHED
        return build().height(x-ix,z-iz);
#else
        // A whole miniature district often lies in one metre-scale roof.
        // Reuse exact float-quantized samples; never cache mutable world data.
        struct Entry {std::uint64_t seed{};int x{},z{};TerrainRoof roof{};bool valid=false;};
        static thread_local std::array<Entry,64> cache{};
        const auto slot=CellHash{}({ix,0,iz})%cache.size();
        auto& e=cache[slot];
        if(!e.valid || e.seed!=seed || e.x!=ix || e.z!=iz)e={seed,ix,iz,build(),true};
        return e.roof.height(x-ix,z-iz);
#endif
    }
    static Vec elevated(Vec xz,std::uint64_t seed,int footprintWidth=Fortress::width,
                        int footprintDepth=Fortress::depth){
        const double u=Fortress::cell;
        // Use the triangulated surface, not a smooth approximation.
        double high=-1e20;
        for(double dx:{0.,double(footprintWidth)*u})
            for(double dz:{0.,double(footprintDepth)*u})
                high=std::max(high,terrainY(xz.x+dx,xz.z+dz,seed));
        return {xz.x,std::ceil(high/u+3.0)*u,xz.z};
    }
    static constexpr std::array<Vec,Factions> capitals{{
        {14.5,0,2.5},{7.5,0,-4.5},{20.5,0,8.5},{0.5,0,-7.1}}};
    static constexpr std::array<Vec,VillagesPerFaction> offsets{{
        {0,0,0},{-240,0,0},{0,0,240}}};
    static int faction(int village){return village/VillagesPerFaction;}
    static bool enemies(int first,int second){return faction(first)!=faction(second);}
    static int district(int village){return village%VillagesPerFaction;}
    static constexpr int roadVillage(int road){
        return road/2*VillagesPerFaction+1+road%2;
    }
    // Start with the physically nearest site, then complete its allied
    // capital/outpost pair before spending a minute constructing a different
    // clan. Each group's first connecting road is eligible after TWO sites,
    // independently of which citadel/outpost is closest to the player.
    // This work-order changes no world seed, physical footprint or road path.
    static std::array<int,VillageCount> constructionOrder(Vec viewer,
            std::uint64_t seed,Vec focus){
        std::array<double,VillageCount> distances{};
        for(int site=0;site<VillageCount;++site){
            const Vec p=chest(site,seed,focus);
            const double x=p.x-viewer.x,z=p.z-viewer.z;
            distances[site]=x*x+z*z;
        }
        std::array<int,Factions> clans{{0,1,2,3}};
        const auto closest=[&](int clan){
            const int start=clan*VillagesPerFaction;
            return std::min({distances[start],distances[start+1],distances[start+2]});
        };
        std::sort(clans.begin(),clans.end(),[&](int a,int b){
            const double da=closest(a),db=closest(b);
            return da==db?a<b:da<db;
        });
        std::array<int,VillageCount> result{};
        for(int i=0;i<Factions;++i){
            const int capital=clans[i]*VillagesPerFaction;
            std::array<int,VillagesPerFaction> sites{{capital,capital+1,capital+2}};
            std::sort(sites.begin(),sites.end(),[&](int a,int b){
                const double da=distances[a],db=distances[b];
                return da==db?a<b:da<db;
            });
            if(sites[0]!=capital && sites[1]!=capital)
                std::swap(sites[1],sites[2]);
            for(int j=0;j<VillagesPerFaction;++j)
                result[i*VillagesPerFaction+j]=sites[j];
        }
        return result;
    }
    static bool readyRoad(int road,const std::array<int,VillageCount>& order,int completed){
        if(road<0 || road>=8)return false;
        const int village=roadVillage(road);
        const int capital=faction(village)*VillagesPerFaction;
        const auto end=order.begin()+std::clamp(completed,0,VillageCount);
        return std::find(order.begin(),end,capital)!=end &&
               std::find(order.begin(),end,village)!=end;
    }
    static Vec capital(int group,std::uint64_t seed,Vec focus=NoFocus){
        if(localRegion(focus)){
            // All four clans are within one discoverable fine-scale district.
            // No faction shares a road, spawn cell or territorial footprint.
            constexpr std::array<Vec,Factions> placement{{
                {0,0,0},{-355,0,-245},{385,0,-180},{40,0,420}}};
            Vec c=focus+placement.at(group)*Fortress::cell;
            if(group){
                const auto key=mix(std::uint32_t(seed)^std::uint32_t(seed>>32)^
                                   std::uint32_t(group*0x9e3779b9u)^
                                   std::uint32_t(std::floor(focus.x/Fortress::cell)));
                c.x+=(int(key&31u)-16)*Fortress::cell;
                c.z+=(int((key>>8)&31u)-16)*Fortress::cell;
            }
            return elevated(c,seed);
        }
        if(group==0)return Fortress::origin(seed);
        Vec xz=capitals[group];
        // Seeded offsets create a different regional geography each world.
        // Group 0 preserves Reedwatch, group 3 remains near the spawn so a
        // new player can discover tiny goblin villages without walking miles.
        if(group!=3){
            const std::uint32_t key=mix(std::uint32_t(seed)^
                std::uint32_t(seed>>32)^std::uint32_t(group*0x9e3779b9u));
            const auto signedNoise=[](std::uint32_t bits){
                return (double(bits&65535)/65535.0-.5)*1.4;
            };
            xz.x+=signedNoise(mix(key^0x7e258abdu));
            xz.z+=signedNoise(mix(key^0x2f20d75au));
        }
        // A citadel is forty leaves wide. Sampling only its center could
        // bury the uphill curtain wall even if the origin itself was clear.
        return elevated(xz,seed,Fortress::width,Fortress::depth);
    }
    static Vec uncachedOrigin(int village,std::uint64_t seed,Vec focus=NoFocus){
        if(localRegion(focus)){
            const auto capitalPoint=capital(faction(village),seed,focus);
            // Compact linked camps. A visitor can walk between allied sites.
            constexpr std::array<Vec,VillagesPerFaction> nearby{{
                {0,0,0},{-142,0,0},{0,0,152}}};
            const int size=district(village)==0?Fortress::width:outpostWidth;
            const int depth=district(village)==0?Fortress::depth:outpostDepth;
            return elevated(capitalPoint+nearby[district(village)]*Fortress::cell,
                            seed,size,depth);
        }
        // An outpost 240 fine cells from the capital can sit on a different
        // slope. Copying the capital Y caused floating walls or buried gates.
        const Vec xz=capital(faction(village),seed)+offsets[district(village)]*Fortress::cell;
        return district(village)==0?xz:
               elevated(xz,seed,outpostWidth,outpostDepth);
    }
    static Vec origin(int village,std::uint64_t seed,Vec focus=NoFocus){
#ifdef SCALE_HORIZON_UNCACHED
        return uncachedOrigin(village,seed,focus);
#else
        // One keyed layout per thread, not one cache entry that thrashes
        // when guards patrol across neighboring villages.
        struct Layout {std::uint64_t seed{};Vec focus{};bool valid=false;
            std::array<Vec,VillageCount> positions{};
            std::array<bool,VillageCount> ready{};};
        static thread_local Layout layout;
        if(village<0 || village>=VillageCount)return uncachedOrigin(village,seed,focus);
        if(!layout.valid || layout.seed!=seed || layout.focus.x!=focus.x ||
           layout.focus.y!=focus.y || layout.focus.z!=focus.z){
            layout.seed=seed;layout.focus=focus;layout.valid=true;layout.ready.fill(false);
        }
        if(!layout.ready[village]){
            layout.positions[village]=uncachedOrigin(village,seed,focus);
            layout.ready[village]=true;
        }
        return layout.positions[village];
#endif
    }
    static Vec point(int village,double x,double y,double z,std::uint64_t seed,Vec focus=NoFocus){
        return origin(village,seed,focus)+Vec{x,y,z}*Fortress::cell;
    }
    static Vec local(int village,Vec p,std::uint64_t seed,Vec focus=NoFocus){
        return (p-origin(village,seed,focus))/Fortress::cell;
    }
    static Vec chest(int village,std::uint64_t seed,Vec focus=NoFocus){
        return district(village)==0?point(village,20,1.05,17,seed,focus):
            point(village,12,1.05,11.5,seed,focus);
    }
    static Vec spawn(int village,int role,std::uint64_t seed,Vec focus=NoFocus){
        if(localRegion(focus) && role==0){
            // Scouts patrol OUTSIDE each gate, not only within the courtyard.
            // This makes inhabited territories obvious when approaching the
            // smallest scale, even before reaching a fortress entrance.
            if(district(village)==0)return point(village,-7,1.03,16.5,seed,focus);
            if(district(village)==1)return point(village,28,1.03,11.5,seed,focus);
            return point(village,12,1.03,-6,seed,focus);
        }
        if(district(village)==0){
            constexpr std::array<Vec,3> places{{{17,1.03,17},{12,1.03,22},{12,1.03,11}}};
            const Vec q=places[std::clamp(role,0,2)];
            return point(village,q.x,q.y,q.z,seed,focus);
        }
        // The forager's former boundary point at x=9 overlapped the rear
        // wall of the western tower despite its center cell being open.
        constexpr std::array<Vec,3> places{{{11,1.03,11},{9.5,1.03,16.5},{17,1.03,8}}};
        const Vec q=places[std::clamp(role,0,2)];
        return point(village,q.x,q.y,q.z,seed,focus);
    }
    static int nearest(Vec worldPoint,std::uint64_t seed,Vec focus=NoFocus){
        int chosen=0;double best=1e100;
        for(int i=0;i<VillageCount;i++){
            const Vec q=worldPoint-chest(i,seed,focus);
            const double distance=q.x*q.x+q.z*q.z;
            if(distance<best){best=distance;chosen=i;}
        }
        return chosen;
    }
    static bool near(Vec worldPoint,int village,std::uint64_t seed,double cells,Vec focus=NoFocus){
        const Vec q=worldPoint-chest(village,seed,focus);
        return q.x*q.x+q.z*q.z<cells*cells*Fortress::cell*Fortress::cell;
    }
    // Only two paths per group, to the same group's capital. No cross-faction
    // segments, and no accidental path join at faction boundaries.
    static Vec roadPoint(int village,double t,std::uint64_t seed,Vec focus=NoFocus){
        const int region=district(village);
        if(region==0)return origin(village,seed,focus);
        // Use the ACTUAL surveyed outpost/capital elevations, not the
        // capital's height across the whole district. Roads begin at the
        // outpost threshold and finish in the corresponding citadel gateway.
        const int capitalId=faction(village)*VillagesPerFaction;
        const Vec from=origin(village,seed,focus),to=origin(capitalId,seed,focus);
        const double c=Fortress::cell;
        const Vec a=from+Vec{region==1?24.5:12.,0,
                             region==1?11.5:-.5}*c;
        const Vec b=to+Vec{region==1?-.5:20.,0,
                           region==1?16.5:double(Fortress::depth)-.5}*c;
        t=std::clamp(t,0.,1.);
        Vec v=a+(b-a)*t;
        const double bend=6*c*std::sin(Pi*t);
        v+=region==1?Vec{0,0,bend}:Vec{bend,0,0};
        // Surface roads follow the same float-quantized roof triangles as
        // collision and streamed terrain. A flat capital-height road could
        // float over one hill and disappear inside the next.
        // Neighboring road steps can snap to the SAME physical fine cell.
        // If elevation is evaluated at slightly different subcell positions
        // they may disagree by a full cell, paving the previous sample's
        // headroom. Evaluate elevation and apron blending at the unique cell
        // center to give all overlapping centerline samples the same grade.
        const double sampleX=(std::floor(v.x/c)+.5)*c;
        const double sampleZ=(std::floor(v.z/c)+.5)*c;
        const double naturalY=std::ceil(terrainY(sampleX,sampleZ,seed)/c+1.)*c;
        const double apron=8*c;
        const double distanceFromStart=std::hypot(sampleX-a.x,sampleZ-a.z);
        const double distanceFromFinish=std::hypot(sampleX-b.x,sampleZ-b.z);
        const double startBlend=std::clamp(distanceFromStart/apron,0.,1.);
        const double endBlend=std::clamp(distanceFromFinish/apron,0.,1.);
        // The tiny gate aprons descend smoothly to their natural paths.
        const double startY=std::lerp(from.y,naturalY,startBlend);
        v.y=std::lerp(to.y,startY,endBlend);
        v.y=std::ceil(v.y/c)*c;
        return v;
    }
    static int villageMaterial(int village,int x,int y,int z){
        if(x<0||x>=outpostWidth||z<0||z>=outpostDepth||y<0||y>=outpostHeight)return Air;
        const int districtId=district(village);
        // Roads meet a distinct, hard-packed cobbled forecourt. Never emit
        // Plank/RoofTile here: fine World::apply only accepts terrain IDs.
        if(y==0){
            const bool approach=districtId==1?(z>=9&&z<=14&&x>=10):
                                             (x>=9&&x<=14&&z<=13);
            if(approach)return (x+z)%4==0?Clay:Stone;
            return (x+2*z)%17==0?Stone:(x+z)%11==0?Clay:Dirt;
        }
        const bool wall=x<=1||x>=outpostWidth-2||z<=1||z>=outpostDepth-2;
        const bool gate=districtId==1?(x>=outpostWidth-2 && z>=9 && z<=14):
                                       (z<=1 && x>=9 && x<=14);
        // Real six-cell-thick palisades with defensive parapets. Six-wide
        // gateways have four leaves of free headroom and supported lintels.
        if(wall){
            if(gate && y<=6)return Air;
            if(y<=9)return (x+z+y)%9==0?Clay:Stone;
            // Continuous crown courses support individually spaced merlons
            // and timber caps, including the span above each open gateway.
            if(y==10)return Stone;
            if(y==11 && (x+z)%3==0)return Stone;
            if(y==12 && (x+z)%6==0)return Timber;
        }
        // Two raised lookout platforms with buttressed legs, roof caps,
        // timber handrails and staggered merlons. Center stays hollow.
        const auto tower=[&](int cx,int cz){
            const int dx=std::abs(x-cx),dz=std::abs(z-cz);
            if(dx>3||dz>3)return Air;
            const bool edge=dx==3||dz==3;
            if(y<=9 && edge){
                // Guardrooms are real spaces, not sealed decorative voids.
                // The doors face the court, while the outer face retains its
                // narrow y=3 arrow embrasure for defense.
                if(y<=3 && dz==0 && ((cx==5 && x==cx+3) ||
                                      (cx==18 && x==cx-3)))return Air;
                if(y==3 && dx==3 && dz==0)return Air; // narrow embrasure
                return (x+z+y)%7==0?Clay:Stone;
            }
            if(y==10)return Timber;
            if(y==11 && edge)return Stone;
            if(y==12 && edge && (x+z)%3==0)return Timber;
            return Air;
        };
        for(int towerIndex=0;towerIndex<2;++towerIndex){
            const int tx=towerIndex?18:5,tz=17;
            const int part=tower(tx,tz);
            if(part!=Air)return part;
        }
        // Layered, pitched timber guardhouse roof rather than a thin,
        // hovering board. A western doorway connects to the courtyard.
        if(x>=14 && x<=21 && z>=3 && z<=10){
            const bool edge=x==14||x==21||z==3||z==10;
            if(edge && y<=9){
                if(x==14 && z>=5 && z<=7 && y<=5)return Air;
                // Service door faces the gate apron. Without it, the southern
                // outpost traps a five-cell passage between the guardhouse,
                // gate brace and curtain wall.
                if(z==3 && x>=17 && x<=18 && y<=5)return Air;
                if(y==7 && (x+z)%9==0)return Air; // high window
                return (x+z+y)%9==0?Clay:Timber;
            }
            if(y==10)return Timber;
            if(y==11 && x>=15 && x<=20)return (z%3==0)?Clay:Timber;
            if(y==12 && x>=17 && x<=18)return Timber;
            if(y==13 && x>=17 && x<=18 && z%3==0)return Clay;
        }
        // Road-facing gate braces and watch posts, built on their own feet.
        if((x==3||x==5) && (z==4||z==12) && y<=5)return y==5?Stone:Timber;
        if(districtId==1 && (x==21) && (z==8||z==16) && y<=7)
            return y==7?Clay:Timber;
        if(districtId==2 && (z==2) && (x==7||x==16) && y<=7)
            return y==7?Clay:Timber;
        return Air;
    }
    static bool walkableOutpostCell(int districtId,int x,int z){
        if(x<0||x>=outpostWidth||z<0||z>=outpostDepth||villageMaterial(districtId,x,0,z)==Air)return false;
        for(int y=1;y<=3;++y)if(villageMaterial(districtId,x,y,z)!=Air)return false;
        return true;
    }
    static bool walkableOutpostPatrolPoint(int districtId,double x,double z){
        constexpr double radius=GuardScale*.24;
        for(int cx=int(std::floor(x-radius));cx<=int(std::floor(x+radius));++cx)
            for(int cz=int(std::floor(z-radius));cz<=int(std::floor(z+radius));++cz)
                if(!walkableOutpostCell(districtId,cx,cz))return false;
        return true;
    }
    static Vec patrolTarget(Vec requested,int village,std::uint64_t seed,Vec focus=NoFocus){
        const auto anchor=origin(village,seed,focus);
        const int districtId=district(village);
        if(districtId==0)return Fortress::patrolTarget(requested,anchor);
        const auto q=(requested-anchor)/Fortress::cell;
        const int x=int(std::floor(q.x)),z=int(std::floor(q.z));
        if(x<0||x>=outpostWidth||z<0||z>=outpostDepth||
           walkableOutpostPatrolPoint(districtId,q.x,q.z))return requested;
        double best=1e30;
        Vec safe=requested;
        // Only on a new authored post, in a bounded neighborhood. Exterior
        // gate and faction-road waypoints keep their own existing logic.
        for(int dz=-5;dz<=5;++dz)for(int dx=-5;dx<=5;++dx){
            const double px=x+dx+.5,pz=z+dz+.5;
            const double distance=(px-q.x)*(px-q.x)+(pz-q.z)*(pz-q.z);
            if(distance>=best||!walkableOutpostCell(districtId,x+dx,z+dz))continue;
            best=distance;
            safe={anchor.x+px*Fortress::cell,requested.y,anchor.z+pz*Fortress::cell};
        }
        return safe;
    }
    static Vec passage(Vec from,Vec target,int village,std::uint64_t seed,Vec focus=NoFocus){
        const Vec anchor=origin(village,seed,focus);
        if(district(village)==0){
            const Vec delta=anchor-Fortress::origin(seed);
            return Fortress::passage(from-delta,target-delta,seed)+delta;
        }
        const Vec f=local(village,from,seed,focus),t=local(village,target,seed,focus);
        if(std::hypot(f.x-12.,f.z-11.)>75 || std::hypot(t.x-12.,t.z-11.)>75)return target;
        const auto within=[](Vec p){return p.x>2 && p.x<22 && p.z>2 && p.z<20;};
        if(within(f)==within(t))return target;
        const Vec gate=district(village)==1?Vec{23.0,1,11.5}:Vec{12,1,0};
        const Vec before=district(village)==1?Vec{within(f)?20.0:27.0,1,11.5}:
            Vec{12,1,within(f)?3.0:-4.0};
        const Vec after=district(village)==1?Vec{within(f)?27.0:20.0,1,11.5}:
            Vec{12,1,within(f)?-4.0:3.0};
        (void)gate;
        if(std::hypot(f.x-before.x,f.z-before.z)>1.2)
            return point(village,before.x,1,before.z,seed,focus);
        return point(village,after.x,1,after.z,seed,focus);
    }
    static bool exclusive(Vec candidate,int village,std::uint64_t seed,Vec focus=NoFocus){
        // Keep roaming populations within their own territory, even when an
        // aggressive target approaches a rival faction's land.
        for(int i=0;i<VillageCount;i++)if(faction(i)!=faction(village) &&
            near(candidate,i,seed,80,focus))return false;
        return true;
    }
    static void prepareBlueprints(); // nonblocking immutable CPU work
    static void install(World& world,std::uint64_t seed,Vec focus=NoFocus);
    static void installVillage(World& world,std::uint64_t seed,int village,Vec focus=NoFocus);
    static void installRoad(World& world,std::uint64_t seed,int village,Vec focus=NoFocus);
    // Frame-budgeted incremental construction. cursor is a stable flattened
    // terrain-cell index; preserve it between ticks until the job completes.
    static bool installVillageSlice(World& world,std::uint64_t seed,int village,Vec focus,
                                    std::size_t& cursor,std::size_t maxCells);
    static bool installRoadSlice(World& world,std::uint64_t seed,int village,Vec focus,
                                 std::size_t& cursor,std::size_t maxCells);
};

inline constexpr int GuardClasses=3;
inline constexpr double DefenseRange=3.0;
inline constexpr double attackReach(int role){return role==1?9.0:role==2?2.35:3.0;}
inline constexpr double attackPeriod(int role){return role==1?1.65:role==2?.86:1.12;}
inline constexpr bool rareDeer(std::uint32_t hash){return hash%1000<15;}
struct GuardImpact {
    // Runtime-only. Transform the impulse once at the hit, then decay the
    // deformation independently of the guard's gait and position.
    double at=-1.;
    Vec local{};
    void receive(Vec direction,double yaw,double clock,int damage){
        const double c=std::cos(yaw),s=std::sin(yaw);
        const Vec impulse=unit(direction)*std::clamp(damage/85.,0.,1.);
        local={c*impulse.x-s*impulse.z,impulse.y,s*impulse.x+c*impulse.z};
        at=clock;
    }
    Vec pose(double clock) const{
        const double elapsed=clock-at;
        constexpr double rise=.045, recovery=.27;
        if(at<0. || elapsed<0. || elapsed>=recovery)return {};
        const double t=elapsed<rise?elapsed/rise:(recovery-elapsed)/(recovery-rise);
        return local*(t*t*(3.-2.*t));
    }
};
struct Guard {
    Vec feet{};
    double yaw{},stride{},blockTime{},visualClock{},visualMotion{};
    int health=110;
    int faction=-1,homeland=-1;
    bool ready{},alert{},looted{},fallenToWitness{},defending{};
    double headTurn{},attackAge=-1,attackWait{},fallSpeed{};
    double visualTurn{},defenseBrace{}; // runtime-only pose weights
    double defenseQuiet{}; // transient grace after the local Witness leaves
    GuardImpact impact;
    double suspicion{};Vec lastIntruder{}; // watch first, attack only after aggression
    goblinperception::VisitorNotice visitor; // transient, never serialized
    Vec patrolGoal{},routeGoal{};
    double patrolWait{},routeCooldown{},alertAge{},wanderPhase{};
    int patrolIndex{};
    bool routeActive{};
    // Runtime-only invitation window: never resumes an unfinished trade on load.
    double socialUntil{};
    bool socialPending{};
    goblin_social::Gesture socialGesture;
    // Runtime-only shoe contacts, never part of world saves. Each foot is
    // locked while it supports weight and released for its next stride.
    std::array<Vec,2> footAnchor{};
    std::array<bool,2> footLocked{};
    std::array<bool,2> previousStance{};
    double deathPhase{},deathMotion{},deathIdle{},deathLook{},deathAttack=-1;
    void beginCollapse(){
        deathPhase=stride;deathMotion=visualMotion;deathIdle=visualClock;
        deathLook=headTurn;deathAttack=attackAge;
        visualClock=visualMotion=0;attackAge=-1;impact={};
    }
};

void goblin(Geometry& mesh,bool proxy);
void chest(Geometry& mesh,bool open);
}
