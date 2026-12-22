#include <iostream>
#include <chrono>
#include "game.hpp"
#include "natural-world.hpp"
#include "lantern-art.hpp"
#include "goblin-city-surface.hpp"
#include "civilization.hpp"
#include "goblin-perception.hpp"
#include "goblin-grounding.hpp"

double Game::goblinScale() const{
    return settlement::GuardScale*(level<0 && modernWorld?settlement::Fortress::cell:1.0);
}
int Game::goblinSlot() const {
    return level<0?activeGoblinVillage:settlement::Territories::VillageCount+family*micro::Count+level;
}

Vec Game::guardChest() const{
    if(level<0 && modernWorld && world.seed)
        return settlement::Territories::chest(activeGoblinVillage,*world.seed,territoryFocus);
    return settlement::site(level)->chest;
}

settlement::Guard& Game::goblin(int role){
    auto& guard=guards[guardId(role)];
    if(!guard.ready){
        guard.ready=true;
        if(level<0 && modernWorld && world.seed){
            const auto seed=*world.seed;
            guard.feet=settlement::Territories::spawn(activeGoblinVillage,role,seed,territoryFocus);
        }else{
            guard.feet=settlement::site(level)->guard+Vec{0,0.001,0};
            if(role==1)guard.feet+=Vec{1.8,0,-2.2};
            if(role==2)guard.feet+=Vec{-1.3,0,2.6};
        }
        guard.patrolGoal=guard.feet;
        guard.patrolWait=1.2+role*.85;
        guard.wanderPhase=role*1.618;
    }
    if(level<0 && modernWorld){
        guard.homeland=activeGoblinVillage;
        guard.faction=settlement::Territories::faction(activeGoblinVillage);
    }
    return guard;
}

void Game::makeFortressDetails(){
    if(!world.seed)return;
    settlement::Territories::prepareBlueprints();
    // One immutable art mesh complements the physical tier-eight voxel
    // architecture. No imported assets, animation job, or extra dimension.
    Geometry stone,light;
    const Color iron{.24f,.26f,.28f},bronze{.53f,.39f,.21f},
        masonry{.48f,.48f,.45f},wood{.30f,.25f,.19f};
    const auto inset=[&](Vec lo,Vec hi,int material,Color tint){stone.box(lo,hi,material,tint);};
    // The exposed fortress blocks already receive continuous GPU-textured
    // limestone. Legacy inset ashlar rectangles and dark metal ties painted
    // an artificial black checkerboard across the lower ramparts, obscuring
    // the real stone. Avoid any secondary wall grid at ground level.
    // Each wall has deep projecting buttresses with chiseled sills and caps.
    for(int z=6;z<settlement::Fortress::depth-3;z+=7){
        if(z>11&&z<23)continue; // west arch must remain clear
        for(double x:{-1.35,double(settlement::Fortress::width)+.35}){
            // Subtle stone buttresses share the limestone material,
            // rather than rendering as isolated dark vertical rods.
            const Color limestone{.83f,.82f,.79f};
            stone.box({x-.35,1.,double(z)-.46},
                      {x+.35,8.5,double(z)+.46},
                      FortressMasonryTexture,limestone);
            stone.box({x-.48,8.3,z-.55},{x+.48,8.8,z+.55},
                      FortressMasonryTexture,limestone);
        }
    }
    // Underside details on the battlements and real dark arrow openings.
    for(int i=4;i<settlement::Fortress::width-4;i+=6){
        for(double z:{-.34,double(settlement::Fortress::depth)-.66}){
            inset({double(i)-.65,9.15,z},{double(i)+1.15,9.42,z+.40},Stone,masonry);
        }
    }
    // Taller Nordic curtain wall relief follows the actual 14-leaf
    // ramparts; variation comes from shared vertex colors, not per-clan
    // duplicated meshes or additional fine-world edits.
    for(int y=10;y<=14;y+=2){
        for(int x=2;x<settlement::Fortress::width-2;x+=4){
            const Color dye=(x+y)%8?Color{.44f,.45f,.43f}:Color{.58f,.57f,.51f};
            for(double z:{-.20,double(settlement::Fortress::depth)-.80})
                stone.box({double(x),double(y)+.03,z},
                          {double(x)+3.70,double(y)+.38,z+.22},Stone,dye);
        }
        for(int z=2;z<settlement::Fortress::depth-2;z+=4){
            for(double x:{-.20,double(settlement::Fortress::width)-.80})
                stone.box({x,double(y)+.03,double(z)},
                          {x+.22,double(y)+.38,double(z)+3.70},Stone,masonry);
        }
    }
    for(int x=3;x<settlement::Fortress::width-2;x+=4)
        for(double z:{-.35,double(settlement::Fortress::depth)-.65})
            stone.box({double(x)-.34,14.74,z-.16},
                      {double(x)+.34,15.26,z+.16},Stone,masonry);
    // The entrance has a visible keystone arch rather than a horizontal
    // beam. Side pilasters carry bronze reinforced capitals.
    for(int z:{12,21}){
        stone.tube({-.35,1.,double(z)},{-.35,8.,double(z)},.28,Stone,masonry,9);
        stone.box({-.65,7.8,z-.58},{-.05,8.38,z+.58},BrassTexture,bronze);
    }
    for(int k=0;k<=12;k++){
        const double theta=Pi-k*Pi/12.0;
        const double z=16.5+4.7*std::cos(theta);
        const double y=5.85+3.10*std::sin(theta);
        const double next=Pi-(k+1)*Pi/12.0;
        stone.tube({-.43,y,z},{-.43,5.85+3.10*std::sin(next),16.5+4.7*std::cos(next)},
                   k==6?.35:.22,Stone,k==6?Color{.74f,.64f,.48f}:masonry,7);
    }
    stone.box({-.63,8.9,15.4},{-.12,9.4,17.6},BrassTexture,bronze);
    // Carved entrance crest and contrasting defensive murder holes.
    for(double z:{14.2,15.35,17.65,18.8}){
        stone.box({-.75,8.46,z-.21},{-.58,8.85,z+.21},Steel,iron);
    }
    // Bastions: stepped crowns, contrasting capstones and weathered finials.
    for(double x:{4.,double(settlement::Fortress::width-5)})
      for(double z:{4.,double(settlement::Fortress::depth-5)}){
        for(int j=0;j<8;j++){
            const double a=j*Pi/4, b=(j+1)*Pi/4;
            Vec u{x+4.8*std::cos(a),16.25,z+4.8*std::sin(a)};
            Vec v{x+4.8*std::cos(b),16.25,z+4.8*std::sin(b)};
            stone.tube(u,v,.23,BrassTexture,iron,7);
        }
        stone.stone({x,14.2,z},.42,BrassTexture,bronze,5,9);
        stone.tube({x,18.2,z},{x,19.3,z},.12,Steel,iron,8);
        stone.stone({x,19.42,z},.23,Quartz,{.65f,.68f,.70f},4,8);
      }
    // Carved bastion doorway lintels visibly mark the new REAL inner gates.
    // Every cap sits at y>=4 on solid turret masonry, so no decoration
    // blocks the three-leaf pedestrian openings below it. All six reuse the
    // single immutable citadel art mesh instead of six new uploads.
    const Color gateLimestone{.60f,.55f,.45f};
    const auto bastionCap=[&](Vec lo,Vec hi,Vec crest){
        stone.box(lo,hi,Stone,gateLimestone);
        stone.stone(crest,.15,BrassTexture,bronze,4,7);
    };
    bastionCap({9.88,4.04,3.53},{10.15,4.42,4.47},{10.17,4.51,4.0});
    const double eastShift=settlement::Fortress::width-40.;
    const double northShift=settlement::Fortress::depth-34.;
    bastionCap({29.84+eastShift,4.04,3.53},
               {30.12+eastShift,4.42,4.47},{29.80+eastShift,4.51,4.0});
    bastionCap({29.84+eastShift,4.04,28.53+northShift},
               {30.12+eastShift,4.42,29.47+northShift},
               {29.80+eastShift,4.51,29.0+northShift});
    bastionCap({3.53,4.04,23.84+northShift},
               {4.47,4.42,24.12+northShift},{4.0,4.51,23.80+northShift});
    // Decorative guardroom caps follow the physical, shifted doors.
    bastionCap({36.53+eastShift,4.04,9.88},
               {37.47+eastShift,4.42,10.15},{37.0+eastShift,4.51,10.17});
    bastionCap({36.53+eastShift,4.04,23.84+northShift},
               {37.47+eastShift,4.42,24.12+northShift},
               {37.0+eastShift,4.51,23.80+northShift});
    // Leaded glass windows and warm metal framing on the keep.
    for(int z:{13,21}){
        stone.box({35.82,7.3,double(z)-.44},{36.0,10.3,double(z)+.44},Lamp,{.40f,.26f,.13f});
        for(int y=8;y<=10;y++)stone.tube({36.03,double(y),double(z)-.4},
                        {36.03,double(y),double(z)+.4},.055,BrassTexture,bronze,6);
        stone.tube({36.04,7.3,double(z)},{36.04,10.3,double(z)},.06,BrassTexture,bronze,6);
    }
    // A tiered slate-and-timber keep roof follows the *real* structural
    // roof blocks at y=12,13,14. The previous free-floating flat shingles
    // intersected the top two roof levels, making the keep look unfinished.
    const Color slate{.26f,.29f,.32f},weathered{.34f,.35f,.36f},
                roofCopper{.49f,.34f,.19f},beam{.22f,.16f,.11f};
    for(int layer=0;layer<3;++layer){
        const int left=27+layer,right=34-layer;
        const int front=layer==2?13:10+layer;
        const int back=layer==2?21:24-layer;
        const double top=17.10+layer;
        for(int z=front;z<=back;z+=2)
            for(int x=left;x<=right;x+=2){
                const bool light=((x*17+z*29+layer*11)&3)==0;
                inset({double(x)-.04,top,double(z)-.07},
                      {double(std::min(x+2,right+1))+.04,top+.12,
                       double(std::min(z+2,back+1))+.07},
                      RoofingTexture,light?weathered:slate);
            }
        // Continuous dressed fascia and bronze drip rails.
        for(double z:{double(front)-.08,double(back)+.96}){
            stone.tube({double(left)-.16,top-.12,z},
                       {double(right)+1.18,top-.12,z},
                       .105,Timber,beam,8);
            stone.tube({double(left)-.12,top+.08,z},
                       {double(right)+1.12,top+.08,z},
                       .050,BrassTexture,roofCopper,7);
        }
    }
    for(int z=13;z<=21;z+=4){
        stone.box({29.08,19.23,double(z)-.08},
                  {32.88,19.43,double(std::min(z+4,22))},
                  RoofingTexture,slate);
        stone.stone({31.0,19.53,double(z)},.15,
                    BrassTexture,roofCopper,4,7);
    }
    // Great roof struts and a high, visible iron ridge standard.
    for(double z:{11.,17.,23.}){
        for(double x:{26.25,35.75}){
            stone.tube({x,14.2,z},{x,16.92,z},.13,Timber,beam,8);
            stone.box({x-.27,16.72,z-.33},{x+.27,16.98,z+.33},
                      Stone,{.42f,.42f,.40f});
        }
    }
    stone.tube({31.0,19.44,17.},{31.0,22.2,17.},.12,Steel,iron,8);
    stone.stone({31.,22.29,17.},.32,Quartz,{.55f,.46f,.30f},5,8);
    stone.tube({31.,21.78,17.},{33.2,21.78,17.},.055,
               BrassTexture,roofCopper,8);
    stone.quad({31.18,21.72,17.},{33.1,21.70,17.},
               {32.47,19.96,17.},{31.20,20.13,17.},
               ClothTexture,{.39f,.12f,.09f});
    const double northFacadeZ=double(settlement::Fortress::depth)-.72;
    const double northWallZ=double(settlement::Fortress::depth)-1.;
    // North gate is as important a landmark as the west entrance. Align
    // its visible stone voussoirs above the physical six-cell-high gap.
    for(int k=0;k<14;++k){
        const double a=Pi*double(k)/14.,b=Pi*double(k+1)/14.;
        const double x1=20.-3.7*std::cos(a),x2=20.-3.7*std::cos(b);
        const double h1=6.20+2.55*std::sin(a),h2=6.20+2.55*std::sin(b);
        stone.tube({x1,h1,northFacadeZ},{x2,h2,northFacadeZ},
                   k==6||k==7?.27:.17,Stone,masonry,8);
    }
    for(double x:{15.8,24.2}){
        stone.tube({x,1.0,northFacadeZ},{x,8.35,northFacadeZ},
                   .25,Stone,masonry,8);
        stone.box({x-.40,8.02,northWallZ},{x+.40,8.45,northWallZ+.52},
                  BrassTexture,bronze);
    }
    stone.box({18.65,9.21,northWallZ+.11},
              {21.35,9.52,northWallZ+.42},
              BrassTexture,bronze);
    // Attached shields and vertical metal bindings break up the keep's
    // enormous blank east wall without covering its actual window openings.
    for(double z:{11.0,17.0,23.0}){
        stone.box({36.10,7.82,z-.72},{36.28,9.19,z+.72},
                  BrassTexture,iron);
        stone.quad({36.32,8.91,z-.53},{36.32,8.91,z+.53},
                   {36.34,7.94,z+.32},{36.34,7.94,z-.32},
                   ClothTexture,{.48f,.18f,.11f});
        stone.tube({36.35,8.95,z-.57},{36.35,8.95,z+.57},
                   .052,BrassTexture,bronze,7);
    }
    // Hand-made pennants, exposed banner stays and hanging brass lanterns.
    for(Vec p:std::array<Vec,4>{{{3,10,12},{3,10,22},{37,10,12},{37,10,22}}}){
        stone.tube(p,p+Vec{0,3,0},.07,Timber,wood,7);
        stone.tube(p+Vec{0,2.8,0},p+Vec{1.7,2.8,0},.048,BrassTexture,bronze,7);
        stone.quad(p+Vec{.2,2.68,.03},p+Vec{1.5,2.68,.03},
                   p+Vec{1.35,.7,.08},p+Vec{.25,1.05,.08},ClothTexture,{.40f,.095f,.07f});
        stone.tube(p+Vec{.24,2.68,0},p+Vec{1.5,2.68,0},.045,BrassTexture,bronze,7);
    }
    for(Vec p:std::array<Vec,4>{{{7,1,11},{7,1,22},{21,1,7},{21,1,28}}})
        lanternart::post(stone,light,p,3.7,1);
    // First goblin-city block: a forge and guildhall, complete with layered
    // roofs, bonded corners and raised guild signs. These decorate actual
    // solid cityHouseMaterial cells, so they do not float or occlude doors.
    // Both houses reuse the ONE immutable fortress mesh across all factions.
    for(const auto& house:settlement::Fortress::cityHouses){
        const double x=double(house.x),z=double(house.z);
        const double w=double(house.width),d=double(house.depth);
        const double center=x+w/2.;
        const Color roof=house.forge?Color{.22f,.24f,.28f}:
                                      Color{.32f,.22f,.14f};
        const Color cornice{.55f,.44f,.30f};
        // Original Nordic gabled roofs. Slopes sit above the real
        // timber/stone attic and are attached to both gable walls.
        const double roofLeft=x-.27,roofRight=x+w+.27;
        const double roofPeak=x+w*.5,roofLow=10.45,roofHigh=13.80;
        const double frontZ=z-.26,rearZ=z+d+.26;
        stone.quad({roofLeft,roofLow,frontZ},{roofPeak,roofHigh,frontZ},
                   {roofPeak,roofHigh,rearZ},{roofLeft,roofLow,rearZ},
                   RoofingTexture,roof);
        stone.quad({roofPeak,roofHigh,frontZ},{roofRight,roofLow,frontZ},
                   {roofRight,roofLow,rearZ},{roofPeak,roofHigh,rearZ},
                   RoofingTexture,roof);
        for(double endZ:{frontZ,rearZ}){
            stone.tube({roofLeft,roofLow,endZ},{roofPeak,roofHigh,endZ},
                       .18,Timber,wood,8);
            stone.tube({roofRight,roofLow,endZ},{roofPeak,roofHigh,endZ},
                       .18,Timber,wood,8);
            stone.tube({roofLeft,roofLow-.25,endZ},
                       {roofRight,roofLow-.25,endZ},.12,BrassTexture,cornice,8);
        }
        stone.tube({roofPeak,roofHigh,frontZ},{roofPeak,roofHigh,rearZ},
                   .13,BrassTexture,cornice,8);
        // The eaves sit ON the full y=6 physical roof, not in midair.
        stone.box({x-.24,9.08,z-.24},{x+w+.24,9.29,z+d+.24},
                  RoofingTexture,roof);
        stone.box({x+.76,10.04,z+.74},{x+w-.76,10.25,z+d-.74},
                  RoofingTexture,roof);
        stone.tube({x+double(house.width/2)+.5,11.12,z+1.6},
                   {x+double(house.width/2)+.5,11.12,z+d-1.6},
                   .19,BrassTexture,cornice,8);
        for(double cx:{x+.15,x+w-.15})for(double cz:{z+.15,z+d-.15}){
            stone.tube({cx,1.0,cz},{cx,8.95,cz},.20,Stone,masonry,8);
            stone.box({cx-.29,8.65,cz-.29},{cx+.29,9.13,cz+.29},
                      BrassTexture,bronze);
        }
        const double front=house.doorNorth?z+d-.65:z-.35;
        stone.box({center-1.55,4.31,front-.23},{center+1.55,4.52,front+.23},
                  Timber,wood);
        stone.box({center-.77,4.67,front-.16},{center+.77,5.16,front+.16},
                  BrassTexture,bronze);
        for(double dx:{-1.38,1.38})
            stone.tube({center+dx,4.48,front},{center+dx,5.86,front},
                       .07,Timber,wood,7);
        // The forge's chimney is anchored to roof cells at (x+w-2,z+2).
        if(house.forge){
            stone.box({x+w-2.17,11.03,z+1.79},
                      {x+w-1.83,14.35,z+2.21},Stone,masonry);
            stone.box({x+w-2.32,14.19,z+1.67},
                      {x+w-1.68,14.46,z+2.33},BrassTexture,iron);
        }
    }
    // Permanent cobbled market: cloth roofs, timber bracing and occupied
    // counters sit on real physical stalls, not floating placeholder sheets.
    // Render the pair once in the existing shared citadel geometry mesh.
    for(const auto& stall:settlement::Fortress::cityStalls){
        const double sx=double(stall.x),sz=double(stall.z);
        const double sw=double(stall.width),sd=double(stall.depth);
        const Color awning=stall.facesNorth?Color{.44f,.15f,.12f}:
                                            Color{.25f,.36f,.18f};
        const double frontZ=stall.facesNorth?sz+sd+.18:sz-.18;
        const double rearZ=stall.facesNorth?sz+.5:sz+sd-.5;
        // A real four-post timber frame supports the layered roof.
        for(double px:{sx+.25,sx+sw-.25})
            for(double pz:{sz+.25,sz+sd-.25}){
                stone.tube({px,1.03,pz},{px,5.23,pz},.14,Timber,wood,7);
                stone.box({px-.22,4.95,pz-.22},{px+.22,5.30,pz+.22},
                          BrassTexture,bronze);
            }
        stone.box({sx-.18,5.05,sz-.21},{sx+sw+.18,5.27,sz+sd+.21},
                  RoofingTexture,awning);
        stone.box({sx+sw/2.-.33,6.03,sz+.30},
                  {sx+sw/2.+.33,6.20,sz+sd-.30},
                  RoofingTexture,{.52f,.37f,.21f});
        // The striped fringe hangs above a 3-cell-high pedestrian passage.
        for(int k=0;k<stall.width;++k){
            const double x=sx+k;
            const Color stripe=k%2?awning:Color{.68f,.54f,.31f};
            stone.quad({x,5.08,frontZ},{x+1.,5.08,frontZ},
                       {x+1.,4.55,frontZ+.03},{x,4.55,frontZ+.03},
                       ClothTexture,stripe);
        }
        // A stocked stone counter is anchored to the actual rear row.
        stone.box({sx+1.10,1.43,rearZ-.31},
                  {sx+sw-1.10,1.73,rearZ+.31},Stone,masonry);
        for(int k=0;k<3;++k){
            const double x=sx+1.48+.75*k;
            stone.stone({x,1.84,rearZ},.22,
                        k==1?int(BrassTexture):int(Stone),
                        k==1?bronze:Color{.47f,.38f,.28f},5,6);
        }
    }
    // The expensive shared roofs and joinery stay immutable. Stone facades
    // are a separate shared mesh that can be replaced after mining.
    goblincityart::keepTrim(stone);
    Geometry pristineCity;
    goblincityart::originalMasonry(pristineCity,0);
    sharedCityMasonry[0].upload(pristineCity);
    for(const auto& house:settlement::Fortress::cityHouses){
        goblincityart::houseTimbers(stone,house);
        const double x=double(house.x),z=double(house.z),w=double(house.width),
                     d=double(house.depth);
        goblincityart::roofShingles(stone,x-.27,x+w*.5,x+w+.27,
                                   z-.26,z+d+.26,10.45,13.80,
                                   house.forge?37:83);
    }
    fortressTrim.upload(stone);
    fortressFlames.upload(light);
    // Four goblin factions need legible individual silhouettes and colors,
    // but the walls and roads remain one shared immutable art mesh each.
    // Crest meshes are tiny and instantiated once per clan, not per frame.
    const std::array<Color,settlement::Territories::Factions> clanDyes{{
        {.57f,.13f,.09f}, // iron-red
        {.29f,.43f,.22f}, // moss-green
        {.38f,.28f,.57f}, // dusk-violet
        {.61f,.41f,.13f}  // old-gold
    }};
    for(int faction=0;faction<settlement::Territories::Factions;++faction){
        Geometry citadel,outpost;
        const Color dye=clanDyes[std::size_t(faction)];
        const Color outline{.74f,.62f,.37f},ironDark{.20f,.20f,.22f};
        // Citadel west face: two broad cloth standards between real ashlar
        // brackets, never in the west arch's six-cell-wide open aisle.
        for(double z:{7.,25.}){
            citadel.tube({-.65,11.55,z},{-.65,11.55,z+1.75},
                         .11,Timber,{.24f,.16f,.11f},8);
            citadel.quad({-.79,11.44,z+.12},{-.79,11.44,z+1.63},
                         {-.80,9.35,z+1.32},{-.80,9.35,z+.36},
                         ClothTexture,dye);
            citadel.tube({-.82,11.39,z+.18},{-.82,9.47,z+.44},
                         .045,BrassTexture,outline,7);
            citadel.tube({-.82,11.39,z+1.57},{-.82,9.47,z+1.30},
                         .045,BrassTexture,outline,7);
            // Distinct clan marks using 1, 2, 3 or 4 short hammered rivets.
            for(int i=0;i<=faction;++i)
                citadel.stone({-.84,10.78-i*.26,z+.87},.085,
                              BrassTexture,outline,4,7);
        }
        // Guild insignia above each physical city-house doorway, colored
        // for this clan. Plaques do not intrude into the three-cell passage.
        for(const auto& house:settlement::Fortress::cityHouses){
            const double cx=house.x+house.width/2.;
            const double z=house.doorNorth?house.z+house.depth-.31:house.z-.37;
            citadel.box({cx-.62,4.76,z-.09},{cx+.62,5.09,z+.09},
                        ClothTexture,dye);
            for(int stud=0;stud<=faction;++stud)
                citadel.stone({cx-.38+.24*stud,4.93,z+.16},.052,
                              BrassTexture,outline,4,6);
        }
        // Faction banner is mounted on the NEW northern gateway, not
        // floating above the old courtyard footprint.
        const double northBanner=double(settlement::Fortress::depth)-.49;
        citadel.quad({19.05,11.59,northBanner},{20.95,11.59,northBanner},
                     {20.73,9.78,northBanner+.01},
                     {19.27,9.78,northBanner+.01},ClothTexture,dye);
        citadel.tube({19.10,11.65,northBanner+.04},
                     {20.90,11.65,northBanner+.04},
                     .080,BrassTexture,outline,8);
        for(int i=0;i<=faction;++i)
            citadel.stone({19.52+i*.34,10.81,northBanner+.09},.11,
                          BrassTexture,outline,4,7);

        // Outpost: heraldry hangs from the actual front watch-deck rail,
        // not from an unsupported freestanding object in the courtyard.
        for(double x:{5.,18.}){
            outpost.tube({x-1.,9.72,13.88},{x+1.,9.72,13.88},
                         .078,Timber,ironDark,7);
            outpost.quad({x-.88,9.60,13.78},{x+.88,9.60,13.78},
                         {x+.61,8.17,13.78},{x-.61,8.17,13.78},
                         ClothTexture,dye);
            outpost.tube({x-.92,9.61,13.73},{x-.65,8.25,13.73},
                         .045,BrassTexture,outline,7);
            outpost.tube({x+.92,9.61,13.73},{x+.65,8.25,13.73},
                         .045,BrassTexture,outline,7);
            for(int i=0;i<=faction;++i)
                outpost.stone({x-.36+i*.24,9.02,13.68},.065,
                             BrassTexture,outline,4,6);
        }
        citadelHeraldry[std::size_t(faction)].upload(citadel);
        outpostHeraldry[std::size_t(faction)].upload(outpost);
    }
    // Distinct outpost architecture, not a shrunk duplicate of the citadel.
    Geometry hut,torch;
    const Color oak{.35f,.26f,.15f},trim{.55f,.45f,.29f};
    // Outpost roof slats are attached to the physical roof at y=10-13.
    // The old mesh was a sheet at y=4, visibly suspended mid-house.
    for(int z=3;z<=10;z+=2){
        hut.box({14.05,10.14,double(z)},{21.9,10.32,double(z)+1.4},
                RoofingTexture,oak);
        hut.box({15.05,11.06,double(z)+.06},{20.95,11.25,double(z)+1.35},
                RoofingTexture,{.29f,.22f,.17f});
        hut.box({17.05,12.02,double(z)+.11},{18.95,12.24,double(z)+1.30},
                RoofingTexture,{.38f,.27f,.17f});
        for(double x:{14.,21.})
            hut.tube({x,10.13,double(z)},{x,10.13,double(z)+1.4},
                     .11,Timber,oak,6);
    }
    for(int z=3;z<=10;z+=3)
        hut.tube({17.95,12.40,double(z)},{17.95,12.40,double(z)+2.1},
                 .13,BrassTexture,trim,8);
    for(int x:{3,5,18,20})for(int z:{4,18}){
        // The rear support at (18,4) would look like a solid pole behind
        // the newly opened guardhouse service door at (17..18,3).
        if(x==18 && z==4)continue;
        hut.tube({double(x),1.,double(z)},{double(x),10.,double(z)},.095,Timber,oak,7);
        hut.stone({double(x),10.1,double(z)},.21,BrassTexture,trim,4,8);
    }
    // Inward-facing entrances to BOTH watchtowers and the guardhouse
    // service passage are physical air shafts. Their architectural crowns
    // project from supported y=4 structure, above pedestrian headroom.
    for(double x:{8.,15.}){
        hut.box({x-.20,4.08,16.47},{x+.20,4.39,17.53},Timber,oak);
        hut.stone({x+(x<12?.24:-.24),4.48,17.0},.16,
                  BrassTexture,trim,4,7);
    }
    hut.box({16.80,4.08,2.77},{19.20,4.42,3.12},Timber,oak);
    hut.box({17.70,4.47,2.74},{18.30,4.73,3.10},BrassTexture,trim);
    // Keep the west watchtower's new physical inner entrance at (8,17)
    // visually clear: its old lantern was a ghost post across the door.
    lanternart::post(hut,torch,{8,1,5.5},2.8,1);
    lanternart::post(hut,torch,{10,1,19.5},2.8,1);
    for(int z=3;z<settlement::Territories::outpostDepth-3;z+=3){
        hut.box({-.14,2.,double(z)},{.08,3.55,double(z)+2.1},Stone,{.49f,.47f,.39f});
        // Keep the east gate genuinely open from z=9 to z=14. This trim
        // is shared by outpost types, so never draw a fake blocking panel.
        if(z<15 && z+2.1>9)continue;
        hut.box({23.0,2.,double(z)},{23.2,3.55,double(z)+2.1},Stone,{.49f,.47f,.39f});
    }
    // Visible fortified upper platforms, timber handrails and metal braces.
    // Geometry aligns with physical watchtower cells and does not block gates.
    for(double x:{5.,18.}){
        for(int z=14;z<=20;z+=2){
            hut.box({x-3.15,10.20,double(z)},{x+3.15,10.32,double(z)+1.66},
                    RoofingTexture,{.31f,.26f,.19f});
        }
        for(double dx:{-2.75,2.75})for(double dz:{-2.75,2.75}){
            hut.tube({x+dx,10.1,17+dz},{x+dx,12.0,17+dz},.12,Timber,oak,7);
            hut.stone({x+dx,12.03,17+dz},.22,BrassTexture,trim,5,8);
        }
        for(double dz:{-2.8,2.8}){
            hut.tube({x-2.7,11.3,17+dz},{x+2.7,11.3,17+dz},
                     .085,Timber,trim,8);
        }
    }
    // Layered cross-braces under the accessible gate lintel, off the aisle.
    for(double z:{8.,16.}){
        hut.tube({21.5,1.1,z},{21.5,9.6,z},.18,Timber,oak,8);
        hut.box({21.24,9.3,z-.34},{21.76,9.75,z+.34},
                BrassTexture,trim);
    }
    // Raised dressed-stone bands accent real taller outpost masonry,
    // sharing the same draw mesh and leaving both public gates clear.
    for(int y:{7,9}){
        for(int z=3;z<settlement::Territories::outpostDepth-2;z+=4){
            hut.box({-.20,double(y),double(z)},
                    {.10,double(y)+.27,double(z)+3.55},Stone,{.48f,.47f,.43f});
            if(z<8 || z>15)hut.box({22.91,double(y),double(z)},
                    {23.21,double(y)+.27,double(z)+3.55},Stone,{.48f,.47f,.43f});
        }
        for(int x=3;x<settlement::Territories::outpostWidth-2;x+=4)
            hut.box({double(x),double(y),22.88},
                    {double(x)+3.55,double(y)+.27,23.18},Stone,{.46f,.45f,.42f});
    }
    // Pitched slate-and-timber Nordic guardhouse roof over the existing
    // solid attic, with supported end-wall roof timbers.
    const Color deepSlate{.24f,.28f,.30f};
    const double ox=14.1,ex=21.9,ridge=18.,roofFront=2.75,roofBack=10.25;
    hut.quad({ox,11.50,roofFront},{ridge,15.60,roofFront},
             {ridge,15.60,roofBack},{ox,11.50,roofBack},RoofingTexture,deepSlate);
    hut.quad({ridge,15.60,roofFront},{ex,11.50,roofFront},
             {ex,11.50,roofBack},{ridge,15.60,roofBack},RoofingTexture,deepSlate);
    for(double endZ:{roofFront,roofBack}){
        hut.tube({ox,11.50,endZ},{ridge,15.60,endZ},.16,Timber,oak,8);
        hut.tube({ex,11.50,endZ},{ridge,15.60,endZ},.16,Timber,oak,8);
    }
    hut.tube({ridge,15.60,roofFront},{ridge,15.60,roofBack},
             .12,BrassTexture,trim,8);
    // Each outpost is lit and ornamented differently at its ACTUAL gate.
    // District 1 enters from the east; district 2 enters from the south.
    // Keep the base roof, lookout decks and masonry shared to save memory.
    for(int variant=0;variant<2;++variant){
        Geometry art=hut,flames=torch;
        Geometry pristineOutpost;
        goblincityart::originalMasonry(pristineOutpost,variant+1);
        sharedCityMasonry[variant+1].upload(pristineOutpost);
        goblincityart::roofShingles(art,14.1,18.,21.9,2.75,10.25,
                                   11.50,15.60,107+variant*19);
        const bool east=variant==0;
        const Color darkWood{.23f,.15f,.09f},blackIron{.16f,.17f,.19f};
        const Color clan=east?Color{.53f,.19f,.10f}:Color{.37f,.25f,.55f};
        // Two towers read as proper fortified silhouettes from a distance:
        // corbels, heavy side rails, raised corner standards and weathered
        // projecting timbers all attach to the real timber watch decks.
        for(double cx:{5.,18.}){
            for(double dz:{14.18,19.82}){
                art.box({cx-2.88,9.82,dz-.19},{cx+2.88,10.11,dz+.19},
                        Timber,darkWood);
                art.tube({cx-2.72,11.26,dz},{cx+2.72,11.26,dz},
                         .10,Timber,oak,8);
            }
            for(double dx:{-2.72,2.72}){
                art.tube({cx+dx,11.18,14.28},{cx+dx,11.18,19.72},
                         .095,Timber,darkWood,8);
                for(double dz:{14.32,19.68}){
                    art.tube({cx+dx,10.17,dz},{cx+dx,11.47,dz},
                             .13,Timber,oak,8);
                    art.box({cx+dx-.23,11.44,dz-.23},
                            {cx+dx+.23,11.63,dz+.23},Stone,trim);
                }
            }
            // Narrow pennants break the square tower skyline without
            // introducing invisible collision above the walkable deck.
            const Vec mast{cx,11.1,17.};
            art.tube(mast,mast+Vec{0,3.1,0},.085,Timber,darkWood,8);
            art.stone(mast+Vec{0,3.14,0},.16,BrassTexture,trim,5,8);
            art.tube(mast+Vec{0,2.75,0},mast+Vec{1.35,2.75,0},
                     .05,BrassTexture,trim,8);
            art.quad(mast+Vec{.10,2.63,0},
                     mast+Vec{1.28,2.63,0},
                     mast+Vec{.90,.77,0},
                     mast+Vec{.17,1.08,0},ClothTexture,clan);
            art.tube(mast+Vec{.09,2.65,0},mast+Vec{.10,1.05,0},
                     .034,BrassTexture,trim,7);
        }
        // Visible gable rim around the actual roof layers: all beams have
        // real timber underneath. A chimney sits over the supported back wall.
        for(double z:{3.13,9.88}){
            art.tube({14.1,10.42,z},{21.8,10.42,z},
                     .12,Timber,darkWood,7);
            art.tube({15.15,11.40,z},{20.8,11.40,z},
                     .11,Timber,darkWood,7);
            art.tube({17.15,12.48,z},{18.8,12.48,z},
                     .085,BrassTexture,trim,8);
        }
        art.box({19.2,11.02,8.2},{20.4,13.32,9.4},Stone,{.42f,.40f,.36f});
        art.box({19.05,13.30,8.05},{20.55,13.59,9.55},
                Stone,{.54f,.50f,.42f});
        for(double y:{4.1,5.6}){
            // Dark horizontal oak-and-iron bond above each wall, stopped
            // short of the gate opening in the appropriate orientation.
            for(double z:{3.3,6.3,17.0,20.0}){
                art.box({-.20,y,z},{.05,y+.17,z+2.1},
                        Timber,darkWood);
            }
        }
        // Exposed masonry banding follows the orientation-specific wall
        // openings. East-faced trim should NOT leave a gap on a south-gate
        // outpost's entirely solid east wall, or conceal its real south gate.
        for(int x=3;x<21;x+=3){
            if(!east && x<15 && x+2.3>9)continue;
            art.box({double(x),2.20,-.16},
                    {double(x)+2.25,3.48,.10},
                    Stone,{.47f,.45f,.41f});
            art.box({double(x)+.19,3.47,-.20},
                    {double(x)+2.05,3.57,.13},
                    BrassTexture,blackIron);
        }
        if(!east){
            for(int z=9;z<=14;z+=3){
                art.box({22.99,2.20,double(z)},
                        {23.24,3.48,double(z)+2.1},
                        Stone,{.47f,.45f,.41f});
                art.box({22.94,3.47,double(z)+.18},
                        {23.28,3.57,double(z)+1.89},
                        BrassTexture,blackIron);
            }
        }
        const double center=11.5;
        for(int j=0;j<14;++j){
            const double a=Pi*double(j)/14.;
            const double b=Pi*double(j+1)/14.;
            const double v1=center-3.35*std::cos(a);
            const double v2=center-3.35*std::cos(b);
            const double h1=4.95+1.20*std::sin(a);
            const double h2=4.95+1.20*std::sin(b);
            // Relief begins above the four-cell-high *physical* opening.
            if(east)
                art.tube({23.22,h1,v1},{23.22,h2,v2},
                         j==6||j==7?.20:.14,Stone,{.65f,.59f,.48f},7);
            else
                art.tube({v1,h1,-.20},{v2,h2,-.20},
                         j==6||j==7?.20:.14,Stone,{.65f,.59f,.48f},7);
        }
        for(double side:{8.,15.}){
            // Gate piers sit OUTSIDE the six-cell-wide walkable aisle.
            if(east){
                art.tube({23.22,1.05,side},{23.22,6.40,side},
                         .18,Stone,trim,8);
                art.box({23.00,6.26,side-.40},{23.44,6.63,side+.40},
                        BrassTexture,blackIron);
            }else{
                art.tube({side,1.05,-.20},{side,6.40,-.20},
                         .18,Stone,trim,8);
                art.box({side-.40,6.26,-.42},{side+.40,6.63,.04},
                        BrassTexture,blackIron);
            }
        }
        // A clan shield and portcullis housing crown the proper entrance,
        // with hanging lanterns beside, never in the walking opening.
        if(east){
            art.box({23.29,6.71,10.63},{23.48,7.42,12.37},
                    BrassTexture,blackIron);
            art.stone({23.51,7.27,11.5},.31,BrassTexture,clan,5,8);
            lanternart::post(art,flames,{20.5,1,7.4},2.3,1);
            lanternart::post(art,flames,{20.5,1,17.0},2.3,1);
        }else{
            art.box({10.63,6.71,-.37},{12.37,7.42,-.18},
                    BrassTexture,blackIron);
            art.stone({11.5,7.27,-.40},.31,BrassTexture,clan,5,8);
            lanternart::post(art,flames,{7.1,1,3.5},2.3,1);
            lanternart::post(art,flames,{16.0,1,3.5},2.3,1);
        }
        hamletTrim[variant].upload(art);
        hamletFlames[variant].upload(flames);
    }
}

void Game::makeGoblinModels(){
    for(int role=0;role<settlement::GuardClasses;role++)for(int lod=1;lod>=0;lod--){
        const int i=role*2+lod;
        Geometry guard;
        goblinRigs[i].build(lod!=0,role);
        goblinRigs[i].poseIndexed(guard,0,0,0,0,-1,0,0);
        goblinModels[i].uploadIndexed(guard,goblinRigs[i].skinIndices());
        // Store only settled poses, rather than seven copies of the collapse.
        Geometry fallen;goblinRigs[i].pose(fallen,0,0,0,1);
        fallenGoblinFloor[i]=dread::supportHeight(fallen.points,dread::fallAngle(1));
        fallenGoblin[i].upload(fallen);
        const double angle=dread::fallAngle(1),c=std::cos(angle),s=std::sin(angle);
        for(int part=0;part<dread::Pieces;part++){
            Geometry piece;goblinRigs[i].pose(piece,0,0,0,1,0,-1,part);
            Vec lo{1e9,1e9,1e9},hi{-1e9,-1e9,-1e9};
            for(auto& v:piece.points){
                const double y=v.y*c+v.z*s,z=-v.y*s+v.z*c,ny=v.ny*c+v.nz*s,nz=-v.ny*s+v.nz*c;
                v.y=y+fallenGoblinFloor[i]+.005/goblinScale();v.z=z;v.ny=ny;v.nz=nz;
                for(int a=0;a<3;a++){const Vec p{v.x,v.y,v.z};lo[a]=std::min(lo[a],p[a]);hi[a]=std::max(hi[a],p[a]);}
            }
            // Shared anchors prevent offsets when changing LOD.
            if(lod==1)guardianPieceCenter[role][part]=(lo+hi)*.5;
            const Vec center=guardianPieceCenter[role][part];
            for(auto& v:piece.points){v.x-=center.x;v.y-=center.y;v.z-=center.z;}
            guardianPieces[i][part].upload(piece);
        }
    }
    for(int i=0;i<2;i++){Geometry cache;settlement::chest(cache,i!=0);chestModels[i].upload(cache);}
}

bool Game::goblinStrike(settlement::Guard& guard,int role){
    if(!combatEnabled || !witness.active || !witness.rig.ready || witness.level!=level || witness.family!=family)return false;
    const Vec start=guard.feet+Vec{0,1.18*goblinScale(),0};
    const auto& rig=witness.rig;
    // Check the real posed mesh, not proximity. Terrain and furniture can intercept the strike.
    const double factor=goblinScale()/settlement::GuardScale;
    const double reach=settlement::attackReach(role)*factor;
    for(Vec target:{rig.frame.point(rig.pose.chest),rig.frame.point(rig.pose.neck),rig.frame.point(rig.pose.pelvis)}){
        const Vec delta=target-start;const double d=length(delta);if(d<.01*factor || d>reach+.45*factor)continue;
        const Vec dir=delta/d;
        const auto obstruction=witnessRay(start,dir,reach);
        const double limit=obstruction?obstruction->distance:reach;
        const double hit=witnessHit(start,dir,limit);
        if(hit>=limit)continue;
        const auto cap=std::int64_t(999999)*FullBlock;
        bag[PulseRounds]=std::min(cap,bag[PulseRounds]+FullBlock);
        damageWitness(24,dir);
        witness.rage=std::min(1.,witness.rage+.21);witness.stain=std::min(1.,witness.stain+.07);
        auto& bolt=bolts[nextBolt++%bolts.size()];bolt={start,start+dir*hit,0,true,witness.scale,family,level};
        return true;
    }
    return false;
}

void Game::updateMicroDistrict(){
    if(level>=0 || !modernWorld || !world.seed || precision!=FineDepth)return;
    constexpr double u=settlement::Fortress::cell;
    const double separation=std::hypot(feet.x-territoryFocus.x,feet.z-territoryFocus.z);
    const bool first=!territoryReady;
    // The region persists while the player explores its roads. When changing
    // micro-regions, regenerate an anchored faction layout rather than leaving
    // the player among empty terrain miles away from fixed coordinates.
    if(first || separation>940*u){
        const Vec forward{std::sin(yaw),0,-std::cos(yaw)};
        const Vec proposed=feet+forward*(78*u);
        const double snap=16*u;
        territoryFocus={std::floor(proposed.x/snap+.5)*snap,0,
                        std::floor(proposed.z/snap+.5)*snap};
        territoryReady=true;
        territoryBuildStage=0;
        territoryBuildCursor=0;
        territoryRoadCursors.fill(0);
        territoryRoadDone.fill(false);
        activeGoblinVillage=0;
        // Near-to-far CLANS, with each clan's nearest site followed by its
        // road partner. Pure distance sort used to interleave remote clans;
        // roads could not appear until their two endpoints finally finished.
        territoryOrder=settlement::Territories::constructionOrder(
            feet,*world.seed,territoryFocus);
        // Recycle guard slots only when moving to a genuinely new region.
        // Their independent patrol positions are stable inside that region.
        for(int role=0;role<settlement::GuardClasses;role++)
            for(int village=0;village<settlement::Territories::VillageCount;village++)
                guards[village+role*GuardSites]={};
        for(auto& cache:goblinPoseCache)cache.reset();
    }
    const int stage=territoryBuildStage;
    if(stage>=settlement::Territories::VillageCount+8)return;
    horizon::Scope timing(horizon::Construction);
    // A single S15 update used to place 20,000+ fine voxels synchronously.
    // Budget both wall-clock time and edit count, so slow CPUs keep rendering.
    const auto started=std::chrono::steady_clock::now();
    constexpr auto timeBudget=std::chrono::microseconds(850);
    bool done=false;
    // Eight road jobs have independent cursors. A nearby pair of finished
    // settlements can connect now rather than waiting for all twelve forts.
    // Each update still budgets at most 80 individual construction cells.
    for(int batch=0;batch<10;batch++){
        if(stage<settlement::Territories::VillageCount){
            int villageCells=8;
            // The previous once-per-update road slot could take thousands
            // of frames before a completed pair received its connecting road.
            // Split EACH batch between a ready road and the next citadel:
            // at most 40 road + 40 village cells per update, under the SAME
            // 850us wall-clock cap and 80-cell global edit budget.
            for(int road=0;road<8;++road){
                if(territoryRoadDone[road])continue;
                if(!settlement::Territories::readyRoad(road,territoryOrder,stage))continue;
                const int village=settlement::Territories::roadVillage(road);
                territoryRoadDone[road]=settlement::Territories::installRoadSlice(
                    world,*world.seed,village,territoryFocus,territoryRoadCursors[road],4);
                villageCells=4;
                break;
            }
            done=settlement::Territories::installVillageSlice(
                world,*world.seed,territoryOrder[stage],territoryFocus,
                territoryBuildCursor,villageCells);
        }else{
            const int road=stage-settlement::Territories::VillageCount;
            const int village=settlement::Territories::roadVillage(road);
            done=territoryRoadDone[road] || settlement::Territories::installRoadSlice(
                world,*world.seed,village,territoryFocus,territoryRoadCursors[road],4);
            territoryRoadDone[road]=done;
        }
        if(done){++territoryBuildStage;territoryBuildCursor=0;break;}
        if(std::chrono::steady_clock::now()-started>=timeBudget)break;
    }
}

void Game::updateGoblin(double dt){
    horizon::Scope timing(horizon::Npc);
    if(level>=0 || !modernWorld || !world.seed){
        updateGoblinVillage(dt);return;
    }
    const int previous=activeGoblinVillage;
    if(!territoryReady)return;
    for(int stage=0;stage<std::min(territoryBuildStage,settlement::Territories::VillageCount);stage++){
        const int village=territoryOrder[stage];
        if(!settlement::Territories::near(feet,village,*world.seed,95,territoryFocus))continue;
        activeGoblinVillage=village;
        updateGoblinVillage(dt);
    }
    activeGoblinVillage=previous;
}
void Game::updateGoblinVillage(double dt){
    const auto* site=modernWorld?settlement::site(level):nullptr;
    if(!site || !wantsCapture())return;
    const double factor=level<0 && modernWorld?settlement::Fortress::cell:1.0;
    const Vec player=level<0?feet:innerFeet;
    if(level<0 && world.seed && length(player-guardChest())>80*factor)return;
    const bool present=witness.active && witness.level==level && witness.family==family;
    for(int role=0;role<guardCount();role++)goblin(role);
    bool alarm=false;
    for(int role=0;role<guardCount();role++)alarm|=goblin(role).fallenToWitness;
    const bool firstMealComplete=alarm && !(present && witness.horror.mode==dread::Mode::Feed && witness.horror.prey.kind==dread::Kind::Goblin);
    for(int role=0;role<guardCount();role++){
        auto& guard=goblin(role);
        if(guard.health<=0){if(!guard.fallenToWitness)guard.visualClock=std::min(dread::FallDuration,guard.visualClock+dt);continue;}
        // Campaigns saved before wandering existed have no runtime patrol
        // goal. Initialize it from the saved position without moving saves.
        if(dread::horizontal(guard.patrolGoal-guard.feet)>400.*factor){
            guard.patrolGoal=guard.feet;guard.patrolWait=1.+role*.55;
        }
        guard.visualClock+=dt;
        guard.wanderPhase+=dt;
        guard.visualMotion*=std::exp(-dt*4.2);
        guard.visualTurn*=std::exp(-dt*7.0);
        guard.attackWait=std::max(0.,guard.attackWait-dt);
        guard.routeCooldown=std::max(0.,guard.routeCooldown-dt);
        // A visitor leaving local range should not freeze suspicion for their
        // eventual return. Decay the memory even on the cheap update path.
        guard.suspicion=civilization::coolSuspicion(guard.suspicion,dt);
        const double playerDistance=length(player-guard.feet);
        Vec enemy=witness.feet-guard.feet;
        const double range=dread::horizontal(enemy);
        const bool nearbyThreat=combatEnabled && present && range<14.*factor && std::abs(enemy.y)<4.5*factor;
        const bool hunted=present && witness.horror.mode==dread::Mode::Hunt &&
            witness.horror.prey.kind==dread::Kind::Goblin && witness.horror.prey.index==guardId(role);
        const bool defendingBefore=guard.defending;
        const bool fighting=civilization::defenseUpdate(guard.defending,guard.defenseQuiet,dt,nearbyThreat,
            firstMealComplete || (hunted && range<=settlement::DefenseRange*factor && std::abs(enemy.y)<2.*factor));
        if(defendingBefore!=guard.defending){
            guard.routeActive=false;guard.routeCooldown=0.;guard.blockTime=0.;
        }
        if(playerDistance>55*factor){
            guard.defenseBrace=0.;guard.socialPending=false;guard.socialUntil=0.;guard.socialGesture.cancel();
            continue;
        }
        const auto sweep=[&](Vec p,int axis,double distance){
            if(level>=0)return layer(family,level).sweep(p,goblinScale(),axis,distance,1.44);
            return world.sweep(p,goblinScale(),axis,distance,1.44);
        };
        // Modern ground is no longer a flat authored floor. Snap a trapped
        // spawn out of a shallow slope and keep gravity authoritative after edits.
        if(level<0 && world.seed && world.sculptedTerrain){
            const auto ready=[&](Vec at){
                const Box body=World::playerBox(at,goblinScale(),1.44);
                const Cell lo=floorCell(body.lo),hi=floorCell(body.hi);
                for(int z=divFloor(lo.z,32);z<=divFloor(hi.z,32);++z)
                    for(int x=divFloor(lo.x,32);x<=divFloor(hi.x,32);++x)
                        if(!world.tileReady(x,z))return false;
                return true;
            };
            if(!ready(guard.feet))continue;
            if(goblingrounding::unstick(guard.feet,factor,ready,
                [&](Vec at){return world.overlaps(at,goblinScale(),1.44);},
                [&](Vec at){
                    const double reach=-.42*factor;
                    return goblingrounding::reachedFloor(reach,sweep(at,1,reach),factor);
                })){
                guard.fallSpeed=0.;guard.routeActive=false;guard.routeCooldown=0.;
                guard.blockTime=0.;guard.footLocked.fill(false);
            }
        }
        guard.fallSpeed=std::min(10.,guard.fallSpeed+dt*18);
        const double fall=-guard.fallSpeed*dt*factor;
        const double down=sweep(guard.feet,1,fall);
        guard.feet.y+=down;
        const bool landed=goblingrounding::reachedFloor(fall,down,factor);
        if(landed)guard.fallSpeed=0.;
        enemy.y=witness.feet.y-guard.feet.y;
        // Curiosity is not aggression. Guards remember motion along the wall
        // and briefly watch "god." without ignoring the first-meal retaliation rule.
        bool seesWitness=false;
        if(present && range<14.0*factor && std::abs(enemy.y)<4.5*factor){
            const Vec eyes=guard.feet+Vec{0,1.12*goblinScale(),0};
            const Vec target=witness.feet+Vec{0,1.4*witness.scale,0};
            seesWitness=goblinperception::sees(eyes,target,guard.yaw,guard.headTurn,factor,
                [&](Vec origin,Vec direction,double reach){
                    return bool(witnessRay(origin,direction,reach));
                });
            if(seesWitness){
                guard.suspicion=std::min(1.,guard.suspicion+dt*.75);
                guard.lastIntruder=witness.feet;
            }
        }
        // Reuse the actual eye ray above. Arm bracing never reenables
        // aggression, changes attack reach or spends additional raycasts.
        // At tiny scales the movement solver's absolute fall tolerance can
        // exceed a 120 Hz step. The same sweep still reports real floor contact.
        const bool groundedBrace=landed || guard.fallSpeed<=.2;
        const bool visibleDefense=fighting && seesWitness && guard.attackAge<0. &&
            groundedBrace && range<(role==1?10.5:7.5)*factor;
        guard.defenseBrace=goblinperception::braceStep(guard.defenseBrace,dt,visibleDefense);
        const auto turn=[&](double wanted,double speed){
            const double delta=std::clamp(std::remainder(wanted-guard.yaw,2*Pi),-dt*speed,dt*speed);
            guard.yaw+=delta;
            const double angularRate=dt>1e-6?delta/dt:0.;
            guard.visualTurn=std::clamp(guard.visualTurn+angularRate*.085,-1.,1.);
        };
        // A deliberate peaceful greeting turns the resident toward the
        // visitor. Combat, injury, weapons and departure cancel invitations.
        // Gravity and threat checks above always run before this override.
        if(!civilization::peaceful(armed,guard.health,guard.defending,guard.attackAge) ||
           playerDistance>5.5*factor || fighting || guard.visualClock>=guard.socialUntil){
            guard.socialPending=false;guard.socialUntil=0.;guard.socialGesture.cancel();
        }
        if(guard.socialUntil>guard.visualClock && guard.fallSpeed<=.2){
            guard.visitor={};
            const Vec to=player-guard.feet;
            const double wanted=std::atan2(to.x,to.z);
            turn(wanted,7.);
            guard.headTurn=std::clamp(std::remainder(wanted-guard.yaw,2*Pi),-.95,.95);
            continue;
        }
        // An approaching player interrupts patrol temporarily. When quiet
        // returns the guards resume their individual routines, not a permanent
        // chest-staring state.
        switch(civilization::chestAlert(guard.alert,guard.alertAge,playerDistance/factor,fighting,dt)){
            case civilization::ChestAlert::Entered:
                if(role==0)message("The guardians are returning to their chest");
                // Reset once on transition, not every frame the visitor remains
                // nearby: a blocked guard must be able to try a detour.
                guard.blockTime=0.;guard.routeActive=false;guard.routeCooldown=0.;break;
            case civilization::ChestAlert::Cleared:
                guard.patrolWait=1.+role*.6;break;
            default:break;
        }
        // Neutral visitors passing just outside chest defense get a brief
        // role-specific glance only if the eyes can actually see them.
        const bool visitorEligible=!scoutSub.piloting && !fighting && !guard.alert &&
            civilization::peaceful(armed,guard.health,guard.defending,guard.attackAge) &&
            guard.suspicion<=.25 && guard.fallSpeed<=.2 &&
            playerDistance>=goblinperception::VisitorNotice::Near*factor &&
            playerDistance<goblinperception::VisitorNotice::Far*factor;
        guard.visitor.update(guard.visualClock,role,visitorEligible,player,[&](){
            const Vec eyes=guard.feet+Vec{0,1.12*goblinScale(),0};
            return goblinperception::sees(eyes,camera(),guard.yaw,guard.headTurn,factor,
                [&](Vec origin,Vec ray,double reach){return bool(witnessRay(origin,ray,reach));});
        });
        const bool watchingVisitor=guard.visitor.watching(guard.visualClock);
        const Vec home=guardChest()+Vec{role==1?1.45:role==2?-1.45:0.,0,role==1?1.3:role==2?-1.3:0.}*factor;
        // Stable patrol posts with staggered rests, spanning the courtyard,
        // outer wall, central keep and the chest. All are in the same world.
        constexpr std::array<Vec,16> posts={{
            {-3,0,2},{-5,0,5},{0,0,7},{3,0,7},
            {2,0,-1},{-2,0,-1},{-4,0,-2},{1,0,4},
            {-6,0,9},{4,0,10},{-7,0,0},{6,0,2},
            {-1,0,11},{5,0,-3},{-3,0,10},{0,0,-3}
        }};
        if(!guard.alert && !fighting){
            if(guard.patrolWait>0)guard.patrolWait=std::max(0.,guard.patrolWait-dt);
            else if(dread::horizontal(guard.patrolGoal-guard.feet)<.85*factor ||
                    civilization::patrolStalled(guard.blockTime)){
                ++guard.patrolIndex;
                const Vec shift=posts[civilization::patrolPost(role,guard.patrolIndex,night)];
                // Villages patrol their own courtyards. One scout may use a
                // faction dirt road, never a road into hostile territory.
                guard.patrolGoal=guardChest()+shift*factor;
                if(level<0 && world.seed)
                    guard.patrolGoal=settlement::Territories::patrolTarget(
                        guard.patrolGoal,activeGoblinVillage,*world.seed,territoryFocus);
                if(level<0 && world.seed && role==1 && !night && guard.patrolIndex%9==0){
                    const int neighbor=settlement::Territories::faction(activeGoblinVillage)*3+
                        (settlement::Territories::district(activeGoblinVillage)==0?1:0);
                    guard.patrolGoal=settlement::Territories::roadPoint(
                        neighbor,settlement::Territories::district(activeGoblinVillage)==0?.85:.10,*world.seed,territoryFocus);
                }
                guard.patrolWait=civilization::restDuration(role,guard.patrolIndex,night);
                guard.blockTime=0;
                guard.routeActive=false;
            }
        }
        const bool retreat=fighting && role==1 && range<3.6*factor;
        Vec requested=fighting?(retreat?guard.feet-enemy*1.7:witness.feet):
            guard.alert?home:guard.patrolGoal;
        if(level<0 && world.seed && world.sculptedTerrain)
            requested=settlement::Territories::passage(guard.feet,requested,activeGoblinVillage,*world.seed,territoryFocus);
        if(guard.routeActive && guard.routeCooldown>0 &&
           dread::horizontal(guard.routeGoal-guard.feet)>.55*factor)
            requested=guard.routeGoal;
        else guard.routeActive=false;
        const Vec focus=fighting?witness.feet:guard.alert?player:
            guard.suspicion>.25?guard.lastIntruder:watchingVisitor?guard.visitor.lastSeen:requested;
        const double look=std::atan2(focus.x-guard.feet.x,focus.z-guard.feet.z);
        const auto clearStrike=[&](){
            if(!fighting || range>(settlement::attackReach(role)+.3)*factor)return false;
            const Vec start=guard.feet+Vec{0,1.18*goblinScale(),0};
            const Vec target=witness.feet+Vec{0,1.2*witness.scale,0};
            const Vec v=target-start;const double d=length(v);
            return d>.01*factor && d<(settlement::attackReach(role)+.4)*factor &&
                !witnessRay(start,v/d,std::max(0.,d-.15*factor));
        };
        if(guard.attackAge>=0){
            const double before=guard.attackAge;guard.attackAge+=dt/.66;turn(look,12.);
            if(before<.52 && guard.attackAge>=.52 && fighting)goblinStrike(guard,role);
            if(guard.attackAge>=1){guard.attackAge=-1;guard.attackWait=settlement::attackPeriod(role);}
            continue;
        }
        if(fighting && !retreat && range<=(settlement::attackReach(role)-.25)*factor &&
           std::abs(enemy.y)<2.5*factor && clearStrike()){
            turn(look,10.);guard.headTurn=0;
            if(guard.attackWait<=0 && std::abs(std::remainder(look-guard.yaw,2*Pi))<.32)guard.attackAge=0;
            continue;
        }
        // While idle goblins scan, inspect and rest between destinations.
        // No player-following when there is no active alert or predator.
        const Vec heading=requested-guard.feet;
        const double gap=dread::horizontal(heading);
        const bool resting=!fighting && !guard.alert && guard.patrolWait>0;
        const double stop=fighting && !retreat && !guard.routeActive &&
            requested.x==witness.feet.x && requested.z==witness.feet.z && clearStrike()?
            (settlement::attackReach(role)-.38)*factor:.65*factor;
        if(resting || gap<=stop+.1*factor || guard.fallSpeed>.2 ||
           guard.visitor.pausing(guard.visualClock)){
            if(fighting)turn(look,4.);
            const double idleLook=guard.suspicion>.25 || watchingVisitor?
                std::remainder(look-guard.yaw,2*Pi):
                resting?.28*std::sin(guard.wanderPhase*.57+role):
                std::remainder(look-guard.yaw,2*Pi);
            guard.headTurn=std::clamp(idleLook,-.95,.95);
            continue;
        }
        const Vec forward=unit(Vec{heading.x,0,heading.z}),side{forward.z,0,-forward.x};
        const double speed=fighting?(retreat?3.4:3.0):guard.alert?3.4:1.20;
        const double travel=std::min(dt*speed*factor,gap-stop);
        bool moved=false;
        for(const Vec direction:{forward,unit(forward+(guard.blockTime<.8?side:side*-1)),unit(forward+(guard.blockTime<.8?side*-1:side))}){
            Vec candidate=guard.feet;
            for(int axis:{0,2})candidate[axis]+=sweep(candidate,axis,direction[axis]*travel);
            if(dread::horizontal(candidate-guard.feet)<.9*travel){
                Vec step=guard.feet;const double lift=sweep(step,1,.42*factor);step.y+=lift;
                for(int axis:{0,2})step[axis]+=sweep(step,axis,direction[axis]*travel);
                const double drop=sweep(step,1,-lift-.42*factor);step.y+=drop;
                if(drop>-lift-.419*factor && dread::horizontal(step-guard.feet)>dread::horizontal(candidate-guard.feet))candidate=step;
            }
            if(dread::horizontal(candidate-guard.feet)<.35*travel)continue;
            const double drop=sweep(candidate,1,-.42*factor);if(drop<=-.419*factor)continue;
            candidate.y+=drop;
            bool occupied=false;for(int other=0;other<guardCount();other++)if(other!=role){const auto& g=goblin(other);if(g.health>0 && length(candidate-g.feet)<.63*factor && length(candidate-g.feet)<length(guard.feet-g.feet))occupied=true;}
            if(level<0 && world.seed && !settlement::Territories::exclusive(candidate,activeGoblinVillage,*world.seed,territoryFocus))continue;
            if(occupied)continue;
            const double covered=dread::horizontal(candidate-guard.feet);
            guard.feet=candidate;turn(std::atan2(direction.x,direction.z),9.);
            // Derive stride from actual ground distance, not elapsed time:
            // turning or colliding never produces moon-walking feet.
            guard.stride=std::fmod(guard.stride+std::max(.0,covered)/factor*
                (fighting?5.2:guard.alert?5.0:6.6),2*Pi);
            civilization::obstructionStep(guard.blockTime,dt,true,guard.routeActive);
            guard.visualMotion=std::min(1.,guard.visualMotion+dt*11.0);
            moved=true;break;
        }
        if(!moved){
            if(civilization::obstructionStep(guard.blockTime,dt,false,guard.routeActive)){
                // One committed sidestep, rather than alternating forever
                // against the exact same wall each animation tick.
                const double sideSign=((guard.patrolIndex+role)&1)?1.:-1.;
                guard.routeGoal=guard.feet+forward*(1.2*factor)+side*(sideSign*2.5*factor);
                guard.routeCooldown=1.3;
                guard.routeActive=true;
                // Retain total blocked time until a sweep actually moves.
                // Otherwise the 2.8 s failed-patrol fallback never fires.
            }
            turn(look,4.);
        }
        guard.headTurn=std::clamp(std::remainder(look-guard.yaw,2*Pi),-.95,.95);
    }
}

std::array<Vec,2> Game::goblinFootTargets(settlement::Guard& guard){
    const double size=goblinScale();
    const Vec forward{std::sin(guard.yaw),0,std::cos(guard.yaw)};
    const Vec right{std::cos(guard.yaw),0,-std::sin(guard.yaw)};
    std::array<Vec,2> targets{};
    const bool moving=guard.visualMotion>.12 && guard.fallSpeed<.4;
    for(int i=0;i<2;i++){
        const double phase=guard.stride+(i?Pi:0);
        const bool stance=moving && std::sin(phase)>=0;
        const Vec center=guard.feet+right*((i?1.:-1.)*.098*size);
        // Probe real collision geometry at each shoe, separately. This is not
        // inferred from the goblin body's central ground height.
        const auto ground=[&](Vec p){
            const Vec probe=p+Vec{0,.7*size,0};
            const auto hit=witnessRay(probe,{0,-1,0},1.5*size);
            return hit?probe.y-hit->distance:guard.feet.y;
        };
        Vec target=center;
        if(stance){
            if(!guard.previousStance[i] || !guard.footLocked[i] ||
               length(guard.footAnchor[i]-center)>1.3*size){
                guard.footAnchor[i]=center;
                guard.footAnchor[i].y=ground(center);
                guard.footLocked[i]=true;
            }
            target=guard.footAnchor[i];
        }else{
            guard.footLocked[i]=false;
            // Smooth follow-through and positive clearance during swing. The
            // heel arrives on the ground before it becomes the planted foot.
            const double lift=moving?std::max(0.,-std::sin(phase)):0.;
            target=center+forward*(moving?(.16*std::cos(phase))*size:0.);
            target.y=ground(target)+(.16*lift*lift*size);
        }
        guard.previousStance[i]=stance;
        const Vec ankle=target+Vec{0,.095*size,0}-guard.feet;
        targets[i]={dot(ankle,right)/size,ankle.y/size,dot(ankle,forward)/size};
    }
    return targets;
}

void Game::trackCityMasonryEdits(){
    if(!world.seed)return;
    const bool newDistrict=!cityFocusInitialized ||
        *world.seed!=cityObservedSeed ||
        territoryFocus.x!=cityObservedFocus.x ||
        territoryFocus.y!=cityObservedFocus.y ||
        territoryFocus.z!=cityObservedFocus.z;
    const auto& edits=world.edits();
    if(newDistrict || edits.size()<cityObservedEditCount){
        cityMasonryEdits.fill(0);
        for(auto& cached:cityMasonry)cached.valid=false;
        cityObservedEditCount=0;
        cityObservedFocus=territoryFocus;
        cityObservedSeed=*world.seed;
        cityFocusInitialized=true;
    }
    // Sliced procedural construction is record=false. Only edits recorded
    // by players (or restored from saves) mark specific sites as dynamic.
    if(cityObservedEditCount==edits.size())return;
    // A restored save or terrain brush can deliver a large batch of edits.
    // Compute each site's fixed box once per batch, not once per edit.
    std::array<Box,settlement::Territories::VillageCount> footprints{};
    constexpr double scale=settlement::Fortress::cell;
    for(int village=0;village<settlement::Territories::VillageCount;++village){
        const bool citadel=settlement::Territories::district(village)==0;
        const Vec origin=settlement::Territories::origin(
            village,*world.seed,territoryFocus);
        const int w=citadel?settlement::Fortress::width:settlement::Territories::outpostWidth;
        const int d=citadel?settlement::Fortress::depth:settlement::Territories::outpostDepth;
        const int h=citadel?settlement::Fortress::height:settlement::Territories::outpostHeight;
        footprints[village]={origin,origin+Vec{w*scale,h*scale,d*scale}};
    }
    const auto revision=std::max<std::uint64_t>(1,world.revision());
    std::array<bool,settlement::Territories::VillageCount> refreshed{};
    int remaining=settlement::Territories::VillageCount;
    for(std::size_t i=cityObservedEditCount;i<edits.size()&&remaining;++i){
        const auto& edit=edits[i];
        const Box changed=Leaf{edit.position,edit.level,edit.id}.bounds();
        for(int village=0;village<settlement::Territories::VillageCount;++village){
            if(refreshed[village])continue;
            const auto& footprint=footprints[village];
            if(footprint.intersects(changed)){
                cityMasonryEdits[village]=revision;
                refreshed[village]=true;
                --remaining;
            }
        }
    }
    cityObservedEditCount=edits.size();
}

void Game::drawGoblin(const View& view){
    horizon::Scope timing(horizon::CityDraw);
    if(level>=0 || !modernWorld || !world.seed){drawGoblinVillage(view);return;}
    const int previous=activeGoblinVillage;
    if(!territoryReady)return;
    trackCityMasonryEdits();
    for(int stage=0;stage<std::min(territoryBuildStage,settlement::Territories::VillageCount);stage++){
        const int village=territoryOrder[stage];
        if(!settlement::Territories::near(view.camera,village,*world.seed,135,territoryFocus))continue;
        activeGoblinVillage=village;
        drawGoblinVillage(view);
    }
    activeGoblinVillage=previous;
}
void Game::drawGoblinVillage(const View& view){
    const auto* site=modernWorld?settlement::site(level):nullptr;if(!site)return;
    const auto visible=[&](Vec point,double radius,double height){return view.sees({point-Vec{radius,0,radius},point+Vec{radius,height,radius}},double(fieldWidth)/fieldHeight,view.fog);};
    if(level<0 && world.seed && settlement::showFineFortressTrim(zoom,precision) &&
       settlement::Territories::near(view.camera,activeGoblinVillage,*world.seed,150,territoryFocus)){
        const Vec origin=settlement::Territories::origin(activeGoblinVillage,*world.seed,territoryFocus);
        const int district=settlement::Territories::district(activeGoblinVillage);
        const bool capital=district==0;
        const int variant=std::clamp(district-1,0,1);
        // Each mesh respects that outpost's physical doorway orientation.
        const Mesh& ornament=capital?fortressTrim:hamletTrim[variant];
        const Mesh& fire=capital?fortressFlames:hamletFlames[variant];
        const std::size_t index=std::size_t(activeGoblinVillage);
        const int skin=capital?0:variant+1;
        const Mesh* masonry=&sharedCityMasonry[skin];
        if(cityMasonryEdits[index]){
            auto& cached=cityMasonry[index];
            const Cell anchor=floorCell(origin*subdivisions(FineDepth));
            const auto now=std::chrono::steady_clock::now();
            if(!cached.valid || cached.anchor!=anchor ||
               (cached.revision!=cityMasonryEdits[index] &&
                now-cached.lastBuild>=std::chrono::milliseconds(90))){
                horizon::Scope timing(horizon::Masonry);
                Geometry rebuilt;
                goblincityart::physicalMasonry(rebuilt,world,anchor,district);
                cached.mesh.upload(rebuilt);
                cached.anchor=anchor;
                cached.revision=cityMasonryEdits[index];
                cached.valid=true;
                cached.lastBuild=now;
            }
            if(cached.valid && cached.anchor==anchor)masonry=&cached.mesh;
        }
        renderer.draw(*masonry,origin,settlement::Fortress::cell);
        renderer.draw(ornament,origin,settlement::Fortress::cell);
        const int faction=settlement::Territories::faction(activeGoblinVillage);
        renderer.draw(capital?citadelHeraldry[std::size_t(faction)]:
                              outpostHeraldry[std::size_t(faction)],
                      origin,settlement::Fortress::cell);
        renderer.draw(fire,origin,settlement::Fortress::cell,0,nullptr,1.65f);
    }
    auto& primary=goblin();const Vec chest=guardChest();
    const double factor=goblinScale()/settlement::GuardScale;
    if(visible(chest,.54*factor,.90*factor))renderer.draw(chestModels[primary.looted?1:0],chest,factor);
    for(int role=0;role<guardCount();role++){
        auto& guard=goblin(role);
        if(guard.health<=0){
            // Witness victims are drawn by drawHorror; player kills use the
            // same continuous collapse, then retain the final resting pose.
            if(guard.fallenToWitness || !visible(guard.feet,2.3*goblinScale(),1.72*goblinScale()))continue;
            const double t=std::clamp(guard.visualClock/dread::FallDuration,0.,1.);
            const double size=goblinScale();
            const int lod=length(view.camera-guard.feet)/goblinScale()>(renderer.graphics().detail<2?5.5:9.)?1:0;
            const int model=role*2+lod;
            if(t<1.){
                goblinRigs[model].pose(fallPose,guard.deathPhase,guard.deathMotion,guard.deathIdle,t,guard.deathLook,guard.deathAttack);
                const double angle=dread::fallAngle(t),support=dread::supportHeight(fallPose.points,angle);
                fallingGoblin.upload(fallPose,true);
                renderer.draw(fallingGoblin,guard.feet+Vec{0,support*size+.005,0},size,guard.yaw,nullptr,0,0,0,false,angle);
            }else{
                const double angle=dread::fallAngle(1);
                renderer.draw(fallenGoblin[model],guard.feet+Vec{0,fallenGoblinFloor[model]*size+.005,0},size,guard.yaw,nullptr,0,0,0,false,angle);
            }
            continue;
        }
        if(!visible(guard.feet,.9*goblinScale(),1.72*goblinScale()))continue;
        const double range=length(view.camera-guard.feet)/goblinScale(),limit=renderer.graphics().detail<2?5.5:9.;
        const int lod=range>limit?1:0,i=role*2+lod;
        // At 20Hz even at long range, 30Hz close. The animation clock advances
        // in real seconds and never snaps to a coarse 12-frame distant cycle.
        const double tick=std::floor(guard.visualClock*(lod?20:30));
        // Multiple visible villages used to overwrite the same role/LOD
        // buffer on every draw, defeating the 20/30Hz pose cache.
        const auto choice=goblinPoseCache[i].select(guardId(role),tick);
        auto& mesh=choice.slot==0?goblinModels[i]:extraGoblinPoses[i][choice.slot-1];
        if(choice.upload){
            {
                horizon::Scope timing(horizon::Pose);
                const auto feet=goblinFootTargets(guard);
                goblinRigs[i].poseIndexed(goblinPosed,guard.stride,guard.visualMotion,
                    guard.visualClock+role*1.618,guard.headTurn,guard.attackAge,
                    guard.visualTurn,double(guard.patrolIndex+role*3),&feet,guard.impact.pose(guard.visualClock),guard.defenseBrace,
                    guard.socialGesture.sample(guard.visualClock,role,
                        civilization::peaceful(armed,guard.health,guard.defending,guard.attackAge)&&
                        guard.fallSpeed<=.2));
            }
            {
                horizon::Scope timing(horizon::PoseUpload);
                mesh.uploadIndexed(goblinPosed,goblinRigs[i].skinIndices());
            }
        }
        renderer.draw(mesh,guard.feet,goblinScale(),guard.yaw);
        if(benchmarkGoblinSubmissions>=0)++benchmarkGoblinSubmissions;
    }
}

int Game::goblinSocialTarget() const{
    if(!modernWorld || !settlement::site(level))return -1;
    if(level<0 && (precision!=FineDepth || !territoryReady))return -1;
    const double factor=goblinScale()/settlement::GuardScale;
    const double size=level<0?body():innerSize();
    // Do not let a giant exchange goods with microscopic inhabitants.
    if(size<.25*factor || size>4.*factor)return -1;
    double reach=std::min(4.*size,4.5*factor);
    if(target)reach=std::min(reach,target->distance);
    if(reach<=0)return -1;
    const Vec eye=camera(),ray=viewDirection(yaw,pitch);
    double hit;
    const int id=goblinTarget(eye,ray,reach,hit);
    if(id<0)return -1;
    // At the smallest tier Focus skips surface devices. Match actual
    // interaction visibility so players never see Greet through a closed door.
    if(level<0 && (world.ray(eye,ray,precision,hit) ||
       (!devices.empty() && expedition::furnitureRay(eye,ray,hit,
           [this](Cell cell){return fixtureAt(cell);},
           [this](Cell cell){return fixtureTurn(cell);}))))return -1;
    return id;
}
std::string Game::goblinSocialPrompt() const{
    const int id=goblinSocialTarget();
    if(id<0)return {};
    const auto& guard=guards[id];
    const auto& o=civilization::offer(id/GuardSites);
    return civilization::socialPrompt(o.role,armed,
        civilization::peaceful(armed,guard.health,guard.defending,guard.attackAge),
        guard.socialPending && guard.visualClock<guard.socialUntil,
        gamepadConnected?gamepad::physicalName(gamepadBindings->physical(1)):bindings->name(platform::E));
}
bool Game::useGoblinSocial(){
    const int id=goblinSocialTarget();
    if(id<0)return false;
    auto& guard=guards[id];
    const Vec eye=camera(),ray=viewDirection(yaw,pitch);
    double hit;
    // Surface ray and device geometry were checked above. In rooms the
    // focus ray is refreshed on input, and the actual room tier remains final.
    if(level>=0 && (goblinTarget(eye,ray,4.5,hit)!=id || witnessRay(eye,ray,hit)))return false;
    if(!civilization::peaceful(armed,guard.health,guard.defending,guard.attackAge)){
        guard.socialPending=false;guard.socialUntil=0.;guard.socialGesture.cancel();
        message(armed?"Holster your weapon to greet the goblin":"The goblin cannot trade right now");
        return true;
    }
    const int role=id/GuardSites;
    const int faction=level<0?settlement::Territories::faction(id%GuardSites):settlement::Territories::Factions;
    int& trust=goblinReputation[faction];
    const auto& o=civilization::offer(role);
    const std::string terms=std::to_string(o.cost)+" "+materialName(o.input)+" for "+
        std::to_string(o.quantity)+" "+materialName(o.output);
    if(!guard.socialPending || guard.visualClock>=guard.socialUntil){
        civilization::greet(trust);
        guard.socialPending=true;guard.socialUntil=guard.visualClock+5.;
        guard.routeActive=false;
        guard.socialGesture.begin(goblin_social::Kind::Welcome,guard.visualClock);
        message(std::string(goblin_social::welcome(role,trust))+" "+terms);
        return true;
    }
    guard.socialPending=false;guard.socialUntil=guard.visualClock+1.2;
    switch(civilization::exchange(bag,role,trust)){
        case civilization::Exchange::Done:
            guard.socialGesture.begin(goblin_social::Kind::Deal,guard.visualClock);
            message("Traded "+terms+" | Reputation "+std::to_string(trust));break;
        case civilization::Exchange::Insufficient:
            guard.socialGesture.begin(goblin_social::Kind::Decline,guard.visualClock);
            message("Need "+std::to_string(o.cost)+" "+materialName(o.input));break;
        case civilization::Exchange::Full:
            guard.socialGesture.begin(goblin_social::Kind::Decline,guard.visualClock);
            message("Inventory is full");break;
    }
    return true;
}

bool Game::useGoblinChest(){
    if(level<0 && modernWorld && world.seed){
        // The painted chest appears only at the finest tier in completed
        // villages. Do not spawn unseen guards by interacting with empty land.
        if(!territoryReady || precision!=FineDepth)return false;
        const Vec eye=camera(),ray=viewDirection(yaw,pitch);
        const int count=std::min(territoryBuildStage,settlement::Territories::VillageCount);
        const int aimed=settlement::aimedChest(eye,ray,settlement::Fortress::cell,4.*body(),count,
            [&](int stage){return settlement::Territories::chest(
                territoryOrder[stage],*world.seed,territoryFocus);});
        if(aimed<0)return false;
        const int previous=activeGoblinVillage;
        activeGoblinVillage=territoryOrder[aimed];
        const bool used=useGoblinChestVillage();
        activeGoblinVillage=previous;
        return used;
    }
    return useGoblinChestVillage();
}
bool Game::useGoblinChestVillage(){
    const auto* site=modernWorld?settlement::site(level):nullptr;
    if(!site)return false;
    const Vec eye=camera(),ray=viewDirection(yaw,pitch);
    const double size=level<0?body():innerSize();
    const double reach=4.0*size;
    const Vec chest=guardChest();
    const double hit=settlement::chestHit(eye,ray,chest,goblinScale()/settlement::GuardScale,reach);
    if(hit>=reach || (target && target->distance<hit) || witnessRay(eye,ray,hit))return false;
    auto& guard=goblin();
    bool guarded=false;for(int role=0;role<guardCount();role++){auto& g=goblin(role);guarded|=g.health>0 && length(g.feet-chest)<2.1*goblinScale()/settlement::GuardScale;}
    if(guard.looted)message("The goblin chest is empty");
    else if(guarded){
        message("The goblin is guarding its chest");
    }else{
        guard.looted=true;
        bag[PulseRounds]=std::min(std::int64_t(999999)*FullBlock,bag[PulseRounds]+4*FullBlock);
        awardLoot(6);
        message("Chest looted. Four rounds. "+status);
    }
    return true;
}

int Game::goblinTarget(Vec eye,Vec ray,double reach,double& hit) const{
    hit=reach;int chosen=-1;
    if(!modernWorld || !settlement::site(level))return chosen;
    const int count=level<0?settlement::Territories::VillageCount:1;
    for(int village=0;village<count;village++)for(int role=0;role<guardCount();role++){
        const int id=(level<0?village:goblinSlot())+role*GuardSites;
        const auto& guard=guards[id];if(!guard.ready || guard.health<=0)continue;
        const double at=rayBox(eye,ray,guard.feet-Vec{.23,0,.20}*goblinScale(),guard.feet+Vec{.23,1.44,.32}*goblinScale(),hit);
        if(at<hit){hit=at;chosen=id;}
    }
    return chosen;
}
double Game::goblinHit(Vec eye,Vec ray,double reach) const{double hit;goblinTarget(eye,ray,reach,hit);return hit;}

void Game::verifyGoblinPatrol(){
    if(!modernWorld || !world.seed)throw std::runtime_error("Goblin patrol requires seeded modern world");
    readOnly();level=family=-1;witness.active=false;combatEnabled=false;
    // The fixed S14 fixture remains a separate deterministic regression case.
    settlement::Territories::install(world,*world.seed);
    territoryReady=true;territoryBuildStage=20;
    for(int village=0;village<settlement::Territories::VillageCount;village++){
        activeGoblinVillage=village;
        for(int role=0;role<settlement::GuardClasses;role++){
            auto& guard=goblin(role);
            if(!guard.ready || !settlement::Territories::near(guard.feet,village,*world.seed,35,territoryFocus))
                throw std::runtime_error("Generated goblins did not occupy their own territory");
            for(int enemy=0;enemy<settlement::Territories::VillageCount;enemy++)
                if(settlement::Territories::faction(enemy)!=settlement::Territories::faction(village) &&
                   settlement::Territories::near(guard.feet,enemy,*world.seed,95,territoryFocus))
                    throw std::runtime_error("Hostile faction goblins spawned inside rival borders");
        }
    }
    activeGoblinVillage=0;
    zoom=goalZoom=FineDepth;precision=FineDepth;
    const double u=settlement::Fortress::cell;
    feet=settlement::Fortress::point(17,1.01,17,*world.seed);
    world.stream(floorCell(feet),2);
    std::array<Vec,3> started{};
    for(int role=0;role<3;role++){
        auto& guard=goblin(role);
        guard.alert=false;guard.defending=false;guard.health=110;
        guard.patrolWait=.2+role*.3;
        guard.patrolGoal=guard.feet;
        started[role]=guard.feet;
    }
    std::array<double,3> maximum{};
    for(int frame=0;frame<900;frame++){
        updateGoblin(1./30.);
        for(int role=0;role<3;role++){
            const auto& guard=goblin(role);
            maximum[role]=std::max(maximum[role],dread::horizontal(guard.feet-started[role]));
            if(world.overlaps(guard.feet,goblinScale(),1.44))
                throw std::runtime_error("Tier-eight patrol stepped into the citadel wall");
        }
    }
    for(int role=0;role<3;role++)if(maximum[role]<1.0*u)
        throw std::runtime_error("Goblin did not wander around the microscopic citadel");
    auto& sentinel=goblin(0);
    armed=false;
    sentinel.alert=sentinel.defending=false;
    sentinel.visitor={};
    sentinel.patrolWait=2.;
    sentinel.headTurn=0.;
    bool clearVisitorFixture=false;
    const Vec eyes=sentinel.feet+Vec{0,1.12*goblinScale(),0};
    for(int candidate=0;candidate<16;++candidate){
        const double direction=candidate*Pi/8.;
        feet=sentinel.feet+Vec{std::sin(direction),0,std::cos(direction)}*(12.5*u);
        if(!goblinperception::sees(eyes,camera(),direction,0.,u,
            [&](Vec origin,Vec ray,double reach){return bool(witnessRay(origin,ray,reach));}))
            continue;
        sentinel.yaw=direction-.28;
        clearVisitorFixture=true;
        break;
    }
    if(!clearVisitorFixture)throw std::runtime_error("No clear line for the native visitor fixture");
    const Vec visitor=feet;
    for(int frame=0;frame<18 && !sentinel.visitor.watching(sentinel.visualClock);++frame)
        updateGoblinVillage(1./60);
    if(!sentinel.visitor.watching(sentinel.visualClock) ||
       !sentinel.visitor.pausing(sentinel.visualClock) ||
       sentinel.alert || sentinel.defending || sentinel.visitor.lastSeen!=visitor ||
       sentinel.headTurn<.1)
        throw std::runtime_error("Sentinel did not glance at a visible neutral visitor: watch="+
            std::to_string(sentinel.visitor.watching(sentinel.visualClock))+" pause="+
            std::to_string(sentinel.visitor.pausing(sentinel.visualClock))+" alert="+
            std::to_string(sentinel.alert)+" head="+std::to_string(sentinel.headTurn)+
            " clock="+std::to_string(sentinel.visualClock)+" fall="+std::to_string(sentinel.fallSpeed));
    feet=sentinel.feet-(visitor-sentinel.feet);
    for(int frame=0;frame<45;++frame)updateGoblinVillage(1./60);
    if(sentinel.visitor.watching(sentinel.visualClock) ||
       sentinel.visitor.pausing(sentinel.visualClock) || sentinel.alert || sentinel.defending)
        throw std::runtime_error("Sentinel did not stand down after losing the visitor");
    // A real generated sentinel may brace only when the completed feeding
    // alarm is active and the Witness is in the current eye cone.
    feet=visitor;
    combatEnabled=true;
    sentinel.feet=settlement::Fortress::point(18,1.01,17,*world.seed);
    sentinel.fallSpeed=0.;
    sentinel.attackAge=-1.;sentinel.attackWait=2.;sentinel.headTurn=0.;
    bool clearThreat=false;
    const Vec threatEyes=sentinel.feet+Vec{0,1.12*goblinScale(),0};
    witness={};witness.active=true;witness.family=family;witness.level=level;witness.scale=body();
    for(int candidate=0;candidate<16;++candidate){
        const double direction=candidate*Pi/8.;
        witness.feet=sentinel.feet+Vec{std::sin(direction),0,std::cos(direction)}*(6.3*u);
        const Vec target=witness.feet+Vec{0,1.4*witness.scale,0};
        if(!goblinperception::sees(threatEyes,target,direction,0.,u,
            [&](Vec from,Vec ray,double reach){return bool(witnessRay(from,ray,reach));}))continue;
        sentinel.yaw=direction;clearThreat=true;break;
    }
    if(!clearThreat)throw std::runtime_error("No visible Witness approach in the native brace fixture");
    const Vec stanceOrigin=sentinel.feet;
    updateGoblinVillage(1./120);
    if(sentinel.defenseBrace>1e-8 || sentinel.defending)
        throw std::runtime_error("Visible but neutral Witness triggered a guard stance");
    auto& victim=goblin(2);
    victim.health=0;victim.fallenToWitness=true;
    sentinel.feet=stanceOrigin;sentinel.fallSpeed=0.;
    const Vec enemy=witness.feet-sentinel.feet;
    sentinel.yaw=std::atan2(enemy.x,enemy.z)+Pi;
    sentinel.headTurn=0.;sentinel.defenseBrace=0.;
    updateGoblinVillage(1./120);
    if(!sentinel.defending || sentinel.defenseBrace>1e-8)
        throw std::runtime_error("A Witness behind the guarding sentinel triggered arm bracing");
    sentinel.feet=stanceOrigin;sentinel.fallSpeed=0.;
    sentinel.yaw=std::atan2(enemy.x,enemy.z);sentinel.headTurn=0.;
    double peak=0.;
    for(int i=0;i<36;++i){
        updateGoblinVillage(1./120);peak=std::max(peak,sentinel.defenseBrace);
    }
    if(peak<.65 || sentinel.attackAge>=0)
        throw std::runtime_error("Defending sentinel did not raise its arms at the visible Witness: peak="+
            std::to_string(peak)+" attack="+std::to_string(sentinel.attackAge)+
            " fall="+std::to_string(sentinel.fallSpeed)+" distance/localUnit="+
            std::to_string(length(witness.feet-sentinel.feet)/u));
    // The Witness is still active, but far outside this settlement. Do not
    // send the survivor to chase it or leave a permanent no-trade state.
    witness.feet=stanceOrigin+Vec{25*u,0,0};
    for(int i=0;i<84;++i)updateGoblinVillage(1./120);
    if(sentinel.defending || sentinel.defenseBrace>.02 ||
       !civilization::peaceful(false,sentinel.health,sentinel.defending,sentinel.attackAge))
        throw std::runtime_error("Sentinel did not relax and regain trade eligibility after the Witness left");
    witness.active=false;
    std::cout<<"PASS: native sentinel only braces at the visible confirmed threat, then relaxes; peak="<<peak<<"\n";
    std::cout<<"PASS: three tier-eight goblins patrol continuously, steer around solid architecture; "
        <<"sentinel glances at a visible neutral visitor and stands down after losing sight\n";
}

void Game::previewFortress(const std::filesystem::path& path){
    if(!modernWorld || !world.seed)throw std::runtime_error("Fortress preview requires seeded terrain");
    settlement::Territories::install(world,*world.seed);
    territoryReady=true;territoryBuildStage=20;
    readOnly();combatEnabled=false;witness.active=false;family=level=-1;
    zoom=goalZoom=FineDepth;precision=FineDepth;armed=false;
    feet=settlement::Fortress::point(-47,18,16,*world.seed);
    yaw=Pi/2;pitch=-.18;
    world.stream(floorCell(feet),2);
    for(int i=0;i<90;i++)updateGoblin(1./30.);
    draw(1280,720);
    renderer.screenshot(path.string()+"-west-gate.ppm");
    feet=settlement::Fortress::point(18,23,4,*world.seed);
    yaw=2.43;pitch=-.30;
    for(int i=0;i<90;i++)updateGoblin(1./30.);
    draw(1280,720);
    renderer.screenshot(path.string()+"-inner-keep.ppm");
    // Test surface detail at player height instead of only flying overhead.
    feet=settlement::Fortress::point(10,2.8,17,*world.seed);
    yaw=.77;pitch=.20;
    draw(1280,720);
    renderer.screenshot(path.string()+"-street.ppm");
    feet=settlement::Territories::point(1,58,11,11,*world.seed,territoryFocus);
    yaw=-Pi/2;pitch=-.17;
    for(int i=0;i<60;i++)updateGoblin(1./30.);
    draw(1280,720);
    renderer.screenshot(path.string()+"-outpost.ppm");
    const Vec road=settlement::Territories::roadPoint(1,.55,*world.seed,territoryFocus);
    feet=road+Vec{0,1.03*settlement::Fortress::cell,0};
    yaw=Pi/2;pitch=-.10;
    draw(1280,720);
    renderer.screenshot(path.string()+"-dirt-road.ppm");
    std::cout<<"PASS: physical citadel, faction outpost, connected road and wandering goblins rendered\n";
}

// Full rendering regression: enter tier eight at a location unrelated to any
// authored default citadel and check that local goblins and roads appear.
void Game::previewMicroDistrict(const std::filesystem::path& path){
    if(!modernWorld || !world.seed)throw std::runtime_error("Micro district preview requires seeded terrain");
    readOnly();combatEnabled=false;witness.active=false;family=level=-1;
    zoom=goalZoom=FineDepth;precision=FineDepth;armed=false;
    constexpr double c=settlement::Fortress::cell;
    const double y=settlement::Territories::terrainY(.5,-7.1,*world.seed);
    feet={.5,std::ceil(y/c+2)*c,-7.1};
    yaw=Pi/2;pitch=-.10;
    world.stream(floorCell(feet),2);
    // The preview is not a frame-rate test: build the exact same district in
    // one explicit offline preparation step, so screenshots remain deterministic.
    updateMicroDistrict();
    settlement::Territories::install(world,*world.seed,territoryFocus);
    territoryBuildStage=20;territoryBuildCursor=0;
    if(!territoryReady || territoryBuildStage!=20)
        throw std::runtime_error("Local micro district did not finish installing");
    const Vec capital=settlement::Territories::chest(0,*world.seed,territoryFocus);
    if(std::hypot(capital.x-feet.x,capital.z-feet.z)>120*c)
        throw std::runtime_error("Micro district spawned outside walkable discovery range");
    for(int frame=0;frame<120;frame++)updateGoblin(1.0/60);
    draw(1280,720);
    renderer.screenshot(path.string()+"-entry.ppm");
    // Verify detailed appearance from an approach without modifying saves.
    feet=settlement::Territories::point(0,-62,1.04,16,*world.seed,territoryFocus);
    yaw=Pi/2;pitch=-.14;
    for(int frame=0;frame<120;frame++)updateGoblin(1.0/60);
    draw(1280,720);
    renderer.screenshot(path.string()+"-approach.ppm");
    const Vec road=settlement::Territories::roadPoint(1,.50,*world.seed,territoryFocus);
    feet=road+Vec{0,c*1.04,0};yaw=-Pi/2;pitch=-.12;
    draw(1280,720);
    renderer.screenshot(path.string()+"-road.ppm");
    std::cout<<"PASS: local tier-eight citadel, faction guards and allied road rendered near zoom entry\n";
}
