#include "scale-version.hpp"
#include "game.hpp"
#include "fractal-fauna-art.hpp"
#include "campaign-save.hpp"
#include "terrain-view-budget.hpp"
#include "homestead.hpp"
#include "graphics-dashboard.hpp"
#include "height-hud.hpp"
#include "menu-hit-test.hpp"
#include "god-identity.hpp"
#include "platform.hpp"
#include "mesh-faces.hpp"
#include "arboreal-mesh.hpp"
#include "edited-mesh.hpp"
#include "atmosphere.hpp"
#include "ocean-optics.hpp"
#include "shore-waterline.hpp"
#include "shore-surface-taper.hpp"
#include "trail-world.hpp"
#include "ground-detail.hpp"
#include "shore-story.hpp"
#include "fractal-macro-clues.hpp"
#include "fractal-vault-art.hpp"
#include "render-packet-report.hpp"
#include "dx-replay.hpp"
#include "fractal-rootheart-art.hpp"
#include "scenic-lighting.hpp"
#include "lantern-art.hpp"
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <set>
#include <unordered_set>
#include <stdexcept>
#include <utility>
#include <limits>

namespace {
constexpr double edgeOhms=0.32,lampOhms=8,houseOhms=80;
// Keep the generated trail lanterns consistent with the home-page props.
// Geometry is baked into the terrain chunk once, not updated per frame.
int trailHand(Vec p){
    const int gridX=int(std::floor(p.x));
    const int gridZ=int(std::floor(p.z));
    return ((gridX^gridZ)&1)?-1:1;
}
void trailFixture(Geometry& posts,Geometry& hanging,Geometry& flames,Geometry& glass,Vec p,double foundationBottom){
    lanternart::groundedFooting(posts,p,foundationBottom);
    lanternart::post(posts,flames,p,2.20,trailHand(p),&glass,&hanging);
}


constexpr std::array placement={Dirt,Stone,Timber,Clay,Cable,Lamp,Switch,CopperOre,IronOre,Coal,Lodestone,Sand,Quartz,Quarry,North,Fabricator,Door,Seat,Lantern,Plank,RoofTile,PrismPress,ResourceWell,HouseBuilder,CampTile,MeadowGate,QuartzGate,CrankGenerator,SolarPanel};
constexpr std::array materialsList={Dirt,Stone,Timber,Clay,CopperOre,IronOre,Coal,Lodestone,Sand,Quartz};
constexpr std::array buildPalette={Dirt,Stone,Timber,Clay,CopperOre,IronOre,Coal,Lodestone,Sand,Quartz,
    Door,Seat,Lantern,Plank,RoofTile,Quarry,North,Fabricator,PrismPress,ResourceWell,HouseBuilder,CampTile,MeadowGate,QuartzGate,CrankGenerator,SolarPanel};
bool mounted(int id){return (id>=Cable && id<=Switch) || id==Quarry || id==North || id==Fabricator || furniture(id) || id==PrismPress || id==ResourceWell || id==HouseBuilder || id==CrankGenerator || id==SolarPanel;}
constexpr double quarryOhms=4.0;
constexpr double machineRange=30.0;
constexpr int quarryRadius=6;
bool workshopRecipe(int id){return id==Quarry || id==ResourceWell;}
bool circuitPart(int id){return id!=North && id!=Fabricator && id!=PrismPress && id!=ResourceWell && !furniture(id);}
bool machineRecipe(int id){
    return workshopRecipe(id) || id==SolarPanel || id==North || id==Generator || id==Cable || id==Lamp ||
        id==Switch || id==Fabricator || id==PrismPress || id==HouseBuilder || id==PowerPack;
}
bool prismRecipe(int id){
    return id==PulseCrystal || id==PulseRounds || id==PulseRifle;
}
bool terrainEditsAllowed(int id) {
    return id==Air || sculptable(id);
}
constexpr Color mint{0.55f,0.94f,0.78f},white{0.91f,0.95f,0.94f},
    soft{0.65f,0.75f,0.74f},amber{0.98f,0.76f,0.41f},
    dark{0.088f,0.064f,0.043f,0.88f},rule{0.58f,0.46f,0.28f,0.93f};
struct Recipe {const char* label; int makes,count; bool kiln,power; std::vector<std::pair<int,int>> cost; };
const auto recipes=std::to_array<Recipe>({
    {"Stone pick",Pick,1,false,false,{{Timber,2},{Stone,3}}},
    {"Build kiln",Kiln,1,false,false,{{Clay,4},{Stone,4}}},
    {"Smelt copper",Copper,1,true,false,{{CopperOre,2},{Coal,1}}},
    {"Smelt iron",Iron,1,true,false,{{IronOre,2},{Coal,1}}},
    {"Wind coil",Coil,1,false,false,{{Copper,2},{Timber,1}}},
    {"Forge crank",Crank,1,false,false,{{Iron,2},{Timber,1}}},
    {"Shape magnet",Magnet,1,false,false,{{Lodestone,2}}},
    {"Assemble generator",Generator,1,false,false,{{Coil,1},{Crank,1},{Magnet,1},{Timber,2}}},
    {"Insulated cable",Cable,4,true,true,{{Copper,1},{Clay,1}}},
    {"Field lamp",Lamp,1,true,true,{{Copper,1},{Clay,1}}},
    {"Switch",Switch,1,true,true,{{Copper,1},{Iron,1}}},
    {"Iron pick",IronPick,1,true,false,{{Iron,3},{Timber,2}}},
    {"Machine crafter",Fabricator,1,true,true,{{Iron,6},{Timber,4}}},
    {"Quarry",Quarry,1,true,true,{{Iron,100}}},
    {"North",North,1,true,true,{{Iron,6},{Quartz,2}}},
    {"Prism press",PrismPress,1,true,true,{{Iron,4},{Quartz,2},{Timber,3}}},
    {"Retired pistol (legacy ID)",PulsePistol,0,false,false,{}},
    {"Pulse crystal",PulseCrystal,1,true,true,{{Quartz,1},{Copper,1}}},
    {"Pulse rounds (five)",PulseRounds,5,true,true,{{Iron,1},{PulseCrystal,1}}},
    // Retain the old recipe index for existing tests and saved item IDs.
    {"Retired optic recipe",QuartzSight,0,false,false,{}},
    {"Wearable battery",PowerPack,1,true,true,{{Iron,3},{Copper,3},{Quartz,1}}},
    {"Door",Door,1,false,false,{{Timber,2}}},
    {"Chair",Seat,1,false,false,{{Timber,2}}},
    {"Lantern",Lantern,1,true,false,{{Copper,1},{Coal,1}}},
    {"Planks (four)",Plank,4,false,false,{{Timber,1}}},
    {"Roof tiles (four)",RoofTile,4,true,false,{{Clay,2}}},
    {"Temper stone pick",Tempering,1,true,false,{{Iron,3},{Coal,1}}},
    {"Pulse rifle",PulseRifle,1,true,true,{{Iron,9},{Copper,4},{Quartz,2},{Timber,2}}},
    {"Resource generator",ResourceWell,1,false,false,{{Iron,5}}},
    {"House Builder",HouseBuilder,1,true,true,{{Iron,3},{Copper,1},{Timber,4}}},
    {"Solar panel",SolarPanel,1,true,false,{{Quartz,4},{Copper,3},{Iron,3},{Timber,2}}},
});
std::string number(double value,int digits) {
    std::ostringstream output;
    output<<std::fixed<<std::setprecision(digits)<<value;
    return output.str();
}
std::string amount(std::int64_t units) {
    return std::to_string(units/FullBlock);
}
std::string meters(double distance) {
    if(distance>=1)return number(distance,2)+" m";
    if(distance>=0.01)return number(distance*1e2,2)+" cm";
    if(distance>=0.001)return number(distance*1e3,2)+" mm";
    if(distance>=1e-6)return number(distance*1e6,2)+" um";
    if(distance>=1e-9)return number(distance*1e9,2)+" nm";
    if(distance>=1e-12)return number(distance*1e12,2)+" pm";
    return number(distance*1e15,2)+" fm";
}
bool sameBounds(Bounds a,Bounds b) {return a.lo==b.lo && a.hi==b.hi;}

template<class Fits>
double fitZoom(double current,double desired,const Fits& fits) {
    if(fits(desired))return desired;
    if(desired>=current)return current;
    // Keep the sole fixed and stop growing at the largest hull that still fits.
    double blocked=desired,clear=current;
    for(int step=0;step<13;step++){
        const double middle=(blocked+clear)*0.5;
        if(fits(middle))clear=middle;
        else blocked=middle;
    }
    return clear;
}

Electrical solveNetwork(const std::unordered_map<Cell,Device,CellHash>& devices,Cell port) {
    std::vector<Cell> nodes{port};
    std::unordered_map<Cell,int,CellHash> indices{{port,0}};
    std::vector<std::vector<int>> links;
    for(std::size_t i=0;i<nodes.size();i++) {
        const Cell here=nodes[i];
        links.emplace_back();
        for(const auto& direction:Sides) {
            const Cell next=here+direction;
            auto known=indices.find(next);
            if(known==indices.end()) {
                auto found=devices.find(next);
                if(found==devices.end() || !circuitPart(found->second.id) ||
                   (found->second.id==Switch && !found->second.closed))continue;
                known=indices.emplace(next,int(nodes.size())).first;
                nodes.push_back(next);
            }
            links.back().push_back(known->second);
        }
    }

    Electrical result;
    const int count=int(nodes.size())-1;
    result.connected=count;
    std::vector<double> diagonal(count),residual(count),direction(count),voltage(count),output(count);
    std::vector<int> loads;
    const double edge=1/edgeOhms;
    for(int i=0;i<count;i++) {
        const auto& device=devices.at(nodes[i+1]);
        const double conductance=device.id==Lamp?1/lampOhms:device.id==Quarry && device.closed?1/quarryOhms:device.id==HouseBuilder?1/houseOhms:0;
        if(conductance)loads.push_back(i);
        diagonal[i]=links[i+1].size()*edge+conductance;
        residual[i]=direction[i]=std::find(links[i+1].begin(),links[i+1].end(),0)==links[i+1].end()?0:edge;
    }
    if(loads.empty())return result;
    double magnitude=std::inner_product(residual.begin(),residual.end(),residual.begin(),0.0);
    for(int step=0;step<count*2 && magnitude>1e-20;step++) {
        double projection=0;
        for(int i=0;i<count;i++) {
            double value=diagonal[i]*direction[i];
            for(int neighbor:links[i+1])if(neighbor) value-=edge*direction[neighbor-1];
            output[i]=value;
            projection+=direction[i]*value;
        }
        if(projection<=0)break;
        const double alpha=magnitude/projection;
        double next=0;
        for(int i=0;i<count;i++) {
            voltage[i]+=alpha*direction[i];residual[i]-=alpha*output[i];next+=residual[i]*residual[i];
        }
        const double beta=next/magnitude;
        for(int i=0;i<count;i++)direction[i]=residual[i]+beta*direction[i];
        magnitude=next;
    }
    for(int i:loads) {
        const double ratio=std::clamp(voltage[i],0.0,1.0);
        const int id=devices.at(nodes[i+1]).id;
        auto& inventory=id==Quarry?result.quarries:id==HouseBuilder?result.houses:result.lamps;
        inventory.emplace(nodes[i+1],ratio);
        result.conductance+=ratio/(id==Quarry?quarryOhms:id==HouseBuilder?houseOhms:lampOhms);
    }
    return result;
}


Vec deviceCenter(const Device& dev) { return Vec{0.5,0.5,0.5}-dev.normal.v()*0.39; }

Box geometryBounds(const Geometry& mesh) {
    Box result{{1e9,1e9,1e9},{-1e9,-1e9,-1e9}};
    for(const auto& vertex:mesh.points){
        const Vec p{vertex.x,vertex.y,vertex.z};
        for(int axis=0;axis<3;axis++){
            result.lo[axis]=std::min(result.lo[axis],p[axis]);
            result.hi[axis]=std::max(result.hi[axis],p[axis]);
        }
    }
    return result;
}
}

void GeneratorState::advance(double dt,double load) {
    const double drive=std::clamp(1.8*(rpm*Pi/30-speed),-8.0,8.0);
    const double g=load+(test?1.0/3:0);
    const double loss=1+g*0.055*turns;
    const double exchange=turns*Pi*0.64*0.64*field*std::sin(angle);
    speed+=dt*(drive-exchange*exchange*speed*g/loss-0.025*speed)/0.18;
    angle=std::fmod(angle+speed*dt,2*Pi);
    voltage=turns*Pi*0.64*0.64*field*std::sin(angle)*speed/loss;
    current=voltage*g;
    gridWatts=voltage*voltage*load;
    rms2+=(voltage*voltage-rms2)*(1-std::exp(-dt/0.32));
}

Game::Game(Renderer& draw,std::filesystem::path data,std::filesystem::path save,bool read,bool modern)
    :renderer(draw),world(std::move(data)),saveFile(std::move(save)),modernWorld(modern) {
    coopHostName=identity::defaultHostName();
    coopLobbyName=identity::defaultLobbyName(coopHostName);
    if(!world.validAssets())throw std::runtime_error("Could not find the complete 1 GiB world. Extract the entire archive.");
    if(!saveFile.empty()){
        std::ifstream input(saveFile.parent_path()/"seed.txt");
        std::uint64_t seed;
        if(input>>seed){world.setSeed(seed);legacyRig=false;}
    }
    if(modernWorld){
        if(!world.seed)world.setSeed(62108432);
        world.sculptedTerrain=true;
        legacyRig=false;
        lootState^=world.seed.value_or(0);
        if(!read || saveFile.empty() || !std::filesystem::exists(saveFile)){
            devices.emplace(Cell{-2,29,-4},Device{North});
            bag[PulseRifle]=FullBlock;
            bag[PulseRounds]=12*FullBlock;
            weapon=PulseRifle;
        }
    }
    // S15: settlements are built where players enter the finest surface tier,
    // not 14 metres from their starting point in a microscopic game.
    if(read){load();if(!saveFile.empty())identity::loadProfile(identity::profile(saveFile),wardrobe);}
    rifleLoaded=std::min({rifleLoaded,magazineCapacity(),int(bag[PulseRounds]/FullBlock)});
    if(modernWorld && world.seed){
        // Pre-territory saves used different goblin indices. Keep the original
        // world and materials, but regenerate guards whose old positions would
        // put them inside another clan's settlement.
        for(int village=0;village<settlement::Territories::VillageCount;village++)
            for(int role=0;role<settlement::GuardClasses;role++){
                auto& guard=guards[village+role*GuardSites];
                if(guard.ready && !settlement::Territories::near(
                    guard.feet,village,*world.seed,410,territoryFocus))guard={};
            }
    }
    if(modernWorld){
        night=solarcycle::at(solarClock).night;
        zoom=goalZoom=std::clamp(std::round(zoom),0.0,double(FineDepth));
        innerZoom=innerGoal=std::clamp(std::round(innerZoom),0.0,6.0);
        precision=surfaceTier();
    }
    if(modernWorld && world.seed){
        worldThreadSites=threads::layout(*world.seed);
        keeperTrail=keeper_trail::layout(worldThreadSites,*world.seed);
        if(worldThreadSites.coast){
            gardenSites=lantern_gardens::layout(worldThreadSites.at(threads::Place::Sounding),*world.seed);
            tidePoolSites=tide_pool_marks::layout(worldThreadSites.at(threads::Place::Shore),*world.seed);
        }
        surveyReady=true;
    }
    world.stream(floorCell(feet),2);
    refreshFractal();
    recoverPosition();
    makeRig();
    makeExpeditionModels();
    {
        Geometry frame,wick,pane;
        lanternart::suspension(frame,wick,{0,-lanternart::HangingLength,0},&pane);
        trailHanging.upload(frame);trailWick.upload(wick);trailPane.upload(pane);
    }
    if(modernWorld){
        renderer.setNorthTexture();
        makeGoblinModels();
        makeFortressDetails();
    }
    refreshGrid();
}
Game::~Game(){stopCoopLoopback();coopEditField(-1);closeCoopRadios();coopVoice.reset();resetWorldAudio();save();}
double Game::body() const {return std::pow(0.25,zoom);}
double Game::timeRate() const {
    if(level>=0)return std::pow(0.28,level+2+innerZoom);
    return std::pow(0.43,zoom);
}
Vec Game::camera() const {
    if(scoutSub.piloting)return *scoutSub.position+Vec{0,.31,0};
    if(level>=0)return innerFeet+Vec{0,(crouched?0.83:EyeHeight)*innerSize(),0};
    return feet+Vec{0,(crouched?0.83:EyeHeight)*body(),0};
}
double Game::innerSize() const {return std::pow(modernWorld?0.25:0.42,innerZoom);}
int Game::surfaceTier() const {return modernWorld?int(zoom):mobility::surfaceDetail(zoom);}
int Game::realmTier() const {return modernWorld?int(innerZoom):mobility::realmDetail(innerZoom);}
void Game::message(std::string value){status=std::move(value);statusTime=3.2;}
bool Game::camp() const {return level<0 && std::hypot(feet.x-0.5,feet.z-2)<24 && feet.y>=25 && feet.y<39;}
bool Game::atGenerator() const {return level<0 && legacyRig && built && length(feet-Rig)<7;}

void Game::openCommandWheel(){
    if(!wantsCapture() || scoutSub.piloting)return;
    commandWheelIndex=-1;commandWheelOpenFlag=true;
}
void Game::selectCommandWheel(int index){
    if(commandWheelOpenFlag)commandWheelIndex=index<0?-1:(index%6+6)%6;
}
void Game::pointCommandWheel(float x,float y){
    if(!commandWheelOpenFlag || !std::isfinite(x) || !std::isfinite(y))return;
    const double dx=double(x)-fieldWidth*.5;
    const double dy=fieldHeight*.5-double(y);
    if(std::hypot(dx,dy)<50.0){selectCommandWheel(-1);return;}
    const double angle=std::atan2(dy,dx);
    selectCommandWheel((int(std::lround(angle*3./Pi))+6)%6);
}
void Game::executeCommandWheel(){
    if(!commandWheelOpenFlag)return;
    const int action=commandWheelIndex;
    commandWheelOpenFlag=false;
    if(action<0 || action>=6)return; // Releasing in the dead zone cancels.
    switch(action){
        case 0:if(constructionActive() && level<0 && homestead::basicFurniture(placement[selected]))key(platform::Z);else beginInspection();break;
        case 1:key(platform::Tab);break;
        case 2:key(platform::M);break;
        case 3:key(platform::C);break;
        case 4:key(platform::F);break;
        case 5:key(platform::H);break;
    }
}
void Game::beginInspection(){
    if(!wantsCapture() || scoutSub.piloting)return;
    inspectionRifle=armed && weapon==PulseRifle;
    inspectionMaterial=placement[selected];
    if(!inspectionRifle){
        Geometry shape;
        shape.box({-.43,-.43,-.43},{.43,.43,.43},inspectionMaterial);
        inspectionMesh.upload(shape);
    }
    inspectionYaw=.45;inspectionPitch=-.12;objectInspection=true;
}
void Game::rotateInspection(double dx,double dy){
    if(!objectInspection || !std::isfinite(dx) || !std::isfinite(dy))return;
    inspectionYaw=std::remainder(inspectionYaw+std::clamp(dx,-.35,.35),2*Pi);
    inspectionPitch=std::clamp(inspectionPitch+std::clamp(dy,-.35,.35),-1.35,1.35);
}
void Game::applyGyroAim(double yawDelta,double pitchDelta){
    if(!gyroAimAllowed() || !std::isfinite(yawDelta) || !std::isfinite(pitchDelta))return;
    applyAimDelta(yaw,pitch,std::clamp(yawDelta,-.10,.10),std::clamp(pitchDelta,-.10,.10));
}
void Game::applyGyroVehicle(double yawDelta,double pitchDelta,double rollDelta){
    if(!gyroVehicleAllowed()||!std::isfinite(yawDelta)||!std::isfinite(pitchDelta)||!std::isfinite(rollDelta))return;
    // The pilot control only changes existing yaw and vertical thrust
    // intent. Navigation still uses the authoritative water/hull sweeps.
    applyAimDelta(yaw,pitch,std::clamp(yawDelta+.55*rollDelta,-.10,.10),
                  std::clamp(pitchDelta,-.08,.08));
    gyroDiveTrim=std::clamp(gyroDiveTrim+pitchDelta*1.7,-.85,.85);
}
void Game::touchGesture(int zoom,float panX,float panY){
    if(!advancedTouchEnabled||!std::isfinite(panX)||!std::isfinite(panY))return;
    zoom=std::clamp(zoom,-8,8);
    if(map&&surveyReady&&surveyPage==SurveyPage::Map){
        if(zoom)setSurveyScale(survey_nav::scaleStep(surveyMapScale,zoom>0?1:-1));
        if(panX!=0.f||panY!=0.f){
            const auto chart=surveyChart();
            const auto previous=waypointPicking?chart.groundAt(waypointX,waypointZ):std::nullopt;
            surveyPan.x=std::clamp(surveyPan.x-double(std::clamp(panX,-1.f,1.f))*chart.widthMeters(),-4096.,4096.);
            surveyPan.z=std::clamp(surveyPan.z-double(std::clamp(panY,-1.f,1.f))*chart.widthMeters(),-4096.,4096.);
            if(previous){auto marker=surveyChart().locate(*previous);waypointX=marker.x;waypointZ=marker.z;}
        }
    }else if(wantsCapture()&&!scoutSub.piloting&&zoom)wheel(zoom);
}
bool Game::touchTab(int direction){
    if(!advancedTouchEnabled||!surveyTouchActive())return false;
    setSurveyPage(field_ui::adjacent(surveyPage,direction<0?field_ui::Direction::Previous:field_ui::Direction::Next));
    return true;
}
bool Game::touchQuickPing(){
    if(!advancedTouchEnabled||!surveyReady||level>=0||northTerminal)return false;
    if(map){
        if(surveyPage!=SurveyPage::Map)return false;
        commitSurveyWaypoint(waypointPicking?waypointX:.5,waypointPicking?waypointZ:.5);return true;
    }
    if(!wantsCapture()||scoutSub.piloting)return false;
    focus();
    const Vec at=target?camera()+viewDirection(yaw,pitch)*target->distance:feet;
    if(personalWaypoint.set(at)){message("Personal waypoint set");return true;}
    return false;
}
void Game::setNorthTouchCursor(bool down,float x,float y){
    northTouchCursor=down && northTerminal;
    if(!northTouchCursor || !std::isfinite(x) || !std::isfinite(y))return;
    northTouchX=std::clamp(x,0.f,1.f);northTouchY=std::clamp(y,0.f,1.f);
    northShopRow=std::clamp(int(northTouchY*10),0,9);
}
void Game::look(double x,double y,bool controller) {
    if(!wantsCapture())return;
    const double speed=controller?joystickSensitivity:sensitivity;
    applyAimDelta(yaw,pitch,x*0.0025*speed,-y*0.0025*speed);
}
void Game::wheel(double amount) {
    if(coopDowned())return;
    if(!wantsCapture() || scoutSub.piloting)return;
    if(modernWorld){
        wheelCarry+=amount;
        amount=std::trunc(wheelCarry);
        if(amount==0)return;
        wheelCarry-=amount;
        if(level>=0){
            if(amount<0 && innerGoal==0 && length(innerFeet-micro::Arrival)<3){ascend();return;}
            innerGoal=std::clamp(innerGoal+amount,0.0,6.0);
        }else goalZoom=std::clamp(goalZoom+amount,0.0,double(FineDepth));
        return;
    }
    if(amount<0 && portalZoom){
        portalZoom=false;
        if(level>=0)innerGoal=0.65;
        else goalZoom=2.45;
        return;
    }
    if(level>=0){
        if(amount<0 && innerGoal<=0.01 && length(innerFeet-micro::Arrival)<3){ascend();return;}
        const double previous=innerGoal;
        innerGoal=std::clamp(innerGoal+amount*mobility::RealmStep,0.0,mobility::RealmZoom);
        if(previous<mobility::RealmZoom && innerGoal==mobility::RealmZoom)
            message("Smallest scale reached.");
        if(amount>0)descend(false);
    }else {
        const double previous=goalZoom;
        goalZoom=std::clamp(goalZoom+amount*mobility::SurfaceStep,0.0,mobility::SurfaceZoom);
        if(previous<mobility::SurfaceZoom && goalZoom==mobility::SurfaceZoom)
            message("Smallest scale reached.");
        if(amount>0)descend(false);
    }
}
bool Game::scoutClear(Box b) const {
    return !world.overlaps(b);
}
bool Game::scoutPath(Vec from,Vec to) const {
    const Vec travel=to-from;
    return !world.ray(from,unit(travel),FineDepth,length(travel));
}
void Game::checkRestoredScout(){
    if(level>=0 || !scoutSub.position || !scoutSub.awaitingWaterCheck)return;
    const auto p=*scoutSub.position;
    // Keep the last-known marker while traveling. Do not generate remote
    // terrain or discard a valid parked craft before its hull tiles load.
    if(std::hypot(feet.x-p.x,feet.z-p.z)>18.)return;
    const auto bounds=campaign_sub::hull(p);
    const auto lo=parent(floorCell(bounds.lo),32),hi=parent(floorCell(bounds.hi),32);
    for(int z=lo.z;z<=hi.z;++z)for(int x=lo.x;x<=hi.x;++x)
        if(!world.tileReady(x,z))return;
    if(!campaign_sub::navigable(p,
        [&](Vec point){return world.waterAt(point);},[&](Box box){return scoutClear(box);})){
        scoutSub.reset();scoutSub.searchCooldown=1.5;scoutReturnTracked=false;
        message("Saved scout berth is blocked. Swim into open water to find the scout again.");
        return;
    }
    scoutSub.awaitingWaterCheck=false;
}
Vec Game::scoutSaveFeet() const{
    if(!scoutSub.piloting)return feet;
    auto parking=scoutSub;
    parking.velocity={};
    const auto exit=campaign_sub::exitPoint(parking,[&](Vec p){
        return world.waterAt(p+Vec{0,.87,0}) && !overlapsField(p,1.,PlayerHeight);
    },[&](Vec a,Vec b){return scoutPath(a,b);});
    return exit.value_or(scoutSub.boardingFeet);
}
bool Game::canBoardScout() const{
    if(level>=0||flying||!modernWorld||zoom!=0||!swimming.active)return false;
    return campaign_sub::canBoard(scoutSub,feet,[&](Vec a,Vec b){return scoutPath(a,b);})&&
        campaign_sub::navigable(*scoutSub.position,
            [&](Vec p){return world.waterAt(p);},[&](Box b){return scoutClear(b);});
}
void Game::toggleScoutReturn(){
    if(!surveyReady||!scoutSub.position||scoutSub.piloting)return;
    scoutReturnTracked=!scoutReturnTracked;
    if(scoutReturnTracked)map=false;
}
bool Game::scoutInteract(){
    if(level>=0 || flying || !modernWorld || !scoutSub.position)return false;
    checkRestoredScout();
    if(!scoutSub.position || scoutSub.awaitingWaterCheck)return false;
    const auto path=[&](Vec a,Vec b){return scoutPath(a,b);};
    if(scoutSub.piloting){
        const auto exit=campaign_sub::exitPoint(scoutSub,[&](Vec p){
            return world.waterAt(p+Vec{0,.87,0}) && !overlapsField(p,1.);
        },path);
        if(!exit){
            message(length(scoutSub.velocity)>.72?"Release thrust before exiting":"Hatch blocked. Move into open water.");
            return true;
        }
        scoutSub.piloting=false;scoutSub.velocity={};feet=*exit;
        swimming.reset();vertical.reset();grounded=false;
        message("Hatch open. You are back in the water.");
        return true;
    }
    if(!canBoardScout())return false;
    scoutSub.boardingFeet=feet;scoutSub.piloting=true;scoutSub.velocity={};
    swimming.reset();smoothInput={};footstepGait.reset();vertical.reset();
    crouched=false;feet=*scoutSub.position;grounded=false;
    target.reset();deviceTarget.reset();gateTarget.reset();
    message("Scout helm online. Look to steer; release thrust before exiting.");
    return true;
}
void Game::buildScoutMeshes(){
    Geometry outer,cab;
    const Color steel{.53f,.65f,.68f},stripe{.99f,.72f,.28f},frame{.31f,.45f,.49f};
    // Compact two-person scout: bounded by its conservative collision hull.
    outer.tube({0,0,-1.32},{0,0,1.32},.51,Iron,steel,16);
    outer.stone({0,0,-1.10},.51,Iron,steel,6,14);
    outer.stone({0,0,1.10},.51,Iron,steel,6,14);
    for(double x:{-.65,.65}){
        outer.tube({x,-.25,-1.05},{x,-.25,1.12},.19,Iron,frame,10);
        outer.box({x-.19,-.27,-.39},{x+.19,-.09,.42},Copper,stripe);
    }
    outer.box({-.26,.42,-.42},{.26,.61,.30},Copper,stripe);
    outer.box({-.35,-.05,-1.535},{.35,.26,-1.45},Quartz,{.32f,.66f,.76f});
    scoutHull.upload(outer);
    cab.box({-.66,-.23,-.99},{.66,-.14,-.62},Iron,frame);
    for(double x:{-.59,.59})cab.tube({x,-.21,-.89},{x,.62,-.89},.047,Iron,frame,8);
    cab.tube({-.59,.57,-.89},{.59,.57,-.89},.047,Iron,frame,8);
    cab.box({-.18,-.134,-.88},{.18,-.104,-.70},Quartz,{.27f,.74f,.70f});
    scoutHelm.upload(cab);
}

void Game::movement(double dt,const Motion& controls) {
    scoutSub.searchCooldown=std::max(0.,scoutSub.searchCooldown-dt);
    checkRestoredScout();
    const auto flow=[&](Vec p){return modernWorld&&world.seed?campaign_water::current(p,*world.seed):Vec{};};
    if(scoutSub.piloting){
        clearFractal();
        campaign_sub::advance(scoutSub,dt,controls.ahead,controls.across,
            std::clamp(controls.rise-(controls.crouch?1.:0.)+(gyroVehicleEnabled?gyroDiveTrim:0.),-1.,1.),yaw,
            [&](Vec p){return world.waterAt(p);},[&](Box b){return scoutClear(b);},flow,fieldKits.boost(fieldkit::Kit::Scout));
        feet=*scoutSub.position;
        return;
    }
    if(level>=0 || flying)swimming.reset();
    stance(controls.crouch && !swimming.active);
    if(level>=0){moveMicro(dt,controls);return;}
    Vec planar={std::sin(yaw),0,-std::cos(yaw)};
    Vec right={std::cos(yaw),0,std::sin(yaw)};
    if(overlapsField(feet,body())){swimming.reset();recoverPosition();}
    const double request=std::lerp(zoom,goalZoom,1-std::exp(-11*dt));
    const double nextZoom=modernWorld?goalZoom:std::abs(request-goalZoom)<0.001?goalZoom:request;
    const auto fits=[&](double value){return !overlapsField(feet,mobility::tierSize(value));};
    const double beforeRustleZoom=zoom;
    if(modernWorld)zoom=mobility::fitTier(int(zoom),int(goalZoom),fits);
    else zoom=fitZoom(zoom,nextZoom,fits);
    // Keep time-based recovery independent of rendering cadence.
    rustleMotion=std::clamp(std::max({rustleMotion*std::exp(-6.*dt),
        length(smoothInput)*.84,std::abs(zoom-beforeRustleZoom)}),0.,1.);
    if(nextZoom<zoom-1e-5 && statusTime<=0)message("Move clear of the material to grow");
    precision=surfaceTier();
    refreshFractal();
    fractalHostFade.advance(fractalActive&&fractalSite?std::optional{fractalSite->anchor}:std::nullopt,feet,dt);
    const double scale=body();
    const Vec beforeStep=feet;
    Vec wish=planar*controls.ahead+right*controls.across;
    // Local physical courts use 45mm terraces. The existing maximum
    // step envelope is needed on steep admitted coast sites, without any
    // changes to macro movement or the nested tier's tiny step.
    const double stepHeight=fractalActive&&precision==fractal::RevealTier?
        scale*1.35:std::clamp(1.0001/subdivisions(precision),scale*0.32,scale*1.35);
    const auto sweep=[&](Vec p,double hull,int axis,double distance){
        return sweepField(p,hull,axis,distance);
    };
    if(!flying && campaign_swim::advance(swimming,feet,scale,hullHeight(),dt,wish,
        controls.rise-(controls.crouch?1.:0.),controls.brisk,stepHeight,
        [&](Vec p){return world.waterAt(p);},sweep,flow,keelSurvey.swimPower(fieldKits.boost(fieldkit::Kit::Fin),scale))){
        grounded=false;previousJump=controls.jump;vertical.reset();
        smoothInput={};footstepGait.reset();
        // The exit step still owns displacement, but the player is no longer swimming.
        if(swimming.active && modernWorld && zoom==0 && !scoutSub.position && scoutSub.searchCooldown<=0){
            scoutSub.searchCooldown=1.5;
            if(campaign_sub::moor(scoutSub,feet,yaw,[&](Vec p){return world.waterAt(p);},
                [&](Box b){return scoutClear(b);},[&](Vec a,Vec b){return scoutPath(a,b);}))
                message("A scout sub is moored nearby. Swim to its hatch.");
        }
        return;
    }
    if(flying)wish.y=controls.rise;
    moveInput(dt,wish);
    const auto speed=modernWorld?mobility::scaledSpeed:mobility::speed;
    const double kitSpeed=fieldkit::trailMultiplier(fieldKits,scale,grounded,flying,controls.crouch,controls.brisk);
    const Vec move=smoothInput*(dt*speed(scale,false,flying,controls.crouch,controls.brisk)*kitSpeed);
    mobility::advance(feet,scale,move,dt,stepHeight,modernWorld?scale:std::max(scale,0.0018),flying,controls.jump,
        previousJump,grounded,vertical,sweep);
    const double actual=std::hypot(feet.x-beforeStep.x,feet.z-beforeStep.z);
    if(footstepGait.advance(actual,scale,dt,grounded&&!flying,controls.crouch,controls.brisk)){
        const int tier=std::clamp(precision,0,FineDepth);
        const double subdivision=subdivisions(tier);
        const int material=resonance::contactMaterial(feet,scale,[&](Vec at){
            return world.sample(tier,floorCell(at*subdivision));
        });
        footstepSound(material,controls.crouch?.44:controls.brisk?.85:.64,++footstepAlternation,scale);
    }
}

void Game::recoverPosition(){
    if(level>=0){
        auto& room=layer(family,level);
        if(!room.overlaps(innerFeet,innerSize(),hullHeight()))return;
        innerFeet=micro::Arrival;
        innerGoal=innerZoom=0;
        vertical.reset();
        message("Moved to the entrance of this layer");
        return;
    }
    const double scale=body();
    if(!overlapsField(feet,scale))return;
    const Vec original=feet;
    for(double distance: {0.001,0.005,0.02,0.05,0.12,0.26,0.51,1.02,2.04,4.08}){
        for(Vec offset:{Vec{0,1,0},Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1},
                        Vec{1,1,0},Vec{-1,1,0},Vec{0,1,1},Vec{0,1,-1}}){
            const Vec candidate=original+offset*distance;
            if(overlapsField(candidate,scale))continue;
            feet=candidate;
            goalZoom=zoom;vertical.reset();
            return;
        }
    }
    feet={0.5,29,-7.1};zoom=goalZoom=0;precision=0;vertical.reset();
    world.stream(floorCell(feet),2);
    message("Returned to camp from an enclosed spot");
}

void Game::focus() {
    gateTarget.reset();
    fractalRelicTarget=fractalNestedRelicTarget=false;
    if(level>=0){
        deviceTarget.reset();
        const int detailLevel=realmTier();
        double reach=4.8*std::sqrt(innerSize());
        if(detailLevel)reach=std::min(reach,3.0/subdivisions(detailLevel-1));
        target=layer(family,level).ray(camera(),viewDirection(yaw,pitch),reach,detailLevel);
        return;
    }
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    double reach=5.0*std::pow(body(),0.65);
    if(precision)reach=std::min(reach,(precision>=3?2.0:3.0)/subdivisions(precision-1));
    target=world.ray(eye,dir,precision,reach);
    if(fractalActive && fractalSite){
        const bool found=fractalJournal.contains(fractalSite->anchor);
        const auto parentMask=fractal::parentMask(fractalDeferred,fractalNested,fractalNestedActive,body());
        double nearest=target?target->distance:reach;
        if(const auto hit=fractal::ray(*fractalSite,eye,dir,nearest,found,&parentMask);hit&&hit->first<nearest){
            nearest=hit->first;target.reset();fractalRelicTarget=hit->second;
        }
        if(fractalNestedActive&&fractalNested){
            const auto& child=fractalNested->chamber;
            if(const auto hit=fractal::ray(child,eye,dir,nearest,fractalNestedJournal.contains(child.anchor),&fractalNestedDeferred);
                hit&&hit->first<nearest){
                target.reset();fractalRelicTarget=false;fractalNestedRelicTarget=hit->second;
            }
        }
    }
    deviceTarget.reset();
    if(precision>0)return;
    double best=target?target->distance:reach;
    for(int i=0;i<int(gates.size());i++)if(gates[i]){
        const Vec anchor=*gates[i];
        const double hit=rayBox(eye,dir,anchor-Vec{0.61,0,0.61},anchor+Vec{0.61,1.85,0.61},best);
        if(hit<best){best=hit;gateTarget=i;}
    }
    auto consider=[&](Cell cell,const Device& device) {
        if(furniture(device.id)){
            const auto shape=expedition::furnitureVolume(device.id,cell.v(),!device.closed,device.quarterTurn);
            const double hit=rayBox(eye,dir,shape.lo,shape.hi,best);
            if(hit<best){best=hit;deviceTarget=cell;gateTarget.reset();}
            return;
        }
        Vec center=cell.v()+deviceCenter(device);
        if(device.id==North)center=northOrigin(cell)+Vec{0,1.2,0};
        Vec r;
        if(device.id==Cable)for(int i=0;i<3;i++)r[i]=device.normal[i]?0.115:0.32;
        else {
            const double height=device.id==North?2.4:(workshopRecipe(device.id)||device.id==Fabricator||device.id==HouseBuilder||device.id==Lamp||device.id==SolarPanel||device.id==CrankGenerator)?0.92:0.52;
            if(device.id!=North)center.y=cell.y+height/2;
            r={device.id==North?.53:.34,height/2,device.id==North?.44:.34};
        }
        double hit=rayBox(eye,dir,center-r,center+r,best);
        if(hit<best){best=hit;deviceTarget=cell;gateTarget.reset();}
    };
    if(built && legacyRig)consider(Port,{Socket,true,{0,1,0}});
    consider(CampStation,{Fabricator,true,{0,1,0}});
    consider(CraftTable,{Fabricator,true,{0,1,0}});
    for(const auto& [cell,device]:devices){
        const Vec offset=(device.id==North?northOrigin(cell):cell.v())-eye;
        if(dot(offset,offset)<(reach+2)*(reach+2))consider(cell,device);
    }
}
void Game::notePlayerTerrainEdit(Vec point){
    lastPlayerTerrainAt=std::chrono::steady_clock::now();
    lastPlayerTerrainPoint=point;
    lastPlayerTerrainRevision=world.revision();
}
bool Game::shovel(int id,bool deposit){
    const int tier=level<0?precision:realmTier();
    if(!sculptable(id))return false;
    if(!deposit && id==CampTile && !bag[IronPick]){message("Camp flooring requires an iron pick");return true;}
    if(!deposit && level<0 && requiresPick(id) && !bag[IronPick] && bag[Pick]<FullBlock){
        message("Craft a stone pick first"+keyHint(platform::C));return true;
    }
    const int material=harvestMaterial(id);
    if(!deposit && !homestead::canReceive(bag[material])){message("Inventory full");return true;}
    if(deposit && bag[material]<FullBlock){message(std::string("Gather more ")+materialName(material));return true;}
    const Vec point=camera()+viewDirection(yaw,pitch)*target->distance;
    const Vec normal=length(target->surfaceNormal)>0.5?target->surfaceNormal:target->normal.v();
    const auto player=World::playerBox(level<0?feet:innerFeet,level<0?body():innerSize(),hullHeight());
    const std::int64_t budget=deposit?std::min(bag[material],FullBlock):FullBlock;
    const auto allowed=[&](Leaf leaf){
        const auto root=parent(leaf.position,subdivisions(leaf.level));
        if(deposit && player.intersects(leaf.bounds()))return false;
        for(const auto cell:{root,root+Cell{0,1,0}}){
            if(cell==CampStation || cell==CraftTable || (legacyRig && built && cell==Port) ||
               std::any_of(gates.begin(),gates.end(),[&](const auto& g){return g && floorCell(*g)==cell;}))
                return false;
        }
        if(devices.contains(root))return false;
        for(const auto side:Sides){
            const auto part=devices.find(root+side);
            if(part!=devices.end() && part->second.normal==side)return false;
        }
        return true;
    };
    const auto moved=level<0?world.wholeStroke(point,tier,material,deposit,budget,allowed,normal):
        layer(family,level).shovel(point,tier,material,deposit,budget,player,normal);
    if(moved){
        if(level<0)notePlayerTerrainEdit(point);
        if(!deposit)noteToolChips(point,normal,id);
        else notePlacement(point,normal,id);
        bag[material]+=deposit?-moved:moved;
        const bool broke=!deposit && level<0 && requiresPick(id) && !bag[IronPick] && bag[Pick] && --pickUses<=0;
        if(broke)bag[Pick]=0;
        message(std::string(deposit?"Packed ":"Scooped ")+amount(moved)+" "+materialName(material)+(broke?" | Stone pick broke":""));
        focus();
    }else message(deposit?"Not enough clear space for one unit":"Not enough connected material for one unit; shrink to dig smaller pieces");
    return true;
}
std::optional<miningstroke::Target> Game::miningTarget(bool exact) const{
    if(!modernWorld||armed||scoutSub.piloting||!wantsCapture()||deviceTarget||gateTarget||!target||
       furniture(target->id)||(!sculptable(target->id)&&!homestead::buildingMaterial(target->id)&&target->id!=CampTile))return {};
    const int id=target->id;
    if(protectedMaterial(id)&&!(id==CampTile&&bag[IronPick]))return {};
    if(level<0&&requiresPick(id)&&bag[Pick]<FullBlock&&!bag[IronPick])return {};
    if(!homestead::canReceive(bag[harvestMaterial(id)]))return {};
    return miningstroke::Target{target->cell,target->level,level<0?precision:realmTier(),id,family,level,exact};
}
int Game::coopSelectedMaterial() const {return placement[selected];}
void Game::requestMining(bool exact){
    if(coopGuest()){coopGuestEdit(false);return;}
    focus();
    if(const auto next=miningTarget(exact)){
        const Vec at=camera()+viewDirection(yaw,pitch)*target->distance;
        const Vec n=length(target->surfaceNormal)>.5?target->surfaceNormal:target->normal.v();
        miningStroke.start(*next,at,n,1./subdivisions(next->editTier),bag[IronPick]>0);
        return;
    }
    miningStroke.cancel();
    const auto before=level<0?world.revision():layer(family,level).blocks().revision();
    const Vec point=target?camera()+viewDirection(yaw,pitch)*target->distance:camera();
    collect(exact);
    if(before!=(level<0?world.revision():layer(family,level).blocks().revision()))noticeWitness(point);
}
void Game::advanceMining(double dt){
    if(!miningStroke.target)return;
    const auto current=miningTarget(miningStroke.target->exact);
    const int material=miningStroke.target->id;
    const bool done=miningStroke.advance(dt,current);
    if(!miningStroke.target)return;
    if(miningStroke.stage()!=miningStroke.emittedStage){
        miningStroke.emittedStage=miningStroke.stage();
        toolImpactSound(material,.33,level<0?body():innerSize());
    }
    if(!done)return;
    const bool exact=miningStroke.target->exact;
    const Vec point=miningStroke.point;
    miningStroke.cancel();
    const auto before=level<0?world.revision():layer(family,level).blocks().revision();
    collect(exact);
    if(before!=(level<0?world.revision():layer(family,level).blocks().revision()))noticeWitness(point);
}
void Game::drainMiningProof(){
    // Verification inputs use the same deferred transaction as live clicks.
    for(int frame=0;frame<120&&miningStroke.target;++frame)advanceMining(1./120.);
    if(miningStroke.target)throw std::runtime_error("Mining stroke did not resolve");
}
void Game::collect(bool exact) {
    focus();
    if(level>=0){
        if(!target)return;
        const auto hit=*target;
        if(!exact && shovel(hit.id,false))return;
        if(protectedMaterial(hit.id) && !(hit.id==CampTile && bag[IronPick])){
            message(hit.id==CampTile?"Camp flooring requires an iron pick":"That surface is fixed");return;
        }
        auto& area=layer(family,level);
        const int local=furniture(hit.id)?0:realmTier();
        const Cell selected=parent(hit.cell,subdivisions(hit.level-local));
        if(!furniture(hit.id) && sculptable(hit.id)){
            const auto pieces=area.blocks().composition(local,selected);
            const int item=harvestMaterial(hit.id);
            MatterVolume matching=0;
            for(int m=1;m<int(pieces.size());++m)if(harvestMaterial(m)==item)matching+=pieces[m];
            if(matching!=volume(local)){message("Shrink to recover this fragment, or scoop connected material");return;}
        }
        const int item=furniture(hit.id)?furnitureBase(hit.id):harvestMaterial(hit.id);
        if(!homestead::canReceive(bag[item])){message("Inventory full");return;}
        if(area.setDetail(local,selected,Air,bag[IronPick]>0)){
            noteToolChips(camera()+viewDirection(yaw,pitch)*hit.distance,
                length(hit.surfaceNormal)>.5?hit.surfaceNormal:hit.normal.v(),hit.id);
            bag[item]+=FullBlock;
            message(std::string("+1 ")+materialName(item));
            focus();
        }
        return;
    }
    if(gateTarget){
        if(!bag[IronPick]){message("Recovering a portal requires an iron pick");return;}
        const int i=*gateTarget;
        const int item=i==0?MeadowGate:QuartzGate;
        if(!homestead::canReceive(bag[item])){message("Inventory full");return;}
        bag[item]+=FullBlock;
        gates[i].reset();gateTarget.reset();message("Portal recovered");return;
    }
    if(deviceTarget){
        auto found=devices.find(*deviceTarget);
        if(found==devices.end()){
            message(*deviceTarget==CampStation?"Camp Machine Crafter":*deviceTarget==CraftTable?"Crafting table":"Generator terminal");return;
        }
        const int item=found->second.id;
        int refund=1;
        auto mate=devices.end();
        if(item==Door && found->second.doorPart){
            const auto candidate=devices.find(homestead::partner(found->first,found->second.doorPart));
            if(candidate!=devices.end() && candidate->second.id==Door &&
               homestead::validDoorPair(found->second.doorPart,candidate->second.doorPart)){
                mate=candidate;
            }else if(found->second.doorPart==2)refund=0; // Never duplicate an orphaned upper half.
        }
        if(!homestead::canReceive(bag[item],refund)){message("Inventory full");return;}
        if(mate!=devices.end())devices.erase(mate);
        bag[item]+=refund*FullBlock;
        message(std::string("Recovered ")+materialName(item));
        devices.erase(found);refreshGrid();focus();return;
    }
    if(!target)return;
    if(!exact && shovel(target->id,false))return;
    const int level=precision,id=target->id;
    const Cell cell=parent(target->cell,subdivisions(target->level-level));
    if(protectedMaterial(id) && !(id==CampTile && bag[IronPick])){message(id==CampTile?"Camp flooring requires an iron pick":"This barrier is fixed");return;}
    if(requiresPick(id) && bag[Pick]<FullBlock && !bag[IronPick]){message("Craft a stone pick first"+keyHint(platform::C));return;}
    const Cell root=parent(cell,subdivisions(level));
    {
        for(const auto& direction:Sides){
            const Cell housing=root+direction;
            if(direction==Cell{0,1,0} && (housing==CampStation || housing==CraftTable || std::any_of(gates.begin(),gates.end(),[&](const auto& gate){return gate && floorCell(*gate)==housing;}))){message("This block supports a station or portal");return;}
            if(legacyRig && built && housing==Port && direction==Cell{0,1,0}){message("That block supports the terminal");return;}
            auto found=devices.find(housing);
            if(found!=devices.end() && found->second.normal==direction){
                message("Recover the component mounted on this block first");return;
            }
        }
    }
    const auto materials=world.composition(level,cell);
    for(int mineral=1;mineral<int(materials.size());mineral++)if(materials[mineral]>0){
        if(protectedMaterial(mineral) && !(mineral==CampTile && bag[IronPick])){message("This section contains protected material");return;}
        if(requiresPick(mineral) && !bag[Pick] && !bag[IronPick]){message("Craft a stone pick first"+keyHint(platform::C));return;}
    }
    if(sculptable(id)){
        MatterVolume matching=0;
        for(int m=1;m<int(materials.size());++m)if(harvestMaterial(m)==harvestMaterial(id))matching+=materials[m];
        if(matching!=volume(level)){message("Shrink to recover this fragment, or scoop connected material");return;}
    }
    if(!homestead::canReceive(bag[harvestMaterial(id)])){message("Inventory full");return;}
    const auto removed=-world.apply({level,cell,Air});
    if(removed>0){
        noteToolChips(camera()+viewDirection(yaw,pitch)*target->distance,
            length(target->surfaceNormal)>.5?target->surfaceNormal:target->normal.v(),id);
        notePlayerTerrainEdit(camera()+viewDirection(yaw,pitch)*target->distance);
        const int item=harvestMaterial(id);
        const bool broken=requiresPick(id) && !bag[IronPick] && bag[Pick] && --pickUses<=0;
        if(broken)bag[Pick]=0;
        bag[item]+=FullBlock;
        message(std::string("+1 ")+materialName(item)+(broken?" | Stone pick broke":""));
    }
}
bool Game::constructionActive() const {
    return constructionMode && !armed && homestead::buildingMaterial(placement[selected]);
}
Cell Game::constructionFace() const {
    if(gateTarget)return {};
    if(deviceTarget){
        const auto it=devices.find(*deviceTarget);
        if(it==devices.end() || !furniture(it->second.id))return {};
        const auto shape=expedition::furnitureVolume(it->second.id,it->first.v(),!it->second.closed,it->second.quarterTurn);
        const auto hit=intersectRay(camera(),viewDirection(yaw,pitch),shape,5.0*std::pow(body(),.65));
        return hit?hit->normal:Cell{};
    }
    if(!target)return {};
    if(level>=0 && furniture(target->id) && length(target->surfaceNormal)>.5)
        return {int(std::lround(target->surfaceNormal.x)),int(std::lround(target->surfaceNormal.y)),int(std::lround(target->surfaceNormal.z))};
    return target->normal;
}
std::optional<Cell> Game::constructionCell() const {
    if(!constructionActive() || gateTarget)return {};
    const int tier=level>=0?realmTier():precision;
    const Cell normal=constructionFace();
    if(std::find(Sides.begin(),Sides.end(),normal)==Sides.end())return {};
    if(deviceTarget){
        if(tier!=0)return {};
        return *deviceTarget+normal;
    }
    if(!target)return {};
    if(level>=0 && furniture(target->id) && tier==0)return target->cell+normal;
    auto hit=*target;hit.normal=normal;
    return homestead::snap(hit,camera()+viewDirection(yaw,pitch)*hit.distance,tier);
}
bool Game::constructionReady(Cell cell,int id) {
    if(!homestead::canSpend(bag[id]))return false;
    const int tier=level>=0?realmTier():precision;
    if(furniture(id) && tier!=0)return false;
    const Cell normal=constructionFace();
    if((id==Door || id==Seat || id==Lantern) && normal!=homestead::DoorUp)return false;
    const auto player=World::playerBox(level>=0?innerFeet:feet,level>=0?innerSize():body(),hullHeight());
    const auto clear=[&](Cell p){
        const auto root=parent(p,subdivisions(tier));
        if(player.intersects(homestead::cellBox(p,tier)))return false;
        if(level>=0){
            auto& area=layer(family,level);
            return root.y>0 && micro::within(root) && !furniture(area.raw(root)) &&
                !area.blocks().sample(tier,p).amount;
        }
        if(root.x< -2048 || root.x>=2048 || root.z< -2048 || root.z>=2048 ||
           root.y<1 || root.y>=world.heightLimit() ||
           root==CampStation || root==CraftTable || (legacyRig && built && root==Port) ||
           devices.contains(root))return false;
        for(const auto& gate:gates)if(gate && (floorCell(*gate)==root || floorCell(*gate)+homestead::DoorUp==root))return false;
        return !world.sample(tier,p).amount;
    };
    return clear(cell) && (level>=0 || id!=Door || clear(cell+homestead::DoorUp));
}
void Game::drawConstructionPreview(){
    if(!wantsCapture() || !constructionActive())return;
    const auto cell=constructionCell();
    if(!cell)return;
    const int tier=level>=0?realmTier():precision,id=placement[selected];
    const double width=1.0/subdivisions(tier);
    const bool ready=constructionReady(*cell,id);
    const auto& mesh=ready?buildPreviewValid:buildPreviewBlocked;
    renderer.draw(mesh,cell->v()*width,width,0,nullptr,1.0f);
    if(level<0 && tier==0 && id==Door)
        renderer.draw(mesh,(*cell+homestead::DoorUp).v(),1,0,nullptr,1.0f);
}
void Game::place(bool exact) {
    if(coopGuest()){coopGuestEdit(true);return;}
    focus();
    if(constructionActive()){
        const auto snap=constructionCell();
        const int id=placement[selected],tier=level>=0?realmTier():precision;
        if(!snap || !constructionReady(*snap,id)){
            message(!homestead::canSpend(bag[id])?std::string("Gather more ")+materialName(id):
                "Build blocked: clear the space, stand back or choose another face");
            return;
        }
        const auto cell=*snap;
        bool placed=false;
        if(level>=0){
            placed=layer(family,level).setDetail(tier,cell,id,false,{},!furniture(id));
        }else if(furniture(id)){
            Device part{id,true,constructionFace()};
            part.quarterTurn=constructionTurn;
            if(id==Door){
                part.doorPart=1;
                devices.emplace(cell,part);
                part.doorPart=2;part.normal=homestead::DoorUp;
                devices.emplace(cell+homestead::DoorUp,part);
            }else devices.emplace(cell,part);
            refreshGrid();placed=true;
        }else{
            placed=world.apply({tier,cell,id,{},true})>0;
            if(placed){
                const auto box=homestead::cellBox(cell,tier);
                notePlayerTerrainEdit((box.lo+box.hi)*.5);
            }
        }
        if(placed){
            const auto bounds=homestead::cellBox(cell,tier);
            notePlacement(Vec{(bounds.lo.x+bounds.hi.x)*.5,bounds.hi.y,(bounds.lo.z+bounds.hi.z)*.5},{0,1,0},id);
            bag[id]-=FullBlock;
            message(std::string("Built ")+materialName(id)+" | "+amount(bag[id])+" left");
            focus();
        }else message("Build blocked: no material was spent");
        return;
    }
    if(!target || deviceTarget || gateTarget || target->normal==Cell{})return;
    const int id=placement[selected];
    if(!exact && shovel(id,true))return;
    Cell cell=target->previous;
    const int level=this->level>=0?realmTier():precision;
    if(target->level!=level){
        const double size=1.0/subdivisions(target->level);
        auto point=camera()+viewDirection(yaw,pitch)*target->distance;
        for(int axis=0;axis<3;axis++)if(target->normal[axis]){
            point[axis]=(target->cell[axis]+(target->normal[axis]>0?1:0))*size+target->normal[axis]*size*1e-5;
        }
        cell=floorCell(point*subdivisions(level));
    }
    if(id==MeadowGate || id==QuartzGate){
        if(this->level>=0 || level || target->normal!=Cell{0,1,0} || bag[id]<FullBlock){
            message("Place portals on a clear surface at normal scale");return;
        }
        const int i=id==MeadowGate?0:1;
        const Vec anchor=cell.v()+Vec{0.5,0,0.5};
        const Box portal{anchor-Vec{0.6,0,0.6},anchor+Vec{0.6,1.85,0.6}};
        if(gates[i] || world.overlaps(anchor,1.5,1.24) || devices.contains(cell) || devices.contains(cell+Cell{0,1,0}) ||
            portal.intersects(World::playerBox(feet,body(),hullHeight())) ||
            (gates[1-i] && length(anchor-*gates[1-i])<3)){message("Portal needs a clear landing");return;}
        bag[id]-=FullBlock;gates[i]=anchor;message("Portal anchored");return;
    }
    if(this->level>=0){
        if((mounted(id) && (!furniture(id) || level>0)) || bag[id]<FullBlock){
            message("Select a block you own. Furniture is placed at realm scale.");
            return;
        }
        auto& area=layer(family,this->level);
        const auto root=parent(cell,subdivisions(level));
        if(!micro::within(root) || furniture(area.raw(root)) || area.blocks().sample(level,cell).amount)return;
        const double size=1.0/subdivisions(level);
        const auto lo=cell.v()*size;
        if(World::playerBox(innerFeet,innerSize(),hullHeight()).intersects({lo,lo+Vec{size,size,size}}))return;
        if(area.setDetail(level,cell,id)){notePlacement(lo+Vec{size*.5,size,size*.5},{0,1,0},id);bag[id]-=FullBlock;message(std::string("Placed ")+materialName(id));}
        return;
    }
    if(mounted(id)){
        if((!built && circuitPart(id) && id!=SolarPanel && id!=CrankGenerator) || level!=0 || bag[id]<FullBlock){message("Mount parts at normal scale");return;}
        if(id==North && (std::any_of(devices.begin(),devices.end(),[](const auto& item){return item.second.id==North;}) ||
            world.overlaps(cell.v()+Vec{0.5,0,0.5},1,2) ||
            World::playerBox(feet,body(),hullHeight()).intersects({cell.v(),cell.v()+Vec{1,2,1}}))){
            message("North needs a clear space");return;
        }
        if((legacyRig && built && cell==Port) || cell==CampStation || cell==CraftTable || devices.contains(cell) || world.sample(0,cell).solid())return;
        const auto normal=target->normal;
        if(id!=Cable && normal!=Cell{0,1,0}){message("Mount this part on top of a solid block");return;}
        if(cell.y<1 || cell.y>=world.heightLimit())return;
        if(furniture(id) && World::playerBox(feet,body(),hullHeight()).intersects({cell.v(),cell.v()+Vec{1,1,1}}))return;
        devices.emplace(cell,Device{id,true,normal});
        if(id==SolarPanel || id==CrankGenerator)built=true;
        bag[id]-=FullBlock;refreshGrid();message(std::string("Mounted ")+materialName(id));return;
    }
    if(bag[id]<FullBlock){message(std::string("Gather more ")+materialName(id));return;}
    if(world.sample(level,cell).amount)return;
    const Cell root=parent(cell,subdivisions(level));
    if((legacyRig && built && root==Port)||devices.contains(root))return;
    const double size=1.0/subdivisions(level);
    const Vec lo=cell.v()*size,hi=lo+Vec{size,size,size};
    if(World::playerBox(feet,body(),hullHeight()).intersects({lo,hi}))return;
    if(world.apply({level,cell,id})>0){
        notePlayerTerrainEdit(lo+Vec{size*.5,size*.5,size*.5});
        notePlacement(lo+Vec{size*.5,size,size*.5},{0,1,0},id);
        bag[id]-=FullBlock;
        message(std::string("Placed ")+materialName(id)+"  "+meters(size));
    }
}
void Game::toggleSwitch(){
    focus();
    if(!deviceTarget)return;
    auto found=devices.find(*deviceTarget);
    if(found==devices.end())return;
    if(workshopRecipe(found->second.id)){
        auto& machine=found->second;
        const auto i=std::find(materialsList.begin(),materialsList.end(),machine.material);
        selectMachineMaterial(machine,materialsList[(std::size_t(i-materialsList.begin())+1)%materialsList.size()]);
        return;
    }
    if(found->second.id==North){northSound();northShopRow=0;northTerminal=true;return;}
    if(found->second.id==Fabricator || found->second.id==PrismPress || found->second.id==HouseBuilder){
        const int id=found->second.id;
        openWorkshop(id==PrismPress?Workshop::Press:id==HouseBuilder?Workshop::House:Workshop::Machine,found->first);
        return;
    }
    if(found->second.id==Switch){
        found->second.closed=!found->second.closed;
        message(found->second.closed?"Switch closed":"Switch open");
        refreshGrid();
    }
}
void Game::refreshGrid(){
    network=legacyRig && built?solveNetwork(devices,Port):Electrical{};
    const auto accumulate=[](auto& total,const auto& branch,double power){
        for(const auto& [cell,ratio]:branch)total[cell]=std::hypot(total[cell],ratio*std::sqrt(power));
    };
    for(const auto& [cell,device]:devices){
        const double power=device.id==CrankGenerator?1:device.id==SolarPanel && !night?2:0;
        if(power==0)continue;
        const auto branch=solveNetwork(devices,cell);
        accumulate(network.lamps,branch.lamps,power);
        accumulate(network.quarries,branch.quarries,power);
        accumulate(network.houses,branch.houses,power);
        network.conductance+=branch.conductance;
        network.connected+=branch.connected;
    }
    dirtyGrid=true;
}

void Game::selectMachineMaterial(Device& machine,int material){
    if(machine.material==material)return;
    machine.material=material;
    machine.energy=machine.cycleEnergy=machine.probeDelay=0;
    message(std::string(machine.id==Quarry?"Quarry target: ":"Resource target: ")+materialName(material));
}

void Game::operateMachine(int key){
    using namespace platform;
    const auto found=devices.find(*machineConsole);
    if(found==devices.end() || key==E){machineConsole.reset();return;}
    auto& machine=found->second;
    if(key==Left || key==Right){
        const auto material=std::find(materialsList.begin(),materialsList.end(),machine.material);
        const int count=int(materialsList.size());
        const int index=(int(material-materialsList.begin())+count+(key==Right?1:-1))%count;
        selectMachineMaterial(machine,materialsList[index]);
    }
    if(workshopRecipe(machine.id) && key==Enter){
        machine.closed=!machine.closed;
        machine.probeDelay=0;
        refreshGrid();
    }
}

double Game::housePower(Cell position) const {
    const auto load=network.houses.find(position);
    if(load==network.houses.end())return 0;
    return generator.rms2*load->second*load->second/houseOhms;
}

bool Game::visibleRecipe(int index) const {
    const auto& plan=recipes[index];
    if(plan.makes==QuartzSight || plan.makes==PulsePistol)return false; // reserve retired item IDs only for save migration
    if(plan.power && !built)return false;
    switch(workshop){
        case Workshop::Machine:return machineRecipe(plan.makes);
        case Workshop::Press:return prismRecipe(plan.makes);
        case Workshop::House:return furniture(plan.makes);
        case Workshop::Workbench:
            return !prismRecipe(plan.makes) && !machineRecipe(plan.makes) &&
                (camp() || homestead::portableRecipe(plan.makes) || plan.makes==Pick);
    }
    return false;
}

void Game::openWorkshop(Workshop station,std::optional<Cell> position){
    workshop=station;
    workshopCell=position;
    for(int i=0;i<int(recipes.size());i++)if(visibleRecipe(i)){
        recipe=i;crafting=true;return;
    }
    message("Build a generator first");
}

namespace {
struct NorthOffer {const char* name;int iron,copper,quartz;bool maxed;};
NorthOffer northOffer(int row,int magazine,int damage,bool automatic){
    switch(row){
        case 0:return {"Magazine +4",4+3*magazine,2+2*magazine,0,magazine>=3};
        case 1:return {"Rifle damage +25",5+3*damage,0,2+damage,damage>=4};
        case 2:return {"Unlock full-auto",10,0,4,automatic};
        default:return {"Buy 12 pulse rounds",2,1,0,false};
    }
}
}
bool Game::ownsWeapon() const {return bag[PulseRifle]>=FullBlock;}
void Game::purchaseNorth(){
    if(northShopRow==4 || northShopRow==5){
        const int slot=northShopRow-4;
        if(wardrobe.owns(slot,1)){
            wardrobe.equip(slot,1-wardrobe.equipped[slot]);
            message("North: appearance equipped");
            return;
        }
        const int material=slot==identity::Sleeve?Timber:Copper;
        const int cost=slot==identity::Sleeve?12:4;
        const int credits=slot==identity::Sleeve?15:25;
        if(bag[material]>=std::int64_t(cost)*FullBlock)bag[material]-=std::int64_t(cost)*FullBlock;
        else if(!progression.spend(credits)){message("North: insufficient outfit materials or credits");return;}
        wardrobe.unlock(slot,1);
        message("North: new appearance unlocked and equipped");
        return;
    }
    if(northShopRow==6 || northShopRow==7){
        const bool timber=northShopRow==6;
        constexpr std::int64_t cap=999999LL*FullBlock;
        if(!identity::exchange(bag[timber?Timber:Stone],bag[timber?Copper:Iron],
            (timber?20LL:30LL)*FullBlock,FullBlock,cap)){
            message("North: insufficient stock or inventory full");return;
        }
        message("North: trade completed");return;
    }
    if(northShopRow==8){
        if(bag[Stone]<10LL*FullBlock || !progression.earn(2)){message("North: insufficient stone or wallet full");return;}
        bag[Stone]-=10LL*FullBlock;message("North: earned 2 credits");return;
    }
    if(northShopRow==9){
        if(bag[PulseRounds]>999999LL*FullBlock-12LL*FullBlock || !progression.spend(6)){
            message("North: insufficient credits or ammunition inventory full");return;
        }
        bag[PulseRounds]+=12LL*FullBlock;message("North: ammunition purchased");return;
    }
    const auto offer=northOffer(northShopRow,magazineLevel,damageLevel,autoFireEnabled);
    if(offer.maxed){message("Upgrade already at maximum");return;}
    if(northShopRow==3 && bag[PulseRounds]>999999LL*FullBlock-12LL*FullBlock){message("North: ammunition inventory full");return;}
    if(bag[Iron]<std::int64_t(offer.iron)*FullBlock ||
       bag[Copper]<std::int64_t(offer.copper)*FullBlock ||
       bag[Quartz]<std::int64_t(offer.quartz)*FullBlock){
        message("North requires more iron, copper or quartz");return;
    }
    bag[Iron]-=std::int64_t(offer.iron)*FullBlock;
    bag[Copper]-=std::int64_t(offer.copper)*FullBlock;
    bag[Quartz]-=std::int64_t(offer.quartz)*FullBlock;
    if(northShopRow==0)++magazineLevel;
    else if(northShopRow==1)++damageLevel;
    else if(northShopRow==2)autoFireEnabled=true;
    else bag[PulseRounds]+=12*FullBlock;
    message(std::string("North installed: ")+offer.name);
}

void Game::reloadRifle(){
    if(!armed || weapon!=PulseRifle)return;
    if(rifleReloadRemaining>0)return;
    if(rifleLoaded>=magazineCapacity()){message("Rifle magazine already full");return;}
    if(int(bag[PulseRounds]/FullBlock)<=rifleLoaded){message("No spare pulse rounds. Craft more at a Prism Press.");return;}
    rifleReloadRemaining=0.85;
    message("Reloading pulse rifle...");
}
void Game::controllerContextAction(){
    if(!wantsCapture() || scoutSub.piloting)return;
    if(armed && weapon==PulseRifle){reloadRifle();return;}
    // X without an equipped rifle opens a real local crafting workstation.
    if(level>=0){openWorkshop(Workshop::Workbench);return;}
    if(deviceTarget && length(deviceTarget->v()-feet)<6.5){
        if(*deviceTarget==CraftTable){openWorkshop(Workshop::Workbench);return;}
        if(*deviceTarget==CampStation){openWorkshop(built?Workshop::Machine:Workshop::Workbench);return;}
        const auto it=devices.find(*deviceTarget);
        if(it!=devices.end()){
            if(it->second.id==PrismPress){openWorkshop(Workshop::Press,*deviceTarget);return;}
            if(it->second.id==HouseBuilder){openWorkshop(Workshop::House,*deviceTarget);return;}
            if(it->second.id==Fabricator){openWorkshop(Workshop::Machine,*deviceTarget);return;}
        }
    }
    if(camp())openWorkshop(Workshop::Workbench);
    else if(nearCrafter())openWorkshop(Workshop::Machine);
    else openWorkshop(Workshop::Workbench);
}
void Game::controllerInteractOrAscend(){
    if(!wantsCapture())return;
    if(level>=0){focus();if(useGoblinSocial())return;if(target && furniture(target->id)){key(platform::E);return;}}
    key(level>=0?platform::B:platform::E);
}

bool Game::nearCrafter() const{
    if(level>=0)return false;
    if(length(CampStation.v()+Vec{0.5,0,0.5}-feet)<6)return true;
    return std::any_of(devices.begin(),devices.end(),[&](const auto& entry){
        return entry.second.id==Fabricator && length(entry.first.v()-feet)<6;
    });
}

void Game::craft(){
    const auto& plan=recipes[recipe];
    if(!visibleRecipe(recipe)){message("Use the station for this recipe");return;}
    if(workshop==Workshop::House){
        if(!workshopCell || !devices.contains(*workshopCell) || length(feet-workshopCell->v())>6 ||
            housePower(*workshopCell)<0.025){message("House Builder needs 25 mW of steady power");return;}
    }else if(prismRecipe(plan.makes)){
        const bool press=level<0 && std::any_of(devices.begin(),devices.end(),[&](const auto& entry){
            return entry.second.id==PrismPress && length(entry.first.v()-feet)<6;
        });
        if(!press){message("Mount a Prism Press within 6 m");return;}
    }else if(machineRecipe(plan.makes)){
        if(!nearCrafter()){message("Use camp's Machine Crafter or mount one within 6 m");return;}
    }else if(!camp() && !homestead::portableRecipe(plan.makes) && plan.makes!=Pick){message("Craft at camp");return;}
    if(plan.makes==North && (bag[North] || std::any_of(devices.begin(),devices.end(),[](const auto& item){return item.second.id==North;}))){message("There is only one North");return;}
    if(plan.makes==Tempering && (!bag[Pick] || bag[IronPick])){
        message("Requires a stone pick without an iron pick");return;
    }
    if((plan.makes==PulsePistol || plan.makes==PulseRifle || plan.makes==PowerPack) && bag[plan.makes]){
        message("You already made this");return;
    }
    if((plan.kiln && !bag[Kiln]) || (plan.power && !built)){message("Prerequisite missing");return;}
    if((plan.makes==Pick || plan.makes==Kiln || plan.makes==IronPick) && bag[plan.makes]){
        message("You already made this");return;
    }
    for(const auto& [id,qty]:plan.cost)if(bag[id]<std::int64_t(qty)*FullBlock){
        message(std::string("Need ")+std::to_string(qty)+" "+materialName(id));return;
    }
    const int output=plan.makes==Tempering?IronPick:plan.makes==Generator?CrankGenerator:plan.makes;
    const int count=(plan.makes==Tempering || plan.makes==Generator)?1:plan.count;
    auto remaining=bag[output];
    for(const auto& [id,qty]:plan.cost)if(id==output)remaining-=std::int64_t(qty)*FullBlock;
    if(!homestead::canReceive(remaining,count)){message("Inventory full");return;}
    for(const auto& [id,qty]:plan.cost)bag[id]-=std::int64_t(qty)*FullBlock;
    if(plan.makes==Tempering){
        bag[Pick]=0;bag[IronPick]+=FullBlock;
        message("Tempered pick now has infinite durability");
    }else if(plan.makes==Generator){
        built=true;
        bag[CrankGenerator]+=FullBlock;
        selectMaterial(CrankGenerator);
        message("Crank generator ready to place");crafting=false;
    }else{
        bag[plan.makes]+=std::int64_t(plan.count)*FullBlock;
        if(plan.makes==Pick)pickUses=96;
        auto slot=std::find(placement.begin(),placement.end(),plan.makes);
        if(slot!=placement.end())selected=int(slot-placement.begin());
        message(std::string("Built ")+plan.label);
    }
    updateLesson();
}
int Game::awardLoot(int maxCount){
    // Include all player items, but exclude terrain internals and duplicate uniques.
    constexpr auto items=std::to_array<int>({Dirt,Stone,Timber,Clay,CopperOre,IronOre,Coal,Lodestone,Sand,Quartz,
        CampTile,Pick,Kiln,Copper,Iron,Coil,Crank,Magnet,Cable,Lamp,Switch,IronPick,Quarry,North,Fabricator,
        PulseRounds,PowerPack,Door,Seat,Lantern,Plank,RoofTile,PrismPress,
        PulseCrystal,PulseRifle,ResourceWell,HouseBuilder,MeadowGate,QuartzGate,CrankGenerator,SolarPanel});
    const auto draw=[&]{
        std::uint64_t v=(lootState+=0x9e3779b97f4a7c15ULL);
        v=(v^(v>>30))*0xbf58476d1ce4e5b9ULL;
        v=(v^(v>>27))*0x94d049bb133111ebULL;
        return v^(v>>31);
    };
    for(std::size_t attempt=0;attempt<items.size();attempt++){
        const int item=items[draw()%items.size()];
        if(item==North && std::any_of(devices.begin(),devices.end(),[](const auto& d){return d.second.id==North;}))continue;
        if((item==MeadowGate && gates[0]) || (item==QuartzGate && gates[1]))continue;
        const bool unique=item==North || item==MeadowGate || item==QuartzGate ||
            item==PulseRifle || item==Pick || item==IronPick || item==Kiln || item==PowerPack;
        if(unique && bag[item])continue;
        const auto count=unique?1:1+draw()%maxCount;
        bag[item]=std::min(std::int64_t(999999)*FullBlock,bag[item]+std::int64_t(count)*FullBlock);
        if(item==Pick)pickUses=96;
        message("Found "+std::to_string(count)+" "+materialName(item));
        return item;
    }
    bag[Stone]=std::min(std::int64_t(999999)*FullBlock,bag[Stone]+FullBlock);
    message("Found 1 Stone");
    return Stone;
}

void Game::rollLoot(){
    if(rollCooldown>0)return;
    rollCooldown=1.4;
    awardLoot(8);
}

void Game::setDaytime(bool daytime){
    if(navigating())return;
    if(modernWorld){
        solarClock=daytime?solarcycle::CycleSeconds*.5:0;
        night=solarcycle::at(solarClock).night;
    }else night=!daytime;
    refreshGrid();
}
void Game::shiftSolarTime(int halfHours){
    if(navigating() || !modernWorld || halfHours==0)return;
    solarClock=solarcycle::wrap(solarClock+double(halfHours)*solarcycle::CycleSeconds/48.0);
    const bool nowNight=solarcycle::at(solarClock).night;
    if(nowNight!=night){night=nowNight;refreshGrid();}
}
void Game::key(int key) {
    if(coopDrawer){coopDrawerKey(key);return;}
    if(key==platform::V&&voicePTT())return;
    if(coopSession&&wantsCapture()&&coopRadioKey(key))return;
    if(coopDowned()&&!paused&&key!=platform::Escape){if(key==platform::E)message("SOS | await teammate revive");return;}
    if(coopSession&&wantsCapture()&&key==platform::B&&coopPlaceTeamSite())return;
    if(coopGuest()&&wantsCapture()&&key!=platform::Escape){
        if(key==platform::E)coopAction();
        else if(key==platform::F)flashlight=!flashlight;
        else if(key==platform::I)coopGuestEdit(false);
        else if(key==platform::G)coopChestAction(true);
        else if(key==platform::Plus)wheel(1);
        else if(key==platform::Minus)wheel(-1);
        return;
    }
    using namespace platform;
    if(commandWheelOpenFlag){
        if(key==platform::Escape || key==T){commandWheelOpenFlag=false;return;}
        if(key==Enter || key==Space){executeCommandWheel();return;}
        if(key==Left)selectCommandWheel(3);
        else if(key==Right)selectCommandWheel(0);
        else if(key==Up)selectCommandWheel(1);
        else if(key==Down)selectCommandWheel(4);
        return;
    }
    if(objectInspection){
        if(key==platform::Escape || key==K || key==Enter){objectInspection=false;return;}
        if(key==Left)rotateInspection(-.14,0);
        if(key==Right)rotateInspection(.14,0);
        if(key==Up)rotateInspection(0,.14);
        if(key==Down)rotateInspection(0,-.14);
        return;
    }
    if(northTerminal){
        if(key==platform::Escape || key==E)northTerminal=false;
        else if(key==Up)northShopRow=std::max(0,northShopRow-1);
        else if(key==Down)northShopRow=std::min(9,northShopRow+1);
        else if(key==Enter)purchaseNorth();
        return;
    }
    if(gamepadBindingCapture){
        if(key==platform::Escape)gamepadBindingCapture=false;
        return;
    }
    if(bindingCapture){bindInput(key);return;}
    if(settingsPage){
        if(key==platform::Escape){settingsPage=settingsPage==1?0:1;return;}
        if(settingsPage==1){
            if(key==T)settingsPage=2;
            if(key==G)settingsPage=3;
            if(key==M)tuxedoKittenMeow();
            if(key==D){settingsPage=4;dualSenseRow=0;}
            if(key==Enter){
                if(settingsRow==9)settingsPage=2;
                else if(settingsRow==10)settingsPage=3;
                else if(settingsRow==11)tuxedoKittenMeow();
                else if(settingsRow==12){settingsPage=4;dualSenseRow=0;}
            }
            if(key==Up)settingsRow=std::max(0,settingsRow-1);
            if(key==Down)settingsRow=std::min(12,settingsRow+1);
            if(key==Left || key==Right){
                const int dir=key==Right?1:-1;
                if(settingsRow==0)sensitivity=std::clamp(sensitivity+dir*.1,.4,2.6);
                else if(settingsRow==1)joystickSensitivity=std::clamp(joystickSensitivity+dir*.1,.35,3.);
                else if(settingsRow==2)renderer.renderScale(std::clamp(renderer.renderScale()+dir*5,25,200));
                else if(settingsRow==3)gyroAimMode=std::clamp(gyroAimMode+dir,0,2);
                else if(settingsRow==4)gyroAimSensitivity=std::clamp(gyroAimSensitivity+dir*.1,.2,3.);
                else if(settingsRow==5)gyroInspectEnabled=dir>0;
                else if(settingsRow==6)gyroInspectSensitivity=std::clamp(gyroInspectSensitivity+dir*.1,.2,3.);
                else if(settingsRow==7)gyroInvertYaw=dir>0;
                else if(settingsRow==8)gyroInvertPitch=dir>0;
            }
        }else if(settingsPage==4){
            if(key==Up)dualSenseRow=std::max(0,dualSenseRow-1);
            if(key==Down)dualSenseRow=std::min(5,dualSenseRow+1);
            if(key==Left||key==Right||key==Enter){
                const int direction=key==Left?-1:1;
                if(dualSenseRow==0)gyroVehicleEnabled=direction>0;
                else if(dualSenseRow==1)gyroVehicleSensitivity=std::clamp(gyroVehicleSensitivity+direction*.1,.2,3.);
                else if(dualSenseRow==2)gyroDeadzone=std::clamp(gyroDeadzone+direction*.005,.005,.18);
                else if(dualSenseRow==3)gyroInvertRoll=direction>0;
                else if(dualSenseRow==4)advancedTouchEnabled=direction>0;
                else if(dualSenseRow==5)touchSensitivity=std::clamp(touchSensitivity+direction*.1,.5,2.);
            }
        }else if(settingsPage==3){
            if(key==Up)graphicsRow=graphicsui::step(graphicsRow,-1);
            if(key==Down)graphicsRow=graphicsui::step(graphicsRow,1);
            if(key==Tab)graphicsRow=graphicsui::column(graphicsRow);
            if(key==Left)renderer.graphics().adjust(graphicsRow,-1);
            if(key==Right || key==Enter)renderer.graphics().adjust(graphicsRow,1);
            if(key==Backspace){
                const int selectedBackend=renderer.graphics().backend;
                renderer.graphics()=GraphicsOptions{};
                renderer.graphics().backend=selectedBackend;
            }
            if(key>=One && key<One+graphicsui::Presets){
                renderer.graphics().preset(key-One);
                if(key==Five)graphicsRow=9; // Point to the editable cap, not a promised FPS.
            }
        }else{
            if(key==Tab){
                controlTab=1-controlTab;
                bindingCapture=gamepadBindingCapture=false;
                return;
            }
            if(controlTab==0){
                if(key==Up)bindingRow=std::max(0,bindingRow-1);
                if(key==Down)bindingRow=std::min(int(input::actions.size())-1,bindingRow+1);
                if(key==Enter && input::actions[bindingRow].first!=G)bindingCapture=true;
                if(key==Backspace){
                    bindings->reset();
                    if(!bindings->save())message("Could not save controls");
                }
            }else{
                if(key==Up)gamepadRow=std::max(0,gamepadRow-1);
                if(key==Down)gamepadRow=std::min(int(gamepad::actions.size())-1,gamepadRow+1);
                if(key==Enter && !gamepad::reserved(gamepad::actions[gamepadRow].role)){
                    if(gamepadConnected)gamepadBindingCapture=true;
                    else message("Connect a controller to remap");
                }
                if(key==Backspace){
                    gamepadBindings->reset();
                    if(!gamepadBindings->save())message("Could not save controller controls");
                }
            }
        }
        return;
    }
    if(map&&surveyReady&&surveyPage==SurveyPage::Map&&(key==platform::Plus||key==platform::Minus)){
        setSurveyScale(survey_nav::scaleStep(surveyMapScale,key==platform::Plus?1:-1));
        return;
    }
    if(map&&waypointPicking){
        if(key==platform::Escape){waypointPicking=false;return;}
        if(key==platform::M){waypointPicking=false;map=false;return;}
        if(key==platform::Left)waypointX=std::max(0.,waypointX-.025);
        if(key==platform::Right)waypointX=std::min(1.,waypointX+.025);
        if(key==platform::Up)waypointZ=std::max(0.,waypointZ-.025);
        if(key==platform::Down)waypointZ=std::min(1.,waypointZ+.025);
        if(key==platform::Enter||key==platform::Space)commitSurveyWaypoint(waypointX,waypointZ);
        return;
    }
    if(key==platform::Escape) {
        if(machineConsole){machineConsole.reset();}
        else if(inventory){inventory=false;}
        else if(crafting||materials||electrical||map){crafting=materials=electrical=map=false;}
        else {paused=!paused;if(paused)pauseSelection=0;}
        return;
    }
    if(paused){
        if(key==C&&modernWorld){openCoopDrawer();return;}
        if(key==T){settingsPage=1;return;}
        if(key==Q || (key==W && !worldTitle.empty())){
            if(save()){
                saveFile.clear();
                done=key==Q;
                pickWorld=key==W;
            }else message("Could not save this world. Your session is still open.");
            return;
        }
        if(key==Up)pauseSelection=std::max(0,pauseSelection-1);
        if(key==Down&&modernWorld&&pauseSelection>=4)pauseSelection=5;
        else if(key==Down)pauseSelection=std::min(4,pauseSelection+1);
        if(key==Enter){
            // Every visible pause option is reachable without a keyboard.
            // Preserve the same save-or-stay path as the original shortcuts.
            switch(pauseSelection){
                case 0:paused=false;break;
                case 1:this->key(R);break;
                case 2:this->key(T);break;
                case 3:toggleFullscreenFromMenu=true;break;
                case 4:this->key(worldTitle.empty()?Q:W);break;
                case 5:openCoopDrawer();break;
            }
            return;
        }
        if(key==R)returnToCamp();
        return;
    }
    if(inventory){
        if(key==Tab){inventory=false;return;}
        // Controller arrows and keyboard arrows browse actual owned items;
        // empty slots are never focus targets.
        std::vector<int> owned;
        for(int id=1;id<ItemLimit;++id)if(bag[id]>0)owned.push_back(id);
        if(!owned.empty()){
            inventoryFocus=std::clamp(inventoryFocus,0,int(owned.size())-1);
            if(key==Up)inventoryFocus=std::max(0,inventoryFocus-1);
            if(key==Down)inventoryFocus=std::min(int(owned.size())-1,inventoryFocus+1);
            if(key==Left)inventoryFocus=std::max(0,inventoryFocus-16);
            if(key==Right)inventoryFocus=std::min(int(owned.size())-1,inventoryFocus+16);
            if(key==Enter || key==Space){
                const int id=owned[std::size_t(inventoryFocus)];
                if(std::find(placement.begin(),placement.end(),id)!=placement.end()){
                    selectMaterial(id);
                    inventory=false;
                }else message("This item is stored but cannot be placed");
            }
        }
        return;
    }
    if(machineConsole){operateMachine(key);return;}
    if(crafting){
        if(key==C)crafting=false;
        if(key==Up || key==W || key==Down || key==S){
            const int direction=(key==Up || key==W)?-1:1;
            for(int next=recipe+direction;next>=0 && next<int(recipes.size());next+=direction){
                if(visibleRecipe(next)){recipe=next;break;}
            }
        }
        if(key==Enter || key==Space)craft();
        return;
    }
    if(materials){
        const int end=int(buildPalette.size())-1;
        if(key==H){materials=false;return;}
        if(key==Left || key==A)picker=std::max(0,picker-1);
        if(key==Right || key==D)picker=std::min(end,picker+1);
        if(key==Up || key==W)picker=std::max(0,picker-2);
        if(key==Down || key==S)picker=std::min(end,picker+2);
        if(key==Enter){
            const int item=buildPalette[picker];
            constructionMode=homestead::buildingMaterial(item) && !(constructionMode && item==placement[selected]);
            selectMaterial(item);materials=false;
            if(constructionMode)message("Grid build: select again in Materials to return to sculpting");
        }
        return;
    }
    if(electrical){
        if(key==R || key==Enter)electrical=false;
        if(key==Up || key==W)generator.rpm=std::min(240.0,generator.rpm+10);
        if(key==Down || key==S)generator.rpm=std::max(0.0,generator.rpm-10);
        if(key==Left)generator.turns=std::max(1,generator.turns-4);
        if(key==Right)generator.turns=std::min(80,generator.turns+4);
        if(key==I)generator.test=!generator.test;
        if(key==M)generator.field=generator.field==0.08?0.32:generator.field==0.32?0:0.08;
        return;
    }
    if(map){
        if(key==M){map=false;return;}
        if(surveyReady && (key==Left || key==Right || key==Tab)){
            using enum field_ui::Direction;
            setSurveyPage(field_ui::adjacent(surveyPage,key==Tab?Cycle:key==Right?Next:Previous));
        }else if(surveyPage==SurveyPage::Workshop){
            if(key==Up || key==Down){
                fieldKitRow=std::clamp(fieldKitRow+(key==Up?-1:1),0,WorkshopCount-1);
                fieldKitNotice.clear();
            }
            if(key==Enter || key==Space)buyFieldKit();
        }else if(surveyPage==SurveyPage::Map){
            if(!surveyReady)return;
            if(key==Up||key==Down){
                const auto enabled=[&](int choice){return choice==1||choice==3||
                    (choice==0&&scoutSub.position&&!scoutSub.piloting)||
                    (choice==2&&personalWaypoint.point);};
                for(int i=0;i<4;++i){
                    surveyMapAction=(surveyMapAction+(key==Down?1:3))%4;
                    if(enabled(surveyMapAction))break;
                }
            }
            if(key==Enter||key==Space)chooseSurveyAction(surveyMapAction);
        }else if(surveyPage==SurveyPage::Journal){
            if(key==Up)journalRow=std::max(0,journalRow-1);
            if(key==Down)journalRow=std::min(threads::Count-1,journalRow+1);
            if(key==Enter || key==Space)toggleJournalTrack();
        }else if(surveyPage==SurveyPage::Dispatch){
            if(key==Up||key==Down){
                dispatchRow=std::clamp(dispatchRow+(key==Up?-1:1),0,keeper_dispatch::Count-1);
                dispatchNotice.clear();
            }
            if(key==Enter||key==Space)activateDispatch();
        }
        return;
    }
    if(scoutSub.piloting){
        if(key==E)scoutInteract();
        else if(key==F)flashlight=!flashlight;
        else if(key==M)openSurvey();
        return;
    }
    if(key==T){openCommandWheel();return;}
    if(key==K){beginInspection();return;}
    if(key==Plus)wheel(1);
    if(key==Minus)wheel(-1);
    if(key==F3)debug=!debug;
    if(key==V){flying=!flying;vertical.reset();message(flying?"Flight on  |  "+bindings->name(Space)+" up, "+bindings->name(Q)+" down":"Flight off");}
    if(key>=One && key<=Seven)selected=key-One;
    if(key==LeftBracket || key==RightBracket){
        const int count=int(placement.size()),step=key==RightBracket?1:-1;
        for(int i=1;i<=count;i++){
            const int slot=(selected+count+step*i)%count;
            if(bag[placement[slot]]>0){selectMaterial(placement[slot]);break;}
        }
    }
    if(key==H){
        if(deviceTarget && devices.contains(*deviceTarget) && devices.at(*deviceTarget).id==Quarry &&
           !mounted(placement[selected])){
            auto& machine=devices.at(*deviceTarget);
            selectMachineMaterial(machine,placement[selected]);
            return;
        }
        const auto found=std::find(buildPalette.begin(),buildPalette.end(),placement[selected]);
        picker=found==buildPalette.end()?0:int(found-buildPalette.begin());
        materials=true;
    }
    if(key==C)openWorkshop(Workshop::Workbench);
    if(key==X){
        if(!ownsWeapon()){message("Craft a weapon at the Prism Press");return;}
        if(armed){armed=false;sightOn=false;aiming=false;sightBlend=0;message("Weapon holstered");return;}
        weapon=PulseRifle;armed=true;sightOn=true;message("Pulse Rifle equipped");return;
    }
    if(key==Z){
        if(constructionActive() && level<0 && homestead::basicFurniture(placement[selected])){
            constructionTurn=(constructionTurn+1)%4;
            message("Fixture rotation "+std::to_string(constructionTurn*90)+" degrees");
        }else if(!armed){
            constructionMode=!constructionMode;
            message(constructionMode?"Grid build enabled":"Sculpt mode enabled");
        }else message("Rifle optic is permanently installed");
        return;
    }
    if(key==B && level>=0){ascend();return;}
    if(key==E){
        if(coopSession&&coopAction())return;
        if(useFractal())return;
        if(recoverKeelPlate() || recoverEchoRecorder() || scoutInteract() || useSignalStation() || useTideDesk() || readSmallRoad() || useRefuge() || observeGarden() || observeTidePoolMark() || readKeeperSign())return;
        const int oldFamily=family,oldLevel=level;
        const Vec point=deviceTarget?deviceTarget->v()+Vec{.5,.5,.5}:camera();
        if(interact(true)){if(oldFamily==family && oldLevel==level)noticeWitness(point);return;}
    }
    if(key==F)flashlight=!flashlight;
    if(key==I)requestMining(true);
    if(key==Tab){
        inventory=true;
        inventoryFocus=0;
        const int equipped=placement[selected];
        for(int id=1;id<ItemLimit;++id){
            if(bag[id]>0){
                if(id==equipped)break;
                ++inventoryFocus;
            }
        }
        int count=0;
        for(int id=1;id<ItemLimit;++id)if(bag[id]>0)++count;
        inventoryFocus=count>0?std::clamp(inventoryFocus,0,count-1):0;
    }
    if(key==G){if(coopSession&&coopChestAction(true))return;rollLoot();}
    // Keyboard players must also be able to reload the new rifle magazine.
    // Unarmed R retains its existing generator and machine-control action.
    if(key==R && armed && weapon==PulseRifle){reloadRifle();return;}
    if(key==R){
        if(deviceTarget==CampStation && !devices.contains(CampStation))openWorkshop(Workshop::Machine,CampStation);
        else if(deviceTarget)toggleSwitch();
        else if(atGenerator())electrical=true;
    }
    if(key==M && level<0)openSurvey();
    if(key==P)setDaytime(night);
}
bool Game::interact(bool directKey){
    focus();
    if(directKey && useGoblinSocial())return true;
    if(useGoblinChest())return true;
    if(level>=0 && target && furniture(target->id)){
        const int next=alternateFurniture(target->id);
        if(next!=target->id){
            const auto lower=target->cell.v();
            if(next==Door && World::playerBox(innerFeet,innerSize(),hullHeight()).intersects({lower,lower+Vec{1,1,1}})){
                message("Step clear of the door");return true;
            }
            layer(family,level).set(target->cell,next);
            focus();
            return true;
        }
    }
    if(level<0){
        focus();
        if(deviceTarget){
            if(*deviceTarget==CraftTable){openWorkshop(Workshop::Workbench,CraftTable);return true;}
            if(*deviceTarget==CampStation && !devices.contains(CampStation)){openWorkshop(Workshop::Machine,CampStation);return true;}
            const auto machine=devices.find(*deviceTarget);
            if(machine!=devices.end()){
                if(machine->second.id==CrankGenerator){electrical=true;return true;}
                if(workshopRecipe(machine->second.id)){machineConsole=deviceTarget;return true;}
                if(machine->second.id==Fabricator || machine->second.id==PrismPress || machine->second.id==HouseBuilder || machine->second.id==North || machine->second.id==Switch){toggleSwitch();return true;}
                if(alternateFurniture(machine->second.id)!=machine->second.id){
                    const bool nextClosed=!machine->second.closed;
                    const auto player=World::playerBox(feet,body(),hullHeight());
                    const auto blocked=[&](const auto& entry){
                        return player.intersects(expedition::furnitureVolume(entry.second.id,entry.first.v(),!nextClosed,entry.second.quarterTurn));
                    };
                    auto mate=devices.end();
                    if(machine->second.id==Door && machine->second.doorPart){
                        auto candidate=devices.find(homestead::partner(machine->first,machine->second.doorPart));
                        if(candidate!=devices.end() && candidate->second.id==Door &&
                           homestead::validDoorPair(machine->second.doorPart,candidate->second.doorPart))mate=candidate;
                    }
                    if(blocked(*machine) || (mate!=devices.end() && blocked(*mate))){
                        message("Step clear of the furniture");return true;
                    }
                    machine->second.closed=nextClosed;
                    if(mate!=devices.end())mate->second.closed=nextClosed;
                    dirtyGrid=true;focus();return true;
                }
            }
        }
    }
    if(level==expedition::Village){
        const auto eye=camera(),dir=viewDirection(yaw,pitch);
        auto& residents=wildlife(family,level);
        auto& folks=residents.elves;
        constexpr std::array lines={
            "Aurel: Welcome, Delbert. There's a bed of quartz past the last lantern.",
            "Mira: We build around the trees. Their roots hold the whole village up.",
            "Lethan: Beyond the banners, stay on the lit trail. Crawlers hide among the roots.",
            "Sable: Cedar chairs are for guests. You're welcome by the lantern."};
        double best=4;
        int choice=-1;
        for(int i=0;i<int(folks.size());i++){
            if(residents.missingElves[i])continue;
            const auto offset=folks[i].feet+Vec{0,1.38,0}-eye;
            const double d=length(offset);
            if(d<best && dot(unit(offset),dir)>0.94){best=d;choice=i;}
        }
        if(choice>=0){
            creatureVoice(choice,false,0,.75,true);noticeWitness(folks[choice].feet+Vec{0,1,0});
            message(lines[choice]);return true;
        }
    }
    if((directKey || gateTarget || (level>=0 && length(innerFeet-micro::Descent)<2.0)) && descend(true))return true;
    if(deviceTarget==Port){electrical=true;return true;}
    return false;
}
void Game::selectMaterial(int id) {
    const auto it=std::find(placement.begin(),placement.end(),id);
    if(it==placement.end())return;
    selected=int(it-placement.begin());
    message(std::string("Selected ")+materialName(id));
}

void Game::button(int button,bool modifier) {
    if(coopDowned())return;
    if(coopGuest()){
        if(wantsCapture()&&button==1)coopGuestEdit(false);
        if(wantsCapture()&&button==3)coopGuestEdit(true);
        return;
    }
    if(!wantsCapture() || scoutSub.piloting)return;
    if(button==1){
        if(armed)fire();
        else requestMining(false);
    }
    if(button==2){
        focus();
        if(target)selectMaterial(furniture(target->id)?furnitureBase(target->id):harvestMaterial(target->id));
    }
    if(button==3 && (!armed || modifier)){
        miningStroke.cancel();
        const auto before=level<0?world.revision():layer(family,level).blocks().revision();
        const int oldFamily=family,oldLevel=level;
        const Vec point=target?camera()+viewDirection(yaw,pitch)*target->distance:camera();
        focus();
        if(constructionActive() && (!gateTarget && (!deviceTarget || constructionCell())))place(true);
        else if(!interact(false))place(modifier && !armed);
        if(oldFamily==family && oldLevel==level && before!=(level<0?world.revision():layer(family,level).blocks().revision()))noticeWitness(point);
    }
}

void Game::updateLesson() {
    auto has=[&](int id,int qty=1){return bag[id]>=std::int64_t(qty)*FullBlock;};
    if(built){lesson=7;return;}
    if(has(Pick))lesson=std::max(lesson,2);
    if((has(CopperOre,4)&&has(IronOre,4)&&has(Clay,4)&&has(Lodestone,2))||has(Kiln))lesson=std::max(lesson,3);
    if(has(Kiln)&&(has(Coal,4)||has(Copper)||has(Iron)||has(Coil)||has(Crank)))lesson=std::max(lesson,4);
    if(has(Coil)&&has(Crank)&&has(Magnet))lesson=std::max(lesson,5);
    if(lesson==0 && has(Timber,2) && has(Stone,3))lesson=1;
}
void Game::frameDuration(double elapsed){
    horizon::profile.recordFrame(elapsed);
    if(elapsed>0 && elapsed<0.5)
        frameSeconds=std::lerp(frameSeconds>0?frameSeconds:elapsed,elapsed,1-std::exp(-elapsed*4));
}

void Game::update(double dt,const Motion& controls,double elapsed) {
    if(coopSession){
        coopTick(dt);
        if(coopGuest()){
            if(coopSession->ready()&&wantsCapture()){
                auto own=coopSession->localSlot();
                const auto& roster=coopSession->roster();
                const bool riding=own<4&&roster[own]&&(roster[own]->posture==scale::net::Posture::Perched||
                    roster[own]->posture==scale::net::Posture::Navigator);
                if(!riding&&!coopDowned())movement(std::min(dt,.05),controls);
                world.streamInteractive(floorCell(feet),precision>=6?1:3,{});
                focus();
            }
            statusTime=std::max(0.0,statusTime-dt);
            return; // Host is sole AI, terrain transaction, and world-clock authority.
        }
    }
    const Vec cueStart=feet;
    const int cueLevel=level;
    const bool cuePilot=scoutSub.piloting;
    if(!paused)rollCooldown=std::max(0.0,rollCooldown-dt);
    if(!paused && rifleReloadRemaining>0){
        rifleReloadRemaining=std::max(0.0,rifleReloadRemaining-dt);
        if(rifleReloadRemaining==0){
            rifleLoaded=std::min(magazineCapacity(),int(bag[PulseRounds]/FullBlock));
            message("Pulse rifle reloaded  |  "+std::to_string(rifleLoaded)+"/"+std::to_string(magazineCapacity()));
        }
    }
    fireCooldown=std::max(0.,fireCooldown-dt);
    statusTime=std::max(0.0,statusTime-dt);
    if(portalZoom && (!ownsWeapon() || (level<0?entrance()<0:length(innerFeet-micro::Descent)>3.1)))
        portalZoom=false;
    if(!wantsCapture()){smoothInput={};footstepGait.reset();miningStroke.cancel();}
    if(!paused){
        const bool crewRiding=coopSession&&coopSession->hosting()&&coopSession->roster()[0]&&
            (coopSession->roster()[0]->posture==scale::net::Posture::Perched||coopSession->roster()[0]->posture==scale::net::Posture::Navigator);
        if(wantsCapture()&&!crewRiding&&!coopDowned()){
            const int steps=std::max(1,int(std::ceil(dt*60)));
            for(int i=0;i<steps;i++)movement(dt/steps,controls);
        }
        if(level<0) {
            const Cell here=survey_atlas::key(parent(floorCell(feet),32));
            if(survey_atlas::chartable(here))static_cast<void>(visited.emplace(here,true));
            // At microscopic scales only the immediate macro context is needed.
            // Streaming a 7x7 forest tile grid adds work without visible benefit.
            world.streamInteractive(floorCell(feet),precision>=6?1:3,
                length(smoothInput)>.2?unit(smoothInput):Vec{std::sin(yaw),0,-std::cos(yaw)});
            if(wantsCapture() && !scoutSub.piloting && !coopDowned())descend(false);
            if(!scoutSub.piloting)focus();
            if(!crawled && feet.x>=72 && feet.x<=82 && feet.y<20 && feet.z>=20 && feet.z<=29){
                crawled=true;message("Survey logged: Quartz chamber");
            }
        }else if(level>=0)focus();
        advanceMining(dt);
        aiming=!scoutSub.piloting && armed && controls.aim && !controls.crouch && wantsCapture();
        if(!armed || scoutSub.piloting)sightBlend=0;
        if(autoFireEnabled && armed && controls.fire && !scoutSub.piloting && wantsCapture() &&
           fireCooldown<=0 && rifleLoaded>0 && rifleReloadRemaining<=0 &&
           bag[PulseRounds]>=FullBlock)fire();
        updateExpedition(dt);
        updateFractalFauna(dt);
        if(wantsCapture()){updateWorldThreads(dt);advanceCoastalFish(dt);}
        updateMicroDistrict();
        updateGoblin(dt);
        updateNorth(dt);
        if(wantsCapture() && combatEnabled)updateForestLife(dt);
        updateWitness(dt);
        workWells(std::clamp(elapsed>=0?elapsed:dt,0.0,5.0));
        const double time=dt*timeRate();
        playTime+=time;
        if(modernWorld){
            solarClock=solarcycle::wrap(solarClock+std::clamp(elapsed>=0?elapsed:dt,0.0,2.0));
            const bool nextNight=solarcycle::at(solarClock).night;
            if(nextNight!=night){night=nextNight;refreshGrid();}
        }
        if(built){
            const int steps=std::max(1,int(std::ceil(time*180)));
            const double stepTime=time/steps;
            double sourceEnergy=0;
            const double inductionLoad=bag[PowerPack] && camp() && battery<expedition::BatteryCapacity?0.055:0;
            for(int i=0;i<steps;i++){
                generator.advance(stepTime,network.conductance+inductionLoad);
                sourceEnergy+=generator.voltage*generator.voltage*stepTime;
            }
            if(level<0){
                workQuarries(time,sourceEnergy);
            }
            if(!wired)for(const auto& [position,ratio]:network.lamps)if(generator.rms2*ratio*ratio/lampOhms>=0.25){
                wired=true;message("First field light");break;
            }
        }
    }
    // Observe actual movement after all displacement owners have completed.
    // The listener medium also applies in the submerged scout cabin; bubbles
    // and swim-stroke audio only follow a moving, input-driven swimmer.
    const bool submerged=modernWorld&&level<0&&!flying&&wantsCapture()&&
        (swimming.active||scoutSub.piloting)&&world.waterAt(camera());
    double stroke=0.;
    if(submerged&&swimming.active&&!scoutSub.piloting&&!cuePilot&&cueLevel==level){
        const auto aim=aimFrame(yaw,pitch);
        const double rise=controls.rise-(controls.crouch?1.:0.);
        const double effort=std::clamp(std::hypot(controls.ahead,controls.across)+std::abs(rise)*.68,0.,1.);
        const Vec direction=unit(Vec{std::sin(yaw),0.,-std::cos(yaw)}*controls.ahead+
            aim.right*controls.across+Vec{0.,rise,0.});
        // A current that moves the swimmer sideways while they push into a
        // wall does not stand in for progress in the active stroke direction.
        const Vec progress=direction*std::max(0.,dot(feet-cueStart,direction));
        stroke=waterCues.advance(dt,true,camera(),aim.right,aim.forward,progress,body(),effort,
            [&](Vec p){return world.waterAt(p);},
            [&](Vec p){return world.seed?campaign_water::current(p,*world.seed):Vec{};});
    }else waterCues.clear();
    if(submerged&&std::isfinite(dt)&&dt>0.)
        marineSnowClock=std::fmod(marineSnowClock+std::min(dt,.05),32.);
    const double hullDrive=submerged&&scoutSub.piloting?
        std::clamp(length(scoutSub.velocity)/5.,0.,1.):0.;
    campaignWaterAudio(submerged,body(),stroke,hullDrive);
    updateHorrorAudio(dt);
    updateLesson();
    if(!paused&&!saveFile.empty()&&(fileTimer+=dt)>7){
        fileTimer=0;
        const bool saved=save(false);
        if(!saved&&!autosaveFailed)message("Autosave failed. The last good save is intact.");
        else if(saved&&autosaveFailed)message("Autosave is working again.");
        autosaveFailed=!saved;
    }
}

std::optional<Cell> Game::findDeposit(Cell machine,int material,int range) const {
    const auto player=World::playerBox(feet,body(),hullHeight());
    const auto footing=Box{player.lo-Vec{0,0.1,0},player.hi};
    for(int radius=1;radius<=range;radius++)
        for(int depth=1;depth<=radius;depth++)
            for(int dz=-radius;dz<=radius;dz++)for(int dx=-radius;dx<=radius;dx++){
                if(std::max({std::abs(dx),std::abs(dz),std::abs(depth)})!=radius)continue;
                const Cell cell=machine+Cell{dx,-depth,dz};
                if(cell.y<=0 || devices.contains(cell+Cell{0,1,0}) ||
                    cell+Cell{0,1,0}==Port || cell+Cell{0,1,0}==CampStation)continue;
                if(footing.intersects({cell.v(),cell.v()+Vec{1,1,1}}))continue;
                const auto sample=world.sample(0,cell);
                if(!sample.solid() || harvestMaterial(sample.id)!=material || protectedMaterial(sample.id))continue;
                bool supports=false;
                for(const auto side:Sides){
                    auto d=devices.find(cell+side);
                    supports|=d!=devices.end() && d->second.normal==side;
                }
                if(supports)continue;
                auto contents=world.composition(0,cell);
                MatterVolume matching=0;
                for(int id=1;id<int(contents.size());++id)if(harvestMaterial(id)==material)matching+=contents[id];
                if(matching==FullVolume && !contents[CampTile] && !contents[Bedrock] && !contents[Water])return cell;
            }
    return {};
}

void Game::workQuarries(double dt,double sourceEnergy){
    if(sourceEnergy<=0 || generator.field==0)return;
    for(const auto& [cell,ratio]:network.quarries){
        auto& device=devices.at(cell);
        if(length(cell.v()-feet)>machineRange || ratio<=0)continue;
        if(device.cycleEnergy<=0){
            if(generator.rms2<0.01)continue;
            device.cycleEnergy=4*std::ceil(generator.rms2/quarryOhms);
        }
        device.energy=std::min(device.cycleEnergy,device.energy+sourceEnergy*ratio*ratio/quarryOhms);
        if(device.energy<device.cycleEnergy)continue;
        device.probeDelay=std::max(0.0,device.probeDelay-dt);
        if(device.probeDelay>0)continue;
        if(auto deposit=findDeposit(cell,device.material,quarryRadius);deposit && world.apply({0,*deposit,Air})<0){
            device.energy=device.cycleEnergy=0;
            bag[device.material]+=FullBlock;
            message(std::string("Quarry +1 ")+materialName(device.material));
        }else device.probeDelay=1.0;
    }
}

void Game::workWells(double dt){
    const auto maxBalance=std::int64_t(FullBlock)*999999;
    for(auto& [cell,well]:devices){
        if(well.id!=ResourceWell || !well.closed)continue;
        well.energy+=dt;
        const auto blocks=static_cast<std::int64_t>(well.energy+1e-9);
        if(!blocks)continue;
        well.energy=std::max(0.0,well.energy-blocks);
        if(bag[well.material]<maxBalance)
            bag[well.material]=std::min(maxBalance,bag[well.material]+blocks*FullBlock);
    }
}

const std::vector<Vec>& Game::cachedTrail(Cell tile){
    static const std::vector<Vec> empty;
    if(!world.seed || !world.sculptedTerrain || tile.x< -64 || tile.x>=64 || tile.z< -64 || tile.z>=64)return empty;
    tile.y=0;
    const auto revision=world.detailVersion({tile*32,tile*32+Cell{32,world.heightLimit(),32}},0);
    if(auto found=trailCache.find(tile);found!=trailCache.end() &&
        found->second.revision==revision && found->second.seed==*world.seed)return found->second.posts;
    world.require(tile.x,tile.z);
    auto& cached=trailCache[tile];cached.revision=revision;cached.seed=*world.seed;
    cached.posts=natural::groundedTrail(world,tile.x,tile.z);
    return cached.posts;
}

bool Game::streamPreviewMesh(Chunks& mesh,Cell chunk){
    // Render-only bridge: exact admitted dry, unedited natural roof shapes.
    // Never infer water, plant silhouettes, authored blocks or unknown cells.
    if(mesh.depth>=0||mesh.streamPreviewRejected||!world.tileReady(chunk.x,chunk.z)||
       world.meshVersion(chunk)!=0||world.exactMeshVersion(chunk)!=0)return false;
    if(mesh.streamPreview.vertices)return true;
    const Cell origin{chunk.x*32,0,chunk.z*32};
    for(int z=0;z<32;++z)for(int x=0;x<32;++x){
        const auto* roof=world.roof(origin+Cell{x,0,z});
        if(!roof||roof->low()<=shore_waterline::SeaY+.25){mesh.streamPreviewRejected=true;return false;}
    }
    Geometry preview;preview.points.reserve(32*32*6);
    for(int z=0;z<32;++z)for(int x=0;x<32;++x){
        const Cell column=origin+Cell{x,0,z};
        const auto& roof=*world.roof(column);
        int id=world.sample(0,column+Cell{0,int(std::ceil(roof.height(.5,.5)))-1,0}).id;
        if(!id||arbor::treeMaterial(id))id=Grass;
        if(id==Water){mesh.streamPreviewRejected=true;return false;}
        terrain::roofTop(preview,roof,{double(x),0,double(z)},id,{.93f,.96f,.95f});
    }
    mesh.streamPreview.uploadTerrain(preview);
    return mesh.streamPreview.vertices!=0;
}

void Game::terrainMesh(Chunks& mesh,Cell chunk,int depth,bool proxyOnly) {
    horizon::Scope timing(horizon::TerrainMesh);
    Geometry near,far,exact,contours,shoreTaper,trees,leafSprigs,openCrown,openSprigs,crownFlourishes,trailPosts,trailSuspended,trailFlames,trailGlass;
    mesh.rootContacts.clear();mesh.postContacts.clear();mesh.lanternPivots.clear();
    const Cell origin{chunk.x*32,0,chunk.z*32};
    const bool forestMesh=modernWorld && world.seed && world.sculptedTerrain;
    // Dual cells at the tile border need one sample from the adjacent tile.
    if(forestMesh)for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx)
        world.require(chunk.x+dx,chunk.z+dz);
    const auto treeSample=[&](Cell root){
        // Most stencil cells contain terrain or air. Reject them using the
        // natural-tree bit before the considerably more costly matter query.
        return world.uneditedTreeMaterial(root);
    };
    const auto treeRevision=world.treeVersion(chunk);
    const int crownTier=proxyOnly?0:arbor::crownTier(renderer.graphics().foliage);
    const bool rebuildTrees=forestMesh && (!mesh.treeReady || mesh.treeVersion!=treeRevision ||
                                          (!proxyOnly && !mesh.treeDetail) ||
                                          (crownTier && crownTier!=mesh.treeCrownTier));
    if(rebuildTrees){
        const Bounds area{origin,origin+Cell{32,world.heightLimit(),32}};
        arbor::mesh(trees,leafSprigs,area,treeSample,!proxyOnly);
        if(crownTier){
            const auto rootRoof=[&](Vec p)->std::optional<double>{
                const Cell c=floorCell(p);
                if(const auto* roof=world.roof(c))return roof->height(p.x-c.x,p.z-c.z);
                return {};
            };
            arbor::mesh(openCrown,openSprigs,area,treeSample,true,&crownFlourishes,crownTier==4,rootRoof);
        }
    }
    // Repeated height, face and proxy queries share the same root-cell
    // samples. This cache is local to one rebuild, never stale after editing.
    constexpr int width=34;
    const int height=world.heightLimit()+2;
    std::vector<Sample> sampled(width*height*width,Sample{Air,-1});
    const auto coarse=[&](Cell root){
        const Cell p=root-origin+Cell{1,1,1};
        if(p.x<0 || p.x>=width || p.z<0 || p.z>=width || p.y<0 || p.y>=height)
            return world.sample(0,root);
        auto& v=sampled[(p.z*height+p.y)*width+p.x];
        if(v.amount<0)v=world.sample(0,root);
        return v;
    };
    // Shared corner samples, calculated once per chunk. A material-only
    // overlay uses these on the actual roof triangles, so no z-fighting or
    // floating path surfaces and no extra physics cells are introduced.
    std::array<float,33*33> pathEdge{};
    pathEdge.fill(-2.f);
    if(forestMesh)for(int z=0;z<=32;++z)for(int x=0;x<=32;++x)
        pathEdge[z*33+x]=float(natural::trailEdge(origin.x+x,origin.z+z,*world.seed));
    const auto nearPath=[&](int x,int z){
        return std::max({pathEdge[z*33+x],pathEdge[z*33+x+1],pathEdge[(z+1)*33+x],pathEdge[(z+1)*33+x+1]})>-.85f;
    };
    const auto shadePath=[&](Geometry& mesh,std::size_t first,int x,int z,int material){
        if(!forestMesh || (material!=Grass && material!=Dirt) || !nearPath(x,z))return;
        const float a=pathEdge[z*33+x],b=pathEdge[z*33+x+1],c=pathEdge[(z+1)*33+x+1],d=pathEdge[(z+1)*33+x];
        for(std::size_t i=first;i<mesh.points.size();++i){
            auto& v=mesh.points[i];
            const float u=std::clamp(v.x-x,0.f,1.f),w=std::clamp(v.z-z,0.f,1.f);
            // Match the roof diagonal, including triangles clipped by a voxel.
            v.u=u>=w?a+(b-a)*u+(c-b)*w:a+(c-d)*u+(d-a)*w;
            v.id=float(TrailSurfaceTexture);
        }
    };
    std::array<std::int8_t,33*33> shoreCorners;
    if(forestMesh)shoreCorners.fill(-1);
    std::array<float,33*33> bedCorners;
    std::array<float,34*34> bedColumns;
    if(forestMesh){bedCorners.fill(-1.f);bedColumns.fill(-1.f);}
    // Each of the four neighboring columns is shared by up to four corners.
    // Cache its conservative depth classification once per chunk rebuild.
    const auto bedColumn=[&](Cell root){
        const Cell p=root-origin+Cell{1,0,1};
        auto& result=bedColumns[p.z*34+p.x];
        if(result>=0.f)return result;
        for(int depth=0;depth<=3;++depth){
            const Cell cell=root-Cell{0,depth,0};
            if(world.altered(cell))return result=0.f;
            const auto sample=coarse(cell);
            if(sample.id==Water&&sample.amount==FullVolume)continue;
            if(depth>0&&sample.solid()&&sample.amount==FullVolume)
                return result=std::array<float,4>{0.f,1.f,.55f,.18f}[depth];
            return result=0.f;
        }
        return result=0.f;
    };
    const auto bedCorner=[&](int x,int z){
        auto& result=bedCorners[z*33+x];
        if(result<0.f)result=shore_waterline::bedCorner(origin.x+x,origin.z+z,bedColumn);
        return result;
    };
    mesh.shoreWaterFaces=mesh.coastalOpticsVertices=0;
    const auto shoreCorner=[&](int x,int z){
        auto& corner=shoreCorners[z*33+x];
        if(corner>=0)return float(corner);
        corner=shore_waterline::touchesBank(origin.x+x,origin.z+z,
            [&](Cell root){
                const auto sample=coarse(root);
                if(!sample.solid())return false;
                // Ignore partial edited leaves here: their exact mesh still
                // owns the fine shore, and this macro mask needn't outlive it.
                if(world.altered(root))return sample.amount==FullVolume;
                if(const auto* roof=world.roof(root);roof&&roof->covers(root.y))
                    // The campaign fills whole water cells up to the next
                    // roof cell. The bank column can be dry even when its
                    // shared shore corner is below the visible water plane.
                    return roof->high()>shore_waterline::WaterCell;
                return sample.amount==FullVolume;
            });
        return float(corner);
    };
    std::unordered_map<Cell,shore_surface::Column,CellHash> shoreColumns;
    const auto shoreColumn=[&](Cell p){
        if(const auto found=shoreColumns.find(p);found!=shoreColumns.end())return found->second;
        shore_surface::Column col;
        const Cell above=p+Cell{0,1,0};
        if(!world.altered(p)&&!world.altered(above)&&!world.altered(p-Cell{0,1,0})){
            const auto block=coarse(p);
            if(block.id==Water&&block.amount==FullVolume&&!coarse(above).amount)
                col.water=true;
            else if(block.id==Sand||block.id==Grass||block.id==Dirt||block.id==Stone||block.id==Clay){
                if(const auto* roof=world.roof(p);roof&&shore_surface::taperBank(*roof))
                    col.bank=*roof;
            }
        }
        return shoreColumns.emplace(p,col).first->second;
    };
    const auto taperWaterline=[&](int x,int z,Geometry& waterline){
        const Cell p=origin+Cell{x,shore_waterline::WaterCell,z};
        const auto col=shoreColumn(p);
        if(!col.bank)return;
        std::array<float,4> contact{},bed{};
        for(std::size_t i=0;i<shore_surface::Corners.size();++i){
            const auto c=shore_surface::Corners[i];
            contact[i]=shoreCorner(x+c.x,z+c.z);
            bed[i]=bedCorner(x+c.x,z+c.z);
        }
        for(unsigned side=0;side<TerrainRoof::faces.size();++side){
            const auto poly=shore_surface::clip(*col.bank,side);
            if(poly.count<3||!shore_surface::connected({p,side},shoreColumn))continue;
            const Vec horizontal{double(x),0.,double(z)};
            const auto first=waterline.points.size();
            for(int i=1;i+1<poly.count;++i)
                waterline.triangle(horizontal+poly.points[0],horizontal+poly.points[i],
                    horizontal+poly.points[i+1],Water,{1,1,1});
            for(std::size_t i=first;i<waterline.points.size();++i){
                auto& vertex=waterline.points[i];
                const double u=vertex.x-x,v=vertex.z-z;
                const float lip=shore_surface::featherBank(col.bank->height(u,v));
                vertex.u=std::max(float(shore_surface::weightedCorner(u,v,contact)),lip);
                vertex.v=shore_waterline::WaterTag+std::max(float(shore_surface::weightedCorner(u,v,bed)),lip);
            }
        }
    };
    const auto wetNeighbor=[&](Cell cell){
        return forestMesh&&shore_waterline::wetNeighbor(cell,coarse,[&](Cell p){return world.altered(p);},
            Water,FullVolume);
    };
    const auto wetLip=[&](Cell root){
        if(!forestMesh || root.y<shore_waterline::WaterCell ||
           root.y>shore_waterline::WaterCell+1)return false;
        root.y=shore_waterline::WaterCell;
        return wetNeighbor(root+Sides[0])||wetNeighbor(root+Sides[1])||
               wetNeighbor(root+Sides[4])||wetNeighbor(root+Sides[5]);
    };
    const auto markCoastalOptics=[&](Geometry& g,std::size_t begin){
        mesh.coastalOpticsVertices+=unsigned(g.points.size()-begin);
        for(std::size_t i=begin;i<g.points.size();++i)g.points[i].id+=shore_waterline::OpticsTag;
    };
    std::optional<TerrainFaces> faces;
    if(!proxyOnly)faces.emplace(Bounds{{0,0,0},{32,world.heightLimit(),32}});
    std::array<int,32*32> elevations{};
    auto terrainSample=[&](Cell root){
        const auto block=coarse(root);
        // A distant proxy may simplify a natural cube. Isolated fine placements
        // stay out of its height map so a tiny chip cannot become a distant tower.
        const bool tree=forestMesh && arbor::treeMaterial(block.id) && block.amount==FullVolume &&
            world.naturalTree(root) && !world.altered(root);
        return block.amount && !tree && (!world.editedChildren(root) || block.amount>=FullVolume/2);
    };
    for(int z=0;z<32;z++) for(int x=0;x<32;x++) {
        int top=world.heightLimit()-1;
        while(top>0 && !coarse(origin+Cell{x,top,z}).amount)top--;
        int silhouette=top;
        while(silhouette>0 && !terrainSample(origin+Cell{x,silhouette,z}))silhouette--;
        elevations[z*32+x]=silhouette;
        if(proxyOnly)continue;
        const Cell column=origin+Cell{x,0,z};
        const auto* profile=world.roof(column);
        if(forestMesh&&profile&&shore_surface::taperBank(*profile))
            taperWaterline(x,z,shoreTaper);
        int firstY=std::max(1,std::min(top-10,depth-11));
        // Looking down from the canopy must not drop the ground below it.
        if(forestMesh && profile)firstY=std::min(firstY,std::max(1,int(std::floor(profile->low()))-1));
        for(int y=firstY;y<=top;y++){
            const Cell local{x,y,z},root=origin+local;
            const auto block=coarse(root);
            if(!block.amount)continue;
            const float tone=0.91f+(CellHash{}(root)&31)*0.0045f;
            const Color tint{tone,tone,tone};
            if(profile && profile->covers(y) && world.altered(root)){
                terrain::editedRoot(exact,world,root,origin.v(),tint,!world.sculptedTerrain);
                continue;
            }
            // A tree root crossing the ground roof needs both a turf plane
            // and its continuous wood mesh. Never clip the tree shell to a
            // terrain cap or paint an entire ground column brown.
            const bool living=forestMesh && arbor::treeMaterial(block.id) && treeSample(root)!=Air;
            if(profile && block.id!=Water && profile->covers(y)){
                const int roofMaterial=living?(profile->high()<24.5?Sand:
                    natural::trailSurface(root.x+.5,root.z+.5,*world.seed)?Dirt:Grass):block.id;
                const auto roofStart=contours.points.size();
                if(forestMesh && living && block.id==Timber){
                    const double rootY=profile->height(.5,.5);
                    if(rootY>=y&&rootY<y+1.)
                        mesh.rootContacts.push_back({{root.x+.5,rootY,root.z+.5},.82f});
                }
                if(profile->low()>=y && profile->high()<=y+1)
                    terrain::roofTop(contours,*profile,{double(x),0,double(z)},roofMaterial,tint);
                else terrain::roofFragment(contours,*profile,{root,0,roofMaterial},origin.v(),tint);
                shadePath(contours,roofStart,x,z,roofMaterial);
                // Resolve wet-contact from actual neighboring water, not
                // height alone. A dry cavern at sea level remains dry.
                if(wetNeighbor(root+Sides[3])||wetLip(root))
                    markCoastalOptics(contours,roofStart);
                for(int side:{0,1,4,5}){
                    const Cell next=root+Sides[side];
                    if(world.altered(next)){
                        terrain::immediateBoundary(contours,world,{root,0,block.id},side,origin.v(),tint);
                        continue;
                    }
                    const auto* adjacent=world.roof(next);
                    if(!adjacent && coarse(next).solid())continue;
                    const auto wallStart=contours.points.size();
                    terrain::roofWall(contours,*profile,adjacent,root,origin.v(),side,roofMaterial,tint);
                    if(wetNeighbor(next)||(next.y==shore_waterline::WaterCell+1&&
                       wetNeighbor(next+Sides[2])))markCoastalOptics(contours,wallStart);
                }
                continue;
            }
            if(living)continue;
            if(world.editedChildren(root)){
                terrain::editedRoot(exact,world,root,origin.v(),tint,!world.sculptedTerrain);
                continue;
            }
            const auto hash=CellHash{}(root);
            if(const auto piece=world.shapedPiece({root,0,block.id})){
                terrain::stone(exact,local.v(),1.0,block.id,tint,*piece);
                continue;
            }
            const bool shape=terrain::mineral(block.id)||terrain::organic(block.id);
            const bool bevel=!world.sculptedTerrain && shape && (!modernWorld || block.id!=Grass) && terrain::bevelCell(hash);
            const unsigned air=(bevel || (!modernWorld && terrain::mineral(block.id)))?
                terrain::exposed([&](Cell d){return coarse(root+d).amount;}):0;
            const bool onFloor=terrain::mineral(block.id) && terrain::onFloor(air) &&
                coarse(root+Sides[2]).amount==FullVolume;
            if(!modernWorld && (air==63 || onFloor)){
                auto& layer=terrain::mineral(block.id)?exact:near;
                terrain::stone(layer,local.v(),1.0,block.id,tint,hash,onFloor);
                continue;
            }
            for(int side=0;side<6;side++){
                const Cell neighbor=root+Sides[side];
                const int material=block.id==Grass && side==2?Dirt:block.id;
                if(world.editedChildren(neighbor)){
                    terrain::immediateBoundary(near,world,{root,0,material},side,origin.v(),tint);
                }else{
                    const auto adjacent=coarse(neighbor);
                    if(adjacent.amount && (adjacent.id!=Water || block.id==Water)){
                        if(const auto* bank=world.leafRoof({neighbor,0,adjacent.id})){
                            const auto start=near.points.size();
                            terrain::immediateBoundary(near,world,{root,0,material},side,origin.v(),tint);
                            if(near.points.size()>start&&forestMesh&&block.id==Water&&profile&&
                               shore_surface::internalSide(root,side,*profile,*bank,shoreColumn,
                                   [&](Cell c){return world.altered(c)||world.editedChildren(c);},
                                   [&](Cell c){const auto s=coarse(c);return s.id==Water&&s.amount==FullVolume;})){
                                for(std::size_t i=start;i<near.points.size();++i)
                                    near.points[i].v=shore_surface::InternalSideTag;
                            }
                        }
                        continue;
                    }
                    if(forestMesh && side==3 && y==shore_waterline::WaterCell &&
                       block.id==Water && block.amount==FullVolume && !adjacent.amount){
                        std::array<float,4> contact{},bed{};
                        for(std::size_t index=0;index<contact.size();++index){
                            const auto corner=shore_waterline::Corners[index];
                            contact[index]=shoreCorner(x+corner.x,z+corner.z);
                            bed[index]=bedCorner(x+corner.x,z+corner.z);
                        }
                        const bool shoreline=*std::max_element(contact.begin(),contact.end())>0.f;
                        if(shoreline||*std::max_element(bed.begin(),bed.end())>0.f){
                            const auto first=near.points.size();
                            near.face(local.v(),1.,side,Water,tint);
                            for(std::size_t v=first;v<near.points.size();++v){
                                auto& vertex=near.points[v];
                                const int dx=vertex.x>x,dz=vertex.z>z;
                                const auto corner=dx?(dz?2:3):(dz?1:0);
                                vertex.u=contact[corner];
                                vertex.v=shore_waterline::WaterTag+bed[corner];
                            }
                            if(shoreline)++mesh.shoreWaterFaces;
                            continue;
                        }
                    }
                    if(bevel && terrain::beveled(air,side))
                        terrain::face(near,local.v(),1.0,side,material,tint,hash,air);
                    else faces->add(local,side,material,block.id!=Water&&
                        (wetNeighbor(neighbor)||(side==3&&wetLip(root))||
                         (side!=2&&side!=3&&neighbor.y==shore_waterline::WaterCell+1&&
                          wetNeighbor(neighbor+Sides[2]))));
                }
            }
        }
    }
    if(faces)mesh.coastalOpticsVertices+=faces->draw(near,origin,1.0,0.91f,0.14f,1.0f,64,world.sculptedTerrain);
    const auto proxyHeight=[&](int x,int z){
        if(x>=0 && x<32 && z>=0 && z<32)return elevations[z*32+x]+1;
        int top=world.heightLimit()-1;
        while(top>0 && !terrainSample(origin+Cell{x,top,z}))top--;
        return top+1;
    };
    // Share the four sample points at the edge of each distant tile.
    // Diagonal facets roll across the landscape without the old tall proxy steps.
    const auto proxyCorner=[&](int x,int z){
        const Cell column=origin+Cell{x,0,z};
        for(const Cell offset:{Cell{0,0,0},Cell{-1,0,0},Cell{0,0,-1},Cell{-1,0,-1}}){
            const auto* roof=world.roof(column+offset);
            if(!roof)continue;
            const int top=int(std::ceil(roof->high()))-1;
            const Cell cap=column+offset+Cell{0,top,0};
            if(!world.altered(cap) || coarse(cap).amount>=FullVolume/2)
                return roof->height(-offset.x,-offset.z);
        }
        return 0.25*(proxyHeight(x-1,z-1)+proxyHeight(x,z-1)+proxyHeight(x-1,z)+proxyHeight(x,z));
    };
    // A coastal tile must retain two distinct physical surfaces: the actual
    // natural roof (including the submerged silt bed) and the level sea.
    // The old coarse far mesh used the ground heights for Water material,
    // turning an entire 4m land quad into a floating/sloping water shelf.
    // Only unedited, entirely admitted natural roof tiles use this visual
    // proxy; authored cells remain under their existing exact mesh policy.
    const bool coastalProxy=forestMesh&&shore_surface::coastalProxyTile(
        world.meshVersion(chunk)!=0||world.exactMeshVersion(chunk)!=0,
        [&](int x,int z){return world.roof(origin+Cell{x,0,z});},
        [&](int x,int z){return shoreColumn(origin+Cell{x,shore_waterline::WaterCell,z});});
    if(coastalProxy){
        for(int z=0;z<32;++z)for(int x=0;x<32;++x){
            const Cell col=origin+Cell{x,0,z};
            const auto& roof=*world.roof(col);
            const Cell p=col+Cell{0,shore_waterline::WaterCell,0};
            const auto cap=col+Cell{0,int(std::ceil(roof.height(.5,.5)))-1,0};
            int mat=coarse(cap).id;
            if(!mat||mat==Water||arbor::treeMaterial(mat))
                mat=roof.high()<24.5?Sand:Grass;
            const Color tint{.93f,.96f,.95f};
            const auto roofStart=far.points.size();
            terrain::roofTop(far,roof,{double(x),0,double(z)},mat,tint);
            shadePath(far,roofStart,x,z,mat);
            const auto surfaceColumn=shoreColumn(p);
            if(surfaceColumn.water||surfaceColumn.bank)markCoastalOptics(far,roofStart);
            if(surfaceColumn.water){
                const auto begin=far.points.size();
                far.face({double(x),double(shore_waterline::WaterCell),double(z)},1.,3,Water,tint);
                for(std::size_t i=begin;i<far.points.size();++i){
                    auto& v=far.points[i];
                    int xx=x+int(v.x>x),zz=z+int(v.z>z);
                    v.u=shoreCorner(xx,zz);
                    v.v=shore_waterline::WaterTag+bedCorner(xx,zz);
                }
            }else if(surfaceColumn.bank)taperWaterline(x,z,far);
        }
    }
    std::array<double,81> surface{};
    for(int z=0;z<=8;z++)for(int x=0;x<=8;x++)surface[z*9+x]=proxyCorner(x*4,z*4);
    if(!coastalProxy)for(int z=0;z<8;z++)for(int x=0;x<8;x++){
        const int y=proxyHeight(x*4+2,z*4+2);
        const Cell column=origin+Cell{x*4+2,0,z*4+2};
        int id=coarse(column+Cell{0,y-1,0}).id;
        if(forestMesh){
            // Proxy geometry follows the ground roof, not the canopy. Its
            // material must come from that same ground surface.
            if(const auto* roof=world.roof(column)){
                const int cap=int(std::ceil(roof->height(.5,.5)))-1;
                id=coarse(column+Cell{0,cap,0}).id;
                if(arbor::treeMaterial(id))id=roof->high()<24.5?Sand:Grass;
                if(roof->high()<24 && y>=24)id=Water;
            }
        }
        const auto point=[&](int xx,int zz){return Vec{xx*4.0,surface[zz*9+xx],zz*4.0};};
        const auto a=point(x,z),b=point(x+1,z),c=point(x+1,z+1),d=point(x,z+1);
        const Color tint{0.93f,0.96f,0.95f};
        const int material=id?id:Stone;
        // Keep the narrow trail visible even on the distant 4m terrain mesh.
        // Use unit material samples but interpolate inside the original proxy
        // triangles: neighboring coarse quads share precisely the same edges.
        bool trailPatch=false;
        if(forestMesh)for(int zz=0;zz<4 && !trailPatch;++zz)for(int xx=0;xx<4;++xx)
            if(nearPath(x*4+xx,z*4+zz)){trailPatch=true;break;}
        if(trailPatch){
            const auto pointFine=[&](int xx,int zz){
                const double u=xx*.25,v=zz*.25;
                double h=std::lerp(std::lerp(a.y,b.y,u),std::lerp(d.y,c.y,u),v);
                // Boundary tiles already use exact unit roof samples along
                // their outer edges. Preserve those same seam vertices.
                if((x==0 && xx==0)||(x==7 && xx==4)||(z==0 && zz==0)||(z==7 && zz==4))
                    h=proxyCorner(x*4+xx,z*4+zz);
                return Vec{x*4.0+xx,h,z*4.0+zz};
            };
            for(int zz=0;zz<4;++zz)for(int xx=0;xx<4;++xx){
                const Cell col=origin+Cell{x*4+xx,0,z*4+zz};
                int mat=material;bool intact=false;
                if(const auto* roof=world.roof(col)){
                    const Cell cap=col+Cell{0,int(std::ceil(roof->height(.5,.5)))-1,0};
                    if(!world.altered(cap)){
                        intact=true;mat=coarse(cap).id;
                        if(arbor::treeMaterial(mat))mat=roof->high()<24.5?Sand:
                            natural::trailSurface(col.x+.5,col.z+.5,*world.seed)?Dirt:Grass;
                        if(!mat)mat=material;
                    }
                }
                const auto pathStart=far.points.size();
                far.quad(pointFine(xx,zz),pointFine(xx,zz+1),pointFine(xx+1,zz+1),pointFine(xx+1,zz),mat,tint,1.0f);
                if(intact)shadePath(far,pathStart,x*4+xx,z*4+zz,mat);
            }
        }else if(world.sculptedTerrain && (x==0 || x==7 || z==0 || z==7)){
            const int xx=x*4,zz=z*4;
            const Vec center{xx+2.0,proxyCorner(xx+2,zz+2),zz+2.0};
            const auto edge=[&](Vec first,Vec last,bool outside){
                if(!outside){far.triangle(first,last,center,material,tint,0.25f);return;}
                Vec previous=first;
                for(int step=1;step<4;step++){
                    Vec current=first+(last-first)*(step*0.25);
                    current.y=proxyCorner(int(current.x),int(current.z));
                    far.triangle(previous,current,center,material,tint,0.25f);
                    previous=current;
                }
                far.triangle(previous,last,center,material,tint,0.25f);
            };
            edge(a,d,x==0);edge(d,c,z==7);edge(c,b,x==7);edge(b,a,z==0);
        }else if(std::abs(a.y-c.y)<std::abs(b.y-d.y)){
            far.triangle(a,d,c,material,tint,0.25f);
            far.triangle(a,c,b,material,tint,0.25f);
        }else{
            far.triangle(a,d,b,material,tint,0.25f);
            far.triangle(b,d,c,material,tint,0.25f);
        }
    }
    mesh.terrain.uploadTerrain(near);mesh.proxy.uploadTerrain(far);mesh.exact.uploadTerrain(exact);mesh.contours.uploadTerrain(contours);
    if(!shoreTaper.points.empty()||mesh.shoreTaper.vertices)mesh.shoreTaper.uploadTerrain(shoreTaper);
    // Preserve cross-tile normals computed from the identical dual stencil.
    if(rebuildTrees){
        mesh.trees.upload(trees);mesh.trees.terrainSurface=true;
        mesh.leafSprigs.upload(leafSprigs);mesh.leafSprigs.terrainSurface=true;mesh.leafSprigs.twoSidedLeaf=true;
        if(crownTier||mesh.treeCrownTier){
            mesh.openCrown.upload(openCrown);mesh.openCrown.terrainSurface=true;
            mesh.openSprigs.upload(openSprigs);mesh.openSprigs.terrainSurface=true;mesh.openSprigs.twoSidedLeaf=true;
            mesh.crownFlourishes.upload(crownFlourishes);
        }
        mesh.crownFlourishes.terrainSurface=true;mesh.crownFlourishes.twoSidedLeaf=true;
        mesh.treeVersion=treeRevision;mesh.treeReady=true;mesh.treeDetail=!proxyOnly;mesh.treeCrownTier=crownTier;
    }
    groundCoverMesh(mesh,chunk,proxyOnly);
    if(forestMesh)for(Vec p:cachedTrail(chunk)){
        const double footing=natural::trailFoundationBottom(world,p);
        trailFixture(trailPosts,trailSuspended,trailFlames,trailGlass,p-origin.v(),footing-origin.y);
        mesh.lanternPivots.push_back(lanternart::trailPivot(p,2.20,trailHand(p)));
        mesh.postContacts.push_back({{p.x,footing<p.y-.075?footing:p.y,p.z},.53f});
    }
    mesh.trailPosts.upload(trailPosts);mesh.trailSuspended.upload(trailSuspended);mesh.trailFlames.upload(trailFlames);mesh.trailGlass.upload(trailGlass);
    mesh.version=world.meshVersion(chunk);mesh.exactVersion=world.exactMeshVersion(chunk);
    mesh.lastTerrainUpload=std::chrono::steady_clock::now();mesh.depth=depth;mesh.proxyOnly=proxyOnly;
    if(mesh.streamPreview.vertices)mesh.streamPreview=Mesh{};
}

void Game::groundCoverMesh(Chunks& mesh,Cell chunk,bool proxyOnly){
    Geometry cover,stories;
    const auto tier=grounddetail::detail(renderer.graphics());
    if(!proxyOnly && modernWorld && world.seed && world.sculptedTerrain){
        grounddetail::emit(cover,world,chunk.x,chunk.z,*world.seed,tier!=grounddetail::Detail::Sparse);
        if(tier!=grounddetail::Detail::Sparse){
            grounddetail::emitFloor(cover,world,chunk.x,chunk.z,*world.seed,tier);
            shorestory::emit(stories,world,chunk.x,chunk.z,*world.seed);
        }
    }
    mesh.groundCover.upload(cover);
    mesh.groundCover.terrainSurface=true;
    mesh.groundCover.twoSidedLeaf=true;
    mesh.groundCoverTier=int(tier);
    if(!stories.points.empty()||mesh.shoreStories.vertices)mesh.shoreStories.upload(stories);
    mesh.shoreStories.terrainSurface=true;mesh.shoreStories.twoSidedLeaf=true;
}


void Game::finerMesh(const World& matter,DetailMesh& mesh,Bounds area,int level,std::uint64_t revision){
    horizon::Scope timing(horizon::DetailMesh);
    Geometry geometry;
    const double size=1.0/subdivisions(level);
    const int division=subdivisions(level);
    const Cell outer=area.hi-area.lo+Cell{2,2,2};
    const Cell padding=area.lo-Cell{1,1,1};
    TerrainFaces faces({{},area.hi-area.lo});
    using RenderCell=DetailMesh::RenderCell;
    auto& samples=mesh.scratch;
    // Reuse allocation across strokes, but clear every occupancy flag
    // so removed blocks never leave stale voxel silhouettes.
    samples.assign(std::size_t(outer.x)*outer.y*outer.z,RenderCell{});
    const auto at=[&](Cell cell)->RenderCell& {
        const Cell p=cell-padding;
        return samples[(std::size_t(p.z)*outer.y+p.y)*outer.x+p.x];
    };
    const Cell firstRoot=parent(padding,division);
    const Cell lastRoot=parent(area.hi,division);
    const int quarterShift=2*(level-1);
    constexpr auto fullMask=~std::uint64_t{};
    for(int rz=firstRoot.z;rz<=lastRoot.z;rz++)for(int ry=firstRoot.y;ry<=lastRoot.y;ry++)
        for(int rx=firstRoot.x;rx<=lastRoot.x;rx++){
            const Cell root{rx,ry,rz};
            const Cell corner=root*division;
            const auto block=matter.pattern(root);
            if(!block.material)continue;
            const bool uniform=block.mask==fullMask;
            const auto* profile=matter.roof(root);
            const bool living=matter.naturalTree(root) && !matter.altered(root);
            const bool fixedPiece=matter.sculptedTerrain?!living && matter.shapedPiece({root,0,block.material}).has_value():
                this->level!=micro::Count-1 && terrain::mineral(block.material) &&
                terrain::piece(matter,{root,0,block.material});
            const bool persistent=block.refined || (profile && profile->covers(root.y) && !matter.treeThroughRoof(root)) || fixedPiece;
            for(int z=std::max(padding.z,corner.z);z<=std::min(area.hi.z,corner.z+division-1);z++)
                for(int y=std::max(padding.y,corner.y);y<=std::min(area.hi.y,corner.y+division-1);y++)
                    for(int x=std::max(padding.x,corner.x);x<=std::min(area.hi.x,corner.x+division-1);x++){
                        if(!uniform){
                            const int part=((x-corner.x)>>quarterShift)+4*(((y-corner.y)>>quarterShift)+
                                4*((z-corner.z)>>quarterShift));
                            if(((block.mask>>part)&1)==0)continue;
                        }
                        at({x,y,z})={std::uint8_t(block.material),persistent};
                    }
        }
    for(int z=area.lo.z;z<area.hi.z;z++)
        for(int y=area.lo.y;y<area.hi.y;y++)
            for(int x=area.lo.x;x<area.hi.x;x++){
                const Cell atWorld{x,y,z};
                const auto tile=at(atWorld);
                const int material=tile.material;
                if(tile.exact || !material)continue;
                const Cell local=atWorld-area.lo;
                const Vec point=local.v()*size;
                const std::uint32_t key=CellHash{}(atWorld);
                const float variation=0.78f+(key&63)*0.0056f;
                const float depthTint=1-0.027f*level;
                const Color tint{variation,variation*depthTint,variation};
                const bool shape=!matter.sculptedTerrain && (terrain::mineral(material)||terrain::organic(material));
                const bool bevel=shape && terrain::bevelCell(key);
                const unsigned air=(bevel || (shape && terrain::mineral(material)))?terrain::exposed([&](Cell d){return at(atWorld+d).material;}):0;
                const bool onFloor=terrain::mineral(material) && terrain::onFloor(air) && !at(atWorld+Sides[2]).exact;
                if(air==63 || onFloor){
                    terrain::stone(geometry,point,size,material,tint,key,onFloor);
                    continue;
                }
                for(int side=0;side<6;side++){
                    const auto neighbor=at(atWorld+Sides[side]);
                    if(neighbor.exact){
                        terrain::immediateBoundary(geometry,matter,{atWorld,level,material},side,area.lo.v()*size,tint);
                    }else{
                        if(neighbor.material && (neighbor.material!=Water || material==Water))continue;
                        if(bevel && terrain::beveled(air,side))
                            terrain::face(geometry,point,size,side,material,tint,key,air);
                        else faces.add(local,side,material);
                    }
                }

            }
    faces.draw(geometry,area.lo,size,0.78f,0.36f,1-0.027f*level,6,matter.sculptedTerrain);
    mesh.geometry.uploadTerrain(geometry);mesh.area=area;mesh.revision=revision;mesh.valid=true;
}

int Game::prepareMatterDetails(const World& matter,std::array<DetailMesh,FineDepth>& caches,
                               Vec eye,int depth,int limit,std::array<Cut,FineDepth>& cuts){
    const auto regions=detailBounds(eye,depth);
    for(int i=0;i<depth;i++){
        const double size=1.0/subdivisions(i+1);
        auto& cache=caches[i];
        auto desired=regions[i];
        if(cache.valid){
            const auto cameraCell=floorCell(eye/size);
            const Cell inset{5,5,5};
            if(Bounds{cache.area.lo+inset,cache.area.hi-inset}.contains(cameraCell))desired=cache.area;
        }
        const auto revision=matter.detailVersion(desired,i+1);
        const bool moved=!sameBounds(cache.area,desired);
        if(!cache.valid || moved || cache.revision!=revision){
            // Both construction and rapid mining can invalidate a complete
            // microscopic mesh several times per second. Coalesce redraws of
            // the SAME cached bounds for 90ms, without delaying physical voxel
            // edits or collision. Movement/new geometry still builds promptly.
            const auto now=std::chrono::steady_clock::now();
            const bool recentPlayerEdit=modernWorld && level<0 &&
                lastPlayerTerrainRevision &&
                matter.revision()>=lastPlayerTerrainRevision &&
                now-lastPlayerTerrainAt<std::chrono::milliseconds(350) &&
                desired.contains(floorCell(lastPlayerTerrainPoint*subdivisions(i+1)));
            // Preserve the 90ms builder limit, but let the local area of a
            // player mining or placing receive visibly quicker updates.
            // The existing one-mesh-per-frame rebuild budget still applies.
            const auto interval=std::chrono::milliseconds(recentPlayerEdit?32:90);
            const bool defer=modernWorld && level<0 && cache.valid && !moved &&
                now-cache.lastUpload<interval;
            if(!defer){
                // Keep the coarser mesh until the new detail mesh is ready.
                if(limit==0)return i;
                finerMesh(matter,cache,desired,i+1,revision);
                cache.lastUpload=std::chrono::steady_clock::now();
                --limit;
            }
        }
        cuts[i]={desired.lo.v()*size,desired.hi.v()*size,size*0.19};
    }
    return depth;
}

void Game::drawMatterDetails(const std::array<DetailMesh,FineDepth>& caches,int depth,
                             const std::array<Cut,FineDepth>& cuts){
    for(int i=0;i<depth;i++){
        const auto& cache=caches[i];
        renderer.draw(cache.geometry,cache.area.lo.v()/subdivisions(i+1),1,0,
            i+1<depth?&cuts[i+1]:nullptr,0,0,i+1<depth?0.25f:0);
    }
}

void Game::makeRig(){
    Geometry b,r,f,cursor;
    b.box({-1.97,0.45,-1.29},{1.97,0.62,1.29},Steel);
    b.box({-1.97,0.63,-1.29},{1.97,0.67,1.29},CampTile);
    for(double x:{-1.72,1.72})for(double z:{-1.05,1.05})b.box({x-0.11,0,z-0.11},{x+0.11,0.45,z+0.11},Steel);
    for(double x:{-0.55,0.55}){
        b.box({x-0.16,0.67,-0.76},{x+0.16,0.78,0.85},Steel);
        b.box({x-0.06,0.77,-0.51},{x+0.06,1.15,-0.35},Iron);
        b.tube({x,0.78,0.67},{x,0.82,0.67},0.07,Iron,{0.82f,0.85f,0.83f},6);
    }
    b.box({-0.20,0.67,-0.2},{0.20,1.03,0.2},Steel);
    b.box({1.05,0.68,0.2},{1.68,0.87,0.71},Steel);
    b.box({1.12,0.869,0.28},{1.61,0.902,0.63},CampTile);
    b.tube({0.64,1.32,0.47},{1.12,0.91,0.47},0.025,Enamel);
    b.tube({0.64,1.32,-0.48},{1.36,0.84,-0.48},0.024,Enamel);
    b.tube({1.36,0.84,-0.48},{1.65,0.82,0.34},0.024,Enamel);
    r.tube({0,-0.34,0},{0,0.17,0},0.067,Iron,{1,1,1},10);
    r.tube({0,0.15,0},{0.42,0.15,0},0.044,Steel);
    r.tube({0.42,0.15,0},{0.42,0.33,0},0.052,Timber);
    r.box({-0.084,-0.08,0.0},{0.084,0.08,0.43},Magnet,{1.15f,0.60f,0.55f});
    r.box({-0.084,-0.08,-0.43},{0.084,0.08,0.0},Magnet,{0.66f,0.84f,1.25f});
    f.box({1.20,0.90,0.34},{1.53,0.927,0.59},Socket);
    constexpr double overhang=0.035;
    for(int x=0;x<2;x++)for(int y=0;y<2;y++)for(int z=0;z<2;z++){
        const Vec sign{double(1-2*x),double(1-2*y),double(1-2*z)};
        const Vec corner=Vec{double(x),double(y),double(z)}-sign*overhang;
        std::array<Vec,3> arms{corner,corner,corner};
        for(int axis=0;axis<3;axis++)arms[axis][axis]+=sign[axis]*0.13;
        for(int axis=0;axis<3;axis++)cursor.tube(arms[axis],arms[(axis+1)%3],0.009,Socket,white,4);
    }
    bench.upload(b);rotor.upload(r);fixture.upload(f);selectedBox.upload(cursor);
    auto preview=cursor;
    for(auto& vertex:preview.points){vertex.r=.25f;vertex.g=1.f;vertex.b=.48f;}
    buildPreviewValid.upload(preview);
    for(auto& vertex:preview.points){vertex.r=1.f;vertex.g=.23f;vertex.b=.18f;}
    buildPreviewBlocked.upload(preview);
    Geometry portalShape,finalShape;
    micro::gate(portalShape);
    micro::gate(finalShape,true);
    portal.upload(portalShape);focalPortal.upload(finalShape);
    Geometry mote;mote.stone({},.015,GateRuneTexture,{.34f,.045f,.90f},4,6);gateMote.upload(mote);
    Geometry glow;
    glow.box({0.28,0.54,0.28},{0.72,0.81,0.72},Lamp);
    lampGlow.upload(glow);
    Geometry proxy;
    proxy.box({-1.95,0.42,-1.28},{1.95,0.66,1.28},Steel);
    for(double x:{-1.7,1.7})proxy.box({x-0.15,0,-1.15},{x+0.15,0.43,1.15},Steel);
    for(int i=0;i<16;i++){
        auto at=[](int index){double a=2*Pi*index/16;return Vec{0.64*std::cos(a),1.32+0.64*std::sin(a),0};};
        proxy.tube(at(i),at(i+1),0.11,Copper,{0.9f,0.91f,0.88f},4);
    }
    proxy.box({-0.16,0.66,-0.17},{0.16,1.32,0.17},Steel);
    benchDistant.upload(proxy);
    Geometry hardware;
    hardware.box({-0.15,0.53,-0.15},{0.15,0.82,0.15},Iron);
    hardware.tube({0,0.82,0},{0,1.66,0},0.10,Steel);
    hardware.box({0.02,1.28,0.25},{0.23,1.43,0.38},Socket);
    shaftMesh.upload(hardware);
    makeCoil();
}
void Game::makeCoil(){
    Geometry wire;
    usedTurns=generator.turns;
    const auto turns=std::min(45,usedTurns),steps=turns*32;
    const auto helix=[&](double t) {
        const double angle=t*2*Pi*turns;
        return Vec{0.64*std::cos(angle),1.32+0.64*std::sin(angle),-0.48+0.96*t};
    };
    for(int i=0;i<steps;i++)wire.tube(helix(i/double(steps)),helix((i+1)/double(steps)),
        std::min(0.031,0.43/turns),Copper,{1,0.96f,0.89f},6);
    coil.upload(wire);
}

void Game::makeCircuitMesh(){
    Geometry result;
    auto generate=[&](Cell cell,Device device){
        if(device.id==North)return;
        if(furniture(device.id)){
            expedition::decoration(result,device.id,cell.v(),!device.closed,device.quarterTurn,device.doorPart);
            return;
        }
        const Vec center=cell.v()+deviceCenter(device);
        Vec radius{0.30,0.30,0.30};
        for(int i=0;i<3;i++)if(device.normal[i])radius[i]=0.083;
        if(device.id==Cable)radius=radius*0.68;
        result.box(center-radius,center+radius,Steel);
        result.box(center-radius*0.70,center+radius+device.normal.v()*0.032,device.id==Socket?Socket:Cable);
        if(device.id==Lamp){
            const Vec ground=cell.v();
            result.box(ground+Vec{0.41,0.17,0.41},ground+Vec{0.59,0.61,0.59},Steel);
            result.box(ground+Vec{0.29,0.54,0.29},ground+Vec{0.71,0.80,0.71},Lamp);
        }
        const Vec ground=cell.v();
        if(device.id==SolarPanel){
            for(double x:{0.22,0.78})result.tube(ground+Vec{x,0.10,0.52},ground+Vec{x,0.56,0.52},0.045,Steel);
            for(int row=0;row<4;row++)for(int col=0;col<5;col++){
                const double x=0.14+col*0.147,z=0.13+row*0.18,y=0.31+z*0.53;
                result.quad(ground+Vec{x,y,z},ground+Vec{x,y+0.089,z+0.168},
                    ground+Vec{x+0.137,y+0.089,z+0.168},ground+Vec{x+0.137,y,z},Steel,{0.38f,0.74f,1.14f});
            }
        }else if(device.id==CrankGenerator){
            result.box(ground+Vec{0.12,0.11,0.13},ground+Vec{0.88,0.27,0.86},Timber);
            result.tube(ground+Vec{0.24,0.47,0.5},ground+Vec{0.76,0.47,0.50},0.22,Copper,{0.94f,0.63f,0.38f},12);
            result.tube(ground+Vec{0.69,0.64,0.5},ground+Vec{0.89,0.64,0.5},0.055,Steel);
        }else if(device.id==Quarry){
            result.box(ground+Vec{0.16,0.11,0.16},ground+Vec{0.84,0.25,0.84},Steel);
            for(double x:{0.19,0.70}){
                result.box(ground+Vec{x,0.23,0.22},ground+Vec{x+0.11,0.73,0.78},Steel);
                result.box(ground+Vec{x-0.025,0.66,0.20},ground+Vec{x+0.135,0.76,0.80},Copper);
            }
            result.box(ground+Vec{0.36,0.29,0.36},ground+Vec{0.64,0.56,0.64},Iron);
            result.tube(ground+Vec{0.5,0.26,0.5},ground+Vec{0.5,0.10,0.5},0.08,Copper);
            result.box(ground+Vec{0.34,0.69,0.37},ground+Vec{0.66,0.78,0.63},
                device.closed?Socket:Enamel);
        }else if(device.id==Fabricator){
            result.box(ground+Vec{0.17,0.14,0.17},ground+Vec{0.83,0.55,0.83},Copper);
            result.box(ground+Vec{0.17,0.53,0.17},ground+Vec{0.83,0.60,0.83},Steel);
            result.box(ground+Vec{0.23,0.60,0.66},ground+Vec{0.77,0.80,0.81},Steel);
            result.box(ground+Vec{0.37,0.74,0.64},ground+Vec{0.63,0.80,0.68},Socket);
        }else if(device.id==PrismPress){
            result.box(ground+Vec{0.17,0.12,0.17},ground+Vec{0.83,0.55,0.83},Steel);
            result.box(ground+Vec{0.27,0.37,0.23},ground+Vec{0.73,0.44,0.77},Copper);
            result.stone(ground+Vec{0.5,0.64,0.5},0.17,Socket,{0.85f,1.0f,1.2f},5,9);
        }else if(device.id==ResourceWell){
            result.tube(ground+Vec{0.5,0.13,0.5},ground+Vec{0.5,0.66,0.5},0.32,Steel,{0.79f,0.88f,0.91f},10);
            result.tube(ground+Vec{0.5,0.55,0.5},ground+Vec{0.5,0.69,0.5},0.35,Copper,{0.85f,0.73f,0.61f},10);
            result.stone(ground+Vec{0.5,0.68,0.5},0.18,device.closed?Socket:Enamel,{0.8f,0.99f,0.86f},6,10);
        }else if(device.id==HouseBuilder){
            for(double x:{0.23,0.77})for(double z:{0.24,0.76}){
                result.tube(ground+Vec{x,0.08,z},ground+Vec{x,0.66,z},0.047,Timber,{0.67f,0.50f,0.34f},6);
            }
            result.box(ground+Vec{0.15,0.61,0.16},ground+Vec{0.85,0.73,0.84},Timber);
            result.box(ground+Vec{0.22,0.73,0.60},ground+Vec{0.78,0.82,0.77},Copper);
            result.stone(ground+Vec{0.5,0.77,0.45},0.115,Steel,{0.94f,0.90f,0.75f},6,10);
        }
        if(device.id==Switch){
            const Vec ground=cell.v();
            result.box(ground+Vec{0.32,0.18,0.29},ground+Vec{0.68,0.40,0.71},Switch);
            double offset=device.closed?0.36:0.60;
            result.box(ground+Vec{0.39,0.38,offset},ground+Vec{0.61,0.52,offset+0.12},device.closed?Socket:Enamel);
        }
        if(!circuitPart(device.id))return;
        for(const auto& direction:Sides){
            Cell next=cell+direction;
            auto connected=devices.find(next);
            if(!(legacyRig && built && next==Port) && (connected==devices.end() || !circuitPart(connected->second.id)))continue;
            Device other=connected==devices.end()?Device{Socket,true,{0,1,0}}:connected->second;
            const Vec midpoint=(center+next.v()+deviceCenter(other))*0.5;
            result.tube(center,midpoint,0.049,Cable,{0.86f,0.95f,0.96f},5);
        }
    };
    if(built && legacyRig)generate(Port,{Socket,true,{0,1,0}});
    if(!devices.contains(CampStation))generate(CampStation,{Fabricator,true});
    const Vec table=CraftTable.v();
    for(double x:{0.15,0.83})for(double z:{0.15,0.83})
        result.tube(table+Vec{x,0.02,z},table+Vec{x,0.77,z},0.068,Timber,{0.69f,0.53f,0.37f},7);
    result.box(table+Vec{0.02,0.73,0.02},table+Vec{0.98,0.87,0.98},Timber,{0.94f,0.76f,0.56f});
    result.box(table+Vec{0.27,0.88,0.21},table+Vec{0.73,0.91,0.59},CampTile);
    result.tube(table+Vec{0.22,0.92,0.63},table+Vec{0.64,0.92,0.71},0.034,Steel);
    for(const auto& [cell,piece]:devices)generate(cell,piece);
    if(built && legacyRig){
        const Vec a=Rig+Vec{1.6,0.76,0.55},b=Rig+Vec{1.75,0.12,1.0};
        result.tube(a,b,0.036,Socket);result.tube(b,Port.v()+Vec{0.5,0.12,0.5},0.036,Socket);
    }
    grid.upload(result);dirtyGrid=false;
}

double Game::lightAt(Cell cell) const {
    const auto found=network.lamps.find(cell);
    return found==network.lamps.end()?0:generator.rms2*found->second*found->second/lampOhms;
}

void Game::drawTerrainSelection(const World& matter,Cell cell,int tier,int material,float glow){
    const double size=1.0/subdivisions(tier);
    if(target && !armed && sculptable(material)){
        Vec normal=target->surfaceNormal;
        if(length(normal)<0.5)normal=target->normal.v();
        if(length(normal)<0.5)normal={0,1,0};
        if(!shovelOutline.vertices || length(normal-outlineNormal)>0.035){
            const Vec tangent=unit(cross(normal,std::abs(normal.y)<0.9?Vec{0,1,0}:Vec{0,0,1}));
            const Vec across=cross(normal,tangent);
            Geometry outline;
            const auto rim=[&](double a){return (tangent*std::cos(a)+across*std::sin(a))*ShovelRadius;};
            for(int i=0;i<16;i++)outline.tube(rim(i*Pi/8),rim((i+0.64)*Pi/8),0.005,Socket,white,4);
            shovelOutline.upload(outline);
            outlineNormal=normal;
        }
        const Vec hit=camera()+viewDirection(yaw,pitch)*target->distance;
        renderer.draw(shovelOutline,hit+normal*(0.012*size),size,0,nullptr,glow);
        return;
    }
    const Vec corner=cell.v()*size;
    const auto* slope=matter.leafRoof({cell,tier,material});
    if(!slope){
        renderer.draw(selectedBox,corner,size,0,nullptr,glow);
        return;
    }
    const auto root=parent(cell,subdivisions(tier));
    constexpr std::array<Vec,4> corners={{{0,0,0},{1,0,0},{1,0,1},{0,0,1}}};
    std::array<double,4> heights{};
    for(std::size_t i=0;i<corners.size();i++){
        const auto point=corner+corners[i]*size-root.v();
        heights[i]=std::clamp((slope->height(point.x,point.z)-corner.y)/size,0.0,1.0);
    }
    if(!slopeSelection.vertices || selectionHeights!=heights){
        Geometry outline;
        for(std::size_t i=0;i<corners.size();i++){
            const auto next=(i+1)%corners.size();
            const auto a=corners[i]+Vec{0,heights[i]+0.018,0};
            const auto b=corners[next]+Vec{0,heights[next]+0.018,0};
            outline.tube(a,a+(b-a)*0.24,0.007,Socket,white,4);
            outline.tube(a+(b-a)*0.76,b,0.007,Socket,white,4);
        }
        slopeSelection.upload(outline);
        selectionHeights=heights;
    }
    renderer.draw(slopeSelection,corner,size,0,nullptr,glow);
}

void Game::drawGate(Vec origin,double scale,bool final){
    renderer.draw(final?focalPortal:portal,origin,scale);
    if(renderer.graphics().detail==0 || length(camera()-origin)>22*scale)return;
    const int count=renderer.graphics().detail>=2?16:8;
    for(int i=0;i<count;i++){
        const double t=std::fmod(playTime*.28+i*.61803398875,1.),a=2*Pi*(i*.382+playTime*.11);
        const double rad=(.38+.67*t)*scale;
        const Vec p=origin+Vec{cos(a)*rad,(.16+2.1*t)*scale,.64*sin(a)*rad};
        const double pulse=std::max(.12,sin(t*Pi));
        renderer.draw(gateMote,p,scale*pulse,0,nullptr,1.2);
    }
}

namespace {
enum class FramePhase { Simulation, Setup, Detail, Chunks, Shadows, Terrain, Actors, Sky, Hud, Drain, Count };
constexpr std::array phaseNames{"simulation","setup","detail","chunks","shadows","terrain","actors","sky","hud_and_post","gpu_drain"};
using ProfileClock=std::chrono::steady_clock;
using PhaseRow=std::array<double,static_cast<std::size_t>(FramePhase::Count)>;
// Optional diagnostic only. Timestamp commands are queued without waiting
// for each pass. Read the complete batch only after the existing frame drain.
// These are GPU command-stream intervals, which can include time spent idle
// waiting for CPU submission, not isolated hardware execution counters.
class CampaignGpuTimers {
    static constexpr unsigned Timestamp=0x8e28,CounterBits=0x8864,Result=0x8866;
    using Gen=void(*)(int,unsigned*);
    using Del=void(*)(int,const unsigned*);
    using Check=void(*)(unsigned,unsigned,int*);
    using Mark=void(*)(unsigned,unsigned);
    using Read=void(*)(unsigned,unsigned,std::uint64_t*);
    Gen gen{};Del del{};Check check{};Mark mark{};Read read{};
    std::vector<unsigned> queries;
    std::vector<std::size_t> marked;
    std::size_t offset{},current{};
public:
    static constexpr std::size_t Passes=std::size_t(FramePhase::Hud)+1;
    explicit CampaignGpuTimers(std::size_t frames){
        const char* requested=std::getenv("SCALE_CAMPAIGN_GPU_TIMERS");
        if(!requested || std::string_view(requested)!="1")return;
        gen=reinterpret_cast<Gen>(SDL_GL_GetProcAddress("glGenQueries"));
        del=reinterpret_cast<Del>(SDL_GL_GetProcAddress("glDeleteQueries"));
        check=reinterpret_cast<Check>(SDL_GL_GetProcAddress("glGetQueryiv"));
        mark=reinterpret_cast<Mark>(SDL_GL_GetProcAddress("glQueryCounter"));
        read=reinterpret_cast<Read>(SDL_GL_GetProcAddress("glGetQueryObjectui64v"));
        int bits=0;
        if(gen&&del&&check&&mark&&read)check(Timestamp,CounterBits,&bits);
        if(bits<32){std::cout<<"GPU_TIMERS unavailable (timestamp counter)\n";return;}
        queries.resize(frames*(Passes+1));
        marked.resize(frames);
        gen(int(queries.size()),queries.data());
        if(std::any_of(queries.begin(),queries.end(),[](unsigned q){return q==0;})){
            del(int(queries.size()),queries.data());queries.clear();
            std::cout<<"GPU_TIMERS unavailable (query allocation)\n";
        }
    }
    CampaignGpuTimers(const CampaignGpuTimers&)=delete;
    CampaignGpuTimers& operator=(const CampaignGpuTimers&)=delete;
    ~CampaignGpuTimers(){if(!queries.empty())del(int(queries.size()),queries.data());}
    bool enabled() const{return !queries.empty();}
    void begin(std::size_t frame){
        if(!enabled())return;
        current=frame;offset=frame*(Passes+1);marked.at(frame)=0;
        mark(queries.at(offset),Timestamp);
    }
    void end(FramePhase phase){
        const auto i=std::size_t(phase);
        if(!enabled() || i>=Passes)return;
        auto& count=marked.at(current);
        // A missing, repeated or out-of-order phase cannot silently reuse
        // stale query results left over from the previous zoom tier.
        if(count!=i){count=Passes+1;return;}
        mark(queries.at(offset+i+1),Timestamp);
        ++count;
    }
    bool readFrame(std::size_t frame,PhaseRow& durations) const{
        if(!enabled() || marked.at(frame)!=Passes)return false;
        const auto first=frame*(Passes+1);
        std::uint64_t previous=0;read(queries.at(first),Result,&previous);
        for(std::size_t p=0;p<Passes;++p){
            std::uint64_t next=0;read(queries.at(first+p+1),Result,&next);
            if(next<previous || (previous==0 && next==0))return false;
            durations[p]=double(next-previous)/1e6;
            previous=next;
        }
        return true;
    }
};
struct FrameBreakdown {
    PhaseRow elapsed{};
    ProfileClock::time_point last=ProfileClock::now();
    CampaignGpuTimers* gpu{};
    bool terrainNearFirst{};
};
thread_local FrameBreakdown* benchmarkFrame=nullptr;
void endPhase(FramePhase phase){
    if(!benchmarkFrame)return;
    const auto now=ProfileClock::now();
    benchmarkFrame->elapsed[std::size_t(phase)]+=std::chrono::duration<double,std::milli>(now-benchmarkFrame->last).count();
    benchmarkFrame->last=now;
    if(benchmarkFrame->gpu)benchmarkFrame->gpu->end(phase);
}
struct MeasureFrame {
    FrameBreakdown& row;
    explicit MeasureFrame(FrameBreakdown& value):row(value){benchmarkFrame=&row;}
    ~MeasureFrame(){benchmarkFrame=nullptr;}
};
}
void Game::drawWaterCues(const View& view){
    const int quality=renderer.graphics().detail;
    const bool drawSnow=quality>=2&&view.coastalOptics;
    if(quality==0||(!drawSnow&&!waterCues.active()))return;
    auto& geometry=waterBubbleGeometry;
    geometry.points.clear();
    // Camera-relative vertices preserve precision at a microscopic scale.
    // One bounded mesh and one draw, with no simulation or render-queue sources.
    constexpr std::array<std::array<double,2>,8> Ring{{
        {1.,0.},{.70710678118,.70710678118},{0.,1.},{-.70710678118,.70710678118},
        {-1.,0.},{-.70710678118,-.70710678118},{0.,-1.},{.70710678118,-.70710678118}
    }};
    if(drawSnow){
        const double size=ocean_optics::particleBody(view.detailBody);
        const auto cell=floorCell(view.camera/ocean_optics::snowSpacing(size));
        const Vec current=world.seed?campaign_water::current(view.camera,*world.seed):Vec{};
        unsigned shown=0;
        const unsigned cap=quality>=3?32u:18u;
        for(int z=-2;z<=2&&shown<cap;++z)for(int x=-2;x<=2&&shown<cap;++x)
            for(int y=-1;y<=1&&shown<cap;++y){
                const auto fleck=ocean_optics::snow(cell+Cell{x,y,z},size,marineSnowClock,current);
                const Vec local=fleck.position-view.camera;
                const double ahead=dot(local,view.forward),range=length(local);
                if(ahead<std::max(view.near*1.5,.14*size)||range>2.1*size||
                   std::abs(dot(local,view.right))>ahead*1.8||
                   std::abs(dot(local,view.up))>ahead*.9||!world.waterAt(fleck.position))continue;
                const double beam=view.torchRange>0.?ocean_optics::smooth(.82,.99,ahead/range):0.;
                const double fade=ocean_optics::smooth(.14,.43,range/size)*
                    (1.-ocean_optics::smooth(1.30,2.10,range/size));
                const float glow=float((.14+.64*beam)*fade);
                if(glow<.015f)continue;
                const Vec a=view.right*fleck.radius,b=view.up*(fleck.radius*.69);
                if(quality>=3){
                    // Softly illuminated diamond-shaped suspended flecks,
                    // two triangles, no large opaque billboard or RNG.
                    geometry.triangle(local-a,local-b,local+b,Quartz,{glow*.48f,glow*.72f,glow});
                    geometry.triangle(local+b,local-b,local+a,Quartz,{glow*.54f,glow*.83f,glow});
                }else geometry.triangle(local-a-b,local+a-b,local+b,Quartz,{glow*.54f,glow*.83f,glow});
                ++shown;
            }
    }
    if(!scoutSub.piloting)for(const auto& bubble:waterCues.bubbles){
        if(!bubble.live())continue;
        const Vec local=bubble.position-view.camera;
        if(dot(local,view.forward)<view.near+bubble.radius||length(local)>bubble.body*7.)continue;
        const double phase=bubble.age/bubble.lifetime;
        const double r=bubble.radius*(.85+.32*phase);
        const float glow=float(std::clamp((1.-phase)*4.,0.,1.))*.62f+.12f;
        const Color shade{glow*.42f,glow*.79f,glow};
        for(std::size_t i=0;i<Ring.size();++i){
            const auto a=Ring[i],b=Ring[(i+1)%Ring.size()];
            const Vec da=(view.right*a[0]+view.up*a[1])*r,db=(view.right*b[0]+view.up*b[1])*r;
            geometry.quad(local+da,local+db,local+db*.69,local+da*.69,Quartz,shade);
        }
    }
    if(!geometry.points.empty()){
        waterBubbleMesh.upload(geometry,true);
        renderer.draw(waterBubbleMesh,view.camera,1,0,nullptr,.18f);
    }
}

void Game::drawField(){
    if(usedTurns!=generator.turns)makeCoil();
    if(dirtyGrid)makeCircuitMesh();
    const Vec eye=camera();
    const auto frame=aimFrame(yaw,pitch);
    const Vec dir=frame.forward,right=frame.right;
    const double scale=body();
    const bool underground=feet.y<23&&feet.x>63&&feet.x<83&&std::abs(feet.z-24)<6;
    View view{eye,dir,right,frame.up};
    frameWeather=(!neutralWeatherProof && modernWorld && world.seed && world.sculptedTerrain &&
                  !underground && renderer.graphics().detail>=3)?
        fieldweather::at(*world.seed,playTime):fieldweather::State{};
    view.weather=frameWeather;
    view.near=std::max(2e-7,scale*0.034);
    view.detailBody=scale;
    // The former 90-degree vertical lens miniaturized everyday props beside
    // monumental trees. Calibrate the normal-sized surface, not micro-realms.
    if(modernWorld && precision==0)view.fov=grounddetail::SurfaceProjection;
    view.fov*=std::array<float,5>{1.25f,1.111111f,1.f,.909091f,.833333f}[renderer.graphics().fovScale];
    if(armed&&!scoutSub.piloting)view.fov*=rifleModules.projection(level<0?body():innerSize(),sightBlend);
    view.far=200;view.fog=std::lerp(122.0,37.0,std::min(1.0,zoom/2));
    if(modernWorld && precision>=4){
        view.fog=std::lerp(37.0,22.0,double(precision-4)/(FineDepth-4));
        view.far=64;
    }
    // Draw radius is bounded by the streamed terrain system. Far extends fog
    // within that radius; it never requests unbounded synchronous tiles.
    view.fog*=std::array<double,4>{.48,.75,1.0,1.20}[renderer.graphics().distance];
    view.far=std::max(view.far,view.fog+20);
    view.ambient=night?0.17f:underground?0.39f:0.95f;
    view.sky=night?Color{0.021f,0.038f,0.065f}:Color{0.36f,0.58f,0.66f};
    view.skyMode=underground?0:night?2:1;
    view.forestLighting=modernWorld && world.seed && world.sculptedTerrain && !night && !underground && precision<=2;
    std::array<Light,8> lamps{};
    if(modernWorld && !underground){
        const auto solar=solarcycle::at(solarClock);
        view.dayCycle=true;view.sun=solar.sun;view.shadowSun=solarcycle::shadowSun(solarClock);
        view.daylight=float(solar.day);view.twilight=float(solar.twilight);
        view.shadowWeight=float(solarcycle::smooth(.08,.32,solar.sun.y));
        const auto palette=sceniclighting::clouded(sceniclighting::at(solar.day,solar.twilight),
                                                 view.weather,solar.day);
        view.ambient=palette.ambient;
        view.sky=palette.sky;
        view.sunTint=palette.sunlight;
        view.skyMode=1;
        view.forestLighting=world.seed && world.sculptedTerrain && precision<=2 &&
            view.shadowWeight>0 && view.shadowSun.y>.04;
    }
    std::size_t lampCount=0;
    std::optional<Vec> warning;
    if(surveyReady && !underground){
        const auto post=threads::warningPost(worldThreadSites);
        if(length(eye-post)<85.)warning=surveyGround(post);
        if(warning && worldThreads.warningRaised() && length(eye-*warning)<29.)
            lamps[lampCount++]={*warning+Vec{0,2.42,0},float(std::lerp(4.2,.45,view.daylight)),true};
        if(worldThreadSites.refuge&&worldThreads.stage[3]==3){
            const auto point=worldThreadSites.at(threads::Place::Refuge);
            if(length(eye-point)<24.)
                if(const auto at=surveyGround(point))
                    lamps[lampCount++]={*at+Vec{0,1.00,0},float(std::lerp(2.5,.35,view.daylight)),true};
        }
    }
    if(built&&(night||underground)){
        std::vector<std::pair<double,Cell>> nearby;
        for(const auto& [cell,ratio]:network.lamps){
            if(ratio<=0 || lightAt(cell)<0.13)continue;
            double d=length(cell.v()-eye);
            if(d<15)nearby.emplace_back(d,cell);
        }
        std::sort(nearby.begin(),nearby.end());
        for(std::size_t n=0;n<std::min<std::size_t>(nearby.size(),4);n++){
            auto cell=nearby[n].second;
            lamps[lampCount++]={cell.v()+Vec{0.5,0.70,0.5},float(std::clamp(lightAt(cell)*0.93,0.0,2.2))};
        }
    }
    if(modernWorld && world.seed && world.sculptedTerrain && !underground && precision<6){
        // Macro trail lanterns are meters tall; do not enumerate them while
        // looking at micrometer-scale goblin roads.
        const Cell tile=parent(floorCell(eye),32);
        std::vector<std::pair<double,Vec>> nearby;
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx)
            for(Vec p:cachedTrail({tile.x+dx,0,tile.z+dz})){
                // The light travels with the hanging cage, not the post base.
                const Vec pivot=lanternart::trailPivot(p,2.20,trailHand(p));
                p=lanternart::trailLightSource(p,2.20,trailHand(p));
                if(renderer.graphics().foliage>=4 &&
                   length(eye-Vec{double((tile.x+dx)*32+16),eye.y,double((tile.z+dz)*32+16)})<42.)
                    p=pivot+lanternart::swayPoint(p-pivot,lanternart::weatherSway(playTime,pivot,frameWeather));
                const double d=length(p-eye);
                if(d<27)nearby.emplace_back(d,p);
            }
        std::sort(nearby.begin(),nearby.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        for(const auto& [distance,p]:nearby){
            if(lampCount==lamps.size())break;
            lamps[lampCount++]={p,lanternart::trailLightStrength(view.daylight,playTime,p),true};
        }
    }
    if(coopSession&&coopSession->ready())for(unsigned i=0;i<4&&lampCount<lamps.size();++i)
        if(i!=coopSession->localSlot())if(auto a=coopSession->visual(uint8_t(i),coopClock);a&&a->torch&&length(a->feet-eye)<32.){
            const double s=a->height/PlayerHeight;
            const Vec source=a->feet+Vec{0,1.33*s,0}+viewDirection(a->yaw,a->pitch)*(.24*s);
            lamps[lampCount++]={source,float(std::clamp(.9*s,.015,.9)),true};
        }
    if(coopSession&&coopSession->ready()&&coopSession->scene().team.beacon){
        const auto at=coopSession->scene().team.beaconLight();
        if(length(at-eye)<6.){
            auto spot=std::find_if(lamps.begin(),lamps.end(),[](const Light& light){return light.strength<=0;});
            if(spot==lamps.end())spot=std::min_element(lamps.begin(),lamps.end(),[](const Light& a,const Light& b){return a.strength<b.strength;});
            *spot={at,2.2f,true,{.55f,1.f,.82f}};
        }
    }
    view.torchRange=flashlight?float(25*body()):0;
    view.microTorch=fractalActive && fractalSite.has_value() && precision>=fractal::RevealTier;
    flashLight(lamps);
    view.effectTime=playTime;
    if(renderer.graphics().foliage>=4 && rustleMotion>.001 && !flying){
        view.rustleCenter=feet-eye;
        view.rustleRadius=float(std::clamp(body()*1.28,.02,1.28));
        view.rustleStrength=float(.21*body()*rustleMotion);
    }
    view.submerged=world.waterAt(eye);
    view.coastalOptics=modernWorld && world.seed && world.sculptedTerrain;
    if(view.submerged){
        view.skyMode=0;
        const double light=view.dayCycle?view.daylight:night?0.:1.;
        // Only use ocean depth when the water column has a verified sea
        // surface in this loaded column. Enclosed pockets get neutral optics.
        const bool seaColumn=view.coastalOptics&&eye.y<shore_waterline::SeaY&&
            world.waterAt({eye.x,shore_waterline::SeaY-.06,eye.z});
        view.verifiedSeaColumn=seaColumn;
        const double depth=seaColumn?ocean_optics::seaDepth(shore_waterline::SeaY,eye.y):1.1;
        const auto medium=ocean_optics::medium(depth,light);
        view.sky={float(medium.scatter.x),float(medium.scatter.y),float(medium.scatter.z)};
        view.waterExtinction=medium.extinction;
        if(view.torchRange>0.f)view.torchRange*=float(1.-.36*medium.deep);
        if(view.coastalOptics&&precision<=2&&renderer.graphics().detail>=1){
            // Small local colored spill for actual admitted garden geometry;
            // reuse existing slots, never relocate a lamp or force streaming.
            constexpr std::array<Color,3> palette{{{.24f,.86f,.79f},{1.f,.57f,.19f},{.53f,.52f,1.f}}};
            for(int id=0;id<lantern_gardens::Count&&id<int(palette.size());++id){
                if(!gardenSites[id]||length(eye-*gardenSites[id])>7.)continue;
                if(const auto at=submergedGarden(id)){
                    auto slot=std::find_if(lamps.begin(),lamps.end(),[](const Light& lamp){return lamp.strength<=0.f;});
                    if(slot==lamps.end())break;
                    const float power=float(.62+.13*std::sin(std::fmod(playTime,8.)*Pi/4.+id*2.1));
                    *slot={*at+Vec{0,.53,0},power,false,palette[id]};
                }
            }
        }
    }
    for(const auto& gate:gates)if(gate && length(*gate-eye)<45)view.gateLights[view.gateLightCount++]=*gate+Vec{0,1,0};
    if(view.coastalOptics && precision<=1 && !view.submerged && renderer.graphics().detail==3){
        // Pick four roots and four posts from only adjacent resident chunks.
        // Ignore stale shading anchors while an edit waits for a mesh rebuild.
        using Ranked=std::pair<double,GroundContact>;
        std::array<Ranked,4> roots{},posts{};
        for(auto* ranked:{&roots,&posts})for(auto& item:*ranked)item.first=13.*13.;
        const auto offer=[&](auto& slots,GroundContact contact){
            const Vec towards=contact.center-eye;
            const double d2=dot(towards,towards);
            if(d2>=slots.back().first || dot(towards,dir)<-1.)return;
            auto it=std::find_if(slots.begin(),slots.end(),[&](const auto& old){return d2<old.first;});
            for(auto at=slots.end()-1;at!=it;--at)*at=*(at-1);
            *it={d2,contact};
        };
        const Cell tile=parent(floorCell(eye),32);
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
            const Cell key{tile.x+dx,0,tile.z+dz};
            const auto it=chunks.find(key);
            if(it==chunks.end()||it->second.version!=world.meshVersion(key)||it->second.proxyOnly)continue;
            for(const auto& root:it->second.rootContacts)offer(roots,root);
            for(const auto& post:it->second.postContacts)offer(posts,post);
        }
        for(const auto* ranked:{&roots,&posts})for(const auto& [d2,contact]:*ranked)
            if(contact.radius>0.f)view.groundContacts[view.groundContactCount++]=contact;
    }
    if(fractalNestedActive&&fractalNested&&!fractalNestedJournal.contains(fractalNested->chamber.anchor)&&
       !fractalNestedDeferred.test(fractalNested->chamber.count-1)){
        view.fractalLight=fractalNested->chamber.anchor.base+fractalNested->chamber.relic;
        view.fractalLightRadius=.018f;
    }else if(fractalActive&&zoom>=fractal::RevealTier&&fractalSite&&
       !fractalDeferred.test(fractalSite->count-1)&&!fractalJournal.contains(fractalSite->anchor)){
        view.fractalLight=fractalSite->anchor.base+fractalSite->relic;
        view.fractalLightRadius=.18f;
    }
    if(renderer.graphics().detail==3&&fractalActive&&fractalSite&&zoom>=fractal::RevealTier&&
       fractalSite->anchor.kind==fractal::Kind::Root&&fractalSite->near(eye,.52)){
        const auto mask=fractal::parentMask(fractalDeferred,fractalNested,fractalNestedActive,body());
        for(std::size_t i=fractal::TerraceCount;i<fractalSite->count&&view.sapLightCount<2;++i){
            const auto& part=fractalSite->parts[i];
            if(!mask.test(i)&&fractal::rootheart::altarCap(*fractalSite,part))
                view.sapLights[view.sapLightCount++]=fractalSite->anchor.base+fractal::rootheart::light(part);
        }
    }
    // Admission hysteresis is not interior occupancy. Fog and light are
    // scoped to the actual camera inside either vault, not its resident band.
    if(renderer.graphics().detail==3&&fractalActive&&fractalSite){
        const fractal::Site* cavity=fractalNestedActive&&fractalNested?
            &fractalNested->chamber:&*fractalSite;
        if(cavity->vault&&cavity->vault->contains(eye-cavity->anchor.base)){
            const bool nested=cavity->vault->nested;
            // Keep global far/depth/streaming constraints; only the interior
            // atmosphere attenuates distant macro props behind the vault.
            view.ambient*=nested?.48f:.68f;
            view.forestLighting=false;
            const auto slits=fractal::vaultart::slits(*cavity->vault);
            for(std::size_t i=0;i<slits.size();++i)
                view.fractalCracks[i]=cavity->anchor.base+fractal::vaultart::crack(*cavity,slits[i]);
            view.fractalCrackRadius=nested?.016f:.13f;
            view.fractalCrackStrength=.07f+.65f*view.daylight;
            if(nested){
                view.fog=.175;
                view.sky={.042f,.053f,.063f};
                view.weather={};
                view.skyMode=0;
            }
        }
    }
    std::optional<Cell> dissolveTile;
    if(renderer.graphics().detail==3&&fractalHostFade.owner&&fractalHostFade.phase>0. &&
       (precision<=2||fractalHostFade.phase<1.)){
        const auto owner=fractalHostFade.owner->base;
        dissolveTile=parent(floorCell(owner),32);dissolveTile->y=0;
        view.fractalHostAnchor=owner;
        view.fractalHostFade=float(fractalHostFade.coverage());
        view.fractalHostMode=precision>2?2:1;
    }
    witnessAtmosphere(view);
    const double requestedFog=view.fog;
    if(modernWorld&&world.seed&&world.sculptedTerrain&&precision==0&&!underground&&!view.submerged){
        // Never expose the unfinished tile edge as a floating shelf. Query
        // only already-uploaded visual meshes, not physical terrain storage.
        // Preserve the full target view distance for background streaming.
        const auto tile=parent(floorCell(feet),32);
        int previews=0;
        // Up to three inexpensive already-admitted roof uploads. They fill
        // near dry holes immediately; the heavy art upload remains one/frame.
        for(int radius=0;radius<=2&&previews<3;++radius)for(int dz=-radius;dz<=radius&&previews<3;++dz)
            for(int dx=-radius;dx<=radius&&previews<3;++dx){
                if(std::max(std::abs(dx),std::abs(dz))!=radius)continue;
                const Cell at{tile.x+dx,0,tile.z+dz};
                if(at.x<-64||at.x>=64||at.z<-64||at.z>=64)continue;
                const Vec corner{at.x*32.,0.,at.z*32.};
                if(radius&&!view.sees({corner,corner+Vec{32.,double(world.heightLimit()),32.}},
                    double(fieldWidth)/fieldHeight,requestedFog))continue;
                auto& candidate=chunks[at];
                if(candidate.streamPreview.vertices&&(world.meshVersion(at)||world.exactMeshVersion(at)))
                    candidate.streamPreview=Mesh{};
                if(!candidate.streamPreview.vertices&&streamPreviewMesh(candidate,at))++previews;
            }
        const auto haveMesh=[&](int x,int z){
            if(x<-64||x>=64||z<-64||z>=64)return true;
            const Cell at{x,0,z};
            const auto it=chunks.find(at);
            return it!=chunks.end()&&(it->second.depth>=0||
                (it->second.streamPreview.vertices&&!world.meshVersion(at)&&!world.exactMeshVersion(at)));
        };
        double frontier=requestedFog;
        const double spread=double(fieldWidth)/std::max(1,fieldHeight)/view.fov;
        for(double across:{-.94,-.47,0.,.47,.94}){
            const Vec ray=view.forward+view.right*(across*spread);
            frontier=std::min(frontier,terrain_view_budget::frontierDistance(eye.x,eye.z,ray.x,ray.z,requestedFog,haveMesh));
        }
        view.fog=terrain_view_budget::frontierFog(requestedFog,view.near,frontier);
    }
    renderer.start(view,fieldWidth,fieldHeight,lamps);
    endPhase(FramePhase::Setup);
    std::array<Cut,FineDepth> cuts{};
    const int visibleDepth=prepareMatterDetails(world,detail,eye,precision,
        (modernWorld && precision>0) || std::abs(goalZoom-zoom)>0.10?1:2,cuts);
    endPhase(FramePhase::Detail);
    const Cell current=parent(floorCell(feet),32);
    const int depth=int(feet.y);
    const int residentRadius=precision>=6?1:3;
    std::erase_if(chunks,[&](const auto& pair){
        return std::abs(pair.first.x-current.x)>residentRadius ||
               std::abs(pair.first.z-current.z)>residentRadius;
    });
    std::erase_if(trailCache,[&](const auto& pair){
        return std::abs(pair.first.x-current.x)>residentRadius ||
               std::abs(pair.first.z-current.z)>residentRadius;
    });
    const int drawRadius=precision>=6?1:requestedFog>64?3:2;
    if(drawRadius==3)world.streamInteractive(floorCell(feet),drawRadius,
        length(smoothInput)>.2?unit(smoothInput):Vec{std::sin(yaw),0,-std::cos(yaw)});
    const double aspect=double(fieldWidth)/fieldHeight;
    const auto inView=[&](Cell tile){
        const Vec corner{tile.x*32.0,0,tile.z*32.0};
        const double padding=modernWorld && precision>=4?8.0:24.0;
        return view.sees({corner,corner+Vec{32,double(world.heightLimit()),32}},aspect,requestedFog+padding);
    };
    int rebuilds=0;
    const int rebuildBudget=modernWorld?1:std::abs(goalZoom-zoom)>0.1?1:2;
    // Build visible chunks first, so the shadow and color passes use the
    // same meshes. Cached off-screen trees also cast into the visible scene.
    struct VisibleTile { Cell tile{};bool distant{};double distanceSquared{}; };
    std::array<VisibleTile,49> visibleTiles{};
    std::size_t visibleTileCount=0;
    const auto now=std::chrono::steady_clock::now();
    const auto editTile=parent(floorCell(lastPlayerTerrainPoint),32);
    const auto floorTier=grounddetail::detail(renderer.graphics());
    const bool drawGroundCover=precision==0 || (renderer.graphics().foliage>=4 && precision<=2);
    const int selectedCrown=precision==0?arbor::crownTier(renderer.graphics().foliage):0;
    const auto selectedOpen=[&](const Chunks& mesh){return selectedCrown&&mesh.treeCrownTier==selectedCrown;};
    const auto canopyTileDistance=[&](Cell tile){
        const double x=std::max({0.0,tile.x*32.0-eye.x,eye.x-(tile.x+1)*32.0});
        const double z=std::max({0.0,tile.z*32.0-eye.z,eye.z-(tile.z+1)*32.0});
        return x*x+z*z;
    };
    constexpr double crownTipRangeSquared=60.*60.;
    for(int radius=0;radius<=drawRadius;radius++)for(int dz=-radius;dz<=radius;dz++)for(int dx=-radius;dx<=radius;dx++){
        if(std::max(std::abs(dx),std::abs(dz))!=radius)continue;
        Cell tile{current.x+dx,0,current.z+dz};
        if(tile.x<-64 || tile.x>=64 || tile.z<-64 || tile.z>=64)continue;
        if(radius && !inView(tile))continue;
        auto& mesh=chunks[tile];
        const bool outer=radius>2;
        const auto macroVersion=world.meshVersion(tile),fineVersion=world.exactMeshVersion(tile);
        const bool edited=mesh.depth>=0 && mesh.version!=macroVersion;
        const bool exactEdited=!outer && mesh.depth>=0 && mesh.exactVersion!=fineVersion;
        const double distanceSquared=canopyTileDistance(tile);
        const bool proxy=terrain_view_budget::proxyBuild(outer,precision,distanceSquared,
            macroVersion!=0||fineVersion!=0,mesh.depth>=0,mesh.proxyOnly);
        const bool localPlayer=lastPlayerTerrainRevision &&
            now-lastPlayerTerrainAt<std::chrono::milliseconds(350) &&
            std::abs(editTile.x-tile.x)<=1 && std::abs(editTile.z-tile.z)<=1;
        // Keep the existing single rebuild/frame budget. Construction
        // batches cannot trigger a rebuild on every voxel. The exact
        // revision is consumed only after an actual mesh upload.
        const bool treeEdited=mesh.treeReady && mesh.treeVersion!=world.treeVersion(tile);
        const bool exactDue=(exactEdited || treeEdited) && now-mesh.lastTerrainUpload>=
            std::chrono::milliseconds(localPlayer?32:180);
        const bool newCrown=modernWorld&&world.seed&&world.sculptedTerrain&&!proxy&&
            selectedCrown&&mesh.treeCrownTier!=selectedCrown;
        const bool remake=mesh.depth<0 || edited || exactDue ||
            (!proxy && (mesh.proxyOnly || depth+4<mesh.depth)) || newCrown;
        // Only a mesh actually queued for rebuild needs a ready stencil.
        // No synchronous far-chunk generation from this draw budget.
        if(remake && rebuilds<rebuildBudget){
            bool ready=true;
            if(modernWorld && world.seed && world.sculptedTerrain)
                for(int az=-1;az<=1;++az)for(int ax=-1;ax<=1;++ax)
                    ready=ready && world.tileReady(tile.x+ax,tile.z+az);
            if(ready){terrainMesh(mesh,tile,depth,proxy);++rebuilds;}
        }
        if(!remake && !proxy && modernWorld && world.seed && world.sculptedTerrain &&
           drawGroundCover && renderer.graphics().foliage>0 && mesh.groundCoverTier!=int(floorTier) &&
           distanceSquared<=grounddetail::radius(floorTier)*grounddetail::radius(floorTier) &&
           rebuilds<rebuildBudget){
            groundCoverMesh(mesh,tile,false);++rebuilds;
        }
        if(mesh.depth<0 || (!radius && !inView(tile)))continue;
        const double farDistance=precision?18.:42.;
        const bool distant=outer || mesh.proxyOnly || distanceSquared>farDistance*farDistance;
        visibleTiles[visibleTileCount++]={tile,distant,distanceSquared};
    }
    endPhase(FramePhase::Chunks);
    if(view.forestLighting){
        // Stable, order-independent revision: any changed or newly streamed
        // caster invalidates the cached map. Camera rotation alone does not.
        std::uint64_t revision=*world.seed;
        // Use exactly the visible crown variant for sunlight occlusion.
        // A quality switch or a newly admitted open crown invalidates the
        // cached shadow atlas, even if the editable world did not change.
        const auto caster=[&](const Chunks& mesh)->const Mesh&{
            return selectedOpen(mesh)?mesh.openCrown:mesh.trees;
        };
        const auto tipsCast=[&](Cell tile,const Chunks& mesh){
            return selectedCrown==4&&selectedOpen(mesh)&&mesh.crownFlourishes.vertices&&
                canopyTileDistance(tile)<=crownTipRangeSquared;
        };
        for(const auto& [tile,mesh]:chunks){
            if(mesh.depth<0)continue;
            const auto& tree=caster(mesh);
            const bool open=selectedOpen(mesh);
            const bool tips=tipsCast(tile,mesh);
            const auto cards=open&&selectedCrown==4?mesh.openSprigs.vertices:0;
            if(!tree.vertices&&!cards&&!tips)continue;
            const std::uint64_t key=CellHash{}(tile);
            const unsigned variant=open?std::uint32_t(selectedCrown)*0x57107u:0u;
            const auto streams=std::uint32_t(tree.vertices)^mix(std::uint32_t(cards))^
                (tips?mix(std::uint32_t(mesh.crownFlourishes.vertices)^0x4c277u):0u);
            revision+=((key<<32)|mix(std::uint32_t(mesh.treeVersion)^streams^variant)) * 0x9e3779b97f4a7c15ull;
        }
        if(renderer.beginCanopy(revision)){
            for(const auto& [tile,mesh]:chunks){
                if(mesh.depth<0)continue;
                const Vec origin{double(tile.x*32),0,double(tile.z*32)};
                if(renderer.canopyIntersects({origin-Vec{2,2,2},origin+Vec{34,double(world.heightLimit()+2),34}})){
                    renderer.shadowTree(caster(mesh),origin);
                    if(selectedCrown==4&&selectedOpen(mesh))renderer.shadowTree(mesh.openSprigs,origin);
                    if(tipsCast(tile,mesh))renderer.shadowTree(mesh.crownFlourishes,origin);
                }
            }
            renderer.endCanopy();
        }
    }
    // Independent close-range map: the full animated skeleton is submitted
    // without rebuilding the cached forest shadow map every simulation tick.
    if(view.forestLighting && renderer.graphics().shadows>=2){
        const bool castWitness=witness.active && witness.rig.ready && witness.level==level && witness.family==family &&
            length(witness.feet-eye)<42*witness.scale;
        std::optional<Vec> north;
        for(const auto& [cell,dev]:devices)if(dev.id==North){const Vec p=northOrigin(cell);if(length(p-eye)<20)north=p;}
        std::optional<Vec> localCenter;
        double radius=7.;
        if(castWitness){localCenter=witness.feet+Vec{0,2,0}*witness.scale;radius*=witness.scale;}
        else if(north)localCenter=*north+Vec{0,1,0};
        else for(const auto& gate:gates)if(gate && length(*gate-eye)<14){localCenter=*gate+Vec{0,1,0};break;}
        if(localCenter && renderer.beginCreatureShadow(*localCenter,radius)){
            if(castWitness){witnessBody.upload(true);witnessMantle.upload(true);
                for(const auto& part:witnessPose())renderer.shadowCreature(part.mesh->render,part.origin,witness.scale,part.heading,part.tilt);}
            if(north && length(*north-*localCenter)<radius+2){
                const int lod=prepareNorth(length(*north-eye));
                renderer.shadowCreature(northModels[lod],*north,1,northHome?northHeading:0.0,0);
            }
            for(const auto& gate:gates)if(gate && length(*gate-*localCenter)<radius+2)renderer.shadowCreature(portal,*gate,1.05,0,0);
            renderer.endCreatureShadow();
        }
    }
    endPhase(FramePhase::Shadows);
    // Submit nearest terrain first only in the measured dry sea-facing
    // workload. Repeated inland measurements did not justify a change.
    // Use actual loaded sea cells ahead rather than a quest or camera flag.
    // Never generate a far tile just to choose draw order.
    bool dryWaterAhead=false;
    if(view.coastalOptics && !view.submerged &&
       std::abs(eye.y-shore_waterline::SeaY)<12.){
        for(double distance:{8.,16.,24.}){
            const Vec point{eye.x+dir.x*distance,shore_waterline::SeaY-.5,eye.z+dir.z*distance};
            const auto tile=parent(floorCell(point),32);
            if(world.tileReady(tile.x,tile.z)&&world.waterAt(point)){dryWaterAhead=true;break;}
        }
    }
    const bool nearFirst=terrain_view_budget::preferNearFirst(view.coastalOptics,dryWaterAhead);
    if(nearFirst)terrain_view_budget::nearestFirst(visibleTiles.data(),visibleTileCount);
    if(benchmarkFrame)benchmarkFrame->terrainNearFirst=nearFirst;
    renderer.faceCulling(true);
    for(std::size_t i=0;i<visibleTileCount;++i){
        const auto& [tile,distant,distanceSquared]=visibleTiles[i];
        auto& mesh=chunks.at(tile);
        const Vec location{double(tile.x*32),0,double(tile.z*32)};
        renderer.draw(distant?mesh.proxy:mesh.terrain,location,
            1,0,visibleDepth?&cuts[0]:nullptr,0,0,distant?1.5f:visibleDepth?0.65f:0);
        if(!distant){
            renderer.draw(mesh.contours,location);
            if(renderer.graphics().detail>=3&&mesh.shoreTaper.vertices)
                renderer.draw(mesh.shoreTaper,location,1,0,visibleDepth?&cuts[0]:nullptr,0,0,visibleDepth?.65f:0);
        }
        const auto foliage=renderer.graphics().foliage;
        const bool useOpen=selectedOpen(mesh);
        const Mesh& treeShell=useOpen?mesh.openCrown:mesh.trees;
        const Mesh& sprigs=useOpen?mesh.openSprigs:mesh.leafSprigs;
        renderer.draw(treeShell,location,1,0,visibleDepth?&cuts[0]:nullptr);
        const bool richCrown=useOpen&&mesh.crownFlourishes.vertices&&distanceSquared<=crownTipRangeSquared;
        if((!distant || foliage>=3) && (sprigs.vertices||richCrown) && foliage>0 &&
            (foliage>=2 || length(eye-location-Vec{16,0,16})<38)){
            renderer.faceCulling(false);
            if(sprigs.vertices)renderer.draw(sprigs,location,1,0,visibleDepth?&cuts[0]:nullptr);
            if(richCrown)renderer.draw(mesh.crownFlourishes,location,1,0,visibleDepth?&cuts[0]:nullptr);
            renderer.faceCulling(true);
        }
        if(!distant && renderer.graphics().foliage>0 && drawGroundCover && mesh.groundCover.vertices &&
           mesh.groundCoverTier<=int(floorTier) &&
           distanceSquared<=grounddetail::radius(floorTier)*grounddetail::radius(floorTier)){
            renderer.faceCulling(false);
            renderer.draw(mesh.groundCover,location);
            renderer.faceCulling(true);
        }
        if(!distant&&(precision<=2||(dissolveTile&&tile==*dissolveTile))&&
           floorTier!=grounddetail::Detail::Sparse&&mesh.shoreStories.vertices&&distanceSquared<=43.*43.&&
           mesh.version==world.meshVersion(tile)&&mesh.exactVersion==world.exactMeshVersion(tile)){
            // Hide any stale owner immediately after a shovel/build edit,
            // then honor the same one-upload budget as the rest of the roof.
            renderer.faceCulling(false);
            renderer.draw(mesh.shoreStories,location,1,0,visibleDepth?&cuts[0]:nullptr);
            renderer.faceCulling(true);
        }
        renderer.draw(mesh.exact,location,1,0,nullptr,0,precision?0.14f:0);
        renderer.draw(mesh.trailPosts,location);
        const float glow=float(std::lerp(1.25,.65,double(view.daylight)));
        if(renderer.graphics().foliage>=4 &&
           length(eye-Vec{location.x+16,eye.y,location.z+16})<42.){
            for(const Vec pivot:mesh.lanternPivots){
                const double sway=lanternart::weatherSway(playTime,pivot,frameWeather);
                renderer.draw(trailHanging,pivot,1,0,nullptr,0,0,0,false,sway);
                renderer.draw(trailWick,pivot,1,0,nullptr,glow,0,0,false,sway);
            }
        }else {
            renderer.draw(mesh.trailSuspended,location);
            renderer.draw(mesh.trailFlames,location,1,0,nullptr,glow);
        }
    }
    // Preview surfaces are submitted only while the complete owning tile is
    // absent, so there is no overlapping terrain or altered collision.
    if(modernWorld&&world.seed&&world.sculptedTerrain&&precision==0&&!underground&&!view.submerged){
        for(const auto& [tile,mesh]:chunks)if(mesh.depth<0&&mesh.streamPreview.vertices&&
            !world.meshVersion(tile)&&!world.exactMeshVersion(tile)&&inView(tile))
            renderer.draw(mesh.streamPreview,{double(tile.x*32),0.,double(tile.z*32)});
    }
    drawMatterDetails(detail,visibleDepth,cuts);
    renderer.faceCulling(false);
    drawFractalClues();
    drawFractal();
    drawFractalFauna();
    endPhase(FramePhase::Terrain);
    if(built){
        if(legacyRig && length(eye-Rig)<105){
            const double distance=length(eye-Rig);
            if(distance>(precision?4.7:36))renderer.draw(benchDistant,Rig,1,0,nullptr,0,0,1);
            else {
                renderer.draw(bench,Rig);renderer.draw(coil,Rig);
                renderer.draw(generator.field?rotor:shaftMesh,generator.field?Rig+Vec{0,1.32,0}:Rig,1,generator.field?generator.angle:0);
                if(generator.test && generator.rms2>0.3)renderer.draw(fixture,Rig,1,0,nullptr,0.95f);
            }
        }
        for(const auto& [cell,ratio]:network.lamps){
            if(ratio<=0 || lightAt(cell)<0.13 || length(cell.v()-eye)>55)continue;
            const float powered=float(std::clamp(lightAt(cell)*0.52,0.35,1.8));
            renderer.draw(lampGlow,cell.v(),1,0,nullptr,powered);
        }
    }
    renderer.draw(grid);
    if(surveyReady){drawSignalStations(eye);drawTideDesk(eye);drawEchoWreck(eye);drawCoastalFish(eye);drawLanternGardens(eye);drawTidePoolMarks(eye);drawSmallRoad(eye);drawRefuge(eye);drawKeeperTrail(eye);}
    if(view.submerged)drawWaterCues(view);
    if(warning)drawWarningPost(*warning);
    if(scoutSub.position && !scoutSub.awaitingWaterCheck && length(eye-*scoutSub.position)<100.){
        if(!scoutHull.vertices)buildScoutMeshes();
        renderer.draw(scoutSub.piloting?scoutHelm:scoutHull,*scoutSub.position,1,-scoutSub.yaw);
    }
    drawNorth(view);
    drawGoblin(view);
    drawWitness(view);
    drawHorror(view);
    for(const auto gate:gates)if(gate && length(*gate-eye)<45)
        drawGate(*gate,1.05);
    if(constructionActive() && wantsCapture())drawConstructionPreview();
    else if(gateTarget && gates[*gateTarget])renderer.draw(selectedBox,*gates[*gateTarget]-Vec{0.5,0,0.5},1,0,nullptr,0.75f);
    else if(machineConsole)renderer.draw(selectedBox,machineConsole->v(),1,0,nullptr,0.75f);
    else if(deviceTarget)renderer.draw(selectedBox,deviceTarget->v(),1,0,nullptr,0.75f);
    else if(target && precision<=2){
        const auto cell=parent(target->cell,subdivisions(target->level-precision));
        drawTerrainSelection(world,cell,precision,target->id,1.0f);
    }
    endPhase(FramePhase::Actors);
}

namespace {
void panel(Renderer& r,float x,float y,float width,float height) {
    r.rect(x,y,width,height,dark);
    r.line(x,y,width,1,rule);r.line(x,y+height-1,width,1,rule);
    r.line(x,y,1,height,rule);r.line(x+width-1,y,1,height,rule);
    if(width>190 && height>82){
        const Color inset{0.65f,0.51f,0.31f,0.36f};
        r.line(x+4,y+4,width-8,1,inset);r.line(x+4,y+height-5,width-8,1,inset);
        for(float corner:{x+4,x+width-9}){
            r.rect(corner,y+4,5,5,rule);
            r.rect(corner,y+height-9,5,5,rule);
        }
    }
}
constexpr Color goldInk{0.99f,0.85f,0.62f},creamInk{0.99f,0.91f,0.78f},
    menuInk{0.17f,0.100f,0.062f},menuMuted{0.31f,0.215f,0.14f},menuAccent{0.41f,0.095f,0.07f};

// A selected row is visibly LIFTED above the surrounding panel, not just
// recolored. Shared by mouse, keyboard and controller selection alike.
void raisedMenuButton(Renderer& r,float x,float y,float w,float h,float s,
                      bool selected,bool hovered=false){
    const Color quiet{.92f,.82f,.66f,.42f};
    if(selected){
        r.rect(x+3*s,y+4*s,w,h,{.035f,.025f,.085f,.69f}); // cast shadow
        r.rect(x,y-3*s,w,h,{.14f,.13f,.28f,.98f});       // lifted face
        r.line(x+2*s,y-3*s,w-4*s,2*s,{.89f,.76f,.47f,.99f});
        r.line(x+2*s,y+h-4*s,w-4*s,1.5f*s,{.56f,.40f,.77f,.93f});
        r.rect(x+2*s,y-1*s,4*s,h-5*s,{.97f,.78f,.38f,.96f});
        r.diamond(x+13*s,y+(h-4*s)*.5f,5*s,8*s,goldInk);
        r.diamond(x+w-15*s,y+(h-4*s)*.5f,5*s,8*s,{.72f,.58f,1.f,.96f});
    }else{
        r.rect(x,y,w,h,hovered?Color{.66f,.54f,.77f,.48f}:quiet);
        r.line(x+2*s,y+1*s,w-4*s,1*s,{.97f,.91f,.79f,.46f});
        r.line(x+2*s,y+h-2*s,w-4*s,1*s,{.34f,.20f,.35f,.24f});
    }
}
float liftedTextY(bool selected,float s){return selected?-3*s:0.f;}
void menuFrame(Renderer& r,float x,float y,float w,float h,float s,std::string_view title){
    const Color edge{0.65f,0.42f,0.21f},shadow{0.055f,0.035f,0.024f,0.80f};
    const Color leather{0.16f,0.082f,0.054f,0.94f};
    r.rect(x+w+2*s,y+9*s,8*s,h,{.025f,.021f,.055f,.64f});
    r.rect(x+8*s,y+h+2*s,w,9*s,{.025f,.021f,.055f,.64f});
    r.rect(x+w,y+8*s,6*s,h,shadow);
    r.rect(x+6*s,y+h,w,8*s,shadow);
    r.rect(x,y,w,43*s,leather);
    r.rect(x,y+h-9*s,w,9*s,leather);
    r.rect(x,y+43*s,9*s,h-52*s,leather);
    r.rect(x+w-9*s,y+43*s,9*s,h-52*s,leather);
    r.vellum(x+9*s,y+42*s,w-18*s,h-51*s,{0.89f,0.73f,0.52f,0.86f});
    r.rect(x+11*s,y+7*s,w-22*s,33*s,{0.12f,0.072f,0.046f,0.91f});
    r.line(x+12*s,y+46*s,w-24*s,1.5f*s,edge);
    r.rect(x+12*s,y+45*s,std::min(102.f*s,w*.23f),2*s,{.69f,.52f,.98f,.87f});
    r.line(x+17*s,y+h-17*s,w-34*s,1*s,{.36f,.26f,.52f,.24f});
    if(h>270*s){
        // Faint inset rails and a few instrument-like ticks add depth
        // without reducing readability of the parchment content.
        r.line(x+17*s,y+53*s,1*s,h-78*s,{.39f,.29f,.54f,.17f});
        r.line(x+w-18*s,y+53*s,1*s,h-78*s,{.39f,.29f,.54f,.17f});
        for(int i=0;i<5;++i)
            r.rect(x+w-(36+i*11)*s,y+32*s,6*s,2*s,
                   i==0?Color{.95f,.74f,.44f,.93f}:Color{.68f,.48f,.93f,.46f});
    }
    for(float inset:{0.f,4.f,9.f}){
        const float d=inset*s,t=std::max(1.f,(inset==4?2.f:1.f)*s);
        const auto color=inset==4?edge:Color{0.86f,0.63f,0.33f,0.90f};
        r.line(x+d,y+d,w-2*d,t,color);
        r.line(x+d,y+h-d-t,w-2*d,t,color);
        r.line(x+d,y+d,t,h-2*d,color);
        r.line(x+w-d-t,y+d,t,h-2*d,color);
    }
    for(float px:{x+9*s,x+w-9*s})for(float py:{y+9*s,y+h-9*s}){
        r.diamond(px,py,8*s,8*s,edge);
        r.diamond(px,py,4*s,4*s,goldInk);
        r.diamond(px,py,2*s,2*s,shadow);
    }
    const float titleX=x+23*s;
    for(float stem:{x+4*s,x+w-4*s}){
        r.diamond(stem,y+h*0.5f,4.5f*s,13*s,edge);
        r.diamond(stem,y+h*0.5f,2.3f*s,5*s,goldInk);
    }
    r.title(titleX,y+9*s,title,goldInk,1.05f*s);
    r.diamond(x+w-24*s,y+24*s,7*s,5*s,edge);
    r.diamond(x+w-24*s,y+24*s,2.5f*s,2.5f*s,goldInk);
}
void paragraph(Renderer& r,float x,float y,float width,std::string_view text,Color tint,float size) {
    std::istringstream words{std::string(text)};
    std::string word,line;
    while(words>>word){
        if(!line.empty() && r.textWidth(line+" "+word,size)>width){r.text(x,y,line,tint,size);y+=23*size;line.clear();}
        if(!line.empty())line+=" ";
        line+=word;
    }
    if(!line.empty())r.text(x,y,line,tint,size);
}
std::string bearing(double yaw) {
    if(!std::isfinite(yaw))return "--";
    const int degrees=(int(std::lround(std::remainder(yaw,2.*Pi)*180./Pi))+360)%360;
    constexpr std::array names={"N","NE","E","SE","S","SW","W","NW"};
    return std::string(names[((degrees+22)/45)%8])+" "+std::to_string(degrees);
}
}

void Game::drawCraft(float s){
    const float w=740*s,h=575*s,x=(fieldWidth-w)*0.5f,y=(fieldHeight-h)*0.5f;
    constexpr std::array titles={"Workbench","Machine Crafter","Prism Press","House Builder"};
    menuFrame(renderer,x,y,w,h,s,titles[int(workshop)]);
    const bool crafterInRange=nearCrafter();
    const bool atCamp=camp();
    const bool press=level<0 && std::any_of(devices.begin(),devices.end(),[&](const auto& entry){
        return entry.second.id==PrismPress && length(entry.first.v()-feet)<6;
    });
    const int product=recipes[recipe].makes;
    const char* instructions=workshop==Workshop::House
        ?"Connect the bench to the generator with cable. Minimum power is 25 mW."
        :prismRecipe(product)
        ?(press?"Prism Press in range.":"Mount a Prism Press within 6 m.")
        :machineRecipe(product)
        ?(crafterInRange?"Machine Crafter in range.":"Mount a Machine Crafter within 6 m.")
        :(atCamp?"Select a recipe with the arrow keys.":"Field crafting: pick, doors, planks and chairs.");
    renderer.text(x+23*s,y+52*s,instructions,menuInk,0.76f*s);
    std::vector<int> available;
    for(int i=0;i<int(recipes.size());i++)if(visibleRecipe(i))available.push_back(i);
    const auto selectedRow=std::find(available.begin(),available.end(),recipe)-available.begin();
    const auto first=std::clamp(int(selectedRow)-8,0,std::max(0,int(available.size())-15));
    for(int rowIndex=0;rowIndex<15 && first+rowIndex<int(available.size());rowIndex++){
        const int i=available[first+rowIndex];
        const auto& r=recipes[i];
        const auto tile=menuui::craftRow(rowIndex,fieldWidth,fieldHeight);
        const float row=tile.y;
        const bool selected=i==recipe;
        raisedMenuButton(renderer,tile.x,tile.y,tile.w,tile.h,s,selected);
        bool eligible=(r.kiln?bag[Kiln]>0:true) && (workshop==Workshop::House?workshopCell && housePower(*workshopCell)>=0.025:
            prismRecipe(r.makes)?press:machineRecipe(r.makes)?crafterInRange:
            (atCamp || homestead::portableRecipe(r.makes) || r.makes==Pick));
        std::string ingredients;
        for(const auto& [id,n]:r.cost){
            if(!ingredients.empty())ingredients+="  /  ";
            ingredients+=std::to_string(n)+" "+materialName(id);
            eligible=eligible && bag[id]>=std::int64_t(n)*FullBlock;
        }
        const float lift=liftedTextY(selected,s);
        renderer.text(x+32*s,row+lift,r.label,selected?creamInk:menuInk,0.86f*s);
        renderer.text(x+330*s,row+2*s+lift,ingredients,
                      selected?goldInk:eligible?menuInk:menuMuted,0.67f*s);
    }
    renderer.line(x+20*s,y+h-50*s,w-40*s,1,rule);
    renderer.text(x+25*s,y+h-39*s,
                  "L STICK / D-PAD Browse    A / ENTER Craft    B / ESC Back",
                  menuInk,.72f*s);
    if(available.size()>15){
        const float bar=405*s*15/available.size();
        const float at=86*s+405*s*first/available.size();
        renderer.rect(x+w-15*s,y+86*s,2*s,405*s,rule);
        renderer.rect(x+w-16*s,y+at,4*s,bar,goldInk);
    }
    if(statusTime>0)paragraph(renderer,x+285*s,y+h-42*s,w-315*s,status,menuAccent,0.75f*s);
}
void Game::drawMaterials(float s){
    const float w=590*s,h=407*s,x=(fieldWidth-w)*0.5f,y=(fieldHeight-h)*0.5f;
    menuFrame(renderer,x,y,w,h,s,"Build Materials");
    renderer.text(x+21*s,y+50*s,"Select building materials for grid snap; select again to sculpt.",menuInk,0.81f*s);
    const int first=menuui::paletteFirst(picker,int(buildPalette.size()));
    for(int i=first;i<std::min(first+12,int(buildPalette.size()));i++){
        const int row=i-first;
        const auto tile=menuui::materialTile(row,fieldWidth,fieldHeight);
        const float xx=tile.x,yy=tile.y;
        const int id=buildPalette[i];
        const bool selected=i==picker;
        raisedMenuButton(renderer,tile.x,tile.y,tile.w,tile.h,s,selected);
        const float lift=liftedTextY(selected,s);
        renderer.text(xx+16*s,yy+2*s+lift,materialName(id),
                      selected?creamInk:menuInk,0.84f*s);
        renderer.text(xx+180*s,yy+2*s+lift,amount(bag[id]),
                      selected?goldInk:bag[id]?menuInk:menuMuted,0.78f*s);
    }
    renderer.line(x+21*s,y+h-49*s,w-42*s,1,rule);
    renderer.text(x+21*s,y+h-39*s,
                  "L STICK / D-PAD Move    A / ENTER Select    B / ESC Back",
                  menuMuted,.70f*s);
}
void Game::returnToCamp(){
    const Vec anchor{.5,29.,-7.5};
    const auto originalTile=floorCell(feet);
    world.stream(floorCell(anchor),2);
    std::optional<Vec> landing;
    double best=1.e30;
    for(int dz=-4;dz<=4;++dz)for(int dx=-4;dx<=4;++dx){
        const double distance=dx*dx+dz*dz;
        if(distance>=best)continue;
        const auto candidate=surveyGround(anchor+Vec{double(dx),0,double(dz)});
        if(!candidate||std::abs(candidate->y-anchor.y)>7.)continue;
        const Vec stand=*candidate+Vec{0,.035,0};
        if(overlapsField(stand,1.,PlayerHeight))continue;
        if(world.waterAt(stand+Vec{0,.45,0}))continue;
        if(sweepField(stand,1.,1,-.12,PlayerHeight)<=-.119)continue;
        best=distance;landing=stand;
    }
    if(!landing){
        world.stream(originalTile,2);
        message("No dry footing at camp. Stayed where you were.");
        return;
    }
    scoutSub.leave(); // Leave the scout moored where it was, not at camp.
    swimming.reset();
    level=family=-1;
    feet=*landing;
    yaw=Pi;pitch=-.16;
    zoom=goalZoom=0;precision=0;
    clearFractal();
    flying=crouched=aiming=portalZoom=false;
    sightBlend=0;
    vertical.reset();smoothInput={};wheelCarry=0;
    footstepGait.reset();
    grounded=true;previousJump=true; // Require a fresh press after leaving the menu.
    paused=false;focus();
    message("Returned to camp");
}
void Game::openSurvey(){
    map=true;surveyPan={};
    setSurveyPage(SurveyPage::Map);
    surveyMapAction=scoutSub.position&&!scoutSub.piloting?0:1;
    if(worldThreads.tracking>=0)journalRow=worldThreads.tracking;
    else if(keelRoutePinned())journalRow=1;
}
void Game::setSurveyPage(SurveyPage page){
    surveyPage=page;
    waypointPicking=false;
    fieldKitNotice.clear();
    dispatchNotice.clear();
}
bool Game::journalCanTrack(int row) const{
    return surveyReady&&row>=0&&row<threads::Count&&
        (row!=1||worldThreadSites.coast)&&(row!=3||worldThreadSites.refuge)&&worldThreads.stage[row]<threads::stories[row].count;
}
void Game::toggleJournalTrack(){
    if(journalRow==1&&keelSurveyGoal()){
        const bool show=!keelRoutePinned();
        keelSurvey.track(show);
        if(show){worldThreads.tracking=-1;map=false;}
        return;
    }
    if(worldThreads.tracking==journalRow){worldThreads.tracking=-1;return;}
    if(!journalCanTrack(journalRow))return;
    worldThreads.tracking=journalRow;
    map=false;
}
survey_nav::Chart Game::surveyChart() const{
    const auto at=parent(floorCell(feet),32);
    int extent=std::max(std::abs(at.x),std::abs(at.z));
    const auto include=[&](Vec v){
        const auto tile=parent(floorCell(v),32);
        extent=std::max({extent,std::abs(tile.x),std::abs(tile.z)});
    };
    if(scoutSub.position)include(*scoutSub.position);
    const int pin=worldThreads.tracking;
    if(!routeBearing(pin).empty())include(journalGoal(pin,worldThreads.stage[pin]));
    else if(keelRoutePinned())include(*keelSurveyGoal());
    auto chart=survey_nav::Chart::around(feet,extent).narrowed(feet,surveyMapScale);
    chart.centerX=std::clamp(chart.centerX+surveyPan.x/32.,-64.,64.);
    chart.centerZ=std::clamp(chart.centerZ+surveyPan.z/32.,-64.,64.);
    return chart;
}
void Game::setSurveyScale(survey_nav::Scale scale){
    if(!surveyReady||!map||surveyPage!=SurveyPage::Map||scale==surveyMapScale)return;
    const auto previous=waypointPicking?surveyChart().groundAt(waypointX,waypointZ):std::nullopt;
    surveyMapScale=scale;
    if(previous){
        const auto chart=surveyChart();
        auto mark=chart.locate(*previous);
        if(!mark.inside)mark=chart.locate(feet);
        waypointX=mark.x;waypointZ=mark.z;
    }
}
void Game::chooseSurveyAction(int action){
    if(!surveyReady||!map||surveyPage!=SurveyPage::Map)return;
    if(action==0){toggleScoutReturn();return;}
    if(action==3){setSurveyScale(survey_nav::nextScale(surveyMapScale));return;}
    if(action==2){
        personalWaypoint.point.reset();
        surveyMapAction=1;
        return;
    }
    if(action!=1)return;
    const auto chart=surveyChart();
    const auto cursor=chart.locate(personalWaypoint.point.value_or(feet));
    waypointX=cursor.x;waypointZ=cursor.z;
    waypointPicking=true;
}
void Game::commitSurveyWaypoint(double x,double z){
    const auto chart=surveyChart();
    auto point=chart.groundAt(x,z);
    if(point)
        if(const auto place=nearestSurveyLandmark(surveyLandmarks(),chart,x,z,.017))
            point=place->at;
    if(!point||!personalWaypoint.set(*point)){
        message("That waypoint is outside the supported map.");
        return;
    }
    waypointPicking=false;
    surveyMapAction=1;
    map=false;
    message("Personal waypoint set. Your quest and scout pins are unchanged.");
}
void Game::surveyClick(float mouseX,float mouseY,int width,int height){
    const auto view=field_ui::panel(surveyPage,width,height,bool(scoutSub.position),surveyReady);
    if(!surveyReady)return;
    if(waypointPicking){
        const auto plot=view.chart(true);
        if(plot.contains(mouseX,mouseY))
            commitSurveyWaypoint(std::clamp(double((mouseX-plot.x)/plot.w),0.,1.),
                                 std::clamp(double((mouseY-plot.y)/plot.h),0.,1.));
        else if(view.zoomButton().contains(mouseX,mouseY))chooseSurveyAction(3);
        else if(view.waypointButton(1).contains(mouseX,mouseY))waypointPicking=false;
        else if(view.close().contains(mouseX,mouseY)){waypointPicking=false;map=false;}
        return;
    }
    if(view.close().contains(mouseX,mouseY)){map=false;return;}
    for(int i=0;i<int(field_ui::names.size());++i){
        if(view.tab(i).contains(mouseX,mouseY)){setSurveyPage(SurveyPage(i));return;}
    }
    if(surveyPage==SurveyPage::Map){
        if(view.zoomButton().contains(mouseX,mouseY)){surveyMapAction=3;chooseSurveyAction(3);}
        else if(scoutSub.position&&view.scoutButton().contains(mouseX,mouseY))chooseSurveyAction(0);
        else if(view.waypointButton(0).contains(mouseX,mouseY))chooseSurveyAction(1);
        else if(personalWaypoint.point&&view.waypointButton(1).contains(mouseX,mouseY))chooseSurveyAction(2);
        return;
    }
    if(surveyPage==SurveyPage::Dispatch){
        for(int i=0;i<keeper_dispatch::Count;++i)if(view.row(i,surveyPage).contains(mouseX,mouseY)){
            dispatchRow=i;dispatchNotice.clear();return;
        }
        if(view.button(surveyPage).contains(mouseX,mouseY))activateDispatch();
        return;
    }
    const bool journal=surveyPage==SurveyPage::Journal;
    const int count=journal?threads::Count:WorkshopCount;
    for(int i=0;i<count;++i){
        if(!view.row(i,surveyPage).contains(mouseX,mouseY))continue;
        if(journal)journalRow=i;
        else if(fieldKitRow!=i){fieldKitRow=i;fieldKitNotice.clear();}
        return; // Clicking a row only selects it. The action button confirms.
    }
    if(view.button(surveyPage).contains(mouseX,mouseY)){
        if(journal)toggleJournalTrack();
        else buyFieldKit();
    }
}

std::string Game::waypointName(threads::Place site) const{
    if(site==threads::Place::Shore && !worldThreadSites.coast)return "Inland Signal Post";
    return std::string(threads::placeNames[std::size_t(site)]);
}

Vec Game::journalGoal(int story,int stage) const{
    return threads::objectivePoint(worldThreadSites,threads::stories[story].legs[stage]);
}
std::string Game::routeBearing(int id) const{
    if(!surveyReady || id<0 || id>=threads::Count ||
       worldThreads.stage[id]>=threads::stories[id].count ||
       (id==1 && !worldThreadSites.coast)||(id==3 && !worldThreadSites.refuge))return {};
    const auto& leg=threads::stories[id].legs[worldThreads.stage[id]];
    const Vec d=journalGoal(id,worldThreads.stage[id])-feet;
    const double range=std::hypot(d.x,d.z);
    const bool warning=id==0&&leg.place==threads::Place::Camp;
    return (warning?"Camp Warning Beacon":waypointName(leg.place))+" / "+meters(range)+" "+bearing(std::atan2(d.x,-d.z));
}

namespace {
constexpr Vec SignalLo{-.46,.68,-.40},SignalHi{.46,1.30,.40};
constexpr Vec SignalLens{0,1.19,-.408};
constexpr Vec WarningLo{-.41,.77,-.34},WarningHi{.41,1.42,.34};
}
namespace {
constexpr Vec EchoLo{-.32,.24,-.23},EchoHi{.32,.68,.23};
constexpr Vec EchoCenter{0,.46,0};
constexpr Vec PlateLo{-.32,.24,-.24},PlateHi{.32,.36,.24},PlateCenter{0,.30,0};
constexpr Vec DeskLo{-.66,.77,-.42},DeskHi{.66,1.23,.42};
}
void Game::advanceCoastalFish(double dt){
    if(!surveyReady||!worldThreadSites.coast||!world.seed||level>=0)return;
    const auto reef=worldThreadSites.at(threads::Place::Sounding);
    const Vec eye=camera();
    if(length(eye-reef)>coastfish::ActiveRange)return;
    const auto wet=[&](Vec p){
        const auto t=parent(floorCell(p),32);
        return world.tileReady(t.x,t.z)&&world.waterAt(p);
    };
    std::optional<coastfish::Wake> wake;
    if(scoutSub.piloting&&scoutSub.position)
        wake=coastfish::Wake{*scoutSub.position,scoutSub.velocity-
            campaign_water::current(*scoutSub.position,*world.seed)*.65};
    coastfish::advance(echoShoal,reef,eye,dt,*world.seed,wet,wake);
}
namespace {
constexpr Vec GardenLo{-.84,.14,-.84},GardenHi{.84,1.08,.84};
constexpr Vec GardenCenter{0,.78,0};
}
std::optional<Vec> Game::submergedGarden(int id) const{
    if(id<0||id>=lantern_gardens::Count||!gardenSites[id]||!modernWorld)return {};
    Vec point=*gardenSites[id];
    const auto cell=floorCell(point),tile=parent(cell,32);
    if(!world.tileReady(tile.x,tile.z))return {};
    const auto* roof=world.roof(cell);
    if(!roof)return {};
    point.y=roof->height(point.x-cell.x,point.z-cell.z);
    if(world.waterAt(point-Vec{0,.24,0})||!world.waterAt(point+GardenCenter))return {};
    for(Vec at:{Vec{.7,.67,0},Vec{-.7,.67,0},Vec{0,.67,.7},Vec{0,.67,-.7}})
        if(!world.waterAt(point+at))return {};
    return point;
}
std::optional<int> Game::aimedGarden() const{
    if(!surveyReady||level>=0||flying||!swimming.active||scoutSub.piloting||body()<=.25)return {};
    const auto eye=camera(),dir=viewDirection(yaw,pitch);
    if(!world.waterAt(eye))return {};
    for(int id=0;id<lantern_gardens::Count;++id){
        if(!gardenSites[id]||length(eye-*gardenSites[id])>5.)continue;
        if(const auto p=submergedGarden(id)){
            const double hit=rayBox(eye,dir,*p+GardenLo,*p+GardenHi,lantern_gardens::Reach);
            if(hit<lantern_gardens::Reach&&!world.ray(eye,dir,FineDepth,hit))return id;
        }
    }
    return {};
}
bool Game::observeGarden(){
    const auto id=aimedGarden();
    if(!id)return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    const auto name=std::string(lantern_gardens::Names[*id]);
    if(gardenLog.observe(*id))
        message(name+" logged. Its glow pulses in the Echo Wreck's old signal rhythm.");
    else message(name+" / Already logged. Leave the colony intact.");
    return true;
}
bool Game::activeTidePoolMark(int id) const{
    if(id<0||id>=tide_pool_marks::Count||!tidePoolSites[id])return false;
    const Vec at=*tidePoolSites[id];
    const Cell c=floorCell(at),tile=parent(c,32);
    if(!world.tileReady(tile.x,tile.z))return false;
    // The feature is decorative geometry, never a collider. If a player
    // removes its supporting column or fills its water, hide the decoration.
    for(int y=c.y-2;y<=c.y;++y)
        if(world.altered({c.x,y,c.z}))return false;
    constexpr double r=tide_pool_marks::Radius;
    return world.waterAt(at)&&!world.overlaps(Box{at-Vec{r,.17,r},at+Vec{r,.17,r}});
}
std::optional<int> Game::aimedTidePoolMark() const{
    if(!surveyReady||level>=0||flying||!swimming.active||scoutSub.piloting||precision<1)return {};
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    constexpr double r=tide_pool_marks::Radius,reach=tide_pool_marks::Reach;
    std::optional<int> closest;
    double distance=reach;
    for(int id=0;id<tide_pool_marks::Count;++id){
        if(!tidePoolSites[id]||length(eye-*tidePoolSites[id])>reach+r||!activeTidePoolMark(id))continue;
        if(!world.waterAt(eye))return {};
        const auto at=*tidePoolSites[id];
        const double hit=rayBox(eye,dir,at-Vec{r,.17,r},at+Vec{r,.17,r},reach);
        if(hit<distance&&!world.ray(eye,dir,FineDepth,hit)){closest=id;distance=hit;}
    }
    return closest;
}
bool Game::observeTidePoolMark(){
    const auto id=aimedTidePoolMark();
    if(!id)return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    const auto name=std::string(tide_pool_marks::Names[*id]);
    if(tidePoolLog.see(*id))message(name+" / Logged on the Survey Map.");
    else message(name+" / Already logged. Leave the formation intact.");
    return true;
}
void Game::drawTidePoolMarks(Vec eye){
    // A submerged glint is visible at ordinary scale. Details and logging
    // reward shrinking, while the exact same water and terrain remain solid.
    for(int id=0;id<tide_pool_marks::Count;++id){
        if(!tidePoolSites[id]||length(eye-*tidePoolSites[id])>3.5||!activeTidePoolMark(id))continue;
        const auto at=*tidePoolSites[id];
        if(!tidePoolMeshes[id].vertices){
            Geometry geo;
            constexpr std::array<Color,3> Inks{{{.39f,.87f,.9f},{.89f,.58f,.34f},{.74f,.72f,.55f}}};
            const auto ink=Inks[id];
            // A low mineral stalk visually anchors the feature to the bed.
            const auto cell=floorCell(at);
            const auto* roof=world.roof(cell);
            if(!roof)continue;
            const double base=roof->height(.5,.5)-at.y;
            geo.tube({0,base,0},{0,-.09,0},.048,Copper,ink,6);
            for(int j=0;j<7;++j){
                const double angle=(j*2.399963)+(id*.71);
                const Vec to{.129*std::cos(angle),.013*(j-3),.129*std::sin(angle)};
                geo.tube({0,-.075,0},to,.012,Quartz,ink,5);
                geo.stone(to,.023,Quartz,ink,3,6);
            }
            if(id==2){
                geo.box({-.073,-.06,-.036},{.073,.066,.036},Stone,ink);
                for(int k=0;k<3;++k)
                    geo.tube({-.046,.038-k*.029,.038},{.039,.038-k*.029,.038},.005,Copper,{.99f,.82f,.54f},4);
            }
            tidePoolMeshes[id].upload(geo);
        }
        renderer.draw(tidePoolMeshes[id],at,1.,0.,nullptr,
            float(.31+.11*std::sin(playTime*2.1+id*1.4)));
    }
}
void Game::drawLanternGardens(Vec eye){
    if(!worldThreadSites.coast||precision>2)return;
    bool eyeWet=false,classified=false;
    for(int id=0;id<lantern_gardens::Count;++id){
        if(!gardenSites[id]||length(eye-*gardenSites[id])>lantern_gardens::DrawRange)continue;
        if(!classified){eyeWet=world.waterAt(eye);classified=true;}
        if(!eyeWet)return;
        const auto at=submergedGarden(id);
        if(!at)continue;
        if(!gardenStems[id].vertices){
            Geometry stem,glow;
            constexpr std::array<Color,3> inks{{{.28f,.92f,.83f},{1.f,.63f,.24f},{.64f,.70f,1.f}}};
            const auto ink=inks[id];
            for(int j=0;j<7;++j){
                const double theta=j*2.399963+id*.91;
                const double radius=.15+.083*j;
                const Vec axis{std::sin(theta),0,std::cos(theta)},right{-axis.z,0,axis.x};
                const Vec base=axis*radius+Vec{0,.035,0};
                const double height=.36+.080*((j*5+id)%7);
                const Vec tip=base+axis*(.075+.014*j)+Vec{0,height,0};
                const Color stalk{ink.r*.34f,ink.g*.43f,ink.b*.52f};
                stem.stone(base,.11,Stone,{.34f,.48f,.45f},4,6);
                stem.tube(base,tip,.028,Timber,stalk,6);
                if(id==0){
                    glow.stone(tip,.105,Lamp,ink,5,8);
                    for(int k=0;k<3;++k)
                        stem.tube(tip,tip+(axis*std::sin(k*2.*Pi/3)+right*std::cos(k*2.*Pi/3))*.075-Vec{0,.14,0},
                            .013,Copper,stalk,5);
                }else if(id==1){
                    for(int k=-2;k<=2;++k){
                        const Vec fringe=tip+right*(k*.082)+Vec{0,.23-.022*std::abs(k),0};
                        stem.tube(tip-Vec{0,.22,0},fringe,.013,Copper,stalk,5);
                        glow.stone(fringe,.034,Lamp,ink,4,6);
                    }
                }else{
                    for(int k=0;k<4;++k){
                        const Vec arm=tip+right*((k-1.5)*.064)+Vec{0,k*.045,0};
                        stem.tube(base+Vec{0,height*.63,0},arm,.013,Copper,stalk,5);
                        glow.stone(arm,.047,Lamp,ink,4,6);
                    }
                }
            }
            // The habitat placement is validated against actual underwater
            // cells, so nonemissive stems can receive the same caustics as terrain.
            for(auto& v:stem.points)v.id+=shore_waterline::OpticsTag;
            gardenStems[id].upload(stem);gardenLights[id].upload(glow);
        }
        const double range=length(eye-(*at+GardenCenter));
        const double sway=.095*std::sin(std::fmod(playTime,12.)*2.*Pi/4.+id*.9);
        renderer.draw(gardenStems[id],*at,1.,sway);
        renderer.draw(gardenLights[id],*at,1.,sway,nullptr,
            lantern_gardens::light(id,playTime,range,swimming.active&&!scoutSub.piloting));
    }
}
void Game::drawCoastalFish(Vec eye){
    if(!worldThreadSites.coast||!echoShoal.initialized)return;
    const Vec reef=worldThreadSites.at(threads::Place::Sounding);
    if(length(eye-reef)>coastfish::ActiveRange||!world.waterAt(eye))return;
    if(fishMeshRevision!=echoShoal.revision){
        coastalFishGeometry.points.clear();
        auto& g=coastalFishGeometry;
        g.points.reserve(6000);
        constexpr std::array<double,4> bodyX{-.34,-.18,.12,.40};
        constexpr std::array<double,4> radii{.025,.115,.15,.042};
        constexpr int Sides=6;
        for(const auto& f:echoShoal.fish){
            if(!f.live)continue;
            const Vec origin=f.position-reef,side{-f.heading.z,0,f.heading.x},up{0,1,0};
            const double beat=std::sin(f.tailPhase);
            const auto p=[&](double x,double y,double z){
                const double weight=std::clamp((-.04-x)*2.0,0.,1.);
                return origin+(f.heading*x+up*y+side*(z+.163*weight*weight*beat))*f.length;
            };
            const auto flank=f.amber?Color{1.03f,.63f,.23f}:Color{.48f,1.00f,1.13f};
            const auto back=f.amber?Color{.58f,.33f,.12f}:Color{.21f,.45f,.53f};
            const Color belly{.80f,.92f,.85f},eyeTint{.13f,.20f,.17f};
            const auto crossSection=[&](int ring,int n){
                const double a=2.*Pi*n/Sides;
                const double tall=f.amber?1.31:1.;
                return p(bodyX[ring],std::cos(a)*radii[ring]*tall,std::sin(a)*radii[ring]*.64);
            };
            for(int ring=0;ring<3;++ring)for(int k=0;k<Sides;++k)
                g.quad(crossSection(ring,k),crossSection(ring+1,k),crossSection(ring+1,k+1),crossSection(ring,k+1),
                    Quartz,k==2||k==3?belly:k==0||k==5?back:flank);
            for(int k=0;k<Sides;++k)
                g.triangle(crossSection(3,k),p(.50,0,0),crossSection(3,k+1),Quartz,flank);
            const Vec root=p(-.32,0,0),tip=p(-.55,0,0);
            g.triangle(root,p(-.67,.18,0),tip,Quartz,flank);
            g.triangle(root,tip,p(-.67,-.15,0),Quartz,flank);
            g.triangle(p(.16,.125,0),p(-.11,.26,0),p(-.22,.075,0),Quartz,back);
            for(double z:{-1.,1.}){
                g.triangle(p(.14,-.04,z*.071),p(-.14,-.12,z*.23),p(-.03,-.10,z*.063),Quartz,flank);
                g.stone(p(.32,.041,z*.047),f.length*.025,Coal,eyeTint,3,5);
            }
        }
        coastalFish.upload(g,true);
        fishMeshRevision=echoShoal.revision;
    }
    renderer.draw(coastalFish,reef);
}

void Game::drawEchoWreck(Vec eye){
    if(!worldThreadSites.coast)return;
    const Vec at=worldThreadSites.at(threads::Place::Sounding);
    const auto tile=parent(floorCell(at),32);
    if(length(eye-at)>52. || !world.tileReady(tile.x,tile.z))return;
    if(!echoWreck.vertices){
        // A broken survey skiff: visible keel, sprung ribs, torn plating
        // and a recorder on the floating end of the old signal cable.
        Geometry hull,recorder,beacon;
        const double floor=worldThreadSites.wreckBed-at.y;
        const Color steel{.65f,.79f,.76f}, iron{.58f,.55f,.47f};
        const Color rust{.73f,.48f,.26f},brass{1.0f,.78f,.46f};
        hull.tube({0,floor+.14,-1.65},{0,floor+.19,1.62},.105,Iron,iron);
        const auto rib=[&](int i,double side){
            constexpr std::array<double,5> widths{.27,.76,.88,.69,.23};
            return Vec{side*widths[i],floor+.49+.095*i,1.6-.79*i};
        };
        for(int i=0;i<5;++i){
            const Vec p{0,floor+.145,1.6-.79*i};
            for(double edge:{-1.,1.})hull.tube(p,rib(i,edge),.055,Iron,rust);
            if(i==4)continue;
            for(double edge:{-1.,1.}){
                if(edge>0 && (i==1||i==2))continue; // a split open side
                const Vec a=rib(i,edge),b=rib(i+1,edge);
                hull.tube(a,b,.050,Iron,steel);
                hull.quad(a,b,{0,floor+.15,b.z},{0,floor+.15,a.z},Steel,steel);
            }
        }
        hull.box({-.42,floor+.19,.50},{.39,floor+.29,1.06},Timber);
        hull.tube({-.45,floor+.27,-.55},{.58,floor+.88,.09},.064,Copper,rust);
        hull.tube({-.46,floor+.27,-.55},{-.57,-.25,-.35},.022,Iron,iron);
        hull.tube({-.57,-.25,-.35},{-.19,.28,0},.022,Iron,iron);
        hull.tube({.17,.17,0},{.17,.31,0},.036,Iron,iron);
        hull.stone({.17,.16,0},.13,Copper,brass,4,8);
        recorder.box(EchoLo,EchoHi,BrassTexture,brass);
        for(double x:{-.24,.24})
            recorder.box({x-.035,.23,-.241},{x+.035,.69,.241},Iron,{.82f,.75f,.66f});
        recorder.tube({-.21,.68,0},{-.21,.87,0},.027,Iron,iron);
        for(double z:{-.235,.235})
            beacon.stone({0,.48,z},.066,Lamp,{.40f,.95f,.84f},4,8);
        echoWreck.upload(hull);echoRecorder.upload(recorder);echoRecorderGlow.upload(beacon);
    }
    renderer.draw(echoWreck,at);
    if(keelSurvey.stage()==keel_survey::Stage::Dive && world.waterAt(keelPlateAt()+PlateCenter)){
        if(!keelPlate.vertices){
            Geometry plate;
            plate.box(PlateLo,PlateHi,BrassTexture,{.96f,.66f,.32f});
            for(double x:{-.23,.23})for(double z:{-.15,.15})
                plate.stone({x,.37,z},.033,Iron,{.55f,.70f,.68f},4,8);
            plate.tube({-.14,.37,0},{.14,.37,0},.025,Copper,{1.f,.77f,.40f},8);
            keelPlate.upload(plate);
        }
        renderer.draw(keelPlate,keelPlateAt(),1,0,nullptr,.62f);
    }
    if(worldThreads.stage[1]==0 && world.waterAt(at+EchoCenter)){
        renderer.draw(echoRecorder,at);
        renderer.draw(echoRecorderGlow,at,1,0,nullptr,1.10f);
    }
}
void Game::drawTideDesk(Vec eye){
    if(!worldThreadSites.coast)return;
    const Vec point=worldThreadSites.at(threads::Place::TideDesk);
    if(length(eye-point)>42.)return;
    const auto at=surveyGround(point);
    if(!at)return;
    if(!tideDesk.vertices){
        Geometry desk,log;
        const Color wood{.70f,.52f,.34f},brass{.77f,.62f,.35f},
                    paper{.88f,.83f,.66f},ink{.22f,.42f,.52f};
        for(double x:{-.53,.53})for(double z:{-.31,.31})
            desk.box({x-.055,-.14,z-.055},{x+.055,.87,z+.055},Timber,wood);
        desk.box({-.67,.79,-.44},{.67,.89,.44},Timber,wood);
        desk.box({-.63,.89,.32},{.63,.98,.40},Copper,brass);
        for(double x:{-.35,.30}){
            desk.box({x-.18,.89,-.26},{x+.18,.907,.22},Timber,paper);
            for(int i=0;i<4;++i)
                desk.tube({x-.13,.914,-.10+i*.065},{x+.115,.914,-.05+i*.065},
                    .008,Copper,ink);
        }
        desk.box({-.56,.90,-.36},{-.34,.95,-.27},Copper,brass);
        log.box({-.16,.89,-.12},{.16,1.07,.14},Steel,brass);
        for(double x:{-.09,0.,.09})log.tube({x,1.086,-.075},{x,1.086,.075},.014,Copper);
        log.stone({0,1.092,.092},.035,Lamp,{.32f,.84f,.73f},4,8);
        tideDesk.upload(desk);tideLog.upload(log);
    }
    renderer.draw(tideDesk,*at);
    if(worldThreads.tideLogFiled())renderer.draw(tideLog,*at,1,0,nullptr,.50f);
}
Vec Game::keelPlateAt() const{
    return worldThreadSites.at(threads::Place::Sounding)+Vec{.66,-.18,0};
}
std::optional<Vec> Game::keelSurveyGoal() const{
    if(!surveyReady||!worldThreadSites.coast||!worldThreads.tideLogFiled())return {};
    using enum keel_survey::Stage;
    if(keelSurvey.stage()==Dive)return keelPlateAt();
    if(keelSurvey.stage()==Return)return worldThreadSites.at(threads::Place::TideDesk);
    return {};
}
bool Game::keelRoutePinned() const{
    return keelSurvey.tracked()&&bool(keelSurveyGoal())&&routeBearing(worldThreads.tracking).empty();
}
bool Game::aimsAtKeelPlate() const{
    if(!keelSurveyGoal()||keelSurvey.stage()!=keel_survey::Stage::Dive||level>=0||
       flying||scoutSub.piloting||!swimming.active||body()<=.25)return false;
    const Vec at=keelPlateAt(),eye=camera();
    const auto tile=parent(floorCell(at),32);
    if(!world.tileReady(tile.x,tile.z)||!world.waterAt(eye)||!world.waterAt(at+PlateCenter))return false;
    const auto contact=threads::Contact{feet,body(),true,false,true,false};
    if(!threads::qualifies(threads::stories[1].legs[0],at,contact))return false;
    const double hit=rayBox(eye,viewDirection(yaw,pitch),at+PlateLo,at+PlateHi,2.8);
    return hit<2.8&&!world.ray(eye,viewDirection(yaw,pitch),FineDepth,hit);
}
bool Game::recoverKeelPlate(){
    if(!aimsAtKeelPlate()||!keelSurvey.take())return false;
    message("Keel plate recovered. Take it to the camp Chart Desk to calibrate your swim trim.");
    return true;
}
bool Game::aimsAtTideDesk() const{
    if(!surveyReady||!worldThreadSites.coast||level>=0||scoutSub.piloting||
       swimming.active||flying||!grounded)return false;
    const auto& leg=threads::stories[1].legs[2];
    const Vec point=worldThreadSites.at(leg.place);
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    if(!threads::qualifies(leg,point,contact))return false;
    const auto at=surveyGround(point);
    if(!at)return false;
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    constexpr double reach=3.4;
    const double hit=rayBox(eye,dir,*at+DeskLo,*at+DeskHi,reach);
    return hit<reach&&!world.ray(eye,dir,FineDepth,hit);
}
bool Game::useTideDesk(){
    if(!aimsAtTideDesk())return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    if(dispatchLead()==keeper_dispatch::Lead::Return){
        if(dispatchLog.archive(dispatchLead(),true,progression))
            message("A Light Inland / The coast and hill signals are one network again. +12 Lifebloom.");
        else message("A Light Inland / The dispatch is ready. Make space for 12 Lifebloom.");
        return true;
    }
    if(worldThreads.tideLogFiled()){
        if(keelSurvey.open(true))
            message("Keel Survey accepted. Recover the bronze plate beside the wreck's split rail.");
        else if(keelSurvey.file())
            message("Keel Survey filed. Swim trim calibrated: +10% horizontal thrust at full size.");
        else if(keelSurvey.stage()==keel_survey::Stage::Dive)
            message("Keel Survey open. Dive to the wreck and look beside the split rail.");
        else message("Crew log: swim trim calibrated. The current ran sideways at the wreck.");
        return true;
    }
    if(worldThreads.stage[1]!=2){
        message("Camp Chart Desk: empty. Recover the wreck's tide recorder and return via Shore Station.");
        return true;
    }
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    const auto update=threads::observe(worldThreads,worldThreadSites,contact,progression,threads::Place::TideDesk);
    if(!(update.moved&2u))return false;
    if(worldThreads.tracking==1)worldThreads.tracking=-1;
    message(update.paid&2u?"Crew log filed at camp. +18 Lifebloom":
        "Crew log filed at camp. Reward waits for wallet space.");
    return true;
}
bool Game::aimsAtEchoRecorder() const{
    if(!surveyReady||!worldThreadSites.coast||level>=0||flying||scoutSub.piloting||
       !swimming.active||worldThreads.stage[1]!=0||body()<=.25)return false;
    const auto at=worldThreadSites.at(threads::Place::Sounding);
    if(std::abs(feet.x-at.x)>3. || std::abs(feet.z-at.z)>3.)return false;
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    const auto tile=parent(floorCell(at),32);
    if(!world.tileReady(tile.x,tile.z)||!world.waterAt(eye)||!world.waterAt(at+EchoCenter))return false;
    const threads::Contact c{feet,body(),true,false,true,flying};
    if(!threads::qualifies(threads::stories[1].legs[0],at,c))return false;
    const double hit=rayBox(eye,dir,at+EchoLo,at+EchoHi,2.8);
    return hit<2.8&&!world.ray(eye,dir,FineDepth,hit);
}
bool Game::recoverEchoRecorder(){
    if(!aimsAtEchoRecorder())return false;
    const threads::Contact contact{feet,body(),true,false,true,false};
    const auto step=threads::observe(worldThreads,worldThreadSites,contact,progression,threads::Place::Sounding);
    if(!(step.moved&2u))return false;
    message("Tide recorder recovered. Get ashore with the crew's last log.");
    return true;
}

namespace {
constexpr Vec RubbingLo{-.11,.071,-.075},RubbingHi{.11,.22,.075},RubbingAim{0,.145,0};
}
std::optional<Vec> Game::surveyGround(Vec at) const{
    // Never request streaming from rendering. Use the actual sampled terrain
    // under each prop so it also follows terrain changes rather than floating.
    const auto c=floorCell(at);
    const auto tile=parent(c,32);
    if(!world.tileReady(tile.x,tile.z))return {};
    const auto* roof=world.roof(c);
    if(!roof)return {};
    at.y=roof->height(at.x-c.x,at.z-c.z);
    if(world.waterAt(at+Vec{0,.12,0}))return {};
    return at;
}
void Game::drawSmallRoad(Vec eye){
    const Vec from=worldThreadSites.at(threads::Place::Glade);
    const Vec to=worldThreadSites.at(threads::Place::Notch);
    if(length(eye-from)>62. && length(eye-to)>62.)return;
    if(!smallRoadMarker.vertices){
        Geometry marker,nail,notch,seal;
        const Color shale{.63f,.67f,.59f},rust{.78f,.55f,.30f},linen{.97f,.84f,.59f};
        // Tall trail cairn with a copper fork and a torn survey ribbon.
        marker.stone({0,.19,0},.42,Stone,shale,5,9);
        marker.stone({-.04,.46,.03},.29,Stone,shale,5,8);
        marker.stone({.06,.67,-.01},.21,Stone,shale,5,7);
        marker.tube({.04,.49,0},{.04,1.31,0},.035,Timber);
        marker.tube({.04,.97,0},{.26,1.21,0},.026,Copper,rust);
        marker.tube({.04,.97,0},{-.18,1.18,0},.026,Copper,rust);
        marker.quad({.04,1.21,.014},{.38,1.20,.08},{.31,1.08,.09},{.04,1.09,.014},Timber,linen);
        // Small nails double as visual breadcrumbs and have no edit/save cost.
        nail.stone({0,.026,0},.058,Copper,rust,4,7);
        nail.stone({0,.066,0},.028,Lamp,{.99f,.57f,.29f},4,6);
        for(double x:{-.24,.24}){
            notch.stone({x,.13,0},.14,Stone,shale,5,8);
            notch.stone({x*.94,.27,.014},.108,Stone,shale,5,7);
            notch.stone({x*.71,.36,.015},.093,Stone,shale,4,8);
        }
        notch.tube({-.22,.36,.02},{.18,.40,-.035},.073,Stone,shale);
        notch.box({-.13,-.045,-.12},{.13,.071,.12},Stone,shale);
        seal.box(RubbingLo,RubbingHi,BrassTexture,linen);
        for(double z:{-.077,.077}){
            seal.tube({-.064,.105,z},{.061,.105,z},.009,Copper,rust);
            seal.tube({-.038,.145,z},{.053,.145,z},.009,Copper,rust);
            seal.stone({0,.183,z},.024,Lamp,{.98f,.72f,.34f},4,7);
        }
        smallRoadMarker.upload(marker);smallRoadNail.upload(nail);
        smallRoadNotch.upload(notch);smallRoadSeal.upload(seal);
    }
    if(const auto at=surveyGround(from))renderer.draw(smallRoadMarker,*at);
    const Vec across=unit(Vec{from.z-to.z,0,to.x-from.x});
    for(int i=1;i<=5;++i){
        const Vec trail=from+(to-from)*(double(i)/6.)+across*std::sin(i*.9)*.48;
        if(length(eye-trail)<20.)
            if(const auto at=surveyGround(trail))renderer.draw(smallRoadNail,*at,1,0,nullptr,.45f);
    }
    if(const auto at=surveyGround(to)){
        renderer.draw(smallRoadNotch,*at);
        renderer.draw(smallRoadSeal,*at,1,0,nullptr,worldThreads.stage[2]<2?.75f:0.f);
    }
}
bool Game::aimsAtSmallRoad() const{
    if(!surveyReady||level>=0||flying||scoutSub.piloting||swimming.active||
       !grounded||worldThreads.stage[2]!=1||body()>.25)return false;
    const Vec site=worldThreadSites.at(threads::Place::Notch);
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    if(!threads::qualifies(threads::stories[2].legs[1],site,contact))return false;
    const auto at=surveyGround(site);
    if(!at)return false;
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    const double reach=.56+1.5*body();
    const double hit=rayBox(eye,dir,*at+RubbingLo,*at+RubbingHi,reach);
    return hit<reach&&!world.ray(eye,dir,FineDepth,hit);
}
bool Game::readSmallRoad(){
    if(!aimsAtSmallRoad())return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    const auto step=threads::observe(worldThreads,worldThreadSites,contact,progression,threads::Place::Notch);
    if(!(step.moved&4u))return false;
    message("Rubbing copied. The little road was here all along. Bring your notes back to the glade.");
    return true;
}

namespace {
constexpr Vec RefugeLo{-.42,.56,-.31},RefugeHi{.42,1.46,.31};
constexpr Vec CrownLo{-.42,.17,-.36},CrownHi{.42,.72,.36};
}
std::optional<Vec> Game::keeperSignGround(const keeper_trail::Post& post) const{
    const auto at=surveyGround(post.foot);
    // Do not let a waymark drop down a shaft or appear inside new terrain.
    if(!at||std::abs(at->y-post.foot.y)>.65||
       world.overlaps(*at+Vec{0,.17,0},.26,4.8))return {};
    return at;
}
void Game::drawKeeperTrail(Vec eye){
    if(level>=0)return;
    int drawn=0;
    for(const auto& post:keeperTrail){
        if(length(eye-post.foot)>34.)continue;
        const auto at=keeperSignGround(post);
        if(!at)continue;
        if(!keeperTrailSign.vertices){
            Geometry sign;
            const Color slate{.40f,.47f,.45f},wood{.47f,.31f,.19f},brass{.95f,.66f,.29f};
            sign.stone({0,.08,0},.21,Stone,slate,4,7);
            sign.tube({0,-.13,0},{0,1.24,0},.045,Timber,wood,7);
            sign.box({-.29,.88,-.055},{.19,1.17,.055},Timber,wood);
            for(double side:{-1.,1.}){
                const double z=.058*side;
                // Brass grain follows the trail on both faces, even when
                // read from the opposite shoulder.
                const Vec lo{-.22,.991,z},hi{.085,1.043,z};
                sign.box({lo.x,lo.y,z-.004},{hi.x,hi.y,z+.004},Copper,brass);
                const Vec a{.065,.926,z},b{.244,1.017,z},c{.065,1.108,z};
                if(side>0)sign.triangle(a,b,c,Copper,brass);
                else sign.triangle(c,b,a,Copper,brass);
            }
            keeperTrailSign.upload(sign);
        }
        renderer.draw(keeperTrailSign,*at,1,std::atan2(-post.onward.z,post.onward.x));
        if(++drawn==24)break;
    }
}
bool Game::aimsAtKeeperSign() const{
    if(!surveyReady||level>=0||scoutSub.piloting||swimming.active||flying||!grounded||body()<=.25)return false;
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    for(const auto& post:keeperTrail){
        if(length(eye-post.foot)>5.)continue;
        const auto at=keeperSignGround(post);
        if(!at)continue;
        // The board turns with the route. Test the board in that same local
        // frame rather than letting a large axis-aligned box catch empty air.
        const auto local=[&](Vec v){return Vec{
            v.x*post.onward.x+v.z*post.onward.z,v.y,
            -v.x*post.onward.z+v.z*post.onward.x};};
        const double hit=rayBox(local(eye-*at),local(dir),{-.29,.88,-.062},{.245,1.17,.062},3.2);
        if(hit<3.2&&!world.ray(eye,dir,FineDepth,hit))return true;
    }
    return false;
}
bool Game::readKeeperSign(){
    if(!aimsAtKeeperSign())return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    message("Keeper's Trail: Glass Crown. Follow the brass arrows uphill.");
    return true;
}
void Game::drawRefuge(Vec eye){
    if(!worldThreadSites.refuge)return;
    for(const auto site:{threads::Place::Refuge,threads::Place::Crown}){
        const Vec point=worldThreadSites.at(site);
        if(length(eye-point)>62.)continue;
        const auto at=surveyGround(point);
        if(!at)continue;
        if(site==threads::Place::Refuge){
            if(!refugeFrame.vertices){
                Geometry frame,lens;
                const Color cedar{.51f,.34f,.22f},bronze{.77f,.53f,.27f},
                    tile{.31f,.42f,.43f};
                frame.box({-.63,-.15,-.41},{.63,.11,.41},Stone,tile);
                for(double x:{-.42,.42})for(double z:{-.25,.25}){
                    frame.tube({x,.11,z},{x,1.62,z},.053,Timber,cedar);
                    frame.tube({x,.82,z},{x*.48,1.52,z},.029,Timber,cedar);
                }
                frame.box({-.39,.58,-.28},{.39,.70,.28},Timber,cedar);
                frame.box({-.40,1.32,-.30},{.40,1.43,.30},Copper,bronze);
                frame.tube({-.61,1.56,0},{.61,1.56,0},.039,Timber,cedar);
                for(double z:{-.48,.48})
                    frame.quad({-.68,1.55,z},{.68,1.55,z},{.68,1.92,0},{-.68,1.92,0},Stone,tile);
                for(double y:{.71,1.28})frame.stone({0,y,0},.19,Copper,bronze,4,9);
                lens.stone({0,1.00,0},.20,Lamp,{1.f,.66f,.30f},7,14);
                for(double x:{-.14,.14})for(double z:{-.14,.14})
                    lens.tube({x,.77,z},{x,1.24,z},.014,Copper,bronze);
                refugeFrame.upload(frame);refugeLens.upload(lens);
            }
            renderer.draw(refugeFrame,*at);
            if(worldThreads.stage[3]==3)renderer.draw(refugeLens,*at,1,0,nullptr,1.45f);
        }else{
            if(!crownCache.vertices){
                Geometry cairn;
                const Color shale{.53f,.62f,.68f},brass{.84f,.62f,.34f};
                cairn.stone({0,.14,0},.48,Stone,shale,5,8);
                cairn.stone({.10,.35,.07},.30,Stone,shale,5,8);
                cairn.box({-.28,.32,-.24},{.28,.56,.24},Copper,brass);
                for(double x:{-.19,.19})
                    cairn.tube({x,.57,-.225},{x,.57,.225},.021,Iron);
                cairn.tube({-.48,.21,.23},{-.48,1.38,.23},.033,Timber);
                cairn.quad({-.48,1.35,.23},{-.09,1.24,.26},{-.17,1.11,.27},{-.48,1.12,.23},
                    Timber,{.44f,.70f,.74f});
                crownCache.upload(cairn);
            }
            renderer.draw(crownCache,*at);
        }
    }
}
std::optional<threads::Place> Game::aimedRefuge() const{
    if(!surveyReady||!worldThreadSites.refuge||level>=0||scoutSub.piloting||
       swimming.active||flying||!grounded||body()<=.25)return {};
    const auto state=worldThreads.stage[3];
    const auto site=state==1?threads::Place::Crown:threads::Place::Refuge;
    const auto point=worldThreadSites.at(site);
    const auto at=surveyGround(point);
    if(!at||std::hypot(feet.x-at->x,feet.z-at->z)>3.75||std::abs(feet.y-at->y)>2.6)return {};
    const auto dir=viewDirection(yaw,pitch),eye=camera();
    const bool crown=site==threads::Place::Crown;
    const double hit=rayBox(eye,dir,*at+(crown?CrownLo:RefugeLo),*at+(crown?CrownHi:RefugeHi),3.4);
    if(hit>=3.4||world.ray(eye,dir,FineDepth,hit))return {};
    return site;
}
bool Game::useRefuge(){
    const auto site=aimedRefuge();
    if(!site)return false;
    focus();
    if(deviceTarget||gateTarget)return false;
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    const auto change=threads::observe(worldThreads,worldThreadSites,contact,progression,site);
    if(change.moved&8u){
        if(*site==threads::Place::Crown)
            message("The keeper's lens is intact. Carry it back to Cedar Refuge.");
        else message(change.paid&8u?"Cedar Refuge lit. +24 Lifebloom":
            "Cedar Refuge lit. Reward waits for wallet space.");
    }else message(worldThreads.stage[3]==3?"The lantern still burns. The road is yours.":
        "A cold lantern. Its keeper took the lens to Glass Crown.");
    return true;
}

void Game::drawSignalStations(Vec eye){
    for(auto site:{threads::Place::Ridge,threads::Place::Shore}){
        const Vec at=worldThreadSites.at(site);
        const auto cell=floorCell(at);
        if(length(eye-at)>100 || !world.tileReady(cell.x>>5,cell.z>>5))continue;
        auto& mesh=site==threads::Place::Ridge?signalTower:signalReceiver;
        if(!mesh.vertices){
            Geometry frame;
            frame.box({-.53,-.40,-.44},{.53,.14,.44},Stone,{.66f,.72f,.73f});
            for(double x:{-.35,.35}){
                frame.tube({x,.10,-.29},{x,1.29,-.29},.052,Iron);
                frame.tube({x,.10,.29},{x,1.29,.29},.052,Iron);
                frame.tube({x,.21,-.29},{x,.83,.29},.027,Iron);
            }
            frame.box(SignalLo,SignalHi,Steel,{.43f,.63f,.60f});
            frame.box({-.47,1.27,-.42},{.47,1.35,.42},Copper,{.65f,.55f,.41f});
            for(double x:{-.29,.29})for(double z:{-.40,.40}){
                const double side=z>0?1.:-1.;
                frame.box({x-.10,.87,z-.018},{x+.10,1.14,z+.018},Iron);
                for(double y:{.92,.99,1.06})frame.tube({x-.07,y,z+side*.024},{x+.07,y,z+side*.024},.014,Copper);
            }
            frame.tube({0,1.30,.11},{0,site==threads::Place::Ridge?3.60:2.05,.11},.046,Iron);
            if(site==threads::Place::Ridge){
                for(double y:{2.13,2.55,2.97}){
                    const double span=.59-(y-2.13)*.29;
                    frame.tube({-span,y,.11},{span,y,.11},.038,Copper);
                    frame.tube({0,y,-span},{0,y,span+.14},.024,Iron);
                }
                frame.tube({-.68,.12,.55},{0,2.51,.11},.014,Iron);
                frame.tube({.68,.12,-.51},{0,2.51,.11},.014,Iron);
            }else for(int i=-2;i<=2;++i)
                frame.tube({i*.11,1.58,.08},{i*.17,1.87,-.32},.022,Copper);
            mesh.upload(frame);
        }
        if(!signalLamp.vertices){
            Geometry lens;
            for(double z:{SignalLens.z,-SignalLens.z})
                lens.stone({0,SignalLens.y,z},.061,Lamp,{.39f,.90f,.73f},4,8);
            signalLamp.upload(lens);
        }
        renderer.draw(mesh,at);
        const bool live=worldThreads.stage[0]>(site==threads::Place::Ridge?0:1);
        renderer.draw(signalLamp,at,1,0,nullptr,live?1.25f:0.f);
    }
}
void Game::drawWarningPost(Vec at){
    if(!warningFrame.vertices){
        Geometry frame,lens,flag;
        const Color wood{.68f,.57f,.45f},copper{.78f,.55f,.35f},warn{.92f,.36f,.17f};
        frame.box({-.47,-.18,-.39},{.47,.13,.39},Stone);
        for(double x:{-.28,.28}){
            frame.box({x-.065,.08,-.14},{x+.065,2.10,.14},Timber,wood);
            frame.tube({x,.35,-.14},{-x,.74,-.14},.026,Iron);
        }
        frame.box(WarningLo,WarningHi,Timber,wood);
        for(double z:{-.35,.35}){
            frame.box({-.31,.92,z-.01},{.31,1.30,z+.01},Copper,copper);
            frame.box({-.27,.98,z-.022},{.21,1.23,z+.022},Timber,{.89f,.83f,.68f});
            for(int i=0;i<3;++i)
                frame.tube({-.22,1.03+i*.065,z},{.09+i*.04,1.03+i*.065,z},.013,Iron);
        }
        frame.box({-.23,2.13,-.23},{.23,2.23,.23},Copper);
        frame.box({-.27,2.61,-.26},{.27,2.72,.26},Copper);
        for(double x:{-.184,.184})for(double z:{-.185,.185})
            frame.tube({x,2.2,z},{x,2.65,z},.017,Iron);
        frame.tube({0,2.71,0},{0,3.30,0},.038,Iron);
        lens.stone({0,2.42,0},.188,Lamp,{1.f,.67f,.19f},6,10);
        for(int i=0;i<7;++i){
            const double a=i/7.,b=(i+1)/7.;
            const auto edge=[](double t,double y){return Vec{t*1.28,y+.04*std::sin(t*8.),.065*std::sin(t*7.)};};
            flag.quad(edge(a,0),edge(b,0),edge(b,-.61*(1.-b)),edge(a,-.61*(1.-a)),Timber,warn);
        }
        warningFrame.upload(frame);warningLens.upload(lens);warningFlag.upload(flag);
    }
    renderer.draw(warningFrame,at);
    const bool raised=worldThreads.warningRaised();
    renderer.draw(warningLens,at,1,0,nullptr,raised?1.6f:0.f);
    if(raised)renderer.draw(warningFlag,at+Vec{.03,3.24,0},1,.18*std::sin(playTime*1.8));
}
std::optional<threads::Place> Game::aimedSignalStation() const{
    if(!surveyReady||level>=0||scoutSub.piloting||swimming.active||flying||!grounded)return {};
    const Vec eye=camera(),dir=viewDirection(yaw,pitch);
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    constexpr double reach=3.6;
    for(const auto& leg:threads::stories[0].legs){
        if(leg.way!=threads::Way::Operate)continue;
        const auto point=threads::objectivePoint(worldThreadSites,leg);
        if(!threads::qualifies(leg,point,contact))continue;
        const bool campPost=leg.place==threads::Place::Camp;
        const auto at=campPost?surveyGround(point):std::optional{point};
        if(!at)continue;
        const auto cell=floorCell(*at);
        if(!world.tileReady(cell.x>>5,cell.z>>5))continue;
        const double hit=rayBox(eye,dir,*at+(campPost?WarningLo:SignalLo),*at+(campPost?WarningHi:SignalHi),reach);
        if(hit>=reach)continue;
        const auto obstruction=world.ray(eye,dir,FineDepth,hit);
        if(!obstruction)return leg.place;
    }
    return {};
}
bool Game::useSignalStation(){
    // Normal tools, furniture, portals, and the scout keep their own input.
    const auto station=aimedSignalStation();
    if(!station)return false;
    focus();
    if(deviceTarget || gateTarget)return false;
    if(threads::signalStation(worldThreads)!=station){
        if(*station==threads::Place::Shore && worldThreads.stage[0]==0)
            message("Receiver: silence. The ridge relay is still offline.");
        else if(*station==threads::Place::Camp)
            message(worldThreads.warningRaised()?"Warning posted: keep to high ground after dark.":"No warning logged yet. The shore receiver holds the last transmission.");
        else message("Signal holds steady.");
        return true;
    }
    const threads::Contact contact{feet,body(),true,grounded,false,flying};
    const auto advance=threads::observe(worldThreads,worldThreadSites,contact,progression,station);
    if(advance.moved&1u){
        if(*station==threads::Place::Camp){
            if(worldThreads.tracking==0)worldThreads.tracking=-1;
            message(advance.paid&1u?"Beacon lit. Keep to high ground after dark. +18 Lifebloom":
                "Beacon lit. Keep to high ground after dark. Reward waits for wallet space.");
        }else message(*station==threads::Place::Ridge?
            "Relay online. Its far receiver is waiting.":
            "Warning decoded: keep to high ground after dark. Raise the beacon at camp.");
    }
    return true;
}

void Game::updateWorldThreads(double dt){
    if(!surveyReady || level>=0 || scoutSub.piloting)return;
    surveyPoll-=std::max(0.,dt);
    if(surveyPoll>0)return;
    surveyPoll=.12;
    const bool diving=swimming.active && world.waterAt(camera());
    const threads::Contact check{feet,body(),true,grounded&&!swimming.active,diving,flying};
    const auto advance=threads::observe(worldThreads,worldThreadSites,check,progression);
    if(!(advance.moved|advance.paid))return;
    int id=worldThreads.tracking;
    if(id<0 || !((advance.moved|advance.paid)&(1u<<unsigned(id)))){
        id=0;while(id<threads::Count && !((advance.moved|advance.paid)&(1u<<unsigned(id))))++id;
    }
    if(id==threads::Count)return;
    const auto& story=threads::stories[id];
    if(advance.paid&(1u<<unsigned(id))){
        message(std::string(story.name)+" complete / +"+std::to_string(story.reward)+" Lifebloom");
        if(worldThreads.tracking==id)worldThreads.tracking=-1;
    }else if(worldThreads.stage[id]>=story.count){
        message(std::string(story.name)+" complete / Reward waits for wallet space");
    }else message(std::string(story.name)+" / Survey logged");
}

namespace {
void surveyButton(Renderer& renderer,menuui::Rect r,float s,std::string_view text,
                  bool active,bool hover,bool enabled=true){
    renderer.rect(r.x,r.y,r.w,r.h,!enabled?Color{.43f,.36f,.32f,.50f}:
        active?Color{.12f,.24f,.30f,.98f}:hover?Color{.31f,.28f,.40f,.98f}:Color{.22f,.16f,.14f,.92f});
    renderer.line(r.x,r.y+r.h-2*s,r.w,2*s,
                  active?mint:enabled?goldInk:Color{.48f,.38f,.27f,.50f});
    const float textScale=std::min(.77f*s,(r.w-8*s)/renderer.textWidth(text,1.f));
    renderer.text(r.x+(r.w-renderer.textWidth(text,textScale))*.5f,r.y+7*s,text,
                  enabled?creamInk:Color{.96f,.87f,.75f,.86f},textScale);
}
void surveyLine(Renderer& renderer,menuui::Rect r,std::string_view text,Color ink,float scale){
    if(text.empty())return;
    renderer.text(r.x,r.y,text,ink,std::min(scale,r.w/renderer.textWidth(text,1.f)));
}
}
void Game::drawSurveyTabs(const field_ui::Panel& view){
    const auto button=[&](menuui::Rect r,std::string_view text,bool active){
        surveyButton(renderer,r,view.s,text,active,r.contains(menuMouseX,menuMouseY));
    };
    for(int i=0;i<int(field_ui::names.size());++i)
        button(view.tab(i),field_ui::names[i],i==int(surveyPage));
    button(view.close(),"Close",false);
}
void Game::drawJournal(float){
    const auto view=field_ui::panel(SurveyPage::Journal,fieldWidth,fieldHeight);
    const auto [x,y,w,h]=view.frame;
    const float s=view.s;
    menuFrame(renderer,x,y,w,h,s,"Field Journal");
    drawSurveyTabs(view);
    surveyLine(renderer,view.at(19,88,568,16),"OPTIONAL STORIES / FOLLOW THEM IN ANY ORDER",menuInk,.66f*s);
    for(int i=0;i<threads::Count;++i){
        const auto& story=threads::stories[i];
        const int state=worldThreads.stage[i];
        const auto row=view.row(i,SurveyPage::Journal);
        const bool ready=i==3?worldThreadSites.refuge:i!=1||worldThreadSites.coast;
        const bool keelRow=i==1&&bool(keelSurveyGoal());
        const bool pin=(worldThreads.tracking==i && state<story.count)||(keelRow&&keelRoutePinned());
        const bool focused=i==journalRow;
        const bool hovered=row.contains(menuMouseX,menuMouseY);
        renderer.rect(row.x,row.y,row.w,row.h,focused?Color{.13f,.25f,.29f,.98f}:
            hovered?Color{.17f,.20f,.29f,.98f}:Color{.08f,.15f,.19f,.98f});
        if(focused)renderer.rect(row.x,row.y,3*s,row.h,mint);
        const std::string mark=keelRow?(pin?"KEEL TRACKED":"KEEL SURVEY"):
            !ready?(i==3?"NO SITE":"NO COAST"):state==story.count?
            (worldThreads.claimed(i)?"COMPLETE":"REWARD PENDING"):pin?"TRACKED":"AVAILABLE";
        surveyLine(renderer,{row.x+12*s,row.y+5*s,row.w*.61f,18*s},story.name,pin?mint:creamInk,.91f*s);
        const float markScale=std::min(.67f*s,row.w*.30f/renderer.textWidth(mark,1.f));
        renderer.text(row.x+row.w-11*s-renderer.textWidth(mark,markScale),row.y+7*s,mark,
                      !ready?creamInk:pin?mint:goldInk,markScale);
        for(int stage=0;stage<story.count;++stage)
            renderer.rect(row.x+(13+21*stage)*s,row.y+29*s,16*s,4*s,
                stage<state?mint:stage==state&&ready?goldInk:Color{.38f,.47f,.50f});
    }
    const auto& story=threads::stories[journalRow];
    const int step=worldThreads.stage[journalRow];
    renderer.line(x+19*s,y+300*s,w-38*s,1,rule);
    const auto line=[&](std::string_view text,float top,Color ink,float size){
        surveyLine(renderer,view.at(23,top+47,560,20),text,ink,size*s);
    };
    const bool keelPage=journalRow==1&&bool(keelSurveyGoal());
    if(keelPage){
        const bool collecting=keelSurvey.stage()==keel_survey::Stage::Dive;
        line("KEEL SURVEY / OPTIONAL FOLLOW-UP",265,menuAccent,.74f);
        line(collecting?"Recover the bronze plate beside the wreck's split rail.":
             "Bring the bronze plate back to the camp Chart Desk.",289,menuInk,.80f);
        line(keelRoutePinned()?"Route is visible on the map and HUD.":
             "Route hidden. You can keep exploring; your progress is saved.",314,menuMuted,.72f);
    }else if(step>=story.count){
        line(story.close,265,menuInk,.77f);
        line(worldThreads.claimed(journalRow)?"Reward received.":"Completed. Reward waits for wallet space.",
             293,menuAccent,.77f);
    }else if(journalRow==3&&!worldThreadSites.refuge){
        line("No dry refuge and cairn pair was charted in this starting region.",265,menuInk,.77f);
        line("Explore freely or choose another story.",293,menuAccent,.77f);
    }else if(journalRow==1&&!worldThreadSites.coast){
        line("No suitable coast was charted near this world’s starting region.",265,menuInk,.77f);
        line("The other stories are still available.",293,menuAccent,.77f);
    }else{
        line(story.hook,262,menuMuted,.74f);
        auto objective=story.legs[step].objective;
        if(story.legs[step].place==threads::Place::Shore&&!worldThreadSites.coast&&journalRow==0)
            objective="Tune the receiver at the Inland Signal Post.";
        line(objective,288,menuInk,.83f);
        line(routeBearing(journalRow),314,menuAccent,.77f);
    }
    const bool pinned=keelPage?keelRoutePinned():worldThreads.tracking==journalRow;
    const auto action=view.button(SurveyPage::Journal);
    surveyButton(renderer,action,s,pinned?"Stop tracking":"Track route",pinned,
                 action.contains(menuMouseX,menuMouseY),keelPage||pinned||journalCanTrack(journalRow));
    surveyLine(renderer,view.at(22,405,374,25),gamepadConnected?
        "D-pad: browse / A or Cross: track / B: close":"Arrows: browse / Enter: track / Esc: close",menuInk,.65f*s);
}

keeper_dispatch::Lead Game::dispatchLead() const{
    return dispatchLog.next(worldThreads,worldThreadSites,keelSurvey);
}
int Game::tideDispatchObservations() const{
    int n=0;
    for(int i=0;i<tide_pool_marks::Count;++i)
        if(tidePoolSites[i]&&tidePoolLog.seen(i))++n;
    return n;
}
keeper_dispatch::Evidence Game::dispatchEvidence() const{
    keeper_dispatch::Evidence out;
    for(const auto& id:fractalJournal.found)if(id.kind>=0&&id.kind<=2)out.hosts|=1u<<unsigned(id.kind);
    for(const auto& id:fractalNestedJournal.found)if(id.kind>=0&&id.kind<=2)out.nested|=1u<<unsigned(id.kind);
    for(int i=0;i<lantern_gardens::Count;++i)if(gardenSites[i]&&gardenLog.seen(i))++out.gardens;
    out.wreck=worldThreads.tideLogFiled();
    out.keel=keelSurvey.stage()==keel_survey::Stage::Calibrated;
    return out;
}
bool Game::dispatchActionAvailable() const{
    using namespace keeper_dispatch;
    if(dispatchRow==0){
        const auto lead=dispatchLead();
        return lead==Lead::Signal||lead==Lead::Wreck||lead==Lead::Rubbing||
            lead==Lead::Refuge||(lead==Lead::Keel&&keelSurvey.active());
    }
    if(!fieldKitService())return false;
    if(dispatchRow==1)return !dispatchLog.has(Receipt::TideChart)&&
        tideDispatchObservations()>=RequiredMarks&&progression.canEarn(TideChartPay);
    if(dispatchRow==2)return !dispatchLog.has(Receipt::RepairSupply)&&bag[Iron]>=IronBlocks*FullBlock&&
        bag[Quartz]>=QuartzBlocks*FullBlock&&progression.canEarn(RepairSupplyPay);
    if(dispatchRow<3||dispatchRow>=Count)return false;
    const auto r=Expanded[std::size_t(dispatchRow-3)];
    return !dispatchLog.has(r)&&ready(r,dispatchEvidence())&&progression.canEarn(payment(r))&&
        (r!=Receipt::WaystoneRepair||(bag[Copper]>=2*FullBlock&&bag[Quartz]>=FullBlock));
}
void Game::activateDispatch(){
    using namespace keeper_dispatch;
    if(!surveyReady)return;
    if(dispatchRow==0){
        switch(dispatchLead()){
        case Lead::Signal:journalRow=0;break;
        case Lead::Wreck:case Lead::Keel:
            if(dispatchLead()==Lead::Keel&&!keelSurvey.active()){
                dispatchNotice="Speak to the keeper's records at the Camp Chart Desk.";
                return;
            }
            journalRow=1;break;
        case Lead::Rubbing:journalRow=2;break;
        case Lead::Refuge:journalRow=3;break;
        case Lead::Return:dispatchNotice="Face the Camp Chart Desk and file the complete dispatch.";return;
        case Lead::Closed:dispatchNotice="The inland warning is archived.";return;
        case Lead::Unavailable:dispatchNotice="This region has no complete coast and refuge route.";return;
        }
        // Browse only. The existing Journal still owns the explicit pin.
        setSurveyPage(SurveyPage::Journal);
        return;
    }
    if(!fieldKitService()){dispatchNotice="Return to Base Camp at full size, on foot.";return;}
    if(dispatchRow==1){
        if(dispatchLog.has(Receipt::TideChart)){dispatchNotice="Tide-pool chart already filed.";return;}
        if(tideDispatchObservations()<RequiredMarks){
            dispatchNotice="Log two distinct tide-pool marks before filing.";return;
        }
        dispatchNotice=dispatchLog.tideChart(tideDispatchObservations(),true,progression)?
            "Tide-pool chart filed. +8 Lifebloom.":"Make space for 8 Lifebloom.";
    }else if(dispatchRow==2){
        if(dispatchLog.has(Receipt::RepairSupply)){dispatchNotice="Repair stock already delivered.";return;}
        if(bag[Iron]<IronBlocks*FullBlock||bag[Quartz]<QuartzBlocks*FullBlock){
            dispatchNotice="Bring 3 iron blocks and 2 quartz blocks.";return;
        }
        dispatchNotice=dispatchLog.repairSupply(true,FullBlock,bag[Iron],bag[Quartz],progression)?
            "Stock accepted: 3 iron and 2 quartz traded for 10 Lifebloom.":"Make space for 10 Lifebloom.";
    }else if(dispatchRow>=3&&dispatchRow<Count){
        const auto r=Expanded[std::size_t(dispatchRow-3)];
        if(dispatchLog.has(r)){dispatchNotice="This expedition is already filed.";return;}
        if(!ready(r,dispatchEvidence())){dispatchNotice="Follow the clues in any order, then come back.";return;}
        const bool hadCompass=dispatchLog.compass();
        if(!dispatchLog.file(r,dispatchEvidence(),true,FullBlock,bag[Copper],bag[Quartz],progression)){
            dispatchNotice=r==Receipt::WaystoneRepair?"Bring two copper and one quartz block; leave room for payment.":"Make space for the expedition reward.";
            return;
        }
        dispatchNotice="Record accepted. +"+std::to_string(payment(r))+" Lifebloom.";
        if(!hadCompass&&dispatchLog.compass()){
            dispatchNotice="Both records joined. Resonant Compass calibrated.";
            compassScanAt=-1.;
        }
    }
}
void Game::drawDispatch(){
    using namespace keeper_dispatch;
    const auto view=field_ui::panel(SurveyPage::Dispatch,fieldWidth,fieldHeight);
    const auto [x,y,w,h]=view.frame;
    const float s=view.s;
    menuFrame(renderer,x,y,w,h,s,"Keeper Dispatches");
    drawSurveyTabs(view);
    surveyLine(renderer,view.at(19,88,567,16),"OPTIONAL MAIN STORY AND CAMP REQUESTS",menuInk,.66f*s);
    const auto lead=dispatchLead();
    const int readyMarks=tideDispatchObservations();
    int availableMarks=0;
    for(const auto& at:tidePoolSites)availableMarks+=bool(at);
    std::array<std::string,Count> state{
        lead==Lead::Closed?"ARCHIVED":lead==Lead::Unavailable?"NO ROUTE":lead==Lead::Return?"READY TO FILE":
            std::to_string(dispatchLog.clues(worldThreads,keelSurvey))+" / 5 CLUES",
        dispatchLog.has(Receipt::TideChart)?"FILED":availableMarks<RequiredMarks?"NO SITES":
            std::to_string(std::min(readyMarks,RequiredMarks))+" / 2 MARKS",
        dispatchLog.has(Receipt::RepairSupply)?"DELIVERED":"3 IRON / 2 QUARTZ"
    };
    const auto evidence=dispatchEvidence();
    const int hosts=int(bool(evidence.hosts&Coast))+int(bool(evidence.hosts&Root))+int(bool(evidence.hosts&Waystone));
    const std::array<std::string,5> progress{
        std::to_string(hosts)+" / 3 MINIATURE RELICS",
        std::to_string(std::min(evidence.gardens,2))+" / 2 REEFS + WRECK",
        "ROOT + AMBER SEED RELICS",
        "RECORDER + KEEL BEARING",
        "WAYMARK + 2 COPPER / QUARTZ"
    };
    for(std::size_t i=0;i<Expanded.size();++i)
        state[i+3]=dispatchLog.has(Expanded[i])?"FILED":
            ready(Expanded[i],evidence)?"READY AT CAMP":progress[i];
    for(int i=0;i<Count;++i){
        const auto row=view.row(i,SurveyPage::Dispatch);
        const bool focused=i==dispatchRow;
        renderer.rect(row.x,row.y,row.w,row.h,focused?Color{.13f,.25f,.29f,.98f}:
            row.contains(menuMouseX,menuMouseY)?Color{.17f,.20f,.29f,.98f}:Color{.08f,.15f,.19f,.98f});
        if(focused)renderer.rect(row.x,row.y,3*s,row.h,mint);
        surveyLine(renderer,{row.x+12*s,row.y+7*s,row.w-24*s,18*s},names[i],creamInk,.82f*s);
        surveyLine(renderer,{row.x+12*s,row.y+26*s,row.w-24*s,14*s},state[i],goldInk,.62f*s);
    }
    std::string_view hint;
    if(dispatchRow==0){
        switch(lead){
        case Lead::Signal:hint="Trace the warning from Windwatch relay to Base Camp.";break;
        case Lead::Wreck:hint="The crew heard the warning in the wreck's last recording.";break;
        case Lead::Rubbing:hint="The rubbing reveals a signal route hidden at a smaller scale.";break;
        case Lead::Keel:hint=keelSurvey.active()?"The keel plate identifies the crew's route and bearing.":
            "Open the Keel Survey at the Camp Chart Desk.";break;
        case Lead::Refuge:hint="Restore the refuge lantern with the lens from Glass Crown.";break;
        case Lead::Return:hint="File the joined record at the Camp Chart Desk. +12 Lifebloom.";break;
        case Lead::Closed:hint="The keepers used two scales to carry their warning inland.";break;
        case Lead::Unavailable:hint="Missing a coast or refuge. Explore without this dispatch.";break;
        }
    }else if(dispatchRow==1){
        hint=availableMarks<RequiredMarks?"Not enough tide-pool sites in this region.":
            "Shrink, log two distinct tide-pool marks, then return to camp for 8 Lifebloom.";
    }else if(dispatchRow==2)hint="Deliver 3 iron blocks and 2 quartz blocks at camp for 10 Lifebloom.";
    else{
        constexpr std::array<std::string_view,5> clues{
            "The old keeper's tide mark leads to Tidelace, Rootheart and Waymark relics.",
            "Follow the Echo Wreck's warning to two living Lantern Gardens and the keel.",
            "Study Rootheart's tiny inhabitants and recover the nested Amber Seed relic.",
            "Read the Echo Wreck recorder, then chart its keel bearing at the camp desk.",
            "Find Waymark Chamber; return with two copper blocks and one quartz to restore its marker."
        };
        hint=clues[std::size_t(std::clamp(dispatchRow-3,0,4))];
    }
    surveyLine(renderer,view.at(22,315,560,20),hint,menuInk,.70f*s);
    surveyLine(renderer,view.at(22,342,560,18),dispatchNotice.empty()?
        dispatchLog.compass()?"RESONANT COMPASS ACTIVE / nearby anomalies only":"All expeditions are optional; join both new records for a Resonant Compass.":dispatchNotice,menuAccent,.71f*s);
    const auto action=view.button(SurveyPage::Dispatch);
    const auto label=dispatchRow==0?"Open lead":dispatchRow==1?"File chart":dispatchRow==2?"Deliver stock":"File expedition";
    surveyButton(renderer,action,s,label,false,action.contains(menuMouseX,menuMouseY),dispatchActionAvailable());
    surveyLine(renderer,view.at(22,382,370,25),
        gamepadConnected?"D-pad: browse / A or Cross: confirm":"Arrows: browse / Enter: confirm",menuMuted,.65f*s);
}

bool Game::fieldKitService() const{
    if(!surveyReady||level>=0||swimming.active||scoutSub.piloting||flying||!grounded||body()!=1.)return false;
    const Vec at=worldThreadSites.at(threads::Place::Camp);
    return std::hypot(feet.x-at.x,feet.z-at.z)<=6. && std::abs(feet.y-at.y)<=2.6;
}
void Game::buyFieldKit(){
    if(fieldKitRow>=fieldkit::Count&&fieldKitRow<WorkshopCount){
        const auto module=rifle_modules::Module(fieldKitRow-fieldkit::Count);
        using enum rifle_modules::Result;
        switch(rifleModules.change(module,fieldKitService(),progression)){
            case Purchased:fieldKitNotice="Module installed and active.";break;
            case Enabled:fieldKitNotice="Module activated. No charge.";break;
            case Disabled:fieldKitNotice="Module removed. Reinstall free at camp.";break;
            case CampOnly:fieldKitNotice="Fit modules at Base Camp, on foot.";break;
            case Credits:fieldKitNotice="Not enough Lifebloom. Nothing spent.";break;
            default:break;
        }
        return;
    }
    using enum fieldkit::Purchase;
    switch(fieldKits.buy(fieldkit::Kit(fieldKitRow),fieldKitService(),worldThreads.anyComplete(),progression)){
        case Installed:fieldKitNotice="Installed. No need to equip it.";break;
        case CampOnly:fieldKitNotice="Install at Base Camp, on foot at full scale.";break;
        case NeedsStory:fieldKitNotice="Complete any Field Journal story first.";break;
        case NeedsCredits:fieldKitNotice="Not enough Lifebloom. Nothing was spent.";break;
        case AlreadyInstalled:fieldKitNotice="Already installed. Nothing was spent.";break;
        default:break;
    }
}
void Game::drawFieldWorkshop(float){
    const auto view=field_ui::panel(SurveyPage::Workshop,fieldWidth,fieldHeight);
    const auto [x,y,w,h]=view.frame;const float s=view.s;
    menuFrame(renderer,x,y,w,h,s,"Field Workshop");
    const auto credits=std::to_string(progression.balance())+" LIFEBLOOM";
    renderer.text(x+w-20*s-renderer.textWidth(credits,.77f*s),y+15*s,credits,goldInk,.77f*s);
    drawSurveyTabs(view);
    surveyLine(renderer,view.at(19,88,568,15),"EXPEDITION KITS / OPTIONAL PULSE MODULES",menuInk,.66f*s);
    for(int i=0;i<WorkshopCount;++i){
        const bool module=i>=fieldkit::Count,focused=i==fieldKitRow;
        const auto kit=fieldkit::Kit(i);
        const auto mod=rifle_modules::Module(i-fieldkit::Count);
        const bool owned=module?rifleModules.owned(mod):fieldKits.installed(kit);
        const bool active=module?rifleModules.enabled(mod):owned;
        const std::string_view name=module?rifle_modules::Plans[std::size_t(mod)].name:fieldkit::Plans[std::size_t(kit)].name;
        const std::string_view description=module?rifle_modules::Plans[std::size_t(mod)].description:fieldkit::Plans[std::size_t(kit)].description;
        const int cost=module?rifle_modules::Plans[std::size_t(mod)].price:fieldkit::Cost;
        const auto row=view.row(i,SurveyPage::Workshop);
        renderer.rect(row.x,row.y,row.w,row.h,focused?Color{.13f,.25f,.29f,.98f}:
            row.contains(menuMouseX,menuMouseY)?Color{.17f,.20f,.29f,.98f}:Color{.08f,.15f,.19f,.98f});
        if(focused)renderer.rect(row.x,row.y,3*s,row.h,mint);
        surveyLine(renderer,{row.x+10*s,row.y+3*s,row.w-20*s,14*s},name,active?mint:creamInk,.75f*s);
        const auto tag=active?"ACTIVE":owned?"STOWED":std::to_string(cost)+" LIFEBLOOM";
        surveyLine(renderer,{row.x+10*s,row.y+17*s,row.w-20*s,12*s},tag,active?mint:goldInk,.60f*s);
        surveyLine(renderer,{row.x+10*s,row.y+30*s,row.w-20*s,13*s},description,creamInk,.58f*s);
    }
    bool eligible=false;std::string label,hint=fieldKitNotice;
    if(fieldKitRow>=fieldkit::Count){
        const auto mod=rifle_modules::Module(fieldKitRow-fieldkit::Count);
        const auto& plan=rifle_modules::Plans[std::size_t(mod)];
        eligible=rifleModules.canChange(mod,fieldKitService(),progression);
        label=rifleModules.enabled(mod)?"Stow module":rifleModules.owned(mod)?"Fit module":"Install for "+std::to_string(plan.price);
        if(hint.empty())hint=!fieldKitService()?"Browse anywhere. Fit or stow modules at camp.":rifleModules.owned(mod)?"Swap owned modules for free.":"Optional upgrade, paid once with earned Lifebloom.";
    }else{
        const bool installed=fieldKits.installed(fieldkit::Kit(fieldKitRow));
        eligible=!installed&&fieldKitService()&&worldThreads.anyComplete()&&progression.balance()>=fieldkit::Cost;
        label=installed?"Installed":"Install for 18";
        if(hint.empty()){
            if(installed)hint="Installed and active.";
            else if(!fieldKitService())hint="Browse anywhere. Install at Base Camp.";
            else if(!worldThreads.anyComplete())hint="Complete any journal story to unlock installation.";
            else if(progression.balance()<18)hint="Not enough Lifebloom. Nothing will be spent.";
            else hint="One-time purchase. No need to equip.";
        }
    }
    surveyLine(renderer,view.at(22,287,562,24),hint,menuAccent,.75f*s);
    const auto action=view.button(SurveyPage::Workshop);
    surveyButton(renderer,action,s,label,false,action.contains(menuMouseX,menuMouseY),eligible);
    surveyLine(renderer,view.at(22,330,375,24),gamepadConnected?
        "D-pad: browse / A or Cross: fit / B: close":"Arrows: browse / Enter: fit / Esc: close",menuInk,.64f*s);
}

std::vector<Game::AtlasLandmark> Game::surveyLandmarks() const{
    std::vector<AtlasLandmark> landmarks;
    landmarks.reserve(12);
    landmarks.push_back({{0,0,-7},"Base Camp",amber});
    landmarks.push_back({{57,0,24},"Quarry",{.76f,.59f,.84f}});
    if(!surveyReady)return landmarks;
    const auto seen=[&](Vec p){
        const auto t=survey_atlas::key(parent(floorCell(p),32));
        const auto mark=visited.find(t);
        return mark!=visited.end()&&mark->second;
    };
    const auto place=[&](threads::Place site,std::string_view name,Color ink,bool revealed=false){
        const auto p=worldThreadSites.at(site);
        if(revealed||seen(p))landmarks.push_back({p,name,ink});
    };
    constexpr Color surveyInk{.98f,.71f,.34f}, seaInk{.50f,.83f,.95f}, roadInk{.88f,.76f,.57f};
    place(threads::Place::Ridge,"Windwatch Ridge",surveyInk,worldThreads.stage[0]>0);
    place(threads::Place::Shore,worldThreadSites.coast?"Shore Station":"Inland Signal Post",seaInk,
          worldThreads.stage[0]>1||worldThreads.stage[1]>1);
    if(worldThreadSites.coast&&worldThreads.stage[1]>0)
        place(threads::Place::Sounding,"Echo Wreck",seaInk,true);
    place(threads::Place::Glade,"Needle Glade",roadInk,worldThreads.stage[2]>0);
    if(worldThreads.stage[2]>1)place(threads::Place::Notch,"Stone Notch",roadInk,true);
    if(worldThreadSites.refuge){
        place(threads::Place::Refuge,"Cedar Refuge",surveyInk,worldThreads.stage[3]>0);
        place(threads::Place::Crown,"Glass Crown",seaInk,worldThreads.stage[3]>1);
    }
    for(int id=0;id<lantern_gardens::Count;++id)
        if(gardenLog.seen(id)&&gardenSites[id])
            landmarks.push_back({*gardenSites[id],lantern_gardens::Names[id],{.45f,.94f,.81f}});
    for(int id=0;id<tide_pool_marks::Count;++id)
        if(tidePoolLog.seen(id)&&tidePoolSites[id])
            landmarks.push_back({*tidePoolSites[id],tide_pool_marks::Names[id],{.84f,.72f,.48f}});
    for(const auto& gate:gates)if(gate)landmarks.push_back({*gate,"Gate",mint});
    return landmarks;
}
std::optional<Game::AtlasLandmark> Game::nearestSurveyLandmark(
    const std::vector<AtlasLandmark>& places,const survey_nav::Chart& chart,
    double x,double z,double radius) const{
    std::optional<AtlasLandmark> hit;
    double best=radius*radius;
    for(const auto& p:places){
        const auto m=chart.locate(p.at,.015);
        const double distance=(m.x-x)*(m.x-x)+(m.z-z)*(m.z-z);
        if(m.inside&&distance<best){best=distance;hit=p;}
    }
    return hit;
}
namespace {
Color atlasInk(survey_atlas::Sounding p){
    constexpr std::array<Color,6> colors{{
        {.095f,.25f,.43f},{.15f,.47f,.60f},{.67f,.57f,.38f},
        {.24f,.43f,.30f},{.46f,.53f,.37f},{.63f,.65f,.57f}}};
    Color c=colors[std::size_t(p.terrain)];
    const float shade=(p.band&1)?.90f:1.08f;
    c.r*=shade;c.g*=shade;c.b*=shade;
    return c;
}
}
std::string Game::surveyWaterReadout(Vec p) const{
    if(!world.seed||!world.sculptedTerrain)return {};
    const auto tile=survey_atlas::key(parent(floorCell(p),32));
    if(!survey_atlas::chartable(tile))return "OUTSIDE THE CHART";
    const auto seen=visited.find(tile);
    if(seen==visited.end()||!seen->second)return "UNCHARTED";
    const double height=natural::surfaceHeight(p.x,p.z,*world.seed);
    using enum survey_atlas::Terrain;
    switch(survey_atlas::classify(height).terrain){
        case Deep:return "DEEP WATER / EST. "+meters(24.-height)+" DEPTH";
        case Shallows:return "SHALLOWS / EST. "+meters(24.-height)+" DEPTH";
        case Shore:return "SHORE";
        case Lowland:return "LOWLAND";
        case Ridge:return "RIDGE";
        case Summit:return "HIGH GROUND";
    }
    return {};
}
void Game::drawMap(float s){
    if(surveyReady && surveyPage==SurveyPage::Journal){drawJournal(s);return;}
    if(surveyReady && surveyPage==SurveyPage::Workshop){drawFieldWorkshop(s);return;}
    if(surveyReady && surveyPage==SurveyPage::Dispatch){drawDispatch();return;}
    const auto view=field_ui::panel(SurveyPage::Map,fieldWidth,fieldHeight,bool(scoutSub.position),surveyReady);
    const auto [ax,ay,w,h]=view.frame;
    s=view.s;
    menuFrame(renderer,ax,ay,w,h,s,"Survey Map");
    if(surveyReady)drawSurveyTabs(view);
    const auto plot=view.chart(surveyReady);
    const float x=plot.x,y=plot.y,side=plot.w;
    const auto pin=worldThreads.tracking;
    std::optional<Vec> destination;
    if(!routeBearing(pin).empty())destination=journalGoal(pin,worldThreads.stage[pin]);
    else if(keelRoutePinned())destination=keelSurveyGoal();
    const auto chart=surveyChart();
    const float step=side/float(2*chart.half);
    const auto point=[&](survey_nav::Marker marker){
        return std::pair{x+float(marker.x)*side,y+float(marker.z)*side};
    };
    const double margin=6.*s/side;
    renderer.rect(x,y,side,side,{0.06f,0.105f,0.135f});
    const bool terrain=surveyReady&&world.seed&&world.sculptedTerrain;
    int budget=survey_atlas::SampleBudget;
    const auto cover=[&](float left,float top,float w,float h,Color ink){
        // Partially visible chart tiles are clipped at all four sides.
        const float r=std::min(x+side,left+w),b=std::min(y+side,top+h);
        left=std::max(left,x);top=std::max(top,y);
        if(r>left&&b>top)renderer.rect(left,top,r-left,b-top,ink);
    };
    const auto lo=chart.groundAt(0,0),hi=chart.groundAt(1,1);
    const auto minTile=parent(floorCell(*lo),32),maxTile=parent(floorCell(*hi),32);
    const int level=step>=15.f?8:step>=7.f?4:step>=4.f?2:1;
    for(int tz=std::max(-64,minTile.z);tz<=std::min(63,maxTile.z);++tz)
        for(int tx=std::max(-64,minTile.x);tx<=std::min(63,maxTile.x);++tx){
            const Cell tile{tx,0,tz};
            const auto mark=visited.find(tile);
            if(mark==visited.end()||!mark->second)continue;
            const float left=x+float(.5+(tx-chart.centerX)/(2.*chart.half))*side;
            const float top=y+float(.5+(tz-chart.centerZ)/(2.*chart.half))*side;
            const auto* samples=terrain?surveyAtlas.tile(tile,*world.seed,budget):nullptr;
            if(!samples){cover(left,top,step,step,{.24f,.40f,.35f});continue;}
            const float pixel=step/float(level);
            for(int z=0;z<level;++z)for(int xx=0;xx<level;++xx){
                const int ix=(2*xx+1)*survey_atlas::Edge/(2*level);
                const int iz=(2*z+1)*survey_atlas::Edge/(2*level);
                cover(left+xx*pixel,top+z*pixel,pixel,pixel,atlasInk((*samples)[iz*survey_atlas::Edge+ix]));
            }
        }
    for(int i=0;i<=16;i++){
        const Color grid{.53f,.48f,.35f,.27f};
        renderer.line(x+side*i/16,y,1,side,grid);
        renderer.line(x,y+side*i/16,side,1,grid);
    }
    const auto landmark=[&](Vec at,Color ink){
        const auto marker=chart.locate(at,margin);
        if(!marker.inside)return;
        const auto [px,py]=point(marker);
        renderer.rect(px-2.5f*s,py-2.5f*s,5*s,5*s,ink);
    };
    const auto landmarks=surveyLandmarks();
    for(const auto& place:landmarks)landmark(place.at,place.ink);
    if(!surveyReady)for(const auto& gate:gates)if(gate)landmark(*gate,mint);
    if(surveyReady){
        surveyLine(renderer,view.at(19,500,400,14),
            terrain?"BLUE: WATER / TAN: SHORE / GREEN: LAND / DARK: UNCHARTED":
                "GREEN: EXPLORED / DARK: UNCHARTED",menuInk,.63f*s);
        const bool useCursor=waypointPicking&&(gamepadConnected||!plot.contains(menuMouseX,menuMouseY));
        const double px=useCursor?waypointX:(menuMouseX-x)/side;
        const double pz=useCursor?waypointZ:(menuMouseY-y)/side;
        const auto hit=nearestSurveyLandmark(landmarks,chart,px,pz,.017);
        if(hit){
            const auto range=std::hypot(hit->at.x-feet.x,hit->at.z-feet.z);
            const std::string label=std::string(hit->name)+" / "+meters(range)+(waypointPicking?" / SNAP MARK":"");
            surveyLine(renderer,view.at(19,518,400,15),label,Color{.40f,.23f,.14f},.72f*s);
        }else{
            const auto ground=chart.groundAt(px,pz);
            const auto readout=ground?surveyWaterReadout(*ground):std::string{};
            surveyLine(renderer,view.at(19,518,400,15),readout.empty()?
                std::string_view{"FIELD CHART / LANDMARKS REVEAL AS YOU EXPLORE"}:std::string_view{readout},
                readout.empty()?menuMuted:Color{.40f,.23f,.14f},.68f*s);
        }
    }
    renderer.text(x+side-20*s,y+8*s,"N",menuMuted,.70f*s);
    if(destination){
        const auto marker=chart.route(feet,*destination,margin);
        const auto [dx,dy]=point(marker);
        renderer.diamond(dx,dy,marker.inside?12*s:7*s,marker.inside?12*s:7*s,{1.f,.83f,.38f});
        if(!marker.inside)
            renderer.text(x+8*s,y+8*s,"GOLD MARK: ROUTE OFF MAP",goldInk,.58f*s);
    }
    landmark(feet,white);
    if(scoutSub.position){
        constexpr Color scoutInk{.42f,.80f,1.f};
        const auto marker=chart.route(feet,*scoutSub.position,margin);
        const auto [sx,sy]=point(marker);
        const float size=(scoutReturnTracked?11.f:7.f)*s;
        renderer.diamond(sx,sy,size,size,scoutInk);
        const Vec delta=*scoutSub.position-feet;
        const double range=std::hypot(delta.x,delta.z);
        std::string label=scoutSub.piloting?"SCOUT SUB / ABOARD":
            scoutSub.awaitingWaterCheck?"SCOUT LAST SEEN":"SCOUT SUB";
        if(!scoutSub.piloting&&range>.30)label+=" / "+meters(range)+" "+bearing(std::atan2(delta.x,-delta.z));
        if(!marker.inside)label+=" / OFF MAP";
        surveyLine(renderer,{ax+17*s,ay+h-(surveyReady?91.f:47.f)*s,(surveyReady?w-196*s:w-34*s),19*s},label,scoutInk,.76f*s);
        if(surveyReady){
            const auto action=view.scoutButton();
            surveyButton(renderer,action,s,scoutReturnTracked?"Hide scout beacon":"Track scout sub",
                surveyMapAction==0&&!waypointPicking,action.contains(menuMouseX,menuMouseY),!scoutSub.piloting&&!waypointPicking);
        }
    }
    if(surveyReady){
        constexpr Color plum{1.f,.59f,.94f};
        if(personalWaypoint.point){
            const auto m=chart.route(feet,*personalWaypoint.point,margin);
            const auto [px,pz]=point(m);
            // Open cross remains distinct from gold/blue diamonds if pins overlap.
            renderer.line(px-7*s,pz-1*s,14*s,2*s,plum);
            renderer.line(px-1*s,pz-7*s,2*s,14*s,plum);
            if(!m.inside)renderer.text(x+8*s,y+19*s,"PINK MARK: WAYPOINT OFF MAP",plum,.58f*s);
        }
        const auto place=view.waypointButton(0),clear=view.waypointButton(1),zoom=view.zoomButton();
        const auto r=chart.rulerMeters();
        const float rulerWidth=float(r/chart.widthMeters())*side;
        const float rx=x+side-9*s-rulerWidth,ry=y+side-14*s;
        renderer.rect(rx-5*s,ry-17*s,rulerWidth+10*s,24*s,{.035f,.067f,.092f,.87f});
        renderer.line(rx,ry,rulerWidth,1.5f*s,creamInk);
        renderer.line(rx,ry-3*s,1.5f*s,5*s,creamInk);
        renderer.line(rx+rulerWidth-1.5f*s,ry-3*s,1.5f*s,5*s,creamInk);
        surveyLine(renderer,{rx,ry-15.5f*s,rulerWidth,14*s},meters(r),creamInk,.66f*s);
        using enum survey_nav::Scale;
        const auto zoomLabel=surveyMapScale==Overview?"View: Overview":surveyMapScale==Area?"View: Area":"View: Close";
        surveyButton(renderer,zoom,s,zoomLabel,surveyMapAction==3,
            zoom.contains(menuMouseX,menuMouseY));
        if(waypointPicking){
            const auto [px,pz]=point({waypointX,waypointZ,true});
            renderer.line(px-7*s,pz-1*s,14*s,2*s,white);
            renderer.line(px-1*s,pz-7*s,2*s,14*s,white);
            surveyLine(renderer,place,"CLICK THE MAP",plum,.77f*s);
            surveyButton(renderer,clear,s,"Cancel",true,clear.contains(menuMouseX,menuMouseY));
            surveyLine(renderer,view.at(19,h/s-43,400,16),gamepadConnected?
                "D-pad: move cursor / Confirm: place / Cancel: back":
                "Arrows: move cursor / Enter: place / Esc: back",creamInk,.70f*s);
        }else{
            surveyButton(renderer,place,s,personalWaypoint.point?"Move waypoint":"Place waypoint",
                         surveyMapAction==1,place.contains(menuMouseX,menuMouseY));
            surveyButton(renderer,clear,s,"Clear waypoint",surveyMapAction==2,
                         clear.contains(menuMouseX,menuMouseY),bool(personalWaypoint.point));
            surveyLine(renderer,view.at(19,h/s-43,400,16),gamepadConnected?
                "D-pad up/down: choose / Confirm: use":
                "Up/down: choose / Enter: use / Wheel: zoom",menuMuted,.70f*s);
        }
    }
    const auto legend=surveyReady?"WHITE: YOU / GOLD: STORY / PINK: WAYPOINT / MINT: GATE":"Camp / Quarry / Gates / You / Esc closes";
    surveyLine(renderer,{ax+18*s,ay+h-24*s,w-36*s,16*s},legend,menuInk,.67f*s);
}
void Game::drawHud(){
    const float width=fieldWidth,height=fieldHeight;
    const float s=menuui::scale(int(width),int(height));
    // The wider Graphics modal can bisect the gameplay size readout at the
    // left margin. Keep the world preview but render a single HUD layer.
    if(settingsPage==3){
        drawSettings(s);
        return;
    }
    const float m=24*s;
    renderer.rect(0,0,width,43*s,{0.032f,0.065f,0.081f,0.94f});
    renderer.line(0,42*s,width,1,rule);
    renderer.rect(m,13*s,14*s,14*s,mint);
    renderer.title(m+22*s,5*s,"!Scale",goldInk,1.03f*s);
    std::string territoryLabel="IN THE FIELD";
    if(level>=0)territoryLabel="BELOW THE SURFACE";
    else if(modernWorld && precision==FineDepth && world.seed){
        if(territoryReady){
            // Prioritize settlements in front of the player. The very nearest
            // outpost may be behind the camera while the citadel is visible.
            int closest=territoryOrder[0];double best=1e30;
            const Vec forward{std::sin(yaw),0,-std::cos(yaw)};
            for(int stage=0;stage<std::min(territoryBuildStage,
                    settlement::Territories::VillageCount);stage++){
                const int village=territoryOrder[stage];
                const Vec d=settlement::Territories::chest(village,*world.seed,territoryFocus)-feet;
                const double distance=std::hypot(d.x,d.z);
                const double score=distance*(d.x*forward.x+d.z*forward.z<0?3.25:1.0);
                if(score<best){best=score;closest=village;}
            }
            const Vec site=settlement::Territories::chest(closest,*world.seed,territoryFocus);
            const Vec delta=site-feet;
            const int cells=int(std::lround(std::hypot(delta.x,delta.z)/settlement::Fortress::cell));
            const double azimuth=std::atan2(delta.x,-delta.z);
            const int bearing=int(std::lround(std::fmod(azimuth*180/Pi+360,360)));
            territoryLabel="GOBLIN FACTION "+
                std::to_string(settlement::Territories::faction(closest)+1)+
                "  /  "+std::to_string(cells)+" CELLS  "+std::to_string(bearing)+" DEG";
        }else territoryLabel="MICRO SURFACE  /  EXPLORING";
    }
    if(fractalNestedActive&&fractalNested)territoryLabel=fractal::nestedName(fractalNested->chamber.anchor.kind);
    else if(fractalActive&&fractalSite)territoryLabel=fractal::name(fractalSite->anchor.kind);
    if(level<0 && !flying && swimming.active)
        territoryLabel=world.waterAt(camera())?"DIVING":"SWIMMING";
    if(scoutSub.piloting)territoryLabel="SCOUT SUB  /  HELM";
    renderer.text(m+155*s,10*s,territoryLabel,soft,0.78f*s);
    const auto heading=bearing(yaw);
    renderer.text((width-renderer.textWidth(heading,s))*0.5f,6*s,heading,mint,s);
    const double rate=timeRate();
    std::ostringstream rateText;
    if(rate<0.0005)rateText<<std::scientific<<std::setprecision(1)<<rate;
    else rateText<<std::fixed<<std::setprecision(3)<<rate;
    const std::string seconds=number(playTime,1)+" s   "+rateText.str()+"x";
    renderer.text(width-m-renderer.textWidth(seconds,0.89f*s),8*s,seconds,white,0.89f*s);
    const float px=m,py=64*s;
    const bool scoutTelemetry=scoutSub.piloting&&scoutSub.position&&modernWorld&&world.seed&&world.sculptedTerrain;
    const double heightMeters=level>=0?micro::details(level).cellMeters*innerSize():body();
    heighthud::draw(renderer,px,py,s,meters(hullHeight()*heightMeters)+" tall");
    if(dispatchLog.compass()&&surveyReady&&level<0&&!flying&&!map&&!paused&&body()==1.){
        const Vec origin=scoutSub.piloting&&scoutSub.position?*scoutSub.position:feet;
        if(compassScanAt<0.||playTime<compassScanAt||playTime-compassScanAt>=.75){
            compassScanAt=playTime;compassSignal.reset();compassOcean=false;
            double best=30.;
            if(swimming.active||scoutSub.piloting){
                for(int i=0;i<lantern_gardens::Count;++i)if(gardenSites[i]&&!gardenLog.seen(i)){
                    const double d=length(*gardenSites[i]-origin);
                    if(d<best){best=d;compassSignal=*gardenSites[i];compassOcean=true;}
                }
            }else{
                for(const auto& a:nearbyFractalAnchors(origin))
                    if(!fractalJournal.contains(a)&&length(a.base-origin)<best&&admitFractal(a)){
                        best=length(a.base-origin);compassSignal=a.base;
                    }
            }
        }
        if(compassSignal){
            Vec d=*compassSignal-origin;
            if(length(d)<=30.){
                const std::string label=std::string(compassOcean?"REEF RESONANCE ":"MICRO RESONANCE ")+bearing(std::atan2(d.x,-d.z));
                heighthud::draw(renderer,px,py+54*s,s,label);
            }
        }
    }
    if(level>=0)renderer.text(px,py+26*s,micro::details(level).name,soft,0.78f*s);
    else if(scoutSub.piloting && wantsCapture()){
        const auto hatch=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(1)):bindings->name(platform::E);
        const auto up=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(0)):bindings->name(platform::Space);
        const auto down=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(8)):bindings->name(platform::Q);
        renderer.text(px,py+26*s,up+" rise  |  "+down+" dive  |  "+hatch+" exit at low speed",mint,0.78f*s);
        if(scoutTelemetry){
            const double depth=ocean_optics::seaDepth(shore_waterline::SeaY,scoutSub.position->y);
            const auto depthText=number(depth,1)+" M";
            const auto course=bearing(scoutSub.yaw);
            const auto velocity=number(length(scoutSub.velocity),1)+" M/S";
            const float left=width-288*s,top=61*s;
            renderer.rect(left,top,262*s,46*s,{.015f,.055f,.071f,.86f});
            renderer.line(left,top,262*s,s,{.31f,.81f,.73f,.76f});
            const std::array<std::string,3> readings{depthText,course,velocity};
            constexpr std::array<const char*,3> titles{"BELOW SEA","HELM","SPEED"};
            for(std::size_t i=0;i<readings.size();++i){
                const float x=left+(10+87*i)*s;
                if(i>0)renderer.line(x-8*s,top+8*s,s,30*s,{.19f,.34f,.40f,.75f});
                renderer.text(x,top+6*s,titles[i],soft,.62f*s);
                renderer.text(x,top+23*s,readings[i],mint,.86f*s);
            }
        }
    }else if(swimming.active && !flying && wantsCapture()){
        const auto up=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(0)):keyName(platform::Space);
        const auto down=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(8)):keyName(platform::Q);
        renderer.text(px,py+26*s,up+" rise  |  "+down+" dive",soft,0.78f*s);
        if(scoutSub.position){
            const auto fix=campaign_sub::returnFix(feet,*scoutSub.position);
            const bool board=fix.range<=campaign_sub::HatchReach&&canBoardScout();
            if(board||scoutReturnTracked||(!scoutSub.awaitingWaterCheck&&fix.range<15.)){
                std::string label=scoutSub.awaitingWaterCheck?"Scout last seen":"Scout hatch";
                const auto delta=*scoutSub.position-feet;
                label+=" / "+meters(fix.range);
                if(fix.horizontal>.30)label+=" "+bearing(std::atan2(delta.x,-delta.z));
                if(board){
                    const auto use=gamepadConnected?gamepad::physicalName(gamepadBindings->physical(1)):bindings->name(platform::E);
                    label+=" / "+use+" board";
                }else if(fix.horizontal<=5.&&!scoutSub.awaitingWaterCheck){
                    if(zoom!=0)label+=" / Return to full size";
                    else if(fix.elevation>.75)label+=" / Rise";
                    else if(fix.elevation<-.75)label+=" / Descend";
                    else label+=" / Approach clear side";
                }
                surveyLine(renderer,{px,py+47*s,width*.48f,18*s},label,mint,.74f*s);
            }
        }
    }
    if(modernWorld && world.seed && level<0 && wantsCapture() && !flying &&
       (scoutSub.piloting || swimming.active)){
        const auto p=scoutSub.piloting && scoutSub.position?*scoutSub.position:feet+Vec{0,hullHeight()*body()*.43,0};
        const Vec flow=campaign_water::current(p,*world.seed);
        if(length(flow)>.09)
            renderer.text(px,py+(scoutSub.piloting?47.f:67.f)*s,
                "Current "+bearing(std::atan2(flow.x,-flow.z))+"  "+number(length(flow),1)+" m/s",soft,.70f*s);
    }
    if(modernWorld && level>=0 && level!=expedition::Village && fauna[family][level]){
        const auto& encounter=*fauna[family][level];
        const auto& w=encounter.wave;
        if(w.enabled){
            const std::string info="WAVE "+std::to_string(w.number)+(w.active?
                "  |  "+std::to_string(expedition::Hostiles-encounter.defeated.count())+" remaining":
                "  |  Prepare "+std::to_string(int(std::ceil(w.wait)))+"s");
            renderer.text(px,py+50*s,info,amber,.74f*s);
        }
    }
    const float cx=width*0.5f,cy=height*0.5f;
    if(hurtCooldown>0.3){
        const Color damage{0.65f,0.03f,0.02f,float((hurtCooldown-0.3)*0.72)};
        renderer.rect(0,43*s,12*s,height-76*s,damage);
        renderer.rect(width-12*s,43*s,12*s,height-76*s,damage);
    }
    if(wantsCapture()){
        // The integral amber optic is the only aiming reticle for the rifle.
        // Preserve the interaction cursor when holstered or using a pistol.
        if(!armed){
            renderer.line(cx-10*s,cy,7*s,1.5*s,white);renderer.line(cx+4*s,cy,7*s,1.5*s,white);
            renderer.line(cx,cy-10*s,1.5*s,7*s,white);renderer.line(cx,cy+4*s,1.5*s,7*s,white);
        }
        if(armed)drawPulseConfirmation(cx,cy,s);
        std::string hit=goblinSocialPrompt();
        if(!hit.empty()){}
        else if(gateTarget)hit=materialName(*gateTarget==0?MeadowGate:QuartzGate);
        else if(deviceTarget){
            const auto d=devices.find(*deviceTarget);
            hit=d!=devices.end()?materialName(d->second.id):
                *deviceTarget==CampStation?"Camp Machine Crafter":*deviceTarget==CraftTable?"Crafting table":"Generator terminal";
            if(d!=devices.end() && d->second.id==Quarry){
                const auto load=network.quarries.find(d->first);
                hit+="  "+std::string(materialName(d->second.material));
                hit+=!d->second.closed?"  Paused":load==network.quarries.end()?"  Unpowered":
                    "  "+number(generator.rms2*load->second*load->second/quarryOhms,1)+" W";
            }
            if(d!=devices.end() && d->second.id==SolarPanel)hit+=night?"  Offline":"  Charging";
        }
        else{
            // Interaction prompts replace the terrain caption instead of
            // drawing a second label on top of it at the reticle.
            const auto interactButton=[&](){
                return gamepadConnected?gamepad::physicalName(gamepadBindings->physical(1)):keyName(platform::E);
            };
            if(fractalNestedRelicTarget)hit=interactButton()+"  Recover rare survey relic";
            else if(fractalRelicTarget)hit=interactButton()+"  Discover miniature relic";
            else if(aimsAtSmallRoad())hit=interactButton()+"  Copy brass rubbing";
            else if(aimsAtKeelPlate())hit=interactButton()+"  Lift bronze keel plate";
            else if(aimsAtEchoRecorder())hit=interactButton()+"  Recover tide recorder";
            else if(const auto garden=aimedGarden())
                hit=interactButton()+std::string(gardenLog.seen(*garden)?"  Inspect ":"  Log ")+
                    std::string(lantern_gardens::Names[*garden]);
            else if(const auto marker=aimedTidePoolMark())
                hit=interactButton()+std::string(tidePoolLog.seen(*marker)?"  Inspect ":"  Log ")+
                    std::string(tide_pool_marks::Names[*marker]);
            else if(aimsAtTideDesk())hit=interactButton()+std::string(
                dispatchLead()==keeper_dispatch::Lead::Return?"  File keeper dispatch":
                keelSurvey.stage()==keel_survey::Stage::Return?"  File keel plate":
                worldThreads.tideLogFiled()?(keelSurvey.stage()==keel_survey::Stage::Offer?"  Take Keel Survey":"  Read crew log"):
                worldThreads.stage[1]==2?"  File tide recorder":"  Inspect chart desk");
            else if(const auto refuge=aimedRefuge())
                hit=interactButton()+std::string(*refuge==threads::Place::Crown?"  Recover keeper's lens":
                    worldThreads.stage[3]==2?"  Fit keeper's lens":"  Inspect wayside lantern");
            else if(const auto station=aimedSignalStation()){
                const bool operating=threads::signalStation(worldThreads)==station;
                hit=interactButton()+std::string(operating?
                    (*station==threads::Place::Ridge?"  Restore relay":
                     *station==threads::Place::Camp?"  Raise warning beacon":"  Tune receiver"):
                     (*station==threads::Place::Camp?"  Read warning board":"  Inspect signal"));
            }else if(aimsAtKeeperSign())hit=interactButton()+"  Read trail marker";
            else if(target){
                hit=materialName(target->id);
                if(level<0 && precision>0)hit+="  "+meters(1.0/subdivisions(precision));
            }
        }
        if(!hit.empty()){
            const float tw=renderer.textWidth(hit,0.83f*s);
            renderer.rect(cx-tw*0.5f-7*s,cy+21*s,tw+14*s,24*s,dark);
            renderer.text(cx-tw*0.5f,cy+21*s,hit,white,0.83f*s);
        }
    }
    float strip=height-104*s;
    if(level>=0 || health<100 || armed || bag[PowerPack]){
        const float xx=width-m-251*s,yy=height-209*s;
        panel(renderer,xx,yy,251*s,101*s);
        renderer.text(xx+13*s,yy+6*s,"Health    "+std::to_string(health)+"/100",
            hurtCooldown>0?Color{1,0.49f,0.40f}:creamInk,0.81f*s);
        renderer.rect(xx+13*s,yy+34*s,225*s,5*s,rule);
        renderer.rect(xx+13*s,yy+34*s,225*s*health/100,5*s,{0.82f,0.29f,0.24f});
        if(armed){
            const int total=int(bag[PulseRounds]/FullBlock);
            const std::string ammo="Rifle "+std::to_string(rifleLoaded)+"/"+std::to_string(magazineCapacity())+
                "  |  "+std::to_string(std::max(0,total-rifleLoaded))+" reserve";
            renderer.text(xx+13*s,yy+47*s,rifleReloadRemaining>0?"Rifle  |  RELOADING":ammo,white,0.67f*s);
        }

        if(bag[PowerPack])renderer.text(xx+13*s,yy+70*s,
            "Battery "+number(battery,0)+"/1000"+(armed && weapon==PulseRifle?"  Integrated optic":""),goldInk,0.67f*s);
    }
    const auto item=placement[selected];
    panel(renderer,cx-100*s,height-67*s,200*s,49*s);
    renderer.text(cx-87*s,height-64*s,materialName(item),creamInk,0.96f*s);
    renderer.text(cx-87*s,height-40*s,amount(bag[item])+" owned"+(constructionActive()?" | BUILD":""),soft,0.71f*s);
    if(constructionActive() && wantsCapture()){
        const std::string hint=level<0 && homestead::basicFurniture(item)?
            "LT / Right click: build | E / B: use | Z / Wheel: rotate":
            "LT / Right click: build | RT / Left click: gather";
        renderer.text(cx-renderer.textWidth(hint,.66f*s)*.5f,height-89*s,hint,creamInk,.66f*s);
    }
    if(inventory){
        const float w=656*s,h=515*s,x=(width-w)/2,y=(height-h)/2;
        menuFrame(renderer,x,y,w,h,s,"Inventory");
        std::vector<int> owned;
        for(int id=1;id<ItemLimit;++id)if(bag[id]>0)owned.push_back(id);
        if(owned.empty())renderer.text(x+25*s,y+65*s,"Backpack is empty",menuInk,0.88f*s);
        else{
            const int focus=std::clamp(inventoryFocus,0,int(owned.size())-1);
            constexpr int perPage=48;
            const int first=(focus/perPage)*perPage;
            const int last=std::min(first+perPage,int(owned.size()));
            for(int i=first;i<last;++i){
                const int offset=i-first,id=owned[i];
                const auto tile=menuui::inventoryTile(offset,int(width),int(height));
                const bool selected=i==focus;
                raisedMenuButton(renderer,tile.x,tile.y,tile.w,tile.h,s,selected);
                renderer.text(tile.x+11*s,tile.y+2*s+liftedTextY(selected,s),
                    std::string(materialName(id))+"  "+amount(bag[id]),
                    selected?creamInk:menuInk,.68f*s);
            }
            renderer.text(x+25*s,y+h-32*s,
                "L STICK / D-PAD  Browse    PAGE "+std::to_string(first/perPage+1)+
                " / "+std::to_string((owned.size()+perPage-1)/perPage)+
                "    A / ENTER Select  |  TAB / B Back",menuMuted,.70f*s);
        }
    }
    if((statusTime>0 || saveRecovery) && !crafting && !materials && !machineConsole){
        const std::string_view notice=statusTime>0?std::string_view(status):
            std::string_view("READ-ONLY  |  Progress will not save");
        const float tw=renderer.textWidth(notice,0.86f*s),y=strip-38*s;
        renderer.rect(cx-tw/2-12*s,y,tw+24*s,30*s,dark);
        renderer.text(cx-tw/2,y,notice,amber,0.86f*s);
    }
    if(debug){
        const std::string info=(frameSeconds>0?number(1/frameSeconds,0)+" FPS   ":"")+
            "MESH "+std::to_string(chunks.size())+"   LEVEL "+std::to_string(precision)+
            "   EDITS "+std::to_string(world.edits().size());
        renderer.text(m,45*s,info+"   3D "+std::to_string(renderer.renderScale())+"%",white,0.63f*s);
        const double reach=20*(level<0?body():innerSize());
        const double presence=witnessHit(camera(),viewDirection(yaw,pitch),reach);
        if(presence<reach)renderer.text(m,59*s,god::OfficialName,amber,0.65f*s);
    }
    if(surveyReady && level<0 && wantsCapture()){
        auto guide=routeBearing(worldThreads.tracking);
        const bool originalRoute=!guide.empty();
        const auto keelGoal=keelRoutePinned()?keelSurveyGoal():std::nullopt;
        const bool personal=bool(personalWaypoint.point);
        if(originalRoute||keelGoal||personal){
            const float x=fieldWidth-m-std::min(fieldWidth*.37f,315*s);
            const int id=worldThreads.tracking;
            const int stage=originalRoute?worldThreads.stage[id]:0;
            const Vec target=personal?*personalWaypoint.point:originalRoute?journalGoal(id,stage):*keelGoal;
            const bool dive=!personal&&(originalRoute?threads::stories[id].legs[stage].way==threads::Way::Recover:
                keelSurvey.stage()==keel_survey::Stage::Dive);
            const std::string_view title=personal?"Personal waypoint":originalRoute?threads::stories[id].name:"Keel Survey";
            const Vec delta=target-feet;
            if(personal||!originalRoute){
                const auto range=std::hypot(delta.x,delta.z);
                guide=personal?"YOUR MARK":dive?"Echo Wreck":"Camp Chart Desk";
                if(range>.30)guide+=" / "+meters(range)+" "+bearing(std::atan2(delta.x,-delta.z));
            }
            const auto steering=survey_nav::steer(delta,yaw);
            using enum survey_nav::Turn;
            std::string hint;
            switch(steering.turn){
                case Ahead:hint="STRAIGHT AHEAD";break;
                case Left:hint="TURN LEFT "+std::to_string(steering.degrees)+" DEG";break;
                case Right:hint="TURN RIGHT "+std::to_string(steering.degrees)+" DEG";break;
                case Around:hint="TURN AROUND";break;
                case Here:hint="AT THE MARK";break;
            }
            const bool aligned=steering.turn==Here||steering.turn==Ahead;
            if(dive&&aligned){
                const auto eye=camera();
                const double range=std::hypot(delta.x,delta.z);
                if(originalRoute){
                    if(range<=5.&&eye.y>target.y+.75)
                        hint=world.waterAt(eye)?"DESCEND TOWARD THE RECORDER":"DIVE AT THE MARK";
                }else{
                    using enum keel_survey::Direction;
                    switch(keel_survey::plateDirection(range,eye.y-(target.y+PlateCenter.y),world.waterAt(eye),aligned)){
                        case Dive:hint="DIVE AT THE MARK";break;
                        case Descend:hint="DESCEND TOWARD THE PLATE";break;
                        case Rise:hint="RISE TOWARD THE PLATE";break;
                        case Look:hint="LOOK BESIDE THE SPLIT RAIL";break;
                        case None:break;
                    }
                }
            }
            const float labelWidth=std::max({renderer.textWidth(title,.79f*s),
                renderer.textWidth(guide,.70f*s),renderer.textWidth(hint,.68f*s)});
            renderer.rect(x-8*s,58*s,labelWidth+16*s,62*s,{.032f,.062f,.079f,.85f});
            renderer.text(x,64*s,title,creamInk,.79f*s);
            renderer.text(x,85*s,guide,personal?Color{1.f,.59f,.94f}:mint,.70f*s);
            renderer.text(x,103*s,hint,creamInk,.68f*s);
        }else if(!worldThreads.anyComplete()){
            const auto mapBinding=gamepadConnected?
                gamepad::physicalName(gamepadBindings->physical(11)):keyName(platform::M);
            const auto hint=mapBinding+(gamepadConnected?" Map / Field Journal":" Map / Journal");
            // The Scout instrument panel ends at 107*s. When it's present,
            // keep the hint underneath it instead of covering the gauges.
            heighthud::drawRight(renderer,width-m,scoutTelemetry?115*s:py,s,hint);
        }
    }
    if(map)drawMap(s);
    if(crafting)drawCraft(s);
    if(materials)drawMaterials(s);
    if(machineConsole)drawMachine(s);
    if(northTerminal)drawNorthTerminal(s);
    if(electrical){
        const float w=496*s,h=240*s,x=(width-w)/2,y=(height-h)/2;
        menuFrame(renderer,x,y,w,h,s,"Generator Controls");
        renderer.text(x+22*s,y+62*s,"UP/DOWN      "+number(generator.rpm,0)+" rpm target",menuInk,0.91f*s);
        renderer.text(x+22*s,y+95*s,"LEFT/RIGHT   "+std::to_string(generator.turns)+" coil turns",menuInk,0.91f*s);
        renderer.text(x+22*s,y+128*s,bindings->name(platform::I)+"            Test load "+(generator.test?"connected":"open"),menuInk,0.91f*s);
        renderer.text(x+22*s,y+161*s,bindings->name(platform::M)+"            "+(generator.field==0?"Magnet removed":generator.field>0.1?"Strong magnet":"Lodestone magnet"),menuInk,0.91f*s);
        renderer.text(x+22*s,y+198*s,"ENTER / ESC   Back",menuMuted,0.85f*s);
    }
    if(commandWheelOpenFlag)drawCommandWheel(s);
    if(objectInspection)drawInspectionHud(s);
    if(coopDrawer)drawCoopDrawer();
    else if(settingsPage)drawSettings(s);
    else if(paused){
        const float w=440*s,h=(worldTitle.empty()?263:300)*s,x=(width-w)/2,y=(height-h)/2;
        menuFrame(renderer,x,y,w,h,s,"!Scale");
        renderer.text(x+w-240*s,y+11*s,std::string("v")+scaleversion::Current+" | Reblebro4200",creamInk,0.78f*s);
        // Draw exactly the same hit rectangles used by mouse selection.
        // The current controller selection lifts with a bevel and shadow.
        const std::array<std::string,5> pauseLabels={
            "ENTER   Resume","R       Return to camp","T       Settings",
            keyName(platform::F11)+"      Fullscreen",
            worldTitle.empty()?"Q       Desktop":"W       Main Menu"
        };
        for(int i=0;i<5;++i){
            const auto row=menuui::pauseRow(i,width,height,!worldTitle.empty());
            const bool selected=i==pauseSelection;
            raisedMenuButton(renderer,row.x,row.y,row.w,row.h-1*s,s,selected,
                             row.contains(menuMouseX,menuMouseY));
            const float lift=liftedTextY(selected,s);
            renderer.text(row.x+20*s,row.y+9*s+lift,pauseLabels[i],
                          selected?creamInk:menuInk,.94f*s);
            if(selected)renderer.text(row.x+row.w-95*s,row.y+11*s+lift,
                                      "A / ENTER",goldInk,.69f*s);
        }
        if(modernWorld){
            const auto c=menuui::coopPauseButton(width,height,!worldTitle.empty());
            raisedMenuButton(renderer,c.x,c.y,c.w,c.h,s,pauseSelection==5,c.contains(menuMouseX,menuMouseY));
            renderer.text(c.x+14*s,c.y+12*s,"C   CO-OP & COMMS",creamInk,.86f*s);
            renderer.text(c.x+14*s,c.y+30*s,coopSession?"SESSION OPEN":"OFFLINE",menuMuted,.64f*s);
        }
        renderer.text(x+22*s,y+(worldTitle.empty()?238:285)*s,
                      "L STICK / D-PAD select   A / CROSS confirm",menuMuted,.70f*s);
        if(!worldTitle.empty()){
            renderer.text(x+22*s,y+248*s,worldTitle,menuMuted,0.82f*s);
            if(world.seed)renderer.text(x+22*s,y+267*s,"Seed "+std::to_string(*world.seed),menuMuted,0.70f*s);
        }
    }
}

void Game::menuInput(int physical,int logical){
    using namespace platform;
    // The command wheel and inspector are real rebindable actions.
    // Only fixed navigation keys should retain their physical meaning here:
    // an old T/K physical key reassigned to another action must NOT close
    // the overlay once its action has been remapped.
    if(commandWheelOpenFlag || objectInspection){
        if(physical==platform::Escape || physical==Enter || physical==Space ||
           physical==Left || physical==Right || physical==Up || physical==Down)
            key(physical);
        else if(logical==T || logical==K)
            key(logical);
        return;
    }
    if(settingsPage || paused){key(physical);return;}
    const int close=inventory?Tab:crafting?C:materials?H:electrical?R:map?M:machineConsole||northTerminal?E:0;
    if(logical && (logical==close || (electrical && (logical==I || logical==M)))){key(logical);return;}
    if(electrical && (physical==I || physical==M) && bindings->physical(physical)!=physical)return;
    if(physical==close && bindings->physical(close)!=close)return;
    key(physical);
}

void Game::bindInput(int physical){
    if(gamepadBindingCapture){
        if(physical==platform::Escape)gamepadBindingCapture=false;
        return; // Keyboard/mouse must not leak into controller capture.
    }
    if(!bindingCapture)return;
    if(physical==platform::Escape){bindingCapture=false;return;}
    if(!input::Bindings::assignable(physical))return;
    if(!bindings->assign(bindingRow,physical)){
        message(physical==platform::G?"G is reserved for loot rolls":"Choose a key or mouse button for a held action");return;
    }
    bindingCapture=false;
    if(!bindings->save())message("Could not save controls");
}

void Game::bindGamepadInput(int physical){
    if(!gamepadBindingCapture)return;
    if(!gamepadBindings->assign(std::size_t(gamepadRow),physical)){
        message("That controller button is reserved");return;
    }
    gamepadBindingCapture=false;
    if(!gamepadBindings->save())message("Could not save controller controls");
}

void Game::settingsClick(float mouseX,float mouseY,int width,int height){
    menuHover(mouseX,mouseY);
    if(bindingCapture || gamepadBindingCapture)return; // Capture owns input.
    const float s=menuui::scale(int(width),int(height));
    const auto hit=[&](float x,float y,float w,float h){
        return mouseX>=x && mouseX<x+w && mouseY>=y && mouseY<y+h;
    };
    if(map && !settingsPage){surveyClick(mouseX,mouseY,width,height);return;}
    if(northTerminal){
        const float w=620*s,h=545*s,x=(width-w)/2,y=(height-h)/2;
        if(hit(x+18*s,y+61*s,w-36*s,420*s)){
            const int chosen=std::clamp(int((mouseY-y-61*s)/(42*s)),0,9);
            // A new hover/focus should not spend resources on the first click.
            // A second click on the focused offer confirms the purchase.
            if(chosen==northShopRow)purchaseNorth();
            else northShopRow=chosen;
        }else if(hit(x+20*s,y+514*s,w-40*s,25*s))northTerminal=false;
        return;
    }
    if(coopDrawer){coopDrawerClick(mouseX,mouseY,width,height);return;}
    if(!settingsPage && paused){
        if(modernWorld&&menuui::coopPauseButton(width,height,!worldTitle.empty()).contains(mouseX,mouseY)){
            pauseSelection=5;openCoopDrawer();return;
        }
        const int action=menuui::hitPause(mouseX,mouseY,width,height,!worldTitle.empty());
        if(action>=0)pauseSelection=action;
        switch(action){
            case 0:key(platform::Enter);break;
            case 1:key(platform::R);break;
            case 2:key(platform::T);break;
            case 3:toggleFullscreenFromMenu=true;break;
            case 4:key(worldTitle.empty()?platform::Q:platform::W);break;
        }
        return;
    }
    if(crafting && !settingsPage){
        std::vector<int> available;
        for(int i=0;i<int(recipes.size());++i)
            if(visibleRecipe(i))available.push_back(i);
        const auto selected=std::find(available.begin(),available.end(),recipe)-available.begin();
        const int first=std::clamp(int(selected)-8,0,std::max(0,int(available.size())-15));
        for(int row=0;row<15 && first+row<int(available.size());++row){
            if(!menuui::craftRow(row,width,height).contains(mouseX,mouseY))continue;
            const int chosen=available[std::size_t(first+row)];
            if(chosen==recipe)craft(); // second click / selected recipe activates
            else recipe=chosen;        // first click moves focus only
            return;
        }
        return;
    }
    if(materials && !settingsPage){
        const int first=menuui::paletteFirst(picker,int(buildPalette.size()));
        for(int index=first;index<std::min(first+12,int(buildPalette.size()));++index){
            if(!menuui::materialTile(index-first,width,height).contains(mouseX,mouseY))
                continue;
            if(index==picker){
                const int item=buildPalette[std::size_t(index)];
                constructionMode=homestead::buildingMaterial(item) && !(constructionMode && item==placement[selected]);
                selectMaterial(item);
                materials=false;
                if(constructionMode)message("Grid build: select again in Materials to return to sculpting");
            }else picker=index;
            return;
        }
        return;
    }
    if(inventory && !settingsPage){
        std::vector<int> owned;
        for(int id=1;id<ItemLimit;++id)if(bag[id]>0)owned.push_back(id);
        if(owned.empty())return;
        const int focus=std::clamp(inventoryFocus,0,int(owned.size())-1);
        const int first=(focus/48)*48;
        for(int index=first;index<std::min(first+48,int(owned.size()));++index){
            const int offset=index-first;
            const auto tile=menuui::inventoryTile(offset,width,height);
            if(!tile.contains(mouseX,mouseY))continue;
            // First click focuses; clicking the already focused item selects
            // it just like A/Enter. This prevents accidental item switches.
            if(inventoryFocus==index)key(platform::Enter);
            else inventoryFocus=index;
            return;
        }
        return;
    }
    if(!settingsPage)return;
    const float w=596*s,h=(settingsPage==1?582:550)*s;
    const float x=(width-w)/2,y=(height-h)/2;
    if(settingsPage!=3 && hit(x+w-138*s,y+5*s,128*s,33*s)){key(platform::Escape);return;}
    if(settingsPage==1){
        const int action=menuui::hitSettingsHome(mouseX,mouseY,width,height);
        switch(action){
            case 0:case 1:case 2:case 3:case 4:case 5:case 6:case 7:case 8:
                // Clicking the label should focus a setting, not silently
                // decrease it. Only the visible arrow targets change values.
                settingsRow=action;
                if(mouseX>=x+(w-232*s) && mouseX<x+(w-199*s))
                    key(platform::Left);
                else if(mouseX>=x+(w-44*s) && mouseX<x+(w-17*s))
                    key(platform::Right);
                break;
            case 9:settingsRow=9;key(platform::Enter);break;
            case 10:settingsRow=10;key(platform::G);break;
            case 11:settingsRow=11;tuxedoKittenMeow();break;
            case 12:settingsRow=12;key(platform::Enter);break;
        }
        return;
    }
    if(settingsPage==3){
        const auto layout=graphicsui::frame(width,height);
        if(graphicsui::back(layout).contains(mouseX,mouseY)){key(platform::Escape);return;}
        for(int p=0;p<graphicsui::Presets;++p)if(graphicsui::preset(layout,p).contains(mouseX,mouseY)){
            key(platform::One+p);return;
        }
        if(graphicsui::reset(layout).contains(mouseX,mouseY)){key(platform::Backspace);return;}
        const int selected=graphicsui::hit(layout,mouseX,mouseY);
        if(selected<0)return;
        graphicsRow=selected;
        const auto row=graphicsui::row(layout,graphicsui::position(selected));
        if(mouseX>=row.x+232*layout.s && mouseX<row.x+255*layout.s)key(platform::Left);
        else if(mouseX>=row.x+351*layout.s)key(platform::Right);
        return;
    }
    if(settingsPage==4){
        for(int i=0;i<6;++i)if(hit(x+17*s,y+(55+60*i)*s,w-34*s,48*s)){
            dualSenseRow=i;
            if(mouseX>x+w-230*s)key(mouseX>x+w-110*s?platform::Right:platform::Left);
            return;
        }
        return;
    }
    if(settingsPage!=2)return;
    if(hit(x+17*s,y+54*s,275*s,30*s)){controlTab=0;return;}
    if(hit(x+303*s,y+54*s,275*s,30*s)){controlTab=1;return;}
    if(hit(x+17*s,y+498*s,w-34*s,28*s)){key(platform::Backspace);return;}
    if(!hit(x+15*s,y+102*s,w-30*s,12*28*s))return;
    const int offset=int((mouseY-y-102*s)/(28*s));
    if(controlTab==0){
        const int first=std::clamp(bindingRow-5,0,int(input::actions.size())-12);
        bindingRow=std::min(int(input::actions.size())-1,first+offset);
        if(input::actions[bindingRow].first!=platform::G)bindingCapture=true;
    }else{
        const int first=std::clamp(gamepadRow-5,0,int(gamepad::actions.size())-12);
        gamepadRow=std::min(int(gamepad::actions.size())-1,first+offset);
        if(!gamepad::reserved(gamepad::actions[gamepadRow].role)){
            if(gamepadConnected)gamepadBindingCapture=true;
            else message("Connect a controller to remap");
        }
    }
}
void Game::menuScroll(int steps){
    if(bindingCapture || gamepadBindingCapture || steps==0)return;
    if(coopDrawer){coopFocus=scale::coopui::step(coopFocus,-steps);return;}
    if(settingsPage==3)graphicsRow=graphicsui::step(graphicsRow,-steps); // focus only; no scrolling viewport
    else if(settingsPage==2){
        if(controlTab==0)
            bindingRow=std::clamp(bindingRow-steps*3,0,int(input::actions.size())-1);
        else gamepadRow=std::clamp(gamepadRow-steps*3,0,int(gamepad::actions.size())-1);
    }else if(inventory){
        int count=0;
        for(int id=1;id<ItemLimit;++id)if(bag[id]>0)++count;
        if(count>0)inventoryFocus=std::clamp(inventoryFocus-steps*3,0,count-1);
    }else if(crafting){
        // Reuse the exact visible-recipe navigation rules used by arrows.
        for(int i=0;i<std::min(std::abs(steps)*2,10);++i)
            key(steps>0?platform::Up:platform::Down);
    }else if(materials){
        picker=std::clamp(picker-steps*2,0,int(buildPalette.size())-1);
    }else if(map && surveyReady){
        const int delta=std::clamp(steps,-8,8);
        if(surveyPage==SurveyPage::Map){
            const auto panel=field_ui::panel(surveyPage,fieldWidth,fieldHeight,bool(scoutSub.position),surveyReady);
            if(panel.chart(true).contains(menuMouseX,menuMouseY))
                setSurveyScale(survey_nav::scaleStep(surveyMapScale,delta));
        }else if(surveyPage==SurveyPage::Journal)journalRow=std::clamp(journalRow-delta,0,threads::Count-1);
        else if(surveyPage==SurveyPage::Dispatch){
            dispatchRow=std::clamp(dispatchRow-delta,0,keeper_dispatch::Count-1);
            dispatchNotice.clear();
        }else if(surveyPage==SurveyPage::Workshop){
            fieldKitRow=std::clamp(fieldKitRow-delta,0,WorkshopCount-1);
            fieldKitNotice.clear();
        }
    }else if(northTerminal){
        northShopRow=std::clamp(northShopRow-steps,0,9);
    }
}

void Game::drawSettings(float s){
    const auto dash=graphicsui::frame(fieldWidth,fieldHeight);
    const float w=(settingsPage==3?dash.w:596*s),h=(settingsPage==3?dash.h:(settingsPage==1?582:550)*s),
        x=(fieldWidth-w)/2,y=(fieldHeight-h)/2;
    const std::string heading=settingsPage==1?"Settings":settingsPage==3?"Graphics":settingsPage==4?"DualSense Controls":
        controlTab==0?"Controls: "+std::string(input::category(input::actions[bindingRow].first)):
                      "Controls: Gamepad";
    const float menuScale=settingsPage==3?dash.s:s;
    if(settingsPage==3){
        // Dedicated dark telemetry-style instrument panel. The pause,
        // settings-home and control panels retain their familiar layout.
        renderer.rect(x+8*menuScale,y+9*menuScale,w,h,{.009f,.014f,.027f,.70f});
        renderer.rect(x,y,w,h,{.021f,.036f,.063f,.965f});
        renderer.line(x,y,w,2*menuScale,{.52f,.73f,.91f,.90f});
        renderer.line(x,y+h-3*menuScale,w,2*menuScale,{.19f,.36f,.51f,.88f});
        renderer.rect(x+17*menuScale,y+12*menuScale,4*menuScale,24*menuScale,
                      {.83f,.70f,.46f,.92f});
        renderer.title(x+33*menuScale,y+7*menuScale,"GRAPHICS",creamInk,1.03f*menuScale);
        renderer.text(x+248*menuScale,y+15*menuScale,
                      "36 VIDEO SETTINGS   /   LIVE CONFIGURATION",
                      {.69f,.81f,.89f},.70f*menuScale);
    }else menuFrame(renderer,x,y,w,h,menuScale,heading);
    renderer.text(x+w-150*menuScale,y+13*menuScale,"[ ESC Back ]",
                  settingsPage==3?Color{.78f,.85f,.91f}:creamInk,.72f*menuScale);
    if(settingsPage==3){
        const float k=dash.s;
        // All 36 options live in three fixed-height columns. Focus moves,
        // but the viewport never scrolls or hides an option.
        renderer.rect(x+12*k,y+52*k,w-24*k,497*k,{.042f,.066f,.106f,.72f});
        const Color quietInk{.73f,.80f,.88f},selectedInk{.98f,.96f,.84f},
            accentInk{.97f,.78f,.48f},subduedInk{.47f,.60f,.72f};
        for(int group=0;group<graphicsui::Columns;++group){
            const float gx=x+(18+390*group)*k;
            renderer.rect(gx,y+61*k,374*k,28*k,{.075f,.12f,.18f,.96f});
            renderer.line(gx,y+87*k,374*k,2*k,{.39f,.66f,.82f,.65f});
            renderer.text(gx+10*k,y+64*k,graphicsui::Headings[group],accentInk,.76f*k);
        }
        for(int visual=0;visual<graphicsui::Count;++visual){
            const int i=graphicsui::VisualOrder[visual];
            const auto box=graphicsui::row(dash,visual);
            const bool selected=i==graphicsRow;
            const bool hovered=box.contains(menuMouseX,menuMouseY);
            renderer.rect(box.x,box.y,box.w,box.h,
                selected?Color{.105f,.20f,.29f,.99f}:
                hovered?Color{.082f,.15f,.22f,.98f}:
                        Color{.060f,.096f,.15f,.90f});
            renderer.line(box.x+3*k,box.y+box.h-1*k,box.w-6*k,1*k,
                          selected?Color{.42f,.72f,.88f,.90f}:Color{.25f,.40f,.54f,.34f});
            if(selected)renderer.rect(box.x,box.y,3*k,box.h,accentInk);
            const float lift=selected?-1*k:0;
            const float labelSize=.63f*k;
            renderer.text(box.x+12*k,box.y+7*k+lift,graphicsui::Names[i],
                          selected?selectedInk:quietInk,labelSize);
            renderer.text(box.x+243*k,box.y+7*k+lift,"<",
                          selected?accentInk:subduedInk,.75f*k);
            const auto value=renderer.graphicsLabel(i);
            const float valueSize=(value.size()>13?.52f:.63f)*k;
            renderer.text(box.x+259*k,box.y+7*k+lift,value,
                          selected?accentInk:quietInk,valueSize);
            renderer.text(box.x+355*k,box.y+7*k+lift,">",
                          selected?accentInk:subduedInk,.75f*k);
        }
        const int activePreset=renderer.graphics().matchingPreset();
        for(int i=0;i<graphicsui::Presets;++i){
            const auto button=graphicsui::preset(dash,i);
            const bool active=i==activePreset;
            renderer.rect(button.x,button.y,button.w,button.h,
                          active?Color{.26f,.19f,.095f,.99f}:
                          button.contains(menuMouseX,menuMouseY)?
                          Color{.12f,.25f,.34f,.95f}:Color{.08f,.13f,.20f,.93f});
            renderer.line(button.x,button.y+button.h-2*k,button.w,active?2*k:k,
                          active?accentInk:Color{.44f,.61f,.76f,.72f});
            if(active)renderer.rect(button.x+3*k,button.y+7*k,3*k,16*k,accentInk);
            renderer.text(button.x+10*k,button.y+6*k,graphicsui::PresetNames[i],
                          active?accentInk:quietInk,.66f*k);
        }
        const auto reset=graphicsui::reset(dash);
        renderer.rect(reset.x,reset.y,reset.w,reset.h,
                      reset.contains(menuMouseX,menuMouseY)?
                      Color{.12f,.25f,.34f,.95f}:Color{.08f,.13f,.20f,.93f});
        renderer.line(reset.x,reset.y+reset.h-2*k,reset.w,1*k,
                      {.44f,.61f,.76f,.72f});
        renderer.text(reset.x+10*k,reset.y+6*k,"RESET DEFAULTS",quietInk,.67f*k);
        renderer.text(x+24*k,y+605*k,
                      graphicsui::Hints[std::clamp(graphicsRow,0,GraphicsOptions::Count-1)],
                      {.85f,.87f,.82f},.73f*k);
        renderer.text(x+24*k,y+634*k,
                      "UP/DOWN Select    LEFT/RIGHT Adjust    TAB Next column    ESC Back   |   Motion blur removed",
                      subduedInk,.66f*k);
        const std::string dimensions=std::to_string(renderer.displayRenderWidth())+"x"+
            std::to_string(renderer.displayRenderHeight());
        std::string status="3D "+dimensions+"  |  HUD "+std::to_string(renderer.width())+
            "x"+std::to_string(renderer.height());
        if(renderer.postprocessingUnavailable())status="Post effects bypassed: framebuffer unavailable";
        else if(renderer.renderScaleLimitedByDriver())
            status="GPU limit: "+dimensions+" ("+std::to_string(renderer.effectiveRenderScale())+"%)";
        else if(renderer.graphics().backend!=renderer.activeBackend())
            status="Selected API inactive; restart to retry (OpenGL fallback)";
        else if(graphicsRow==26)
            status=renderer.activeBackend()==3?renderer.nativeUpscalerStatus():"Temporal requires native DX12; spatial rendering active";
        else if(graphicsRow==18 && renderer.activeBackend()==3)
            status="DX12 active (experimental native backend)";
        const float statusScale=std::min(.57f*k,360*k/std::max(1.f,renderer.textWidth(status)));
        renderer.text(x+818*k,y+568*k,status,subduedInk,statusScale);
        return;
    }
    if(settingsPage==4){
        const std::array<const char*,6> labels={"Scout Sub gyro steering","Vehicle gyro sensitivity","Gyro dead zone (rad/s)","Invert gyro roll","Advanced touch gestures","Touch sensitivity"};
        const std::array<std::string,6> values={gyroVehicleEnabled?"ON":"OFF",number(gyroVehicleSensitivity*100,0)+"%",
            number(gyroDeadzone,3),gyroInvertRoll?"ON":"OFF",advancedTouchEnabled?"ON":"OFF",number(touchSensitivity*100,0)+"%"};
        for(int i=0;i<6;++i){
            const bool selected=dualSenseRow==i;const float rowY=y+(55+60*i)*s;
            raisedMenuButton(renderer,x+17*s,rowY,w-34*s,48*s,s,selected);
            renderer.text(x+29*s,rowY+13*s,labels[i],selected?creamInk:menuInk,.83f*s);
            renderer.text(x+w-218*s,rowY+13*s,"<",goldInk,.85f*s);
            renderer.text(x+w-180*s,rowY+13*s,values[i],selected?goldInk:menuInk,.80f*s);
            renderer.text(x+w-42*s,rowY+13*s,">",goldInk,.85f*s);
        }
        renderer.text(x+23*s,y+432*s,"Pinch / two-finger vertical: scale   |   Map: pan / zoom",menuInk,.65f*s);
        renderer.text(x+23*s,y+460*s,"Single flick: field tabs   |   Centre click: waypoint",menuInk,.65f*s);
        renderer.text(x+23*s,y+488*s,"Scout: gyro yaw / roll turn, pitch trims depth",menuMuted,.65f*s);
        return;
    }
    if(settingsPage==1){
        const std::array<std::string,9> settingsLabels={
            "Mouse sensitivity","Joystick sensitivity","3D resolution",
            "Gyro aim mode","Gyro aim sensitivity",
            "Gyro inspection  ","Gyro inspection speed","Gyro invert yaw","Gyro invert pitch"
        };
        const std::array<std::string,9> values={
            number(sensitivity*100,0)+"%",number(joystickSensitivity*100,0)+"%",
            std::to_string(renderer.renderScale())+"%",
            gyroAimMode==0?"OFF":gyroAimMode==1?"ADS":"ALWAYS",number(gyroAimSensitivity*100,0)+"%",
            gyroInspectEnabled?"ON":"OFF",number(gyroInspectSensitivity*100,0)+"%",
            gyroInvertYaw?"ON":"OFF",gyroInvertPitch?"ON":"OFF"
        };
        const std::array<float,9> meter={
            float(std::clamp((sensitivity-.4)/2.2,0.,1.)),
            float(std::clamp((joystickSensitivity-.35)/2.65,0.,1.)),
            float(std::clamp((renderer.renderScale()-25)/175.,0.,1.)),
            float(gyroAimMode)*.5f,
            float(std::clamp((gyroAimSensitivity-.2)/2.8,0.,1.)),
            gyroInspectEnabled?1.f:0.f,
            float(std::clamp((gyroInspectSensitivity-.2)/2.8,0.,1.)),
            gyroInvertYaw?1.f:0.f,gyroInvertPitch?1.f:0.f
        };
        for(int i=0;i<9;++i){
            const bool selected=settingsRow==i;
            const auto row=menuui::settingsHomeRow(i,fieldWidth,fieldHeight);
            const float top=row.y;
            const float lift=liftedTextY(selected,s);
            raisedMenuButton(renderer,row.x,row.y,row.w,row.h,s,selected);
            renderer.text(x+29*s,top+10*s+lift,settingsLabels[i],
                          selected?creamInk:menuInk,.82f*s);
            renderer.text(x+w-218*s,top+9*s+lift,"<",
                          selected?goldInk:menuMuted,.84f*s);
            renderer.text(x+w-194*s,top+10*s+lift,values[i],
                          selected?goldInk:menuInk,.76f*s);
            // Fine-grained meter showing the value of the focused setting.
            const float barX=x+w-141*s,barY=top+17*s+lift;
            renderer.rect(barX,barY,97*s,6*s,
                          selected?Color{.43f,.36f,.55f,.95f}:Color{.43f,.32f,.46f,.24f});
            if(meter[i]>0)
                renderer.rect(barX,barY,97*s*meter[i],6*s,
                              selected?Color{.91f,.72f,1.f,.98f}:Color{.57f,.40f,.72f,.83f});
            renderer.text(x+w-35*s,top+9*s+lift,">",selected?goldInk:menuMuted,.84f*s);
        }
        const std::array<const char*,4> settingsButtons={
            "Controls & Button Mapping      ENTER","Graphics                              G",
            "TUXEDO KITTEN    [ MEOW ]    M",
            "DualSense advanced controls        D"
        };
        for(int i=9;i<13;++i){
            const bool selected=settingsRow==i;
            const auto row=menuui::settingsHomeRow(i,fieldWidth,fieldHeight);
            const float top=row.y;
            raisedMenuButton(renderer,row.x,row.y,row.w,row.h,s,selected);
            renderer.text(x+29*s,top+7*s+liftedTextY(selected,s),
                          settingsButtons[i-9],selected?creamInk:menuInk,
                          i==11?.82f*s:.90f*s);
        }
        renderer.text(x+25*s,y+553*s,
            std::string(touchSurfaceConnected?"Touchpad: FOUND":"Touchpad: NOT DETECTED")+
            "   |   "+(gyroSensorSampling?"Gyro: SAMPLING":
                     gyroSensorConnected?"Gyro: WAITING FOR DATA":"Gyro: UNAVAILABLE"),
            menuInk,.57f*s);
        return;
    }
    raisedMenuButton(renderer,x+17*s,y+54*s,275*s,30*s,s,controlTab==0);
    raisedMenuButton(renderer,x+303*s,y+54*s,275*s,30*s,s,controlTab==1);
    renderer.text(x+34*s,y+62*s+liftedTextY(controlTab==0,s),
                  "KEYBOARD + MOUSE",controlTab==0?creamInk:menuInk,.80f*s);
    renderer.text(x+320*s,y+62*s+liftedTextY(controlTab==1,s),
                  "GAMEPAD  (TAB to switch)",controlTab==1?creamInk:menuInk,.78f*s);
    renderer.line(x+21*s,y+91*s,w-42*s,1*s,{.37f,.27f,.49f,.36f});
    renderer.text(x+30*s,y+87*s,"ACTION",menuMuted,.55f*s);
    renderer.text(x+361*s,y+87*s,"CURRENT INPUT",menuMuted,.55f*s);
    const int active=controlTab==0?bindingRow:gamepadRow;
    const int count=controlTab==0?int(input::actions.size()):int(gamepad::actions.size());
    const int first=std::clamp(active-5,0,count-12);
    for(int i=first;i<std::min(count,first+12);i++){
        const float row=y+(102+(i-first)*28)*s;
        const bool selected=i==active;
        raisedMenuButton(renderer,x+17*s,row,w-34*s,27*s,s,selected);
        const float lift=liftedTextY(selected,s);
        if(controlTab==0){
            renderer.text(x+31*s,row+3*s+lift,input::actions[i].second,
                          selected?creamInk:menuInk,0.80f*s);
            renderer.text(x+360*s,row+3*s+lift,selected && bindingCapture?
                          "Press key / mouse":bindings->name(input::actions[i].first),
                          selected?goldInk:menuMuted,0.78f*s);
        }else{
            const auto& action=gamepad::actions[i];
            renderer.text(x+31*s,row+3*s+lift,action.label,selected?creamInk:menuInk,.79f*s);
            const std::string bound=gamepad::reserved(action.role)?
                gamepad::physicalName(action.defaultCode)+" [FIXED]":
                gamepad::physicalName(gamepadBindings->physical(action.role));
            renderer.text(x+355*s,row+3*s+lift,selected && gamepadBindingCapture?
                          "Press a gamepad button":bound,
                          selected?goldInk:menuMuted,.76f*s);
        }
    }
    renderer.text(x+25*s,y+470*s,controlTab==0?
                  (bindingCapture?"Press a key or mouse button  |  ESC cancels":
                   "ENTER / CLICK Rebind   |   Used keys swap"):
                  (gamepadBindingCapture?"Release, then press a button  |  Options cancels":
                   gamepadConnected?"ENTER / CLICK Rebind   |   Triggers and stick clicks":
                                    "Connect Xbox / DualSense to remap"),
                  menuMuted,.76f*s);
    renderer.text(x+25*s,y+501*s,"BACKSPACE Reset this tab   |   ESC Cancel / back",menuMuted,.76f*s);
    if(statusTime>0 && (status=="Could not save controls" ||
        status=="Could not save controller controls" ||
        status=="That controller button is reserved" ||
        status=="Connect a controller to remap" ||
        status=="Choose a key or mouse button for a held action" ||
        status=="G is reserved for loot rolls"))
        renderer.text(x+25*s,y+522*s,status,menuAccent,0.75f*s);
}

void Game::drawCommandWheel(float s){
    const float cx=fieldWidth*.5f,cy=fieldHeight*.5f;
    const std::array<const char*,6> labels={
        constructionActive() && level<0 && homestead::basicFurniture(placement[selected])?"ROTATE":"INSPECT","INVENTORY","MAP","CRAFT","FLASHLIGHT","MATERIALS"
    };
    renderer.rect(cx-86*s,cy-18*s,172*s,36*s,{.07f,.08f,.17f,.95f});
    renderer.text(cx-70*s,cy-10*s,
                  commandWheelIndex<0?"CHOOSE ACTION":"COMMAND WHEEL",
                  creamInk,.88f*s);
    for(int i=0;i<6;++i){
        const double angle=i*Pi/3.;
        const float x=cx+std::cos(angle)*198*s-67*s;
        const float y=cy-std::sin(angle)*132*s-19*s;
        const bool selected=i==commandWheelIndex;
        raisedMenuButton(renderer,x,y,134*s,39*s,s,selected);
        renderer.text(x+18*s,y+12*s+liftedTextY(selected,s),labels[i],
                      selected?creamInk:menuInk,.78f*s);
    }
    renderer.text(cx-156*s,cy+183*s,
                  commandWheelIndex<0?"CENTER = CANCEL    SLIDE TO SELECT":
                  "RELEASE PAD / A / ENTER SELECT    B / ESC CANCEL",
                  menuMuted,.7f*s);
}
void Game::drawInspectionHud(float s){
    const float cx=fieldWidth*.5f;
    const std::string item=inspectionRifle?"PULSE RIFLE":materialName(inspectionMaterial);
    renderer.rect(cx-224*s,65*s,448*s,69*s,{.07f,.09f,.17f,.94f});
    renderer.text(cx-206*s,77*s,"OBJECT INSPECTION",creamInk,.90f*s);
    renderer.text(cx-206*s,104*s,item,menuInk,.84f*s);
    renderer.text(cx-260*s,fieldHeight-68*s,
        "GYRO (OPTIONAL) / STICK / MOUSE DRAG / ARROWS    ESC TO CLOSE",
        menuMuted,.71f*s);
}
void Game::drawInspectionObject(){
    if(!objectInspection)return;
    const double size=level>=0?innerSize():body();
    const Vec at=camera()+viewDirection(yaw,pitch)*(.96*size);
    renderer.overlay(false);
    const double scale=inspectionRifle?.42*size:.40*size;
    renderer.draw(inspectionRifle?rifle:inspectionMesh,at,scale,
                  Pi-yaw+inspectionYaw,nullptr,1.2f,0,0,false,inspectionPitch);
}
void Game::drawNorthTerminal(float s){
    const float w=620*s,h=545*s,x=(fieldWidth-w)/2,y=(fieldHeight-h)/2;
    menuFrame(renderer,x,y,w,h,s,"NORTH  |  TRADE & WARDROBE");
    for(int row=0;row<10;++row){
        const float yy=y+(61+row*42)*s;
        const bool selected=row==northShopRow;
        raisedMenuButton(renderer,x+18*s,yy,w-36*s,39*s,s,selected);
        const float lift=liftedTextY(selected,s);
        std::string name,cost;bool owned=false;
        if(row<4){
            const auto offer=northOffer(row,magazineLevel,damageLevel,autoFireEnabled);
            name=offer.name;owned=offer.maxed;
            cost=owned?"MAX / UNLOCKED":"Iron "+std::to_string(offer.iron)+"  Copper "+
                std::to_string(offer.copper)+"  Quartz "+std::to_string(offer.quartz);
        }else if(row<6){
            const int slot=row-4;owned=wardrobe.owns(slot,1);
            name=slot==identity::Sleeve?"Mosswalker sleeve":"Coppertrail gloves";
            cost=owned?(wardrobe.equipped[slot]?"EQUIPPED / Restore original":"UNLOCKED / Equip"):
                slot==identity::Sleeve?"12 Timber or 15 credits (materials first)":"4 Copper or 25 credits (materials first)";
        }else if(row<8){
            name=row==6?"Exchange timber":"Exchange stone";
            cost=row==6?"20 Timber -> 1 Copper":"30 Stone -> 1 Iron";
        }else if(row==8){name="Sell stone for credits";cost="10 Stone -> 2 credits";}
        else{name="Buy 12 pulse rounds with credits";cost="6 credits";}
        renderer.text(x+37*s,yy+3*s+lift,name,selected?creamInk:menuInk,.88f*s);
        renderer.text(x+37*s,yy+20*s+lift,cost,owned?mint:selected?goldInk:menuMuted,.69f*s);
    }
    renderer.text(x+25*s,y+489*s,"Stock: "+std::to_string(bag[Iron]/FullBlock)+" Iron  "+
        std::to_string(bag[Copper]/FullBlock)+" Copper  "+std::to_string(bag[Quartz]/FullBlock)+" Quartz  "+
        std::to_string(bag[Timber]/FullBlock)+" Timber  "+std::to_string(bag[Stone]/FullBlock)+" Stone",menuMuted,.68f*s);
    renderer.text(x+25*s,y+503*s,"Credits: "+std::to_string(progression.balance()),goldInk,.72f*s);
    renderer.text(x+25*s,y+519*s,"L STICK / D-PAD Select    A / ENTER Confirm    B / ESC Back",menuInk,.68f*s);
    if(northTouchCursor){
        const float px=x+(28+northTouchX*560)*s,py=y+(61+northTouchY*420)*s;
        renderer.rect(px-6*s,py-1*s,13*s,3*s,{.94f,.59f,1.f,.96f});
        renderer.rect(px-1*s,py-6*s,3*s,13*s,{.94f,.59f,1.f,.96f});
    }
}
void Game::drawMachine(float s) const{
    const auto found=devices.find(*machineConsole);
    if(found==devices.end())return;
    const auto& machine=found->second;
    const bool quarry=machine.id==Quarry;
    const float w=485*s,h=258*s,x=(fieldWidth-w)/2,y=(fieldHeight-h)/2;
    const float left=x+22*s;
    menuFrame(renderer,x,y,w,h,s,quarry?"Quarry":"Resource Generator");
    renderer.text(left,y+53*s,std::string("Target  ")+materialName(machine.material),menuInk,0.92f*s);
    renderer.text(x+w-129*s,y+56*s,"LEFT / RIGHT",menuMuted,0.74f*s);
    double progress=0;
    std::string state;
    const char* action;
    if(quarry){
        const auto load=network.quarries.find(found->first);
        const double watts=load==network.quarries.end()?0:generator.rms2*load->second*load->second/quarryOhms;
        progress=machine.cycleEnergy>0?machine.energy/machine.cycleEnergy:0;
        if(!machine.closed)state="Paused";
        else if(generator.field==0 || watts<0.01)state="Needs generator power";
        else if(machine.probeDelay>0)state="Searching for a nearby deposit";
        else state="Mining";
        state+="   |   "+number(watts,2)+" W";
        action=machine.closed?"ENTER  Pause":"ENTER  Resume";
    }else{
        progress=machine.energy;
        state=machine.closed?"Producing one block per second":"Paused";
        action=machine.closed?"ENTER  Pause":"ENTER  Resume";
    }
    renderer.text(left,y+90*s,state,menuInk,0.86f*s);
    renderer.rect(left,y+125*s,w-44*s,6*s,rule);
    if(progress>0)renderer.rect(left,y+125*s,(w-44*s)*std::min(progress,1.0),6*s,mint);
    renderer.text(left,y+146*s,action,menuInk,0.84f*s);
    if(statusTime>0)paragraph(renderer,left,y+178*s,w-44*s,status,menuAccent,0.77f*s);
    renderer.text(left,y+220*s,bindings->name(platform::E)+" / ESC  Close",menuMuted,0.80f*s);
}

void Game::draw(int width,int height) {
    fieldWidth=std::max(1,width);fieldHeight=std::max(1,height);
    if(level>=0)drawMicro();
    else {drawField();if(coopSession)drawCoop();}
    renderer.drawSky();
    // Render only the nearby front glass surfaces over the complete opaque
    // scene and sky; the native light and opaque cage stay in their old pass.
    // Low/Pace use the same open panes and do not submit any blended glass.
    if(level<0 && modernWorld && world.seed && world.sculptedTerrain && precision==0 &&
       renderer.graphics().detail==3 && !world.waterAt(camera())){
        const Vec eye=camera();
        struct PaneBatch{double distance;Cell tile;};
        std::vector<PaneBatch> panes;
        for(const auto& [tile,mesh]:chunks){
            if(mesh.proxyOnly||!mesh.trailGlass.vertices||!mesh.trailGlass.localSphere.valid)continue;
            const Vec origin{double(tile.x*32),0,double(tile.z*32)};
            const double d=length(eye-origin-mesh.trailGlass.localSphere.center);
            if(d-mesh.trailGlass.localSphere.radius<35.)panes.push_back({d,tile});
        }
        std::sort(panes.begin(),panes.end(),[](const auto& a,const auto& b){
            if(a.distance!=b.distance)return a.distance>b.distance;
            return std::pair{a.tile.x,a.tile.z}<std::pair{b.tile.x,b.tile.z};
        });
        if(!panes.empty()){
            renderer.faceCulling(true);renderer.translucent(true);
            for(const auto& p:panes){
                const auto& mesh=chunks.at(p.tile);
                const Vec origin{double(p.tile.x*32),0,double(p.tile.z*32)};
                if(renderer.graphics().foliage>=4 &&
                   length(eye-Vec{origin.x+16,eye.y,origin.z+16})<42.){
                    for(const auto pivot:mesh.lanternPivots)
                        renderer.draw(trailPane,pivot,1,0,nullptr,0,0,0,false,lanternart::weatherSway(playTime,pivot,frameWeather));
                }else renderer.draw(mesh.trailGlass,origin);
            }
            renderer.translucent(false);renderer.faceCulling(false);
        }
    }
    if(objectInspection)drawInspectionObject();
    else if(!scoutSub.piloting)drawWeapon();
    endPhase(FramePhase::Sky);
    drawHud();
    if(coopSession&&!coopDrawer){
        unsigned crew=0;for(const auto& a:coopSession->roster())crew+=bool(a);
        const float panelX=std::max(15.f,float(fieldWidth)-310.f);
        renderer.rect(panelX,104,290,24,{.055f,.073f,.079f,.92f});
        renderer.text(panelX+8,111,coopSession->hosting()?"CO-OP HOST  "+std::to_string(crew)+"/4":
            coopSession->ready()?"CO-OP GUEST  "+std::to_string(crew)+"/4":coopSession->state()==scale::net::LobbyState::Disconnected?"CO-OP DISCONNECTED":"CO-OP CONNECTING",mint,.78f);
        const auto& scene=coopSession->scene();
        float lineY=156;
        if(coopVoice){
            const auto& v=*coopVoice;
            const char* mode=v.settings.mode==scale::voice::Mode::PushToTalk?"PTT V / touchpad":v.settings.mode==scale::voice::Mode::OpenMic?"OPEN MIC":"LISTEN ONLY";
            renderer.rect(panelX,lineY,290,24,{.055f,.073f,.079f,.92f});
            renderer.text(panelX+8,lineY+7,std::string("VOICE ")+mode+(v.talking?" | TX":!v.micAvailable()?" | MIC UNAVAILABLE":""),mint,.66f);lineY+=26;
        }
        const auto local=coopSession->localSlot();
        if(local<4){
            const auto& radio=scene.radios.units[local];
            const bool craftHelp=!radio.tier||coopCraftHintUntil>coopClock;
            renderer.rect(panelX,lineY,290,craftHelp?53:34,{.055f,.073f,.079f,.92f});
            const unsigned signal=coopSignal();
            for(unsigned i=0;i<4;++i)renderer.rect(panelX+246+i*9,lineY+15-i*3,6,5+i*3,i<signal?mint:menuMuted);
            renderer.text(panelX+8,lineY+5,radio.tier?std::string(radio.tier==2?"DEEP TRANSCEIVER":"COPPER WALKIE")+"  CH "+std::to_string(radio.channel)+(radio.dropped?" / SPKR":coopRadioTx?" / TX":" / PROX"):"RADIO WORKSHOP",mint,.65f);
            static constexpr const char* recipes[]={"Resin (1 Timber)","2 Amber Shards (2 Quartz)","Deep Reef Pearl (1 Quartz, dive)","Walkie (2 Cu, 1 Quartz, 1 Resin)","Deep (Walkie, 2 Amber, 1 Pearl)","Relay (4 Cu, 3 Iron, 2 Quartz)"};
            if(craftHelp){
                renderer.text(panelX+8,lineY+19,std::string("F4 cycle / F5 ")+recipes[coopRadioRecipe],creamInk,.54f);
                renderer.text(panelX+8,lineY+34,"F6 TX / F9 CH / G drop / F10 ping / F12 echo",mint,.54f);
            }else renderer.text(panelX+8,lineY+20,"F6 TX / F9 CH / G drop / F4 craft",mint,.60f);
            for(unsigned i=0;i<4;++i)renderer.rect(panelX+246+i*9,lineY+(craftHelp?39:24),6,6,(i==local&&coopVoice&&coopVoice->talking)||(coopRadioLast[i]&&coopClock-coopRadioLast[i]<250)?mint:menuMuted);
            lineY+=craftHelp?55:36;
        }
        if(coopPingAt&&coopClock-coopPingAt<8000&&scene.radios.pingSlot<4&&coopSession->roster()[scene.radios.pingSlot]){
            const auto d=coopSession->roster()[scene.radios.pingSlot]->feet-feet;
            const double bearing=std::remainder(std::atan2(d.x,-d.z)-yaw,2*Pi)*180/Pi;
            renderer.rect(panelX,lineY,290,24,{.14f,.12f,.03f,.95f});
            renderer.text(panelX+8,lineY+7,"RADIO PING "+std::to_string(scene.radios.pingSlot+1)+" / "+std::to_string(int(length(d)))+"m / "+std::to_string(int(bearing))+" deg",mint,.64f);lineY+=26;
        }
        if(local<4&&scene.life[local].downed){
            renderer.rect(panelX,lineY,290,24,{.18f,.035f,.035f,.95f});
            renderer.text(panelX+8,lineY+7,"SOS | BLEEDOUT "+std::to_string((scale::net::BleedoutMs-scene.life[local].bleedMs+999)/1000)+"s",mint,.76f);lineY+=26;
        }
        for(const auto& a:coopSession->roster())if(a&&a->slot!=local&&scene.life[a->slot].downed){
            const Vec delta=a->feet-feet;const double az=std::remainder(std::atan2(delta.x,-delta.z)-yaw,2*Pi)*180/Pi;
            const std::string bearing=std::abs(az)<15?"AHEAD":az<0?"LEFT "+std::to_string(int(-az)):"RIGHT "+std::to_string(int(az));
            renderer.rect(panelX,lineY,290,40,{.18f,.035f,.035f,.95f});
            renderer.text(panelX+8,lineY+5,"SOS "+std::to_string(a->slot+1)+" | "+bearing+" | "+std::to_string((scale::net::BleedoutMs-scene.life[a->slot].bleedMs+999)/1000)+"s",mint,.70f);
            renderer.text(panelX+8,lineY+22,"Height "+std::to_string(a->height*1000)+"mm / dy "+std::to_string(delta.y)+"m",mint,.59f);lineY+=42;
        }
        if(scene.team.present&&length(feet-scene.team.origin.v())<10){
            renderer.rect(panelX,lineY,290,24,{.055f,.073f,.079f,.92f});
            renderer.text(panelX+8,lineY+7,std::string("TEAM | ")+(scene.team.open?"OPEN":"LATCH")+" / "+(scene.team.cleared?"CLEAR":"RUBBLE")+" / "+(scene.team.beacon?"LIT":"BEACON"),mint,.66f);
        }
        if(scene.chestPresent&&length(feet-scene.chest)<2.){
            const auto material=coopSelectedMaterial();
            renderer.rect(panelX,130,290,24,{.055f,.073f,.079f,.92f});
            renderer.text(panelX+8,137,"CHEST "+std::string(materialName(material))+" "+std::to_string(scene.chestStock[material])+" | E take / G store",mint,.72f);
        }
    }
    renderer.finishHud();
    endPhase(FramePhase::Hud);
}

namespace {
void writeTerrainEdit(std::ostream& out,const Edit& edit){
    out<<edit.level<<" "<<edit.position.x<<" "<<edit.position.y<<" "<<edit.position.z<<" "<<edit.id;
    if(edit.surface)for(auto h:*edit.surface)out<<" "<<h;
    out<<"\n";
}
bool readTerrainEdit(std::istream& entry,Edit& edit){
    if(!(entry>>edit.level>>edit.position.x>>edit.position.y>>edit.position.z>>edit.id) ||
       !terrainEditsAllowed(edit.id))return false;
    entry>>std::ws;
    if(entry.eof())return true;
    std::string token;
    if(!(entry>>token))return false;
    if(!sculptable(edit.id))return false;
    if(token!="arch"){
        SoilHeights heights{};
        std::istringstream first(token);
        if(!(first>>heights[0]) || !first.eof())return false;
        for(std::size_t i=1;i<heights.size();++i)if(!(entry>>heights[i]))return false;
        edit.surface=heights;
        if(!(entry>>token))return entry.eof();
    }
    if(token!="arch")return false;
    edit.architectural=true;
    entry>>std::ws;
    return entry.eof();
}
}
bool Game::save(bool durable) try {
    if(saveFile.empty())return true;
    std::error_code error;
    const auto folder=saveFile.parent_path();
    if(!folder.empty())std::filesystem::create_directories(folder,error);
    if(error)return false;
    auto pending=saveFile;pending+=".tmp";
    std::ofstream out(pending);
    if(!out)return false;
    out.imbue(std::locale::classic());
    out<<"FRONTIER 7\n"<<std::setprecision(std::numeric_limits<double>::max_digits10);
    out<<"mode "<<modernWorld<<"\nroll "<<lootState<<" "<<rollCooldown<<"\n";
    const double savedYaw=level>=0?surfaceYaw:yaw;
    const double savedPitch=level>=0?surfacePitch:pitch;
    // Players reload outside the stopped craft, never in a moving helm state.
    const Vec savedFeet=scoutSaveFeet();
    out<<"pos "<<savedFeet.x<<" "<<savedFeet.y<<" "<<savedFeet.z<<" "<<savedYaw<<" "<<savedPitch<<" "<<zoom<<"\n";
    if(world.seed)out<<"seed "<<*world.seed<<"\n";
    if(modernWorld)campaign_sub::write(out,scoutSub);
    out<<"rigmode "<<legacyRig<<"\n";
    out<<"state "<<built<<" 0 "<<wired<<" "<<crawled<<" "<<lesson<<" "<<night<<" "<<playTime<<"\n";
    out<<"solarclock "<<solarClock<<"\n";
    out<<"pickuses "<<pickUses<<"\n";
    out<<"delbert "<<health<<" "<<battery<<" "<<armed<<" "<<(weapon==PulseRifle)<<" "<<weapon<<"\n";
    out<<"riflemods "<<magazineLevel<<" "<<damageLevel<<" "<<autoFireEnabled<<"\n";
    out<<"rifleloaded "<<rifleLoaded<<"\n";
    wardrobe.write(out);
    progression.write(out);
    if(modernWorld){
        fractalJournal.write(out);fractalNestedJournal.write(out,"fractal2");
        if(fractalActive&&fractalSite&&level<0&&zoom>=fractal::RevealTier){
            const auto id=fractal::identity(fractalSite->anchor);
            out<<"fractal_resident "<<id.kind<<" "<<id.x<<" "<<id.z<<" "<<id.key<<" "
                <<(fractalNestedActive&&fractalNested&&zoom>=fractal::NestedRevealTier?1:0)<<"\n";
        }
    }
    if(modernWorld){threads::write(out,worldThreads);fieldKits.write(out);rifleModules.write(out);keelSurvey.write(out);personalWaypoint.write(out);gardenLog.write(out);tidePoolLog.write(out);dispatchLog.write(out);}
    out<<"goblinreputation";
    for(int trust:goblinReputation)out<<" "<<std::clamp(trust,0,100);
    out<<"\n";
    for(int i=0;i<int(guards.size());i++)if(guards[i].ready){
        const auto& guard=guards[i];
        out<<"goblin "<<i<<" "<<guard.feet.x<<" "<<guard.feet.y<<" "<<guard.feet.z<<" "<<
            guard.health<<" "<<guard.alert<<" "<<guard.looted<<" "<<guard.fallenToWitness<<"\n";
    }
    for(int i=0;i<int(gates.size());i++){
        out<<"gate "<<i<<" "<<bool(gates[i]);
        if(gates[i])out<<" "<<gates[i]->x<<" "<<gates[i]->y<<" "<<gates[i]->z;
        out<<"\n";
    }
    for(int set=0;set<2;set++)for(int depth=0;depth<micro::Count;depth++)
        if(fauna[set][depth] && fauna[set][depth]->defeated.any())
            out<<"fauna "<<set<<" "<<depth<<" "<<fauna[set][depth]->defeated.to_ulong()<<"\n";
    for(const auto& tile:consumedDeer)out<<"consumeddeer "<<tile.x<<" "<<tile.z<<"\n";
    if(rememberedVoice>=0)out<<"witnessvoice "<<rememberedVoice<<"\n";
    if(learnedVoices.any())out<<"witnessvoices "<<learnedVoices.to_ulong()<<"\n";
    // Compatibility only: old versions see a living Witness.
    out<<"witnesshealth "<<god::LegacyAliveHealth<<"\n";
    out<<"witnesshpv2 "<<god::LegacyAliveHealth<<"\n";
    out<<"witnessrespawn "<<god::LegacyRespawnSeconds<<"\n";
    out<<"witnessai "<<witnessCaution<<" "<<witnessCuriosity<<"\n";
    for(int set=0;set<2;set++)for(int depth=0;depth<micro::Count;depth++)
        if(fauna[set][depth] && fauna[set][depth]->missingElves.any())
            out<<"missingelves "<<set<<" "<<depth<<" "<<fauna[set][depth]->missingElves.to_ulong()<<"\n";
    if(northHome && devices.contains(*northHome) && devices.at(*northHome).id==North)
        out<<"northfollow "<<northHome->x<<" "<<northHome->y<<" "<<northHome->z<<" "<<northFeet.x<<" "<<northFeet.y<<" "<<northFeet.z<<" "<<northHeading<<"\n";
    out<<"look "<<sensitivity<<"\n";
    out<<"joysticklook "<<joystickSensitivity<<"\n";
    out<<"gyrocontrols "<<gyroAimMode<<" "<<gyroAimSensitivity<<" "
        <<gyroInspectEnabled<<" "<<gyroInspectSensitivity<<" "
        <<gyroInvertYaw<<" "<<gyroInvertPitch<<"\n";
    out<<"dualsense2 "<<gyroVehicleEnabled<<" "<<gyroVehicleSensitivity<<" "<<gyroDeadzone<<" "
        <<gyroInvertRoll<<" "<<advancedTouchEnabled<<" "<<touchSensitivity<<"\n";
    out<<"hotbar "<<int(placement[selected])<<"\n";
    out<<"rig "<<generator.rpm<<" "<<generator.turns<<" "<<generator.field<<" "<<generator.test<<"\n";
    for(int i=0;i<ItemLimit;i++)if(bag[i])out<<"bag "<<i<<" "<<bag[i]<<"\n";
    for(const auto& [tile,edits]:world.saveChunks()){
        out<<"chunk "<<tile.x<<" "<<tile.z<<"\n";
        for(const auto& edit:edits){
            out<<"edit ";writeTerrainEdit(out,edit);
            if(edit.architectural){out<<"arch ";writeTerrainEdit(out,edit);}
        }
    }
    for(const auto& [cell,device]:devices)out<<"dev "<<cell.x<<" "<<cell.y<<" "<<cell.z<<" "
        <<device.id<<" "<<device.closed<<" "<<device.normal.x<<" "<<device.normal.y<<" "<<device.normal.z<<" "<<device.material<<" "<<device.energy<<" "
        <<device.cycleEnergy<<" 0 0 "<<device.doorPart<<" "<<device.quarterTurn<<"\n";
    for(const auto& [cell,seen]:visited)if(seen)out<<"seen "<<cell.x<<" "<<cell.z<<"\n";
    saveMicro(out);
    out<<"end\n";
    out.close();
    if(!out)return false;
    const auto result=campaign_save::commit(pending,saveFile,durable);
    if(result==campaign_save::Commit::Failed)return false;
    if(result==campaign_save::Commit::NeedsDirectorySync)
        std::cerr<<"!Scale: world saved, but the filesystem could not confirm the directory flush.\n";
    // A successful world commit is not invalidated by shared-profile failure.
    if(!identity::saveProfile(identity::profile(saveFile),wardrobe)){
        if(!wardrobeProfileWarning){
            wardrobeProfileWarning=true;
            std::cerr<<"!Scale: campaign saved; shared wardrobe profile preserved, sync failed.\n";
            message("World saved. Shared wardrobe profile not changed.");
        }
    }else wardrobeProfileWarning=false;
    return true;
}catch(const std::exception& problem){
    std::cerr<<"!Scale: campaign could not save: "<<problem.what()<<'\n';
    return false;
}
void Game::load(){
    scoutSub.reset();
    clearFractal();fractalHostFade={};fractalJournal={};fractalNestedJournal={};
    scoutReturnTracked=false;
    swimming.reset();
    worldThreads={};
    personalWaypoint={};waypointPicking=false;surveyMapScale=survey_nav::Scale::Overview;
    visited.clear();surveyAtlas.clear();gardenLog={};tidePoolLog={};dispatchLog={};compassScanAt=-1.;compassSignal.reset();compassOcean=false;
    fieldKits={};rifleModules={};
    keelSurvey={};
    echoShoal.reset();fishMeshRevision=0;coastalFish.clear();
    if(saveFile.empty())return;
    saveRecovery=false;
    const auto keepDamaged=[&](const char* reason){
        if(!saveRecovery)message(reason);
        saveRecovery=true;readOnly();
    };
    const auto fileState=campaign_save::source(saveFile);
    if(fileState==campaign_save::Source::Missing)return;
    if(fileState!=campaign_save::Source::Ready){
        keepDamaged("Save is unreadable or exceeds the supported size. Original kept intact.");
        return;
    }
    std::ifstream in(saveFile,std::ios::binary);
    in.imbue(std::locale::classic());
    std::string line;
    if(!campaign_save::readHeader(in,line)){
        keepDamaged("Save format is unreadable or unrecognized. Original kept intact.");
        return;
    }
    progression={}; // historical saves have no Lifebloom economy record
    bool progressionSeen=false,wardrobeSeen=false,threadsSeen=false,kitsSeen=false,modulesSeen=false,keelSeen=false,waypointSeen=false,gardenSeen=false,tidePoolSeen=false,dispatchSeen=false;
    bool complete=false,positionSeen=false,scoutSeen=false,seedSeen=false,fractalSeen=false,fractalNestedSeen=false,fractalResidentSeen=false;
    bool modeSeen=false,rollSeen=false,lessonSeen=false,realmSeen=false,reputationSeen=false;
    std::bitset<ItemLimit> savedStacks;
    std::bitset<micro::Count> savedRopes;
    std::bitset<std::tuple_size_v<decltype(guards)>> savedGuards;
    std::bitset<std::tuple_size_v<decltype(gates)>> savedGates;
    std::unordered_set<Cell,CellHash> savedDeviceCells;
    while(std::getline(in,line)) {
        std::istringstream entry(line);
        entry.imbue(std::locale::classic());
        std::string key;entry>>key;
        if(key=="end"){
            complete=campaign_save::atEnd(entry)&&campaign_save::atEnd(in);
            break;
        }
        if(key=="lifebloom_progress"){
            if(progressionSeen || !progression.read(entry)){
                keepDamaged("Progression record is invalid or newer. Original save kept intact.");
            }
            progressionSeen=true;
        }else if(key=="fractal1"){
            if(fractalSeen||!fractalJournal.read(entry))keepDamaged("Miniature discoveries are invalid. Original save kept intact.");
            fractalSeen=true;
        }else if(key=="fractal2"){
            if(fractalNestedSeen||!fractalNestedJournal.read(entry))keepDamaged("Nested discoveries are invalid. Original save kept intact.");
            fractalNestedSeen=true;
        }else if(key=="fractal_resident"){
            fractal::Identity id;int nested;
            if(fractalResidentSeen||!(entry>>id.kind>>id.x>>id.z>>id.key>>nested)||
               id.kind<0||id.kind>2||std::abs(std::int64_t(id.x))>2097152||
               std::abs(std::int64_t(id.z))>2097152||(nested!=0&&nested!=1)||!campaign_save::atEnd(entry)){
                keepDamaged("Miniature resident identity is invalid. Original save kept intact.");
            }else {fractalRestoreOwner=id;fractalRestoreNested=nested!=0;}
            fractalResidentSeen=true;
        }else if(key=="world_threads"){
            if(threadsSeen || !threads::read(entry,worldThreads)){
                keepDamaged("Quest record is invalid or newer. Original save kept intact.");
            }
            threadsSeen=true;
        }else if(key=="reef_field_log"){
            if(gardenSeen||!gardenLog.read(entry))
                keepDamaged("Reef field log is invalid. Original save kept intact.");
            gardenSeen=true;
        }else if(key=="tide_pool_marks"){
            if(tidePoolSeen||!tidePoolLog.read(entry))
                keepDamaged("Tide-pool marks are invalid. Original save kept intact.");
            tidePoolSeen=true;
        }else if(key=="keeper_dispatch"){
            if(dispatchSeen||!dispatchLog.read(entry))
                keepDamaged("Keeper dispatch record is invalid. Original save kept intact.");
            dispatchSeen=true;
        }else if(key=="survey_waypoint"){
            if(waypointSeen||!personalWaypoint.read(entry))
                keepDamaged("Personal waypoint is invalid. Original save kept intact.");
            waypointSeen=true;
        }else if(key=="field_kits"){
            if(kitsSeen||!fieldKits.read(entry)){
                keepDamaged("Field kit record is invalid or newer. Original save kept intact.");
            }
            kitsSeen=true;
        }else if(key=="rifle_modules"){
            if(modulesSeen||!rifleModules.read(entry))
                keepDamaged("Pulse module record is invalid. Original save kept intact.");
            modulesSeen=true;
        }else if(key=="keel_survey"){
            if(keelSeen||!keelSurvey.read(entry))
                keepDamaged("Keel Survey record is invalid. Original save kept intact.");
            keelSeen=true;
        }else if(key=="mode"){
            bool sculpted;
            if(!modeSeen && (entry>>sculpted) && campaign_save::atEnd(entry)){
                modernWorld=sculpted;world.sculptedTerrain=sculpted;
            }else keepDamaged("World terrain mode is invalid. Original save kept intact.");
            modeSeen=true;
        }else if(key=="roll"){
            std::string state;
            double wait;
            std::uint64_t next;
            if(!rollSeen && (entry>>state>>wait) && std::isfinite(wait) && campaign_save::atEnd(entry)){
                const auto parsed=std::from_chars(state.data(),state.data()+state.size(),next);
                if(parsed.ec==std::errc{}&&parsed.ptr==state.data()+state.size()){
                    lootState=next;
                    rollCooldown=std::clamp(wait,0.0,2.0);
                    rollSeen=true;
                    continue;
                }
            }
            keepDamaged("Reward roll state is invalid. Original save kept intact.");
            rollSeen=true;
        }else if(key=="northfollow"){
            Cell home;Vec pos;double heading;
            if(entry>>home.x>>home.y>>home.z>>pos.x>>pos.y>>pos.z>>heading &&
                std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z) && std::isfinite(heading) &&
                std::abs(pos.x)<2048 && std::abs(pos.z)<2048 && pos.y>=0 && pos.y<ForestWorldHeight){
                northHome=home;northFeet=pos;northHeading=std::remainder(heading,2*Pi);
            }
        }else if(key=="pos"){
            Vec pos;double h,p,z;
            if(!positionSeen && (entry>>pos.x>>pos.y>>pos.z>>h>>p>>z) &&
               campaign_save::validPosition(pos) && std::isfinite(h) && std::isfinite(p) &&
               std::isfinite(z) && campaign_save::atEnd(entry)){
                feet=pos;yaw=std::remainder(h,2*Pi);pitch=std::clamp(p,-1.54,1.54);
                zoom=goalZoom=std::clamp(z,0.0,mobility::SurfaceZoom);
                precision=mobility::surfaceDetail(zoom);
            }else{
                keepDamaged("World position could not be restored. Original save kept intact.");
            }
            positionSeen=true;
        }else if(key=="scout1"){
            if(scoutSeen||!campaign_sub::read(entry,scoutSub)){
                keepDamaged("Scout record is invalid. Original save kept intact.");
            }
            scoutSeen=true;
        }else if(key=="seed"){
            std::string spelling;
            std::uint64_t value;
            if(!seedSeen&&(entry>>spelling)&&!spelling.empty()&&spelling.front()!='-'&&campaign_save::atEnd(entry)){
                std::istringstream number(spelling);
                number.imbue(std::locale::classic());
                if(number>>value&&campaign_save::atEnd(number))world.setSeed(value);
                else{keepDamaged("World seed is invalid. Original save kept intact.");}
            }else{keepDamaged("World seed is invalid. Original save kept intact.");}
            seedSeen=true;
        }else if(key=="rigmode"){
            entry>>legacyRig;
        }else if(key=="state"){
            int b,i,w,c,l,n;double t;
            if(!lessonSeen && (entry>>b>>i>>w>>c>>l>>n>>t) && std::isfinite(t) &&
                campaign_save::atEnd(entry)){
                built=b;wired=w&&b;crawled=c;lesson=std::clamp(l,0,7);night=n;playTime=std::max(0.0,t);
            }else keepDamaged("Campaign progress record is invalid. Original save kept intact.");
            lessonSeen=true;
        }else if(key=="solarclock"){
            double value;if(entry>>value && std::isfinite(value))solarClock=solarcycle::wrap(value);
        }else if(key=="delbert"){
            int hp,equipped,optic;double charge;
            if(entry>>hp>>charge>>equipped>>optic && std::isfinite(charge)){
                health=std::clamp(hp,1,100);battery=std::clamp(charge,0.0,expedition::BatteryCapacity);
                armed=equipped!=0;sightOn=optic!=0;
                int model;if(entry>>model && model==PulseRifle)weapon=PulseRifle;
            }
        }else if(key=="riflemods"){
            int mag,damage,automatic;
            if(entry>>mag>>damage>>automatic){
                magazineLevel=std::clamp(mag,0,3);
                damageLevel=std::clamp(damage,0,4);
                autoFireEnabled=automatic!=0;
            }
        }else if(key=="wardrobe1"){
            if(wardrobeSeen || !wardrobe.read(entry)){
                keepDamaged("Invalid or newer wardrobe record. Original save kept intact.");
            }
            wardrobeSeen=true;
        }else if(key=="rifleloaded"){
            int loaded;if(entry>>loaded)rifleLoaded=std::max(0,loaded); // Clamp after reading upgrades and supplies.
        }else if(key=="goblinreputation"){
            auto loaded=goblinReputation;
            bool valid=true;
            for(auto& trust:loaded)if(!(entry>>trust) || trust<0 || trust>100){valid=false;break;}
            if(!reputationSeen && valid && campaign_save::atEnd(entry))goblinReputation=loaded;
            else keepDamaged("Faction reputation is invalid. Original save kept intact.");
            reputationSeen=true;
        }else if(key=="goblin"){
            int index,health,alert,looted,killed=0;
            Vec point;
            if((entry>>index>>point.x>>point.y>>point.z>>health>>alert>>looted) &&
                index>=0 && index<int(guards.size()) && !savedGuards.test(index) &&
                std::abs(point.x)<2048 && std::abs(point.z)<2048 && point.y>0 && point.y<95 &&
                health>=0 && health<=110 && (alert==0 || alert==1) && (looted==0 || looted==1) &&
                (campaign_save::atEnd(entry) || ((entry>>killed) && (killed==0 || killed==1) &&
                                               campaign_save::atEnd(entry)))){
                auto& guard=guards[index];guard.ready=true;guard.feet=point;guard.health=health;
                guard.alert=alert!=0;guard.looted=looted!=0;guard.fallenToWitness=killed!=0 && health==0;
                if(health==0)guard.visualClock=dread::FallDuration;
                savedGuards.set(index);
            }else keepDamaged("A goblin record is invalid. Original save kept intact.");
        }else if(key=="gate"){
            int index,present;Vec anchor{};
            if((entry>>index>>present) && index>=0 && index<int(gates.size()) && !savedGates.test(index) &&
                (present==0 || (present==1 && (entry>>anchor.x>>anchor.y>>anchor.z) &&
                    anchor.y>=1 && anchor.y<world.heightLimit() &&
                    std::abs(anchor.x)<2048 && std::abs(anchor.z)<2048)) && campaign_save::atEnd(entry)){
                if(present)gates[index]=anchor;
                else gates[index].reset();
                savedGates.set(index);
            }else keepDamaged("A portal record is invalid. Original save kept intact.");
        }else if(key=="consumeddeer"){
            int x,z;if(entry>>x>>z && x>=-64 && x<64 && z>=-64 && z<64){
                consumedDeer.insert({x,0,z});forestDeer.erase({x,0,z});
            }
        }else if(key=="witnessvoice"){
            int voice;if(entry>>voice && voice>=0 && voice<=5){rememberedVoice=voice;learnedVoices.set(voice);}
        }else if(key=="witnessvoices"){
            unsigned long bits;if(entry>>bits && bits<64)learnedVoices|=std::bitset<6>(bits);
        }else if(god::legacyMortalityKey(key)){
            // Ignore all historical mortality values, including dead saves and malformed numbers.
            continue;
        }else if(key=="witnessai"){
            double caution,curiosity;
            if(entry>>caution>>curiosity && std::isfinite(caution) && std::isfinite(curiosity)){
                witnessCaution=std::clamp(caution,0.,1.);
                witnessCuriosity=std::clamp(curiosity,0.,1.);
            }
        }else if(key=="missingelves"){
            int set,depth;unsigned long bits;
            // Only one nonessential villager can be lost in each village.
            if(entry>>set>>depth>>bits && set>=0 && set<2 && depth==expedition::Village &&
                (bits==2 || bits==4 || bits==8)){
                auto& encounter=fauna[set][depth];
                if(!encounter)encounter=std::make_unique<expedition::Wildlife>();
                encounter->missingElves=std::bitset<4>(bits);
            }
        }else if(key=="revenantwave"){
            int set,depth,n,running,kills,x,z;double wait;
            if(entry>>set>>depth>>n>>running>>kills>>wait>>x>>z && set>=0 && set<2 &&
                depth>=0 && depth<micro::Count && depth!=expedition::Village){
                auto& encounter=fauna[set][depth];
                if(!encounter)encounter=std::make_unique<expedition::Wildlife>();
                encounter->wave.restore(n,running,kills,wait,x,z,micro::Width,micro::Depth);
            }
        }else if(key=="revenantmob"){
            int set,depth,id;expedition::Creature mob;
            if(entry>>set>>depth>>id>>mob.feet.x>>mob.feet.y>>mob.feet.z>>mob.health>>mob.yaw>>mob.stride>>mob.attack &&
               set>=0 && set<2 && depth>=0 && depth<micro::Count && depth!=expedition::Village &&
               id>=0 && id<expedition::Hostiles && std::isfinite(mob.feet.x) && std::isfinite(mob.feet.y) &&
               std::isfinite(mob.feet.z) && mob.feet.x>=0 && mob.feet.x<micro::Width &&
               mob.feet.y>=0 && mob.feet.y<micro::Height && mob.feet.z>=0 && mob.feet.z<micro::Depth &&
               std::isfinite(mob.health) && mob.health>0 && mob.health<=60 &&
               std::isfinite(mob.yaw) && std::isfinite(mob.stride) && std::isfinite(mob.attack) &&
               mob.attack>=0 && mob.attack<=2){
                auto& encounter=fauna[set][depth];
                if(encounter && encounter->wave.enabled && encounter->wave.active && !encounter->defeated[id]){
                    mob.yaw=std::remainder(mob.yaw,2*Pi);mob.stride=std::remainder(mob.stride,2*Pi);
                    encounter->restoredWaveMobs[id]=mob;
                }
            }
        }else if(key=="fauna"){
            int set,depth;unsigned long bits;
            if(entry>>set>>depth>>bits && set>=0 && set<2 && depth>=0 && depth<micro::Count){
                auto& encounter=fauna[set][depth];
                if(!encounter)encounter=std::make_unique<expedition::Wildlife>();
                encounter->defeated=std::bitset<expedition::Hostiles>(bits);
            }
        }else if(key=="flight"){
            int value;if(entry>>value)flying=value!=0;
        }else if(key=="micro"){
            int room,depth;Vec p;double h,t,z;
            if(!realmSeen && (entry>>room>>depth>>p.x>>p.y>>p.z>>h>>t>>z) && room>=0 && room<2 &&
                depth>=0 && depth<micro::Count && p.x>=0 && p.x<micro::Width &&
                p.y>=0 && p.y<micro::Height && p.z>=0 && p.z<micro::Depth &&
                std::isfinite(h) && std::isfinite(t) && std::isfinite(z) && campaign_save::atEnd(entry)){
                surfaceYaw=yaw;surfacePitch=pitch;
                family=room;level=depth;innerFeet=p;yaw=h;pitch=std::clamp(t,-1.54,1.54);
                innerZoom=innerGoal=std::clamp(z,0.0,mobility::RealmZoom);
                layer(room,depth);
            }else keepDamaged("Realm position is invalid. Original save kept intact.");
            realmSeen=true;
        }else if(key=="rope"){
            int depth;DepthPoint point;
            if(entry>>depth>>point.feet.x>>point.feet.y>>point.feet.z>>point.yaw>>point.pitch>>point.zoom &&
                depth>=0 && depth<micro::Count && point.feet.x>=0 && point.feet.x<micro::Width &&
                point.feet.y>=0 && point.feet.y<micro::Height && point.feet.z>=0 && point.feet.z<micro::Depth &&
                std::isfinite(point.pitch) && std::isfinite(point.yaw) && std::isfinite(point.zoom) &&
                !savedRopes.test(depth) && campaign_save::atEnd(entry)){
                rope[depth]=point;savedRopes.set(depth);
            }else keepDamaged("A realm return point is invalid. Original save kept intact.");
        }else if(key=="tiny"){
            int room,depth,id;Cell cell;
            if(entry>>room>>depth>>cell.x>>cell.y>>cell.z>>id && room>=0 && room<2 && depth>=0 && depth<micro::Count &&
                micro::within(cell) && (terrainEditsAllowed(id) || furniture(id)) && campaign_save::atEnd(entry))
                layer(room,depth).set(cell,id);
            else keepDamaged("A realm block edit is invalid. Original save kept intact.");
        }else if(key=="tinyfine" || key=="tinyarch"){
            int room,depth;
            Edit edit{};
            if(entry>>room>>depth && room>=0 && room<2 && depth>=0 && depth<micro::Count &&
                readTerrainEdit(entry,edit) && edit.level>=(key=="tinyarch"?0:1) && edit.level<=FineDepth)
                layer(room,depth).setDetail(edit.level,edit.position,edit.id,true,edit.surface,
                    edit.architectural || key=="tinyarch");
            else keepDamaged("A fine realm edit is invalid. Original save kept intact.");
        }else if(key=="hotbar"){
            int id;
            if(entry>>id){
                const auto found=std::find(placement.begin(),placement.end(),id);
                if(found!=placement.end())selected=int(found-placement.begin());
            }
        }else if(key=="pickuses"){
            int remaining;
            if(entry>>remaining)pickUses=std::clamp(remaining,1,96);
        }else if(key=="joysticklook"){
            double value;if(entry>>value && std::isfinite(value))joystickSensitivity=std::clamp(value,.35,3.);
        }else if(key=="gyrocontrols"){
            int aim,inspect;double gain,inspectGain;
            if(entry>>aim>>gain>>inspect>>inspectGain && std::isfinite(gain) &&
               std::isfinite(inspectGain)){
                // Preserve the explicit legacy preference. New games default
                // to ADS, but existing users' Off/On choices must survive.
                int invertYaw=0,invertPitch=0;
                if(entry>>invertYaw>>invertPitch){
                    gyroAimMode=std::clamp(aim,0,2);
                    gyroInvertYaw=invertYaw!=0;gyroInvertPitch=invertPitch!=0;
                }else gyroAimMode=aim!=0?1:0;
                gyroInspectEnabled=inspect!=0;
                gyroAimSensitivity=std::clamp(gain,.2,3.);
                gyroInspectSensitivity=std::clamp(inspectGain,.2,3.);
            }
        }else if(key=="dualsense2"){
            int vehicle,roll,touch;double gain,deadzone,touchGain;
            if(entry>>vehicle>>gain>>deadzone>>roll>>touch>>touchGain&&std::isfinite(gain)&&std::isfinite(deadzone)&&std::isfinite(touchGain)){
                gyroVehicleEnabled=vehicle!=0;gyroVehicleSensitivity=std::clamp(gain,.2,3.);
                gyroDeadzone=std::clamp(deadzone,.005,.18);gyroInvertRoll=roll!=0;
                advancedTouchEnabled=touch!=0;touchSensitivity=std::clamp(touchGain,.5,2.);
            }
        }else if(key=="look"){
            double value;
            if(entry>>value && std::isfinite(value))sensitivity=std::clamp(value,0.4,2.6);
        }else if(key=="rig"){
            double speed,field;int turns,test;
            if(entry>>speed>>turns>>field>>test && std::isfinite(speed)){
                generator.rpm=std::clamp(speed,0.0,240.0);generator.turns=std::clamp(turns,1,80);
                generator.field=field==0.32?0.32:field==0?0:0.08;generator.test=test;
            }
        }else if(key=="bag") {
            int id;std::int64_t units;
            if(entry>>id>>units && id>0 && id<ItemLimit && units>=0 &&
                !savedStacks.test(id) && campaign_save::atEnd(entry)){
                bag[id]=campaign_save::inventoryUnits(units);savedStacks.set(id);
            }else keepDamaged("Inventory data is invalid. Original save kept intact.");
        }else if(key=="edit" || key=="arch") {
            Edit edit{};
            if(readTerrainEdit(entry,edit)){
                edit.architectural=edit.architectural || key=="arch";
                world.restoreEdit(edit);
            }else{
                keepDamaged("Terrain edit record is invalid. Original save kept intact.");
            }
        }else if(key=="dev"){
            Cell c,n;int id,closed;
            if(!(entry>>c.x>>c.y>>c.z>>id>>closed>>n.x>>n.y>>n.z)){
                keepDamaged("A construction record is unreadable. Original save kept intact.");
                continue;
            }
            // Retired lesson port is intentionally migrated away in legacy campaigns.
            if(legacyRig && c==Port)continue;
            if(c.x>=-2048 && c.x<=2047 && c.z>=-2048 && c.z<=2047 && c.y>=1 && c.y<world.heightLimit() &&
                mounted(id) && (closed==0 || closed==1) && std::find(Sides.begin(),Sides.end(),n)!=Sides.end()){
                Device placed{id,closed!=0,n};
                int ore;double energy;
                if(entry>>ore>>energy && std::find(materialsList.begin(),materialsList.end(),ore)!=materialsList.end() && std::isfinite(energy)){
                    placed.material=ore;placed.energy=std::clamp(energy,0.0,1000000.0);
                }
                double budget,remaining;
                if(entry>>budget>>remaining && std::isfinite(budget) && std::isfinite(remaining)){
                    if(id==Quarry)placed.cycleEnergy=std::clamp(budget,0.0,1000000.0);

                }
                int reserved=0,doorPart=0,turns=0;
                if(entry>>reserved>>doorPart>>turns && furniture(id)){
                    if(id==Door && doorPart>=0 && doorPart<=2)placed.doorPart=doorPart;
                    if(turns>=0 && turns<4)placed.quarterTurn=turns;
                }
                // In-place reload can already have live devices. Only two records
                // in this file are evidence of a duplicate, not a populated scene.
                if(savedDeviceCells.insert(c).second)devices.insert_or_assign(c,placed);
                else keepDamaged("Two constructions share a saved cell. Original save kept intact.");
            }else keepDamaged("A construction mount is invalid. Original save kept intact.");
        }else if(key=="seen"){
            int x,z;
            if(entry>>x>>z && x>=-64 && x<64 && z>=-64 && z<64)visited.emplace(Cell{x,0,z},true);
        }
    }
    
    // Every parent of a saved nested realm has a recorded return point.
    // If it is missing, allow an escape via the parent entrance without
    // writing invented return data back to the campaign.
    for(int depth=0;depth<level;++depth)if(!savedRopes.test(depth)){
        rope[depth]={micro::Arrival,0,0,0};
        keepDamaged("A realm return point is missing. Original save kept intact.");
    }

    if(keelSurvey.stage()!=keel_survey::Stage::Offer&&(!modernWorld||!worldThreads.tideLogFiled())){
        keelSurvey={};
        keepDamaged("Keel Survey is missing its original crew log. Original save kept intact.");
    }
    if(!modernWorld)scoutSub.reset();
    std::optional<Cell> north;
    for(const auto& [cell,device]:devices)if(device.id==North &&
        (!north || std::tie(cell.x,cell.y,cell.z)<std::tie(north->x,north->y,north->z)))north=cell;
    if(north){
        std::erase_if(devices,[&](const auto& item){return item.second.id==North && item.first!=*north;});
        bag[North]=0;
    }else bag[North]=std::min<std::int64_t>(bag[North],FullBlock);
    // Preserve historical inventory ID numbering, but remove all playable pistols.
    if(bag[PulsePistol]>=FullBlock && bag[PulseRifle]<FullBlock)bag[PulseRifle]=FullBlock;
    bag[PulsePistol]=0;weapon=PulseRifle;
    armed=armed && bag[PulseRifle]>=FullBlock;
    sightOn=armed && weapon==PulseRifle; // ignore old detachable-optic save flag
    rifleLoaded=std::min({rifleLoaded,magazineCapacity(),int(bag[PulseRounds]/FullBlock)});
    rifleReloadRemaining=0;
    if(!complete){
        keepDamaged("Recovered part of an incomplete save. Original kept intact.");
    }
}
void Game::capture(std::filesystem::path p){
    // Standalone replay witnesses must own their actual shadow producer,
    // not accidentally depend on an atlas built by an earlier GL frame.
    // Normal screenshots and normal gameplay do not request this redraw.
    bool archiveSelected=false;
    if(renderer.lastRecordedFrame()){
        if(const char* stage=std::getenv("SCALE_DX_CAPTURE_STAGE");stage&&*stage){
            std::string_view stages=stage;
            if(stages.size()>128)throw std::runtime_error("DX capture stage selector is too long");
            const auto name=p.filename().string();
            while(!stages.empty()){
                const auto comma=stages.find(',');
                const auto match=stages.substr(0,comma);
                if(!match.empty()&&name.find(match)!=std::string::npos)archiveSelected=true;
                if(comma==std::string_view::npos)break;
                stages.remove_prefix(comma+1);
            }
        }
        if(archiveSelected&&renderer.lastRecordedFrame()->requiresCachedCanopy){
            renderer.refreshRecordedCanopy();
            draw(fieldWidth,fieldHeight);renderer.settle();
            if(!renderer.lastRecordedFrame()||renderer.lastRecordedFrame()->requiresCachedCanopy)
                throw std::runtime_error("Independent DX witness could not regenerate the captured shadow producer.");
        }
    }
    renderer.screenshot(p);
    if(const auto* submitted=renderer.lastRecordedFrame()){
        auto sidecar=p;sidecar+=".packet.txt";renderpacket::writeReceipt(*submitted,sidecar);
        if(archiveSelected){
            auto archive=p;archive+=".dxreplay";
            dxreplay::write(dxreplay::fromFrame(*submitted),archive);
            std::cout<<"PASS archived actual scene draw subset: "<<archive.filename().string()
                     <<" (not complete DirectX parity)"<<std::endl;
        }
    }
}

void Game::smoke(std::filesystem::path prefix){
    auto show=[&](const std::string& name){
        for(int i=0;i<15;i++)draw(1280,720);
        capture(prefix.string()+"-"+name+".ppm");
    };
    show("camp");
    paused=true;show("pause");paused=false;
    crafting=true;show("workbench");crafting=false;
    built=true;feet={0.5,29,15.1};yaw=0;pitch=-0.16;
    devices.emplace(Cell{0,29,12},Device{Cable,true,{0,1,0}});
    devices.emplace(Cell{0,29,13},Device{Lamp,true,{0,1,0}});
    refreshGrid();
    for(int i=0;i<120;i++)update(1.0/60,{});
    night=true;show("circuit");night=false;
    const Cell quarryMachine{1,29,11},north{-1,29,12};
    devices.emplace(quarryMachine,Device{Quarry,true,{0,1,0},IronOre});
    devices.emplace(north,Device{North,true,{0,1,0},Quartz});
    devices.emplace(Cell{-1,29,13},Device{Fabricator});
    refreshGrid();
    for(int i=0;i<120;i++)update(1.0/60,{});
    show("workshop");
    machineConsole=quarryMachine;show("quarry-controls");
    machineConsole.reset();
    yaw=std::atan2(north.x+0.5-feet.x,-(north.z+0.5-feet.z));pitch=-0.02;
    show("north");
    yaw=0;pitch=0.21;night=true;show("night-sky");night=false;
    paused=true;settingsPage=2;show("keybinds");settingsPage=0;paused=false;
    feet={55.8,17.0,23.6};yaw=Pi/2;pitch=-0.17;goalZoom=zoom=0.95;precision=1;
    world.stream(floorCell(feet),2);
    show("quarry");
    feet={63.2,17.0,23.6};yaw=Pi/2;pitch=0;goalZoom=zoom=1.10;precision=1;
    world.stream(floorCell(feet),2);
    show("tunnel");
    feet={74.8,17.0,23.8};yaw=Pi/2;pitch=0.22;goalZoom=zoom=3.7;precision=4;
    world.stream(floorCell(feet),2);
    show("tiny");
    // Draw a stable camera position at both player sizes to catch geometry that
    // still incorrectly expands with the selected render level.
    const Cell fixtureCube{27,59,-11};
    world.stream(fixtureCube,2);
    world.apply({0,fixtureCube,Stone});
    const int samples=subdivisions(2);
    for(int y=7;y<=9;y++)for(int z=6;z<=8;z++)world.apply({2,fixtureCube*samples+Cell{0,y,z},Air});
    const auto chip=Cell{26,59,-11}*samples+Cell{1,8,10};
    world.apply({2,chip,Timber});
    const Vec testCamera{24.7,59.55,-10.50};
    const Vec testView={27,59.53,-10.5};
    const Vec delta=testView-testCamera;
    yaw=std::atan2(delta.x,-delta.z);pitch=std::atan2(delta.y,std::hypot(delta.x,delta.z));
    statusTime=0;zoom=goalZoom=0;precision=0;
    feet=testCamera-Vec{0,EyeHeight*body(),0};target.reset();deviceTarget.reset();
    show("edit-grown");
    zoom=goalZoom=1.7;precision=2;feet=testCamera-Vec{0,EyeHeight*body(),0};
    show("edit-shrunk");
    family=0;
    for(int n=0;n<micro::Count;n++){
        level=n;innerZoom=0;innerFeet={24.5,5.03,19.8};yaw=2.68;pitch=-0.14;
        if(level==6){innerFeet={28.5,7.01,21.89};yaw=2.24;pitch=0.06;}
        if(level==expedition::Village){innerFeet={24.5,5.01,17};yaw=Pi-0.55;pitch=0.02;}
        focus();show("hidden-"+std::to_string(n));
    }
    level=expedition::Village;innerFeet={26.9,5.01,12.5};yaw=1.84;pitch=-0.03;
    auto& elf=wildlife(family,level).elves[1];
    elf.feet={28.7,5.01,13.02};elf.yaw=-1.8;
    focus();show("elderbough-elf");
    bag[PulsePistol]=0;bag[PulseRifle]=bag[PowerPack]=FullBlock;
    bag[PulseRounds]=12LL*FullBlock;battery=1000;armed=true;sightOn=true;
    weapon=PulseRifle;show("pulse-rifle");
    show("quartz-sight");
    fire();
    updateExpedition(0.025);
    show("pulse-round");

    armed=sightOn=false;
    for(auto& shot:bolts)shot.age=1;
    innerFeet={24.53,5.004,7.75};innerZoom=innerGoal=mobility::RealmZoom;
    level=micro::Count-1;yaw=Pi/2;pitch=-0.31;
    const int resolution=subdivisions(4);
    const auto grain=floorCell(camera()*resolution);
    for(int i=3;i<=9;i+=2){
        const int id=i%3?Quartz:CopperOre;
        layer(family,level).setDetail(4,grain+Cell{i,-1,i%3-1},id);
    }
    focus();show("smallest-realm");

    family=level=-1;feet={21.52,59.0000001,-13.25};
    zoom=goalZoom=mobility::SurfaceZoom;precision=FineDepth;
    world.stream(floorCell(feet),2);
    world.apply({0,{21,58,-14},Stone});
    const int lattice=subdivisions(FineDepth);
    const auto seed=floorCell(camera()*lattice);
    for(int i=1;i<=6;i++){
        const int id=i%3?IronOre:Quartz;
        world.apply({FineDepth,seed+Cell{i,0,i%3-1},id});
    }
    focus();show("smallest-surface");
    feet={22.5,61.0002,-19.5};yaw=0;pitch=-0.095;precision=0;zoom=goalZoom=0;
    for(int z=-28;z<=-18;z++)for(int x=18;x<=26;x++)world.apply({0,{x,60,z},Stone});
    world.apply({0,{21,61,-24},IronOre});
    world.apply({0,{23,61,-25},Lodestone});
    world.apply({0,{22,61,-22},Quartz});
    world.apply({0,{25,61,-27},CopperOre});
    focus();show("outcrop");
    // Clean frames for the Steam library artwork.
    const auto scene=[&](const std::string& name){
        if(witness.active && level==witness.level && family==witness.family)updateWitnessRig(0);
        const bool large=name=="art-witness" || name=="witness-close" || name=="witness-climb";
        fieldWidth=large?2560:1280;fieldHeight=large?1440:720;target.reset();deviceTarget.reset();gateTarget.reset();
        for(int frame=0;frame<6;frame++){
            if(level<0)drawField();else drawMicro();
            renderer.drawSky();
            renderer.finishHud();
        }
        capture(prefix.string()+"-"+name+".ppm");
    };
    feet={20.00,33.5,-1.5};yaw=std::atan2(-7.5,5.0);pitch=-0.23;
    zoom=goalZoom=0;precision=0;
    world.stream(floorCell(feet),2);night=true;scene("art-surface");
    yaw-=0.15;night=false;scene("art-day");
    family=0;level=expedition::Village;innerZoom=0;
    innerFeet={24.6,5.08,18.0};yaw=Pi-0.48;pitch=0.09;
    scene("art-elderbough");
    innerFeet={26.9,5.02,12.5};yaw=1.84;pitch=0.13;
    scene("art-elf");
    family=level=-1;feet={north.x+0.44,29,north.z+2.48};yaw=0.02;pitch=0.02;
    scene("art-north");
    const auto footing=[&](double x,double z){
        const auto hit=world.ray({x,63,z},{0,-1,0},0,62);
        return Vec{x,hit?63-hit->distance+0.01:30,z};
    };
    feet=footing(17.5,-4);yaw=Pi/2;pitch=0.13;
    night=true;flashlight=true;
    witness={};witness.active=true;witness.family=family;witness.level=level;
    witness.feet=footing(29.5,-4);witness.heading=-Pi/2;
    pitch=std::atan2(witness.feet.y+2.7-camera().y,12.0);
    scene("art-witness");
    feet=footing(23.0,-4);
    pitch=std::atan2(witness.feet.y+3.40-camera().y,6.5);
    witness.observed=true;witness.stareTime=0.65;witness.sight.observe(camera(),0,witness.scale);
    scene("witness-close");
    for(int z=-6;z<=-2;z++)for(int y=29;y<=38;y++)world.apply({0,{31,y,z},Stone});
    witness.feet={30.003,32.0,-4};witness.climbing=witness.crouched=true;witness.heading=Pi/2;
    witness.climbDirection={1,0,0};witness.rig.ready=false;
    pitch=std::atan2(witness.feet.y+1.40-camera().y,7.0);
    scene("witness-climb");

}

void Game::previewRealms(const std::filesystem::path& path){
    readOnly();family=0;innerZoom=innerGoal=0;armed=false;flashlight=false;witness.active=false;
    // Sample two portal approaches and the full route through all realms.
    for(level=0;level<micro::Count;level++){
        innerFeet={24.5,5.01,8.5};yaw=Pi+.23;pitch=.04;target.reset();gateTarget.reset();
        if(layer(family,level).overlaps(innerFeet,innerSize()))throw std::runtime_error("Realm preview spawn obstructed");
        for(int i=0;i<7;i++)draw(960,540);
        capture(path.string()+"-"+std::to_string(level)+".ppm");
        if(level==0){
            innerFeet={24.5,5.01,29.5};yaw=Pi-1.05;pitch=.18;
            for(int i=0;i<7;i++)draw(960,540);
            capture(path.string()+"-canopy.ppm");
        }
        std::cout<<"Rendered hidden realm "<<level<<": "<<micro::details(level).name<<std::endl;
    }
    level=family=-1;
}

void Game::previewModern(const std::filesystem::path& path){
    const auto image=[&](std::string_view name,int width=1280,int height=720){
        for(int i=0;i<25;i++)draw(width,height);
        capture(path.string()+"-"+std::string(name)+".ppm");
    };
    image("start");
    feet={11.8,29.003,2.7};yaw=1.86;pitch=-0.14;
    world.stream(floorCell(feet),2);
    image("reedwatch");
    feet={17.0,30.7,7.1};yaw=-0.37;pitch=-0.24;
    image("reedwatch-roof");
    level=6;family=0;innerFeet={33.5,2.01,16.5};innerZoom=innerGoal=0;
    yaw=2.89;pitch=0.015;flashlight=true;
    image("hold");
    level=family=-1;flashlight=false;
    feet={300.6,50.8,304.7};yaw=0.555;pitch=0.43;
    world.stream(floorCell(feet),3);
    solarClock=solarcycle::CycleSeconds*.5;night=false;image("planet-day",2560,1440);
    solarClock=0;night=true;image("planet-night",2560,1440);
    solarClock=solarcycle::InitialClock;night=false;pitch=-0.37;image("contours");
    feet={-0.8,29.001,3.8};yaw=Pi;pitch=0.22;
    world.stream(floorCell(feet),2);
    witness={};
    witness.active=true;witness.family=family;witness.level=level;
    witness.feet={-1.1,29.001,10.4};witness.heading=Pi;
    witness.observed=true;witness.stareTime=0.78;witness.sight.observe(camera(),0,witness.scale);
    updateWitnessRig(0);
    pitch=std::atan2(witness.feet.y+2.7-camera().y,6.6);
    solarClock=0;night=true;flashlight=true;
    image("witness",1920,1080);
}

void Game::previewNorth(const std::filesystem::path& path){
    const auto seed=world.seed.value();
    double z=44;
    while(z<100 && (!natural::trailLand(0,z,seed)||!natural::trailLand(0,z+4,seed)))z+=2;
    const auto onTrail=[&](double depth){double x=natural::trailX(0,depth,seed);return Vec{x,natural::surfaceHeight(x,depth,seed)+.015,depth};};
    feet=onTrail(z);world.stream(floorCell(feet),2);
    const auto ground=[&](Vec p){if(const auto* r=world.roof(floorCell(p)))p.y=r->height(p.x-std::floor(p.x),p.z-std::floor(p.z))+.015;return p;};
    feet=ground(feet);family=level=-1;witness.active=false;
    std::erase_if(devices,[](const auto& p){return p.second.id==North;});
    const Vec north=ground(onTrail(z+3.3)+Vec{-1.15,0,0});
    const Cell cell=floorCell(north+Vec{0,.15,0});devices[cell]=Device{North};
    gates[0]=ground(onTrail(z+5.6)+Vec{1.6,0,0});gates[1].reset();
    const Vec target=(north+*gates[0])*.5+Vec{0,1.1,0}-camera();
    yaw=std::atan2(target.x,-target.z);pitch=std::atan2(target.y,std::hypot(target.x,target.z));
    auto shot=[&](const char* name){for(int i=0;i<9;i++)draw(1280,720);capture(path.string()+"-"+name+".ppm");};
    solarClock=solarcycle::CycleSeconds*.40;night=false;playTime=2;shot("day");
    playTime=4.89;shot("twitch");
    solarClock=0;night=true;playTime=6;shot("night");
    // The actor must patrol near its own block, not pursue the distant player.
    northHome.reset();northMoving=false;northWalk=northStride=0;
    const Vec before=northOrigin(cell);
    feet=ground(onTrail(z+12));world.stream(floorCell(feet),2);
    double furthest=0;
    for(int i=0;i<160;i++){
        updateNorth(.05);
        furthest=std::max(furthest,std::hypot(northFeet.x-before.x,northFeet.z-before.z));
    }
    if(!northHome || furthest<.20 || furthest>16 || overlapsField(northFeet,1.6,1.46))
        throw std::runtime_error("North failed camp-resident patrol test");
    std::cout<<"North patrolled "<<furthest<<" meters from his block without player following.\n";
    std::cout<<"Rendered North and an anchored portal in a generated world.\n";
}

void Game::previewGoblin(const std::filesystem::path& path){
    if(!modernWorld || !world.seed)throw std::runtime_error("Goblin preview requires a modern world");
    const auto seed=*world.seed;
    readOnly();combatEnabled=false;witness.active=false;family=level=-1;armed=false;
    if(const char* preset=std::getenv("SCALE_GOBLIN_VISUAL_PRESET")){
        if(std::string_view(preset)=="standard")renderer.graphics().preset(1);
        else if(std::string_view(preset)=="high")renderer.graphics().preset(2);
    }
    // The surface faction guards are fortress-cell scale. Populate their
    // real seeded district and choose a physically clear camera at that scale.
    // Never place a full-size fictitious actor on the overworld trail.
    settlement::Territories::install(world,seed,territoryFocus);
    territoryReady=true;territoryBuildStage=20;activeGoblinVillage=0;
    zoom=goalZoom=FineDepth;precision=FineDepth;
    const double cell=settlement::Fortress::cell;
    auto& guard=goblin();world.stream(floorCell(guard.feet),2);
    territoryOrder=settlement::Territories::constructionOrder(guard.feet,seed,territoryFocus);
    guard.yaw=0.;
    solarClock=solarcycle::CycleSeconds*.40;night=false;flashlight=false;
    auto capturePose=[&](const char* label,double range){
        bool found=false;
        for(int i=0;i<16&&!found;++i){
            const double a=i*Pi/8.;
            Vec candidate=guard.feet+Vec{std::sin(a)*range*cell,.35*cell,std::cos(a)*range*cell};
            if(overlapsField(candidate,body()))continue;
            const double drop=sweepField(candidate,body(),1,-2.*cell,PlayerHeight);
            if(drop<=-2.*cell)continue;
            candidate.y+=drop+.015*cell;
            if(overlapsField(candidate,body()))continue;
            const Vec eye=candidate+Vec{0,EyeHeight*body(),0};
            const Vec target=guard.feet+Vec{0,.80*goblinScale(),0}-eye;
            if(world.ray(eye,unit(target),FineDepth,length(target)-.10*cell))continue;
            feet=candidate;yaw=std::atan2(target.x,-target.z);pitch=std::atan2(target.y,std::hypot(target.x,target.z));
            found=true;
        }
        if(!found)throw std::runtime_error("Goblin proof: no clear camera on the real district floor");
        benchmarkGoblinSubmissions=0;
        for(int frame=0;frame<8;frame++)draw(1280,720);
        if(benchmarkGoblinSubmissions<=0)throw std::runtime_error("Goblin proof did not draw an actual guard");
        benchmarkGoblinSubmissions=-1;
        capture(path.string()+"-"+label+".ppm");
    };
    capturePose("idle",4.4);
    flashlight=true;capturePose("close",2.2);flashlight=false;
    guard.visualClock=.5;guard.stride=Pi*.5;guard.visualMotion=1.;
    capturePose("moving",4.4);
    const Vec direction=unit(guard.feet+Vec{0,.9*goblinScale(),0}-camera());
    if(goblinHit(camera(),direction,8.*cell)>=8.*cell || guard.health!=110 || guard.looted)
        throw std::runtime_error("Goblin rendering changed the guard's gameplay state");
    std::cout<<"Articulated goblin rendered in the actual surface world at physical scale; guard hit and chest state intact.\n";
}

void Game::previewWitness(const std::filesystem::path& path){
    const auto seed=world.seed.value();
    double z=44;
    while(z<100 && (!natural::trailLand(0,z,seed) || !natural::trailLand(0,z+4,seed)))z+=2;
    const auto onTrail=[&](double depth){
        const double x=natural::trailX(0,depth,seed);
        return Vec{x,natural::surfaceHeight(x,depth,seed)+.015,depth};
    };
    feet=onTrail(z);
    world.stream(floorCell(feet),2);
    const auto ground=[&](Vec p){
        if(const auto* r=world.roof(floorCell(p)))
            p.y=r->height(p.x-std::floor(p.x),p.z-std::floor(p.z))+.015;
        return p;
    };
    feet=ground(feet);
    witness={};witness.active=true;witness.crouched=true;witness.observed=true;
    witness.family=family;witness.level=level;witness.scale=1;
    witness.feet=ground(onTrail(z+3.1));
    const Vec delta=camera()-witness.feet;
    witness.heading=std::atan2(delta.x,delta.z)+.72;
    witness.sight.observe(camera(),0,witness.scale);
    for(int i=0;i<30;i++)updateWitnessRig(1.0/60);
    const Vec target=witness.feet+Vec{0,1.17,0}-camera();
    yaw=std::atan2(target.x,-target.z);pitch=std::atan2(target.y,std::hypot(target.x,target.z));
    solarClock=solarcycle::CycleSeconds*.40;night=false;flashlight=true;
    for(int i=0;i<15;i++)draw(1280,720);
    capture(path);

    if(const char* proof=std::getenv("SCALE_REALISM_WITNESS_SCALE_PROOF");proof&&std::string_view(proof)=="1"){
        const auto original=witness;const auto originalFeet=feet;
        const auto originalZoom=zoom,originalGoal=goalZoom,originalYaw=yaw,originalPitch=pitch;
        const int originalPrecision=precision;
        const double originalSolar=solarClock;
        for(int tier:{fractal::RevealTier,fractal::RevealTier+2}){
            // Same terrain coordinates, actual scale owner, no actor clone.
            zoom=goalZoom=double(tier);precision=surfaceTier();
            witness=original;witness.uprightTime=4.;witness.crouched=false;
            feet=originalFeet;feet.y-=.0145;
            witness.sight.observe(camera(),0.,witness.scale);
            const auto before=witness.feet;
            moveWitness(1./60);
            if(witness.scale!=original.scale||!witness.macroHostPresence||!witness.active||
               length(witness.feet-before)>.12)
                throw std::runtime_error("Macro Witness did not retain its physical world-scale identity");
            if(!(body()<.02))throw std::runtime_error("Fixture did not enter miniature player tier");
            witness.crouched=false;witness.rig.ready=false;
            for(int i=0;i<120;++i)updateWitnessRig(1./60);
            const auto aim=witness.rig.frame.point(witness.rig.pose.chest)-camera();
            yaw=std::atan2(aim.x,-aim.z);pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
            witnessDread=.82;solarClock=solarcycle::CycleSeconds*.40;
            for(int i=0;i<10;++i)draw(480,270);
            draw(1280,720);renderer.settle();
            auto image=path;image+=(tier==fractal::RevealTier?"-scale-2cm.ppm":"-scale-mm.ppm");
            capture(image);
            std::cout<<"PASS same-world macro Witness at player body scale "<<body()
                     <<", actor scale "<<witness.scale<<" and same coordinate envelope\n";
        }
        feet=originalFeet;zoom=originalZoom;goalZoom=originalGoal;precision=originalPrecision;
        yaw=originalYaw;pitch=originalPitch;solarClock=originalSolar;
        witness=original;witnessDread=witnessStance=0.;lastBodyPose.reset();updateWitnessRig(0.);
    }

    // Exercise the same sight query used during pursuit. The preview runs in
    // a temporary world. Build an opaque screen between the two eye points.
    moveWitness(1./60);
    if(witness.sight.age!=0)throw std::runtime_error("Witness missed the player on the open trail");
    const Vec sighting=witness.sight.position;
    const Vec head=witness.rig.frame.point(witness.rig.pose.neck);
    const Cell mid=floorCell((head+sighting)*.5);
    const int axis=std::abs(head.x-sighting.x)>std::abs(head.z-sighting.z)?0:2;
    for(int y=-2;y<=2;y++)for(int k=-2;k<=2;k++){
        Cell wall=mid;wall.y+=y;wall[2-axis]+=k;
        world.apply({0,wall,Stone});
    }
    feet[2-axis]+=.3;
    moveWitness(1./60);
    if(witness.sight.age<=0 || witness.sight.position!=sighting)
        throw std::runtime_error("Witness tracked the player through cover");
    std::cout<<"Verified pursuit acquires the visible player and retains the last sighting behind cover.\n";
}

void Game::previewGraphics(const std::filesystem::path& path){
    if(const char* proof=std::getenv("SCALE_DUALSENSE_CAPTURE_ONLY");proof&&std::string_view(proof)=="1"){
        readOnly();key(platform::Escape);key(platform::T);key(platform::D);
        if(settingsPage!=4)throw std::runtime_error("DualSense settings page unavailable");
        key(platform::Right);key(platform::Down);key(platform::Right);
        if(!gyroVehicleEnabled||gyroVehicleSensitivity<=.8)throw std::runtime_error("DualSense settings controls failed");
        draw(1280,720);renderer.settle();capture(path.string()+"-dualsense-settings.ppm");
        key(platform::Escape);key(platform::Escape);key(platform::Escape);
        if(paused||settingsPage)throw std::runtime_error("DualSense settings return failed");
        std::cout<<"PASS live DualSense settings UI and actual value changes\n";return;
    }
    // Opt-in native immersion proof: fixed, reproducible cameras and a real
    // generated coastal world, never a player save or synthetic sky mock.
    if(const char* proof=std::getenv("SCALE_TACTILE_CAPTURE_ONLY");
       proof&&std::string_view(proof)=="1"){
        readOnly();
        const auto check=[](bool passed,const char* clue){if(!passed)throw std::runtime_error(clue);};
        const auto aim=[&](Vec at){const Vec delta=at-camera();yaw=std::atan2(delta.x,-delta.z);
            pitch=std::atan2(delta.y,std::hypot(delta.x,delta.z));};
        const auto shot=[&](const char* label){draw(1280,720);renderer.settle();
            capture(path.string()+"-"+label+".ppm");};
        renderer.graphics().preset(3);
        level=family=-1;precision=0;zoom=goalZoom=0;night=false;
        armed=flashlight=crouched=witness.active=false;flying=false;
        solarClock=solarcycle::CycleSeconds*.5;
        std::optional<Vec> meadow,meadowPlant;
        const Vec start{18.7578,29.8214,44}; // existing seeded coastal trail camera
        const Cell fieldTile=parent(floorCell(start),32);
        world.stream(floorCell(start),3);
        Geometry naturalCover;
        grounddetail::emitFloor(naturalCover,world,fieldTile.x,fieldTile.z,*world.seed,
                                grounddetail::Detail::Ultra);
        const Vec tileOrigin{double(fieldTile.x*32),0,double(fieldTile.z*32)};
        double best=18.;
        for(const auto& blade:naturalCover.points){
            const float weight=blade.id-std::floor(blade.id);
            if(weight<.120f||weight>.13f)continue;
            const Vec tip=tileOrigin+Vec{blade.x,blade.y,blade.z};
            const double distance=length(tip-start);
            if(distance>best)continue;
            for(int i=0;i<8;++i){
                const double theta=i*Pi/4.;
                const auto ground=surveyGround(tip+Vec{.70*std::cos(theta),0,.70*std::sin(theta)});
                if(!ground||std::abs(ground->y-tip.y)>.52)continue;
                const Vec stand=*ground+Vec{0,.025,0},eye=stand+Vec{0,EyeHeight,0};
                if(overlapsField(stand,1.)||world.waterAt(eye)||
                   world.ray(eye,unit(tip-eye),FineDepth,length(tip-eye)-.045))continue;
                meadow=stand;meadowPlant=tip;best=distance;break;
            }
        }
        check(meadow.has_value(),"tactile natural meadow missing");
        feet=*meadow;world.stream(floorCell(feet),3);
        aim(*meadowPlant);playTime=12.;
        for(int i=0;i<20;++i)draw(480,270);
        rustleMotion=0.;shot("ground-still");
        rustleMotion=1.;shot("ground-brush");
        rustleMotion=1.;frameSeconds=0;
        for(int tier:{1,2}){precision=tier;zoom=goalZoom=double(tier);
            draw(960,540);renderer.settle();
            capture(path.string()+"-ground-tier-"+std::to_string(tier)+".ppm");}
        precision=0;zoom=goalZoom=0.;
        // Non-persistent fixture blocks in air on the already streamed tile.
        const Cell deck=floorCell(feet)+Cell{0,4,0};
        feet=deck.v()+Vec{.5,.002,.5};
        const Cell hitBlock=deck+Cell{0,1,-3};
        check(world.apply({0,hitBlock,Stone})>0,"fixture stone unavailable");
        bag[IronPick]=FullBlock;
        aim(hitBlock.v()+Vec{.5,.60,.52});
        armed=true;weapon=PulseRifle;bag[PulseRounds]=8*FullBlock;rifleLoaded=8;
        const auto beforeRay=world.revision();const auto ammo=bag[PulseRounds];
        fire();
        check(nextBolt!=0 && bolts[(nextBolt-1)%bolts.size()].impact==pulsefx::Impact::Terrain &&
            bag[PulseRounds]+FullBlock==ammo&&world.revision()==beforeRay,"terrain impact changed actual shot behavior");
        updateExpedition(.094);shot("stone-impact");
        armed=false;
        const auto beforeMining=nextToolChip;
        const auto miningRevision=world.revision();const auto stock=bag[Stone];
        shot("stone-before");
        requestMining(true);
        check(miningStroke.target.has_value()&&world.revision()==miningRevision&&bag[Stone]==stock,
            "progress begins without changing authoritative material");
        const double duration=miningStroke.seconds;
        advanceMining(duration*.20);shot("stone-fracture-early");
        check(miningStroke.stage()==0&&world.revision()==miningRevision,"early crack edited terrain");
        advanceMining(duration*.35);shot("stone-fracture-middle");
        check(miningStroke.stage()==1&&world.revision()==miningRevision,"middle crack edited terrain");
        advanceMining(duration*.35);shot("stone-fracture-late");
        check(miningStroke.stage()==2&&world.revision()==miningRevision,"late crack edited terrain");
        advanceMining(duration*.11);
        check(nextToolChip==beforeMining+1 && world.sample(0,hitBlock).amount==0&&bag[Stone]==stock+FullBlock,
            "actual mining did not record a visual chip and clear exactly one voxel");
        updateExpedition(.09);shot("stone-chips");
        // A replacement must still consume one exact block, then emits
        // a bounded settling puff without any temporary collision shell.
        const Cell support=hitBlock+Cell{0,-1,0};
        check(world.apply({0,support,Stone,{},true})>0,"placement support unavailable");
        const auto miningFeet=feet;const auto miningYaw=yaw,miningPitch=pitch;
        selectMaterial(Stone);constructionMode=true;
        bool snapped=false;
        for(int i=0;i<8&&!snapped;++i){
            const double angle=i*Pi/4.;
            feet=hitBlock.v()+Vec{.5+2.1*std::cos(angle),1.7,.5+2.1*std::sin(angle)};
            aim(support.v()+Vec{.5,1.,.5});focus();
            const auto placing=constructionCell();
            snapped=placing&&*placing==hitBlock&&constructionReady(*placing,Stone);
        }
        check(snapped,"placement proof did not target removed owner");
        const auto beforeBuild=bag[Stone];place(true);constructionMode=false;
        check(bag[Stone]+FullBlock==beforeBuild&&world.sample(0,hitBlock).amount>0,"replacement did not commit exact cost");
        check(toolChips[(nextToolChip-1)%toolChips.size()].settling,"placement cue missing");
        updateExpedition(.07);shot("stone-placement");
        world.apply({0,hitBlock,Air});world.apply({0,support,Air});
        feet=miningFeet;yaw=miningYaw;pitch=miningPitch;focus();
        const auto initialChips=nextToolChip;
        for(int tier=0;tier<=FineDepth;++tier){
            const double scale=mobility::tierSize(tier);
            const int mat=tier%3==0?Stone:tier%3==1?Timber:Steel;
            precision=tier;zoom=goalZoom=double(tier);
            noteToolChips(camera()+viewDirection(yaw,pitch)*scale,{0,0,1},mat);
            const auto& chip=toolChips[(nextToolChip-1)%toolChips.size()];
            check(chip.scale==body()&&chip.age==0 && chip.surface==pulsefx::classifySurface(mat),"chip tier/source mismatch");
        }
        check(nextToolChip-initialChips==FineDepth+1&&toolChips.size()==6,"chip pool unbounded");
        precision=0;zoom=goalZoom=0;
        updateExpedition(.5);
        for(const auto& chip:toolChips)check(chip.age>=pulsefx::ToolLife,"expired chips remain alive");
        const Cell wet=deck+Cell{0,0,-4};
        check(world.apply({0,wet,Water})>0&&world.waterAt(wet.v()+Vec{.5,.5,.5}),"fixture water unavailable");
        aim(wet.v()+Vec{.5,.95,.50});
        armed=true;fireCooldown=0;fire();
        const auto& bolt=bolts[(nextBolt-1)%bolts.size()];
        check(bolt.waterFraction>=0 && bolt.waterFraction<1,"real pulse path did not identify actual water");
        updateExpedition(.115);shot("water-plume");
        armed=false;feet=*meadow;
        const Cell trailTile=parent(floorCell(start),32);
        std::optional<Vec> lanternCamera,lanternPost;
        for(int dz=-1;dz<=1 && !lanternCamera;++dz)for(int dx=-1;dx<=1 && !lanternCamera;++dx)
            for(const Vec post:cachedTrail({trailTile.x+dx,0,trailTile.z+dz})){
                for(int i=0;i<16&&!lanternCamera;++i){
                    const double a=i*Pi/8;
                    const auto ground=surveyGround(post+Vec{3.0*std::cos(a),0,3.0*std::sin(a)});
                    if(!ground)continue;
                    const Vec stand=*ground+Vec{0,.03,0},eye=stand+Vec{0,EyeHeight,0};
                    if(overlapsField(stand,1.)||world.waterAt(eye))continue;
                    const Vec dir=post+Vec{.18,1.75,0}-eye;
                    if(world.ray(eye,unit(dir),FineDepth,length(dir)-.12))continue;
                    lanternCamera=stand;lanternPost=post;
                }
                if(lanternCamera)break;
            }
        check(lanternCamera.has_value(),"clear natural lantern missing");
        feet=*lanternCamera;
        world.stream(floorCell(feet),3);aim(*lanternPost+Vec{0,1.60,0});
        for(int i=0;i<24;++i)draw(480,270);
        playTime=4.;shot("lantern-wind-a");playTime=5.9;shot("lantern-wind-b");
        feet=*meadow;aim(*meadowPlant);rustleMotion=1.;
        for(const int preset:{0,3}){
            renderer.graphics().preset(preset);
            for(int frame=0;frame<12;++frame)draw(480,270);
            std::array<double,24> times{};
            for(double& duration:times){
                const auto before=std::chrono::steady_clock::now();
                playTime+=1./60.;draw(960,540);renderer.settle();
                duration=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count();
            }
            std::sort(times.begin(),times.end());
            std::cout<<"TACTILE preset="<<preset<<" samples="<<times.size()
                <<" 960x540 median="<<times[12]<<"ms p95="<<times[22]<<"ms max="<<times.back()<<"ms"<<std::endl;
        }
        std::cout<<"PASS native tactile: actual shot, mining, water entry, nine chip tiers, pool bound and expiry; read-only fixture"<<std::endl;
        return;
    }
    if(const char* captureOnly=std::getenv("SCALE_IMMERSION_CAPTURE_ONLY");
       captureOnly && std::string_view(captureOnly)=="1"){
        if(!modernWorld||!world.seed||!surveyReady||!worldThreadSites.coast)
            throw std::runtime_error("Immersion capture requires a seeded coastal campaign.");
        readOnly();level=family=-1;precision=0;zoom=goalZoom=0.;
        witness.active=armed=flashlight=crouched=false;flying=true;swimming.reset();
        renderer.graphics().preset(1);
        const Vec shore=worldThreadSites.at(threads::Place::Shore);
        world.stream(floorCell(shore),2);
        std::optional<Vec> dry;
        for(double radius:{4.,6.,8.,12.}){
            for(int i=0;i<16&&!dry;++i){
                const double angle=i*Pi/8.;
                const auto ground=surveyGround(shore+Vec{radius*std::sin(angle),0.,radius*std::cos(angle)});
                if(!ground)continue;
                Vec stand=*ground+Vec{0,1.45,0};
                if(overlapsField(stand,1.))continue;
                const double drop=sweepField(stand,1.,1,-2.0,PlayerHeight);
                if(drop<=-2.+1e-6)continue;
                stand.y+=drop+.004;
                if(overlapsField(stand,1.)||world.waterAt(stand+Vec{0,EyeHeight,0}))continue;
                dry=stand;
            }
            if(dry)break;
        }
        if(!dry)throw std::runtime_error("Immersion capture: no dry coast approach.");
        const auto target=worldThreadSites.at(threads::Place::Sounding);
        const double oceanYaw=std::atan2(target.x-dry->x,dry->z-target.z);
        struct Scene {const char* label;Vec feet;double yaw,pitch;};
        // Land is an explicitly labeled aerial review view over the actual
        // seeded highlands. The coast view uses the collision-checked stand.
        const Scene land{"land-aerial",{190,91,147},std::atan2(139.-190.,147.-99.),.05};
        const Scene coast{"coast",*dry,oceanYaw,.08};
        struct Time {const char* label;double hours;};
        constexpr std::array<Time,5> times{{{"dawn",6.35},{"noon",12.},{"sunset",17.8},{"twilight",18.65},{"night",0.}}};
        const auto shot=[&](std::string_view label,int frames){
            for(int n=0;n<frames;++n)draw(1280,720);
            renderer.settle();
            capture(path.string()+"-"+std::string(label)+".ppm");
        };
        for(const auto& scene:{land,coast}){
            feet=scene.feet;yaw=scene.yaw;pitch=scene.pitch;
            world.stream(floorCell(feet),3);
            if(overlapsField(feet,1.)||world.waterAt(camera()))
                throw std::runtime_error("Immersion capture: camera obstructed.");
            for(std::size_t n=0;n<times.size();++n){
                const auto& time=times[n];
                solarClock=solarcycle::CycleSeconds*time.hours/24.;
                night=solarcycle::at(solarClock).night;playTime=12.5;
                shot(std::string(scene.label)+"-"+time.label,n?4:28);
            }
            solarClock=solarcycle::CycleSeconds*.5;night=false;
            for(int preset:{0,3}){
                renderer.graphics().preset(preset);
                shot(std::string(scene.label)+(preset==0?"-low":"-ultra"),4);
            }
            renderer.graphics().preset(1);
        }
        std::cout<<"PASS immersion camera proof: five solar times, dry coast and highland aerial; low/ultra captures\n";
        return;
    }
    // Hidden-mode integration test. The actual generated world and its real
    // renderer exercise the menu, not a mock UI or a second rendering engine.
    using namespace platform;
    const auto previous=renderer.graphics();
    const auto image=[&](const char* name,int frames){
        for(int i=0;i<frames;++i)draw(960,540);
        capture(path.string()+"-"+name+".ppm");
    };
    if(!modernWorld || !world.seed)throw std::runtime_error("Graphics preview requires a modern world");
    const auto seed=*world.seed;
    double z=44;
    while(z<100 && (!natural::trailLand(0,z,seed) || !natural::trailLand(0,z+12,seed)))z+=2;
    if(z>=100)throw std::runtime_error("Graphics preview: no suitable trail");
    const double x=natural::trailX(0,z,seed);
    world.stream(floorCell({x,30,z}),2);
    feet={x,natural::surfaceHeight(x,z,seed)+.01,z};
    if(const auto* roof=world.roof(floorCell(feet)))feet.y=roof->height(x-std::floor(x),z-std::floor(z))+.01;
    yaw=std::atan2(natural::trailX(0,z+18,seed)-x,-18.0);pitch=-.12;
    solarClock=solarcycle::CycleSeconds*.5;night=false;witness.active=false;
    if(const char* storyProof=std::getenv("SCALE_STORY_CAPTURE_ONLY");
       storyProof&&std::string_view(storyProof)=="1"){
        readOnly();level=family=-1;precision=0;zoom=goalZoom=0.;
        witness.active=armed=flashlight=crouched=false;swimming.reset();flying=true;
        const Vec trail=feet;
        struct Camera {shorestory::Place prop;Vec eye;};
        std::array<std::optional<Camera>,4> best;
        for(int dz=-4;dz<=4;++dz)for(int dx=-4;dx<=4;++dx){
            world.require(dx,dz);
            for(const auto& p:shorestory::places(world,dx,dz,seed)){
                auto& slot=best[std::size_t(p.kind)];
                if(slot&&length(slot->prop.base-trail)<=length(p.base-trail))continue;
                const bool underwater=p.kind==shorestory::Kind::Reef;
                const double reach=underwater?1.8:p.kind==shorestory::Kind::Driftwood?2.35:2.0;
                const auto aim=p.base+Vec{0,p.kind==shorestory::Kind::Waystone?.35:.25,0};
                for(int i=0;i<12;++i){
                    Vec camera=p.base+shorestory::polar(p.angle+Pi*.43+i*Pi/6.)*reach;
                    const double y=shorestory::roofAt(world,camera);
                    if(!std::isfinite(y))continue;
                    camera.y=std::max(p.base.y+(underwater?1.31:1.20),y+.65);
                    if(underwater){
                        const Vec inland=unit(Vec{p.base.x-camera.x,0,p.base.z-camera.z});
                        const double behind=shorestory::roofAt(world,p.base+inland*2.2);
                        if(std::isfinite(behind)&&behind>p.base.y+.14)continue;
                    }
                    if(world.overlaps(camera,.16,1.)||world.waterAt(camera)!=underwater)continue;
                    const auto dir=aim-camera;const double dist=length(dir);
                    if(dist>4.3||world.ray(camera,unit(dir),FineDepth,dist-.16))continue;
                    slot=Camera{p,camera};break;
                }
            }
        }
        constexpr const char* labels[]{"driftwood","boulder","reef","waystone"};
        for(std::size_t i=0;i<best.size();++i){
            if(!best[i])throw std::runtime_error(std::string("No safe natural story camera: ")+labels[i]);
            const auto [prop,eye]=*best[i];
            const auto dir=prop.base+Vec{0,i==3?.35:.25,0}-eye;
            feet=eye-Vec{0,EyeHeight,0};
            yaw=std::atan2(dir.x,-dir.z);pitch=std::atan2(dir.y,std::hypot(dir.x,dir.z));
            world.stream(floorCell(feet),3);
            const auto owner=parent(floorCell(prop.base),32);
            for(int tier:{0,3}){
                renderer.graphics().preset(tier);
                for(int frame=0;frame<22;++frame)draw(480,270);
                for(int frame=0;frame<2;++frame)draw(1280,720);
                renderer.settle();
                const auto tile=chunks.find({owner.x,0,owner.z});
                if(tile==chunks.end() || (tier==3&&!tile->second.shoreStories.vertices))
                    throw std::runtime_error("Natural story prop wasn't uploaded in its owner tile");
                capture(path.string()+"-"+labels[i]+(tier==3?"-ultra.ppm":"-low.ppm"));
            }
            std::cout<<"STORY "<<labels[i]<<" exact seed "<<seed<<" at "<<prop.base.x<<","<<prop.base.y
                <<","<<prop.base.z<<" camera "<<eye.x<<","<<eye.y<<","<<eye.z<<std::endl;
        }
        renderer.graphics()=previous;
        std::cout<<"PASS generated-world coastal dressing: natural dry, submerged, and trail owners, no save writes\n";
        return;
    }
    if(const char* weatherProof=std::getenv("SCALE_WEATHER_CAPTURE_ONLY");
       weatherProof&&std::string_view(weatherProof)=="1"){
        readOnly();level=family=-1;precision=0;zoom=goalZoom=0.;
        witness.active=armed=flashlight=crouched=flying=false;swimming.reset();
        const Vec trail=feet;
        const double trailYaw=yaw;
        const auto station=worldThreadSites.at(threads::Place::Shore);
        world.stream(floorCell(station),3);
        std::optional<Vec> coast;
        for(double r:{4.,6.,8.,12.})for(int n=0;n<16&&!coast;++n){
            const double angle=n*Pi/8.;
            if(const auto ground=surveyGround(station+Vec{r*std::sin(angle),0,r*std::cos(angle)})){
                Vec point=*ground+Vec{0,1.45,0};
                if(overlapsField(point,1.))continue;
                const double drop=sweepField(point,1.,1,-2.,PlayerHeight);
                if(drop<=-2.+1e-6)continue;
                point.y+=drop+.004;
                if(!overlapsField(point,1.)&&!world.waterAt(point+Vec{0,EyeHeight,0}))coast=point;
            }
        }
        if(!coast)throw std::runtime_error("Weather witness: no unobstructed coastal camera.");
        const auto sea=worldThreadSites.at(threads::Place::Sounding);
        const double coastYaw=std::atan2(sea.x-coast->x,coast->z-sea.z);
        world.stream(floorCell(trail),3);
        constexpr double shaftHour=7.12;
        const auto lowSun=solarcycle::at(solarcycle::CycleSeconds*shaftHour/24.).sun;
        const double sunYaw=std::atan2(lowSun.x,-lowSun.z);
        struct WeatherShot{const char* label;Vec place;double heading,pitch,hour,time;};
        const auto strongest=[&](bool overcast){
            double best=overcast?-1.:2.,time=0.;
            for(int i=0;i<120;++i){
                const auto weather=fieldweather::at(seed,i*10.);
                const double score=overcast?.72*weather.overcast+.28*weather.moisture:weather.overcast;
                if((overcast&&score>best)||(!overcast&&score<best)){best=score;time=i*10.;}
            }
            return time;
        };
        const auto damp=strongest(true),clear=strongest(false);
        const std::array shots{
            WeatherShot{"coastal-mist",*coast,coastYaw,-.027,6.75,damp},
            WeatherShot{"forest-shafts",trail,sunYaw,.10,shaftHour,std::lerp(clear,damp,.14)},
            WeatherShot{"dawn",trail,trailYaw,.045,6.42,damp},
            WeatherShot{"night",trail,trailYaw,.050,0.,damp},
            WeatherShot{"front-clear",trail,trailYaw,.19,12.,clear},
            WeatherShot{"front-overcast",trail,trailYaw,.19,12.,damp}
        };
        // Reflection witness uses the already validated physical shoreline
        // camera, looking along both banks rather than out into empty ocean.
        // A smaller drawable retains real Ultra MSAA on the WARP lab budget.
        if(const char* reflections=std::getenv("SCALE_DX_REFLECTION_PROOF");
           reflections&&std::string_view(reflections)=="1"){
            feet=*coast;world.stream(floorCell(feet),3);
            solarClock=solarcycle::CycleSeconds*7.35/24.;
            night=false;playTime=clear;neutralWeatherProof=false;
            renderer.graphics().preset(3);
            for(const auto& [offset,label]:std::array<std::pair<double,const char*>,2>{{
                {-.92,"reflect-west"},{.92,"reflect-east"}}}){
                yaw=coastYaw+offset;pitch=-.16;
                for(int i=0;i<18;++i)draw(480,270);
                draw(960,540);
                renderer.refreshRecordedCanopy();draw(960,540);renderer.settle();
                if(renderer.postprocessingUnavailable()||renderer.renderScaleLimitedByDriver()||
                    renderer.internalRenderWidth()!=1920||renderer.internalRenderHeight()!=1080||
                    !renderer.lastRecordedFrame())
                    throw std::runtime_error("Reflection witness: exact Ultra scene target unavailable.");
                capture(path.string()+"-"+label+".ppm");
            }
            // A third witness uses the actual validated garden and a swimmer's
            // unobstructed physical approach, not a synthetic light fixture.
            bool foundGarden=false;
            for(int id=0;id<lantern_gardens::Count&&!foundGarden;++id)if(gardenSites[id]){
                world.stream(floorCell(*gardenSites[id]),1);
                if(const auto colony=submergedGarden(id)){
                    swimming.active=true;grounded=false;
                    for(Vec offset:{Vec{0,.31,2.1},Vec{0,.31,-2.1},Vec{2.1,.31,0},Vec{-2.1,.31,0}}){
                        feet=*colony+offset;
                        const Vec aim=*colony+GardenCenter-camera();
                        yaw=std::atan2(aim.x,-aim.z);pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
                        if(overlapsField(feet,body())||aimedGarden()!=id)continue;
                        for(int i=0;i<18;++i)draw(480,270);
                        draw(960,540);renderer.refreshRecordedCanopy();draw(960,540);renderer.settle();
                        if(!gardenStems[id].vertices||!gardenLights[id].vertices||!world.waterAt(camera()))
                            throw std::runtime_error("Garden reflection witness: real luminous geometry missing.");
                        capture(path.string()+"-garden-bounce.ppm");
                        foundGarden=true;break;
                    }
                }
            }
            if(!foundGarden)throw std::runtime_error("Garden bounce witness: no real underwater approach.");
            renderer.graphics()=previous;
            std::cout<<"PASS actual shoreline reflection witnesses and underwater luminous garden, Ultra 1920x1080 scene / 960x540 native HUD\n";
            return;
        }
        // Separate native replay witness gate. The full 36-image weather
        // regression below remains mandatory when this diagnostic is absent.
        if(const char* replayProof=std::getenv("SCALE_DX_WEATHER_REPLAY_ONLY");
           replayProof&&std::string_view(replayProof)=="1"){
            auto replayShots=std::vector<WeatherShot>(shots.begin(),shots.end());
            if(const char* extra=std::getenv("SCALE_REALISM_SKY_REPLAY");extra&&std::string_view(extra)=="1")
                replayShots.push_back({"sunset",trail,trailYaw,.10,17.75,damp});
            for(const auto& scene:replayShots){
                const std::string_view label=scene.label;
                if(label!="coastal-mist"&&label!="forest-shafts"&&label!="night"&&label!="front-clear"&&label!="sunset")continue;
                feet=scene.place;yaw=scene.heading;pitch=scene.pitch;
                world.stream(floorCell(feet),3);
                solarClock=solarcycle::CycleSeconds*scene.hour/24.;
                night=solarcycle::at(solarClock).night;playTime=scene.time;neutralWeatherProof=false;
                const bool ultra=label=="front-clear";
                renderer.graphics().preset(ultra?3:2);
                for(int j=0;j<18;++j)draw(640,360);
                const int width=ultra?1920:1280,height=ultra?1080:720;
                draw(width,height);
                renderer.refreshRecordedCanopy(); // standalone archive owns its actual casters
                draw(width,height);
                renderer.settle();
                if(!renderer.lastRecordedFrame())throw std::runtime_error("DX weather witness requires actual packet capture.");
                const int expected=renderer.graphics().resolution;
                if(renderer.postprocessingUnavailable()||renderer.renderScaleLimitedByDriver()||
                   renderer.internalRenderWidth()!=width*expected/100||renderer.internalRenderHeight()!=height*expected/100)
                    throw std::runtime_error("DX weather witness: real scene allocation failed.");
                capture(path.string()+"-"+scene.label+(ultra?"-ultra-4k.ppm":"-high-live.ppm"));
                std::cout<<"DX WEATHER "<<scene.label<<" real scene "<<renderer.internalRenderWidth()<<"x"<<renderer.internalRenderHeight()
                         <<" -> "<<width<<"x"<<height<<std::endl;
            }
            renderer.graphics()=previous;
            std::cout<<"PASS DX weather replay witnesses: coast, land, night and native 4K scene allocation\n";
            return;
        }
        for(const auto& scene:shots){
            feet=scene.place;yaw=scene.heading;pitch=scene.pitch;
            world.stream(floorCell(feet),3);
            solarClock=solarcycle::CycleSeconds*scene.hour/24.;
            night=solarcycle::at(solarClock).night;playTime=scene.time;
            const auto climate=fieldweather::at(seed,playTime);
            for(const auto& [preset,label]:std::array<std::pair<int,const char*>,3>{{{0,"low"},{2,"high"},{3,"ultra"}}}){
                renderer.graphics().preset(preset);
                neutralWeatherProof=true;
                for(int i=0;i<18;++i)draw(640,360);
                for(int i=0;i<2;++i)draw(1280,720);
                renderer.settle();capture(path.string()+"-"+scene.label+"-"+label+"-base.ppm");
                neutralWeatherProof=false;
                for(int i=0;i<2;++i)draw(1280,720);
                renderer.settle();
                const int percent=renderer.graphics().resolution;
                if(renderer.renderScaleLimitedByDriver()||renderer.postprocessingUnavailable()||
                   renderer.internalRenderWidth()!=1280*percent/100||
                   renderer.internalRenderHeight()!=720*percent/100)
                    throw std::runtime_error("Weather witness: native render target cannot satisfy graphics preset.");
                capture(path.string()+"-"+scene.label+"-"+label+"-live.ppm");
            }
            std::cout<<"WEATHER "<<scene.label<<" at "<<feet.x<<","<<feet.y<<","<<feet.z
                     <<" clock "<<playTime<<" overcast "<<climate.overcast
                     <<" wind "<<climate.wind<<std::endl;
        }
        renderer.graphics()=previous;
        std::cout<<"PASS seeded weather capture matrix: six native camera/time cases, Low/High/Ultra with matched controls\n";
        return;
    }
    if(const char* artProof=std::getenv("SCALE_ART_CAPTURE_ONLY");
       artProof && std::string_view(artProof)=="1"){
        readOnly();level=family=-1;precision=0;zoom=goalZoom=0.;
        witness.active=armed=flashlight=crouched=false;swimming.reset();flying=false;
        struct Scene{const char* label;Vec point;double yaw,pitch,hours;bool aerial;};
        const Vec trail=feet;
        const Scene pathScene{"trail",trail,yaw,pitch,12.,false};
        const Cell tile=parent(floorCell(trail),32);
        world.stream(floorCell(trail),3);
        const auto stand=[&](Vec p)->std::optional<Vec>{
            auto at=surveyGround(p);
            if(!at)return {};
            Vec foot=*at+Vec{0,.025,0};
            if(overlapsField(foot,1.,PlayerHeight)||world.waterAt(foot+Vec{0,EyeHeight,0}))return {};
            return foot;
        };
        const auto sceneAt=[&](const char* label,Vec foot,Vec aim,double hours,bool aerial){
            const Vec d=aim-(foot+Vec{0,EyeHeight,0});
            return Scene{label,foot,std::atan2(d.x,-d.z),std::atan2(d.y,std::hypot(d.x,d.z)),hours,aerial};
        };
        std::vector<Vec> posts;
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx)
            for(Vec p:cachedTrail({tile.x+dx,0,tile.z+dz}))if(length(p-trail)<45.)posts.push_back(p);
        std::sort(posts.begin(),posts.end(),[&](Vec a,Vec b){return length(a-trail)<length(b-trail);});
        std::optional<Scene> lanternScene;
        for(Vec post:posts){
            for(double radius:{3.4,4.4,5.4}){
                for(int i=0;i<16&&!lanternScene;++i){
                    const double angle=(i+4)*Pi/8.;
                    auto foot=stand(post+Vec{radius*std::cos(angle),0,radius*std::sin(angle)});
                    if(!foot)continue;
                    const Vec aim=post+Vec{trailHand(post)*.19,1.28,0},d=aim-(*foot+Vec{0,EyeHeight,0});
                    if(world.ray(*foot+Vec{0,EyeHeight,0},unit(d),FineDepth,length(d)-.10))continue;
                    lanternScene=sceneAt("lantern",*foot,aim,19.4,false);
                }
                if(lanternScene)break;
            }
            if(lanternScene)break;
        }
        auto treeList=natural::treesNearTile(tile.x,tile.z,seed);
        std::sort(treeList.begin(),treeList.end(),[&](const auto& a,const auto& b){
            return std::hypot(a.x+.5-trail.x,a.z+.5-trail.z)<std::hypot(b.x+.5-trail.x,b.z+.5-trail.z);
        });
        std::optional<Scene> roots,canopy;
        for(const auto& tree:treeList){
            if(tree.village)continue;
            const Vec center{tree.x+.5,double(tree.base),tree.z+.5};
            if(std::hypot(center.x-trail.x,center.z-trail.z)>47.)continue;
            std::optional<Scene> rootCandidate,crownCandidate;
            for(int i=0;i<24&&!rootCandidate;++i){
                const double a=i*Pi/12.,radius=std::max(4.6,tree.stemRadius+4.1);
                const auto foot=stand(center+Vec{radius*std::cos(a),0,radius*std::sin(a)});
                if(!foot)continue;
                const Vec aim=center+Vec{0,1.7,0},d=aim-(*foot+Vec{0,EyeHeight,0});
                const auto hit=world.ray(*foot+Vec{0,EyeHeight,0},unit(d),FineDepth,length(d));
                if(!hit||hit->id!=Timber||hit->distance<1.4)continue;
                rootCandidate=sceneAt("roots",*foot,aim,12.,false);
            }
            if(!rootCandidate)continue;
            for(int i=0;i<24&&!crownCandidate;++i){
                const double a=i*Pi/12.,radius=tree.radius+13.;
                Vec foot=center+Vec{radius*std::cos(a),tree.height*.70,radius*std::sin(a)};
                if(overlapsField(foot,1.,PlayerHeight)||world.waterAt(foot+Vec{0,EyeHeight,0}))continue;
                const Vec aim=center+Vec{0,tree.height*.77,0},d=aim-(foot+Vec{0,EyeHeight,0});
                const auto hit=world.ray(foot+Vec{0,EyeHeight,0},unit(d),FineDepth,length(d));
                if(!hit||hit->id!=Leaves||hit->distance<4.)continue;
                crownCandidate=sceneAt("canopy",foot,aim,12.,true);
            }
            if(crownCandidate){roots=rootCandidate;canopy=crownCandidate;break;}
        }
        if(!lanternScene||!roots||!canopy)throw std::runtime_error("Art proof: no clear seeded post or tree camera");
        for(const auto& scene:{pathScene,*lanternScene,*roots,*canopy}){
            feet=scene.point;yaw=scene.yaw;pitch=scene.pitch;flying=scene.aerial;
            world.stream(floorCell(feet),3);
            solarClock=solarcycle::CycleSeconds*scene.hours/24.;
            night=solarcycle::at(solarClock).night;playTime=12.5;
            renderer.graphics().preset(1);
            // Mesh streaming does not need a full native framebuffer.
            for(int i=0;i<18;++i)draw(480,270);
            for(const auto& [preset,name]:std::array<std::pair<int,const char*>,3>{{{0,"low"},{2,"high"},{3,"ultra"}}}){
                renderer.graphics().preset(preset);
                // Warm the shared incremental tile budget at a smaller
                // framebuffer, then capture the exact native drawable.
                for(int i=0;i<18;++i)draw(320,180);
                for(int i=0;i<2;++i)draw(1280,720);
                renderer.settle();
                capture(path.string()+"-"+scene.label+"-"+name+".ppm");
                std::cout<<"ART FRAME "<<scene.label<<"/"<<name<<" native 1280x720"<<std::endl;
            }
            std::cout<<"ART "<<scene.label<<": "<<feet.x<<","<<feet.y<<","<<feet.z<<" / solar "<<scene.hours<<"\n";
        }
        renderer.graphics()=previous;
        std::cout<<"PASS actual generated-world art matrix: trail, lantern, roots, canopy; three presets\n";
        return;
    }
    if(const char* floorProof=std::getenv("SCALE_FOREST_FLOOR_CAPTURE_ONLY");
       floorProof && std::string_view(floorProof)=="1"){
        readOnly();
        // Position and exposure are constant across all three native captures.
        // Look toward the edge of the existing trail, not a planted showcase.
        yaw+=.77;pitch=-.19;
        std::size_t previousVertices=0;
        constexpr std::array<std::pair<int,const char*>,3> settings{{{1,"sparse"},{2,"high"},{3,"ultra"}}};
        for(const auto& [distance,name]:settings){
            renderer.graphics()=previous;
            renderer.graphics().foliage=distance==1?2:3;
            renderer.graphics().distance=distance==1?2:distance;
            for(int n=0;n<18;++n)draw(960,540);
            std::size_t vertices=0;
            const auto tier=grounddetail::detail(renderer.graphics());
            for(const auto& [tile,mesh]:chunks){
                const double nx=std::max({0.,tile.x*32.-camera().x,camera().x-(tile.x+1)*32.});
                const double nz=std::max({0.,tile.z*32.-camera().z,camera().z-(tile.z+1)*32.});
                if(nx*nx+nz*nz<=33.*33. && mesh.groundCoverTier==int(tier))vertices+=mesh.groundCover.vertices;
            }
            if(vertices<=previousVertices)throw std::runtime_error(std::string("Missing native forest floor tier ")+name);
            previousVertices=vertices;
            renderer.settle();
            capture(path.string()+"-floor-"+name+".ppm");
            // Same terrain and exposure, but look down far enough to show
            // mineral relief and path wear rather than specks at the horizon.
            const double priorPitch=pitch;
            pitch=-.61;
            renderer.graphics().detail=distance==1?1:3;
            for(int i=0;i<3;++i)draw(1280,720);
            renderer.settle();
            capture(path.string()+"-ground-close-"+name+".ppm");
            pitch=priorPitch;
            std::cout<<"FOREST FLOOR "<<name<<": "<<vertices<<" buffered ground vertices within 33 m of tile bounds\n";
        }
        renderer.graphics()=previous;
        std::cout<<"PASS native forest floor tier switches at one shared rebuild per frame\n";
        return;
    }
    if(const char* presetProof=std::getenv("SCALE_PRESET_CAPTURE_ONLY");
       presetProof && std::string_view(presetProof)=="1"){
        readOnly();
        constexpr int width=1920,height=1080;
        renderer.graphics().preset(1);
        for(int i=0;i<12;++i)draw(width,height);
        key(platform::Escape);key(T);key(G);
        if(!paused||settingsPage!=3)throw std::runtime_error("Preset proof could not open Graphics");
        for(const auto& [preset,name]:std::array<std::pair<int,const char*>,3>{{{0,"low"},{2,"high"},{3,"ultra"}}}){
            key(One+preset);
            draw(width,height);renderer.settle();
            const int percent=graphicsbackend::PresetRenderPercents[std::size_t(preset)];
            if(renderer.graphics().resolution!=percent||renderer.graphics().matchingPreset()!=preset||
               renderer.postprocessingUnavailable()||
               renderer.renderScaleLimitedByDriver()||renderer.internalRenderWidth()!=width*percent/100||
               renderer.internalRenderHeight()!=height*percent/100)
                throw std::runtime_error(std::string("Preset did not allocate requested scene: ")+name);
            capture(path.string()+"-"+name+".ppm");
            std::cout<<"PRESET "<<name<<": "<<renderer.internalRenderWidth()<<"x"<<
                renderer.internalRenderHeight()<<" -> "<<renderer.width()<<"x"<<renderer.height()<<
                ", "<<renderer.activeSamples()<<" samples\n";
        }
        graphicsRow=0;key(Left);
        draw(width,height);
        if(renderer.graphics().resolution!=190||renderer.graphics().matchingPreset()!=-1||renderer.internalRenderWidth()!=3648||
           renderer.internalRenderHeight()!=2052)throw std::runtime_error("Manual supersampling override failed");
        renderer.settle();capture(path.string()+"-custom.ppm");
        renderer.graphics()=previous;
        std::cout<<"PASS actual 1080p preset allocations and manual render-scale override\n";
        return;
    }
    renderer.graphics().preset(1);image("trail-day",18);
    // Real view-model integration, including a fresh rifle with no crafted sight.
    armed=false;weapon=PulseRifle;bag[PulseRifle]=FullBlock;bag[QuartzSight]=0;sightOn=false;
    if(visibleRecipe(19))throw std::runtime_error("Retired optic recipe is still visible");
    key(X);if(!armed || weapon!=PulseRifle || !sightOn)throw std::runtime_error("Starter rifle lacks permanent optic");
    key(Z);if(!sightOn)throw std::runtime_error("Integrated optic can be removed");
    // Rendering is independent even of the legacy attachment flag.
    sightOn=false;aiming=false;sightBlend=0;image("rifle-day",2);aiming=true;sightBlend=1;image("rifle-aim",2);
    aiming=false;sightBlend=0;armed=false;
    renderer.graphics().preset(3);image("trail-ultra",3);
    solarClock=0;night=true;image("trail-night",3);
    armed=true;image("rifle-night",2);armed=false;
    // Exercise the real menu, including keyboard presets, mouse row selection,
    // navigation and returning to the parent settings page.
    key(platform::Escape);key(T);key(G);
    if(!paused || settingsPage!=3)throw std::runtime_error("Graphics tab failed to open");
    key(One);if(renderer.graphics().resolution!=70 || renderer.graphics().matchingPreset()!=0)
        throw std::runtime_error("Low preset did not apply and match");
    graphicsRow=0;key(Right);if(renderer.graphics().resolution!=80 || renderer.graphics().matchingPreset()!=-1)
        throw std::runtime_error("Resolution override did not clear preset match");
    const auto menu=graphicsui::frame(960,540);
    const auto bloomRow=graphicsui::row(menu,graphicsui::position(2));
    settingsClick(bloomRow.x+bloomRow.w-12*menu.s,
                  bloomRow.y+bloomRow.h*.5f,960,540);
    if(graphicsRow!=2 || renderer.graphics().bloom!=1)throw std::runtime_error("Graphics mouse adjustment failed");
    key(Five);if(renderer.graphics().matchingPreset()!=4)
        throw std::runtime_error("Pace 120 preset did not match");
    graphicsRow=8;key(Right);if(renderer.graphics().matchingPreset()!=-1)
        throw std::runtime_error("Pace 120 must clear after a VSync override");
    key(Four);if(renderer.graphics().matchingPreset()!=3)
        throw std::runtime_error("Ultra preset did not match");
    image("graphics-menu",2);
    key(platform::Escape);if(settingsPage!=1)throw std::runtime_error("Graphics back navigation failed");
    const float settingsScale=menuui::scale(960,540),settingsRight=(960+596*settingsScale)*.5f;
    const auto joystick=menuui::settingsHomeRow(1,960,540);
    const double oldSensitivity=joystickSensitivity;
    settingsClick(joystick.x+22*settingsScale,joystick.y+joystick.h*.5f,960,540);
    if(settingsRow!=1||joystickSensitivity!=oldSensitivity)
        throw std::runtime_error("Settings label did not just focus its row");
    settingsRow=0;
    settingsClick(settingsRight-31*settingsScale,joystick.y+joystick.h*.5f,960,540);
    if(settingsRow!=1||std::abs(joystickSensitivity-oldSensitivity-.1)>1e-8)
        throw std::runtime_error("Visible right Settings arrow did not adjust an unfocused row");
    joystickSensitivity=oldSensitivity;
    const auto cat=menuui::settingsHomeRow(11,960,540);
    settingsClick(cat.x+100*settingsScale,cat.y+cat.h*.5f,960,540);
    if(settingsPage!=1)throw std::runtime_error("Kitten meow click navigated away from Settings");
    image("tuxedo-kitten-settings",2);
    key(platform::Escape);key(platform::Escape);if(settingsPage || paused)throw std::runtime_error("Graphics menu did not close");
    // Extra terrain regression views at the default procedural seed. This
    // exercises the actual high-altitude mesh, shadow pass and grounded trail.
    if(seed==62108432){
        renderer.graphics().preset(1);
        solarClock=solarcycle::CycleSeconds*.5;night=false;witness.active=false;
        const double highZ=76,highX=natural::trailX(1,highZ,seed);
        feet={highX,natural::surfaceHeight(highX,highZ,seed)+.02,highZ};
        world.stream(floorCell(feet),3);
        if(const auto* roof=world.roof(floorCell(feet)))
            feet.y=roof->height(highX-std::floor(highX),highZ-std::floor(highZ))+.02;
        yaw=std::atan2(natural::trailX(1,highZ+18,seed)-highX,-18.0);pitch=.09;
        image("highland-trail",25);
        feet={190,91,147};yaw=std::atan2(139.0-feet.x,feet.z-99.0);pitch=-.48;
        world.stream(floorCell(feet),3);image("highland-aerial",25);
    }
    renderer.graphics()=previous;
    std::cout<<"PASS: generated trail, high quality day/night rendering and actual graphics menu controls\n";
}

void Game::verifyWorldThreads(const std::filesystem::path& data,const std::filesystem::path& output){
    const auto require=[](bool okay,const char* why){
        if(!okay)throw std::runtime_error(std::string("World threads: ")+why);
    };
    require(surveyReady&&worldThreadSites.coast,"default world has a room for every thread");
    openSurvey();const auto overview=surveyChart();
    touchGesture(1,.15f,-.08f);
    require(surveyMapScale==survey_nav::Scale::Area&&std::abs(surveyChart().centerX-overview.centerX)>.1,
        "touchpad pinch and pan did not update the real Keeper Map");
    require(touchTab(1)&&surveyPage==SurveyPage::Journal,"touchpad flick did not switch field tabs");
    surveyMapScale=survey_nav::Scale::Overview;surveyPan={};map=false;setSurveyPage(SurveyPage::Map);

    using namespace platform;
    const auto travel=[&](threads::Place site,int tier=0,bool water=false){
        feet=worldThreadSites.at(site);precision=tier;zoom=goalZoom=double(tier);
        level=-1;flying=false;grounded=!water;swimming.active=water;
        world.stream(floorCell(feet),1);
        require(world.waterAt(camera())==water,"survey contact agrees with authoritative water");
        const Vec saved=feet;
        updateWorldThreads(.2);
        require(length(feet-saved)<1e-8,"no teleport while recording a survey");
    };
    require(wantsCapture(),"default field is free to move");
    travel(threads::Place::Camp);
    {
        // A success receipt can be pending in a full wallet. Gear access
        // depends on completion, not whether the payout already fit.
        const auto previous=progression;
        const auto threadsBefore=worldThreads;
        const auto kitsBefore=fieldKits;
        worldThreads.stage[2]=threads::stories[2].count;
        require(progression.earn(lifebloom::Progression::MaxCredits),"fill test wallet");
        fieldKitRow=0;
        buyFieldKit();
        require(fieldKits.installed(fieldkit::Kit::Trail),"completed route unlocks workshop before payout");
        require(progression.balance()==lifebloom::Progression::MaxCredits-18,"kit frees room");
        updateWorldThreads(.2);
        require(worldThreads.claimed(2)&&progression.balance()==lifebloom::Progression::MaxCredits,
            "pending payout fits after installing the kit");
        progression=previous;worldThreads=threadsBefore;fieldKits=kitsBefore;fieldKitNotice.clear();
    }
    constexpr int layoutWidth=1280,layoutHeight=720;
    const auto click=[&](menuui::Rect box){
        settingsClick(box.x+box.w*.5f,box.y+box.h*.5f,layoutWidth,layoutHeight);
    };
    key(M);key(Enter);
    require(map&&waypointPicking&&!personalWaypoint.point,"controller confirm opens waypoint cursor");
    key(Right);key(Up);
    key(platform::Escape);
    require(map&&!waypointPicking&&!personalWaypoint.point,"cancel does not leave a waypoint");
    const auto compass=field_ui::panel(SurveyPage::Map,layoutWidth,layoutHeight);
    const auto plot=compass.chart(true);
    click(compass.waypointButton(0));
    require(waypointPicking,"mouse invokes the same waypoint cursor");
    const auto expected=surveyChart().groundAt(.75,.25);
    settingsClick(plot.x+plot.w*.75f,plot.y+plot.h*.25f,layoutWidth,layoutHeight);
    require(!map&&!waypointPicking&&personalWaypoint.point&&expected&&
        length(*personalWaypoint.point-*expected)<.001&&worldThreads.tracking==-1,
        "map click pins real coordinates and leaves the quest selection alone");
    key(M);key(Down);key(Enter);
    require(map&&!personalWaypoint.point,"controller map action clears only the waypoint");
    key(Left);
    require(map&&surveyPage==SurveyPage::Map,"left at first tab stays on the Map");
    const auto unseen=surveyLandmarks();
    require(std::none_of(unseen.begin(),unseen.end(),[](const auto& l){return l.name=="Echo Wreck";}),
        "opening the chart does not spoil undiscovered wreck location");
    // Exercise the ordinary visited data, then inspect the land and water
    // colors drawn by the real map. Only the fixture supplies exploration.
    const auto preChart=visited;
    const auto waterTile=survey_atlas::key(parent(floorCell(worldThreadSites.at(threads::Place::Sounding)),32));
    const auto campTile=survey_atlas::key(parent(floorCell(feet),32));
    visited.clear();visited.emplace(waterTile,true);visited.emplace(campTile,true);
    const auto terrainBefore=world.revision();
    draw(1280,720);
    require(surveyAtlas.size()==2&&world.revision()==terrainBefore,
        "chart only samples visited tiles and never changes the world");
    auto quietChart=output;quietChart+=".terrain-chart.ppm";capture(quietChart);
    require(surveyWaterReadout(worldThreadSites.at(threads::Place::Sounding)).find("EST.")!=std::string::npos,
        "charted water identifies estimated depth");
    require(surveyWaterReadout({-496,0,480})=="UNCHARTED",
        "unknown survey positions do not reveal terrain or depth");
    const auto beforeZoom=feet;
    click(compass.zoomButton());
    require(map&&surveyMapScale==survey_nav::Scale::Area&&surveyChart().widthMeters()==256.,
        "chart view button selects 256 metre area view");
    menuHover(plot.x+plot.w*.5f,plot.y+plot.h*.5f);
    menuScroll(1);
    require(surveyMapScale==survey_nav::Scale::Close&&surveyChart().widthMeters()==128.,
        "wheel over chart selects 128 metre close view");
    const auto pinBefore=personalWaypoint.point;
    key(Enter);
    require(surveyMapScale==survey_nav::Scale::Overview&&map&&feet==beforeZoom&&
        personalWaypoint.point==pinBefore,"controller confirm cycles view without moving the player or any pin");
    click(compass.waypointButton(0));
    key(Right);
    const auto worldCursor=surveyChart().groundAt(waypointX,waypointZ);
    key(Plus);
    const auto zoomCursor=surveyChart().groundAt(waypointX,waypointZ);
    require(waypointPicking&&worldCursor&&zoomCursor&&length(*worldCursor-*zoomCursor)<1e-8,
        "zoom retains a visible waypoint cursor at the same world location");
    key(Minus);key(platform::Escape);
    require(surveyMapScale==survey_nav::Scale::Overview&&!waypointPicking&&map,
        "zoom-out and cancel restore overview without placing a waypoint");
    visited=preChart;surveyAtlas.clear();
    const auto mapLayout=field_ui::panel(SurveyPage::Map,layoutWidth,layoutHeight);
    click(mapLayout.tab(1));
    require(map&&surveyPage==SurveyPage::Journal,"mouse selects the Journal tab");
    const auto journalLayout=field_ui::panel(SurveyPage::Journal,layoutWidth,layoutHeight);
    click(journalLayout.row(1,SurveyPage::Journal));
    require(journalRow==1&&worldThreads.tracking==-1,"clicking a story only selects it");
    menuScroll(-1);
    require(journalRow==2&&worldThreads.tracking==-1,"journal scroll moves focus without tracking");
    click(journalLayout.button(SurveyPage::Journal));
    require(wantsCapture()&&worldThreads.tracking==2,"mouse track action resumes exploration");
    key(M);click(mapLayout.tab(1));click(journalLayout.button(SurveyPage::Journal));
    require(map&&worldThreads.tracking==-1,"mouse untrack leaves journal open");
    click(journalLayout.tab(2));
    const auto workshopLayout=field_ui::panel(SurveyPage::Workshop,layoutWidth,layoutHeight);
    click(workshopLayout.row(0,SurveyPage::Workshop));
    click(workshopLayout.row(0,SurveyPage::Workshop));
    require(map&&surveyPage==SurveyPage::Workshop&&progression.balance()==0&&fieldKitNotice.empty(),
        "selecting a kit does not purchase it, even on a repeated click");
    click(workshopLayout.close());
    require(wantsCapture(),"mouse can close the workshop without spending");
    const auto dispatchLayout=field_ui::panel(SurveyPage::Dispatch,layoutWidth,layoutHeight);
    const auto originalDispatchFeet=feet;
    key(M);click(mapLayout.tab(3));
    require(map&&surveyPage==SurveyPage::Dispatch&&dispatchLead()==keeper_dispatch::Lead::Signal,
        "the optional dispatch is available without gating play");
    click(dispatchLayout.row(1,SurveyPage::Dispatch));
    click(dispatchLayout.button(SurveyPage::Dispatch));
    require(!dispatchLog.has(keeper_dispatch::Receipt::TideChart)&&progression.balance()==0,
        "an undiscovered tide chart cannot pay");
    click(dispatchLayout.row(0,SurveyPage::Dispatch));key(Enter);
    require(surveyPage==SurveyPage::Journal&&journalRow==0&&worldThreads.tracking==-1&&feet==originalDispatchFeet,
        "opening a dispatch only selects a lead; no teleport or tracking override");
    key(platform::Escape);
    journalRow=0;
    const Vec moored{8,23,-40};
    scoutSub.position=moored;scoutSub.piloting=true;scoutSub.velocity={1,-2,3};
    flying=crouched=aiming=portalZoom=true;
    precision=2;zoom=goalZoom=2.;smoothInput={1,0,0};wheelCarry=.8;
    vertical.velocity=-20;swimming.active=true;
    key(platform::Escape);key(R);
    require(wantsCapture()&&grounded&&!flying&&!crouched&&!aiming&&!portalZoom&&precision==0&&
        length(smoothInput)<1e-9&&wheelCarry==0&&vertical.velocity==0&&!swimming.active,
        "return to camp lands on dry ground and clears flight, scaling and movement momentum");
    require(scoutSub.position==moored&&!scoutSub.piloting&&length(scoutSub.velocity)==0,
        "return to camp never moves the scout or leaves helm input active");
    scoutSub.position.reset();
    require(bearing(-4*Pi-Pi/2)=="W 270"&&bearing(18*Pi)=="N 0",
        "multi-revolution heading labels stay normalized");
    key(M);key(Right);key(Right);key(Enter);
    require(surveyPage==SurveyPage::Workshop&&!fieldKits.installed(fieldkit::Kit::Trail)&&progression.balance()==0,
        "workshop opens but cannot spend before a story");
    key(M);
    key(M);key(Right);key(Down);key(Down);key(Enter);
    require(wantsCapture()&&worldThreads.tracking==2,"map journal tracks a side story without opting into the main");
    travel(threads::Place::Glade);travel(threads::Place::Notch,1);
    require(worldThreads.stage[2]==1&&progression.balance()==0,
        "walking over the notch is not the same as reading it");
    const auto notch=surveyGround(worldThreadSites.at(threads::Place::Notch));
    require(bool(notch),"small road landmark is on loaded, dry terrain");
    bool reachedNotch=false;
    for(Vec offset:{Vec{0,0,.63},Vec{0,0,-.63},Vec{.63,0,0},Vec{-.63,0,0}}){
        auto ground=surveyGround(*notch+offset);
        if(!ground)continue;
        feet=*ground+Vec{0,.015,0};
        const Vec d=*notch+RubbingAim-camera();
        yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));
        if(!overlapsField(feet,body())&&aimsAtSmallRoad()){reachedNotch=true;break;}
    }
    require(reachedNotch,"the brass rubbing has a clear small-scale approach");
    const auto notchYaw=yaw;
    yaw+=3.141592653589793;key(E);yaw=notchYaw;
    require(worldThreads.stage[2]==1,"facing away cannot read the rubbing");
    const auto nearNotch=feet;
    feet+=Vec{0,0,2.5};key(E);feet=nearNotch;
    require(worldThreads.stage[2]==1,"distant interact cannot read the rubbing");
    precision=0;zoom=goalZoom=0.;key(E);
    require(worldThreads.stage[2]==1,"full-size player cannot read the small rubbing");
    precision=1;zoom=goalZoom=1.;
    draw(1280,720);
    auto road=output;road+=".small-road.ppm";capture(road);
    controllerInteractOrAscend();
    require(worldThreads.stage[2]==2&&progression.balance()==0,"controller copies rubbing before returning");
    key(E);
    require(worldThreads.stage[2]==2,"rubbing cannot be collected again");
    travel(threads::Place::Glade);
    require(worldThreads.stage[0]==0&&worldThreads.claimed(2)&&progression.balance()==18,"independent side quest reward");
    key(M);key(Right);key(Right);key(Enter);
    require(!fieldKits.installed(fieldkit::Kit::Trail)&&progression.balance()==18,
        "remote workshop preview must not spend");
    key(M);
    travel(threads::Place::Camp);
    key(M);key(Right);key(Right);
    click(workshopLayout.row(1,SurveyPage::Workshop));
    click(workshopLayout.row(1,SurveyPage::Workshop));
    require(progression.balance()==18&&!fieldKits.installed(fieldkit::Kit::Fin),
        "focused kit and repeated row click cannot spend earned credits");
    click(workshopLayout.button(SurveyPage::Workshop));key(Enter);
    require(fieldKits.installed(fieldkit::Kit::Fin)&&!fieldKits.installed(fieldkit::Kit::Trail)&&progression.balance()==0,
        "mouse action buys selected side-quest kit; Enter cannot spend twice");
    key(M);
    travel(threads::Place::Sounding,0,true);
    require(worldThreads.stage[1]==0,"swimming over the wreck does not recover the recorder");
    const Vec wreck=worldThreadSites.at(threads::Place::Sounding);
    {
        const auto seenBefore=visited;
        for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)
            visited.emplace(Cell{waterTile.x+x,0,waterTile.z+z},true);
        key(M);key(Plus);key(Plus);
        draw(1280,720);
        require(map&&surveyMapScale==survey_nav::Scale::Close&&swimming.active,
            "the zoomed survey is available in the water");
        auto closeCoast=output;closeCoast+=".close-chart.ppm";capture(closeCoast);
        key(Minus);key(Minus);key(M);
        visited=seenBefore;
    }
    bool reachable=false;
    for(const Vec offset:{Vec{0,-.3,1.8},Vec{0,-.3,-1.8},Vec{1.8,-.3,0},Vec{-1.8,-.3,0}}){
        feet=wreck+offset;
        const Vec d=wreck+EchoCenter-camera();
        yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));
        if(!overlapsField(feet,body())&&aimsAtEchoRecorder()){reachable=true;break;}
    }
    require(reachable,"actual wreck has an unobstructed swim approach");
    {
        // Exercise the real wet query, swept displacement, GPU mesh and
        // authoritative wreck fixture without moving the test's quest state.
        const double originalYaw=yaw,originalPitch=pitch;
        const auto edits=world.revision();
        bool drewCues=false;
        for(int sector=0;sector<16&&!drewCues;++sector){
            yaw=sector*Pi/8.;
            pitch=0.;
            const auto frame=aimFrame(yaw,pitch);
            const Vec eye=camera();
            waterCues.clear();
            for(int tick=0;tick<90&&!waterCues.active();++tick){
                constexpr double dt=1./60.;
                const auto wanted=frame.forward*(2.3*body()*dt);
                const Vec actual{sweepField(feet,body(),0,wanted.x),0.,
                    sweepField(feet,body(),2,wanted.z)};
                waterCues.advance(dt,true,eye,frame.right,frame.forward,actual,body(),1.,
                    [&](Vec p){return world.waterAt(p);},
                    [&](Vec p){return campaign_water::current(p,*world.seed);});
            }
            drewCues=waterCues.active();
        }
        require(drewCues&&world.waterAt(camera()),"wet wreck route admits swept stroke cues");
        for(const auto& bubble:waterCues.bubbles)
            require(!bubble.live()||world.waterAt(bubble.position),"native bubble remains in water");
        const int detailBefore=renderer.graphics().detail;
        renderer.graphics().detail=std::max(1,detailBefore);
        draw(1280,720);
        renderer.graphics().detail=detailBefore;
        require(!waterBubbleGeometry.points.empty()&&world.revision()==edits,
            "swim cues render in the actual campaign without terrain edits");
        auto cues=output;cues+=".wreck-cues.ppm";capture(cues);
        waterCues.clear();
        yaw=originalYaw;pitch=originalPitch;
        std::cout<<"PASS Echo Wreck sensory cues: swept approach, native submerged mesh and no terrain changes\n";
    }
    const auto original=world.revision();
    advanceCoastalFish(1./60.);
    const auto living=[](const auto& f){return f.live;};
    require(std::count_if(echoShoal.fish.begin(),echoShoal.fish.end(),living)>=10,
        "reef populations spawn in the actual seeded coast");
    const auto first=echoShoal.fish;
    for(int i=0;i<90;++i)advanceCoastalFish(1./60.);
    int drifted=0,amber=0;
    for(std::size_t i=0;i<echoShoal.fish.size();++i){
        const auto& f=echoShoal.fish[i];
        if(!f.live)continue;
        require(world.waterAt(f.position),"shoal fish left the real water volume");
        amber+=f.amber;
        if(length(f.position-first[i].position)>.05)++drifted;
    }
    require(drifted>=8&&amber>=3&&world.revision()==original,
        "two schools swim natively without editing terrain");
    {
        const auto originalScout=scoutSub;
        const auto originalShoal=echoShoal;
        const auto originalFeet=feet;
        const auto wet=[&](Vec point){return world.waterAt(point);};
        bool triedWake=false;
        for(const auto& fish:originalShoal.fish){
            if(!fish.live||triedWake)continue;
            for(int j=0;j<12&&!triedWake;++j){
                const double angle=j*Pi/6.;
                const Vec direction=campaign_sub::nose(angle);
                auto place=fish.position+direction*3.1;
                place.y=std::min(place.y,23.25);
                if(!wet(place+Vec{0,.31,0})||!coastfish::directWater(fish.position,place,wet,6.))continue;
                bool clearRun=true;
                for(double ahead:{0.,.5,1.}){
                    if(!campaign_sub::navigable(place+direction*ahead,wet,
                        [&](Box b){return scoutClear(b);}))clearRun=false;
                }
                if(!clearRun)continue;
                echoShoal=originalShoal;
                for(auto& f:echoShoal.fish)f.alarm=0.;
                scoutSub={};scoutSub.position=place;scoutSub.piloting=true;scoutSub.yaw=angle;
                advanceCoastalFish(coastfish::Step);
                const auto alarmed=[](const coastfish::Fish& f){return f.alarm>.15;};
                require(std::none_of(echoShoal.fish.begin(),echoShoal.fish.end(),alarmed),
                    "parked helm does not masquerade as a swimmer");
                for(int step=0;step<13;++step){
                    campaign_sub::advance(scoutSub,1./60.,1.,0.,0.,angle,wet,
                        [&](Box b){return scoutClear(b);},[&](Vec p){return campaign_water::current(p,*world.seed);});
                    advanceCoastalFish(1./60.);
                }
                triedWake=std::any_of(echoShoal.fish.begin(),echoShoal.fish.end(),alarmed);
                if(triedWake){
                    require(length(*scoutSub.position-place)>.10,"native scout really propelled the hull");
                    for(const auto& f:echoShoal.fish)
                        if(f.live)require(coastfish::clear(f.position,f.heading,f.length,wet),
                            "startled fish still clear actual reef terrain");
                }
            }
        }
        require(triedWake&&world.revision()==original,"a real scout wake startles fish without altering terrain");
        scoutSub=originalScout;echoShoal=originalShoal;feet=originalFeet;
        std::cout<<"PASS coastal scout wake: real movement, quiet stopped hull and terrain-safe escape\n";
    }
    const auto oldAim=yaw;
    yaw+=Pi;key(E);yaw=oldAim;
    require(worldThreads.stage[1]==0,"cannot salvage while looking away");
    const Vec pose=feet;
    feet.y=24.6;key(E);feet=pose;
    require(worldThreads.stage[1]==0,"dry camera cannot salvage");
    draw(1280,720);
    require(echoRecorder.vertices>0&&echoWreck.vertices>0&&coastalFish.vertices>0,
        "native wreck, recorder and animated shoal meshes rendered");
    auto wreckImage=output;wreckImage+=".wreck.ppm";capture(wreckImage);
    controllerInteractOrAscend();
    require(worldThreads.stage[1]==1&&!aimsAtEchoRecorder(),"controller recovers recorder once");
    key(E);
    require(worldThreads.stage[1]==1&&progression.balance()==0,"salvage cannot repeat or pay before returning");
    travel(threads::Place::Shore);
    {
        const auto station=feet;
        const auto center=floorCell(station);
        double nearest=1e30;
        Vec shoreEyeFeet{},shoreAim{};
        for(int dz=-15;dz<=15;++dz)for(int dx=-15;dx<=15;++dx){
            const Vec water{center.x+dx+.5,23.90,center.z+dz+.5};
            const auto tile=parent(floorCell(water),32);
            if(!world.tileReady(tile.x,tile.z)||!world.waterAt(water))continue;
            for(const Vec bank:{Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1}}){
                if(!world.sample(0,floorCell(water+bank)).solid())continue;
                // Pick an unobstructed elevated QA camera from the water
                // side, not a shot through the Shore Station cabinet.
                const auto p=water-bank*1.65+Vec{0,1.9,0};
                if(std::hypot(p.x-station.x,p.z-station.z)<3.5)continue;
                const Vec eye=p+Vec{0,EyeHeight,0};
                if(world.overlaps(eye,.24,1.))continue;
                const Vec aim=water+bank*.42+Vec{0,.15,0}-eye;
                const double range=length(aim);
                if(range>6.5||world.ray(eye,aim/range,FineDepth,range-.06))continue;
                const double d=length(station-p);
                if(d<nearest){nearest=d;shoreEyeFeet=p;shoreAim=aim;}
            }
        }
        require(nearest<1e30,"clear natural waterline view near the receiver");
        feet=shoreEyeFeet;
        yaw=std::atan2(shoreAim.x,-shoreAim.z);
        pitch=std::atan2(shoreAim.y,std::hypot(shoreAim.x,shoreAim.z));
        const auto priorClock=solarClock;
        solarClock=solarcycle::CycleSeconds*.5;
        draw(1280,720);
        solarClock=priorClock;
        require(std::any_of(chunks.begin(),chunks.end(),[](const auto& entry){
            return entry.second.depth>=0&&entry.second.shoreWaterFaces>0;
        }),"real coast emits a bank-only surface mesh");
        require(std::any_of(chunks.begin(),chunks.end(),[](const auto& entry){
            return entry.second.depth>=0&&entry.second.coastalOpticsVertices>0;
        }),"real coast emits verified wet-material receiver faces");
        auto shoreProof=output;shoreProof+=".shore-waterline.ppm";capture(shoreProof);
        std::cout<<"PASS shore waterline: native bank-contact faces in the seeded ocean\n";
        // Match the same physical waterline camera across quality presets.
        // Only the requested proof run draws these extra frames; gameplay
        // and normal regression runs keep their original presentation.
        if(const char* polish=std::getenv("SCALE_SHORE_POLISH_CAPTURE");
           polish&&std::string_view(polish)=="1"){
            const auto priorGraphics=renderer.graphics();
            solarClock=solarcycle::CycleSeconds*.5;
            for(const auto& [preset,name]:std::array<std::pair<int,const char*>,3>{{{0,"low"},{2,"high"},{3,"ultra"}}}){
                renderer.graphics().preset(preset);
                for(int i=0;i<18;++i)draw(320,180);
                for(int i=0;i<2;++i)draw(1280,720);
                renderer.settle();
                const Cell viewTile=parent(floorCell(feet),32);
                std::size_t taperVertices=0;
                for(const auto& [tile,mesh]:chunks)
                    if(mesh.depth>=0&&!mesh.proxyOnly&&std::abs(tile.x-viewTile.x)<=1&&std::abs(tile.z-viewTile.z)<=1)
                        taperVertices+=mesh.shoreTaper.vertices;
                if(preset!=0)require(taperVertices>0,"seeded natural coast loads a clipped water surface");
                std::cout<<"SHORE TAPER MESH "<<name<<": "<<taperVertices<<" nearby vertices\n";
                auto image=output;image+=".shore-polish-"+std::string(name)+".ppm";
                capture(image);
                std::cout<<"SHORE POLISH "<<name<<": "<<feet.x<<","<<feet.y<<","<<feet.z<<std::endl;
            }
            renderer.graphics()=priorGraphics;
            solarClock=priorClock;
            std::cout<<"PASS same-camera native shoreline polish matrix (Low/High/Ultra)\n";
        }
    }
    travel(threads::Place::Camp);
    require(worldThreads.stage[1]==2&&progression.balance()==0,"walking through camp does not file the tide recorder");
    const auto desk=surveyGround(worldThreadSites.at(threads::Place::TideDesk));
    require(bool(desk),"camp chart desk has a dry anchor");
    bool deskReached=false;
    for(const Vec offset:{Vec{0,0,2.4},Vec{0,0,-2.4},Vec{-2.4,0,0},Vec{2.4,0,0}}){
        feet=*desk+offset;
        const auto cell=floorCell(feet);
        if(const auto* roof=world.roof(cell))
            feet.y=roof->height(feet.x-cell.x,feet.z-cell.z)+.04;
        const Vec d=*desk+Vec{0,1.02,0}-camera();
        yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));
        if(!overlapsField(feet,body())&&aimsAtTideDesk()){deskReached=true;break;}
    }
    require(deskReached,"the chart desk is reachable on foot");
    const double deskYaw=yaw;
    yaw+=Pi;key(E);
    require(!worldThreads.tideLogFiled(),"looking away cannot file the tide recorder");
    yaw=deskYaw; flying=true;key(E);flying=false;
    require(!worldThreads.tideLogFiled(),"flight cannot file the tide recorder");
    controllerInteractOrAscend();
    require(worldThreads.tideLogFiled()&&worldThreads.claimed(1)&&progression.balance()==18,
        "controller files the tide recorder and pays the independent route");
    const Vec deskFeet=feet;
    const double deskPitch=pitch;
    require(keelSurvey.stage()==keel_survey::Stage::Offer,
        "the first wreck route does not force the follow-up");
    key(E);
    require(keelSurvey.stage()==keel_survey::Stage::Dive&&progression.balance()==18,
        "accept the optional Keel Survey without paying or taking the plate");
    require(keelRoutePinned(),"new survey offers map and HUD guidance");
    key(M);key(Right);
    require(surveyPage==SurveyPage::Journal&&journalRow==1,"active survey opens at its journal entry");
    click(field_ui::panel(SurveyPage::Journal,1280,720).button(SurveyPage::Journal));
    require(map&&!keelRoutePinned()&&bool(keelSurveyGoal()),"hiding the route keeps the dive available");
    key(platform::Enter);
    require(!map&&keelRoutePinned(),"journal confirmation shows the route again");
    key(M);key(Right);key(platform::Enter);key(M);
    require(!map&&!keelRoutePinned(),"keyboard can hide the route without cancelling progress");
    travel(threads::Place::Sounding,0,true);
    const Vec plate=keelPlateAt();
    bool plateReachable=false;
    for(Vec offset:{Vec{0,-.3,1.8},Vec{0,-.3,-1.8},Vec{1.8,-.3,0},Vec{-1.8,-.3,0}}){
        feet=plate+offset;
        const Vec aim=plate+PlateCenter-camera();
        yaw=std::atan2(aim.x,-aim.z);pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
        if(!overlapsField(feet,body())&&aimsAtKeelPlate()){plateReachable=true;break;}
    }
    require(plateReachable,"bronze plate has a real underwater approach");
    const double plateYaw=yaw;
    yaw+=Pi;key(E);yaw=plateYaw;
    require(keelSurvey.stage()==keel_survey::Stage::Dive,"looking away cannot collect the plate");
    draw(1280,720);
    require(keelPlate.vertices>0,"bronze plate rendered natively");
    auto plateImage=output;plateImage+=".keel-plate.ppm";capture(plateImage);
    controllerInteractOrAscend();key(E);
    require(keelSurvey.stage()==keel_survey::Stage::Return&&progression.balance()==18&&
        keelSurvey.swimPower(1.25,1.)==1.25,"plate alone does not install the trim");
    travel(threads::Place::Camp);
    feet=deskFeet;yaw=deskYaw;pitch=deskPitch;
    require(aimsAtTideDesk(),"return to the physical Chart Desk with the plate");
    key(E);key(E);
    require(keelSurvey.stage()==keel_survey::Stage::Calibrated&&progression.balance()==18&&
        keelSurvey.swimPower(1.25,1.)==keel_survey::Log::MaxSwimPower,
        "filing the plate installs the permanent trim once without spending");
    draw(1280,720);
    require(tideDesk.vertices>0&&tideLog.vertices>0,"chart desk and recorder meshes render");
    auto deskImage=output;deskImage+=".chart-desk.ppm";capture(deskImage);
    // A new visit must use the native swim, aim and controller interaction,
    // without turning any reef colony into a quest or mining terrain.
    int garden=-1;
    std::optional<Vec> colony;
    for(int id=0;id<lantern_gardens::Count;++id)if(gardenSites[id]){
        world.stream(floorCell(*gardenSites[id]),1);
        if(const auto wet=submergedGarden(id)){garden=id;colony=wet;break;}
    }
    require(garden>=0&&colony,"seeded coast has a live colony with a wet footprint");
    feet=*colony;swimming.active=true;grounded=false;flying=false;
    bool gardenReachable=false;
    for(Vec d:{Vec{0,.31,2.1},Vec{0,.31,-2.1},Vec{2.1,.31,0},Vec{-2.1,.31,0}}){
        feet=*colony+d;
        const Vec a=*colony+GardenCenter-camera();
        yaw=std::atan2(a.x,-a.z);pitch=std::atan2(a.y,std::hypot(a.x,a.z));
        if(!overlapsField(feet,body())&&aimedGarden()==garden){gardenReachable=true;break;}
    }
    require(gardenReachable,"a swimmer can reach the colony without touching terrain");
    const auto reefTerrain=world.revision();
    const auto reefFace=yaw;
    yaw+=Pi;key(E);yaw=reefFace;
    require(!gardenLog.seen(garden),"reef observation needs an aimed interact");
    swimming.active=false;key(E);swimming.active=true;
    require(!gardenLog.seen(garden),"dry interactions cannot log the reef");
    draw(1280,720);
    require(gardenStems[garden].vertices>0&&gardenLights[garden].vertices>0,
        "the native view drew stems and a separate luminous mesh");
    auto gardenImage=output;gardenImage+=".lantern-garden.ppm";capture(gardenImage);
    controllerInteractOrAscend();key(E);
    require(gardenLog.seen(garden)&&world.revision()==reefTerrain&&progression.balance()==18,
        "reef observation records a discovery once without editing terrain or paying currency");
    const auto flora=surveyLandmarks();
    require(std::any_of(flora.begin(),flora.end(),[&](const auto& p){
        return p.name==lantern_gardens::Names[garden];}),
        "observed colony appears as a named destination on the atlas");
    // The new deep story consumes the real reef journal, not a second
    // quest counter. Observe another physically reachable colony in any order.
    int secondGarden=-1;
    for(int id=0;id<lantern_gardens::Count&&secondGarden<0;++id)if(id!=garden&&gardenSites[id]){
        world.stream(floorCell(*gardenSites[id]),1);
        const auto wet=submergedGarden(id);if(!wet)continue;
        for(Vec offset:{Vec{0,.31,2.1},Vec{0,.31,-2.1},Vec{2.1,.31,0},Vec{-2.1,.31,0}}){
            feet=*wet+offset;swimming.active=true;grounded=false;
            const Vec dir=*wet+GardenCenter-camera();yaw=std::atan2(dir.x,-dir.z);pitch=std::atan2(dir.y,std::hypot(dir.x,dir.z));
            if(overlapsField(feet,body())||aimedGarden()!=id)continue;
            key(E);if(gardenLog.seen(id)){secondGarden=id;break;}
        }
    }
    require(secondGarden>=0&&dispatchEvidence().gardens>=2&&
        keeper_dispatch::ready(keeper_dispatch::Receipt::DeepLantern,dispatchEvidence()),
        "two real submerged observations combine with wreck and keel evidence");
    // Coastal micro-marks are independent of the journal's quests or payout.
    int tideMark=-1;
    for(int id=0;id<tide_pool_marks::Count;++id)if(tidePoolSites[id]){
        world.stream(floorCell(*tidePoolSites[id]),1);
        if(activeTidePoolMark(id)){tideMark=id;break;}
    }
    require(tideMark>=0,"the native coast has a tide-pool observation volume");
    const auto tideAnchor=*tidePoolSites[tideMark];
    const auto previousFeet=feet;
    const auto previousYaw=yaw,previousPitch=pitch,previousZoom=zoom,previousGoal=goalZoom;
    const auto previousPrecision=precision;
    const bool previousCrouched=crouched;
    crouched=false;
    feet=tideAnchor+Vec{.34,-EyeHeight*body(),0};
    yaw=-Pi*.5;pitch=0.;
    require(!aimedTidePoolMark()&&!tidePoolLog.seen(tideMark),"ordinary scale cannot resolve micro-marks");
    zoom=goalZoom=2;precision=surfaceTier();
    feet=tideAnchor+Vec{.34,-EyeHeight*body(),0};
    require(!overlapsField(feet,body())&&aimedTidePoolMark()==tideMark,
        "a shrunk swimmer can read the micro-mark from clear water");
    draw(1280,720);
    require(tidePoolMeshes[tideMark].vertices>0,"native terrain flight draws the tide-pool decoration");
    const auto beforeTideMark=world.revision();
    yaw+=Pi;key(E);yaw-=Pi;
    require(!tidePoolLog.seen(tideMark),"micro-marks need an aimed interact");
    key(E);key(E);
    require(tidePoolLog.seen(tideMark)&&world.revision()==beforeTideMark&&progression.balance()==18,
        "micro-mark observation does not move terrain or pay currency");
    const auto tideAtlas=surveyLandmarks();
    require(std::any_of(tideAtlas.begin(),tideAtlas.end(),[&](const auto& q){
        return q.name==tide_pool_marks::Names[tideMark]&&q.at==tideAnchor;}),
        "a logged micro-mark resolves to the correct atlas position");
    int secondMark=-1;
    for(int id=0;id<tide_pool_marks::Count;++id)if(id!=tideMark&&tidePoolSites[id]){
        const auto at=*tidePoolSites[id];
        world.stream(floorCell(at),1);
        if(!activeTidePoolMark(id))continue;
        feet=at+Vec{.34,-EyeHeight*body(),0};yaw=-Pi*.5;pitch=0.;
        if(overlapsField(feet,body())||aimedTidePoolMark()!=id)continue;
        controllerInteractOrAscend();
        if(tidePoolLog.seen(id)){secondMark=id;break;}
    }
    require(secondMark>=0&&tideDispatchObservations()==2,
        "dispatch tide survey uses two physically logged marks");
    feet=previousFeet;yaw=previousYaw;pitch=previousPitch;
    zoom=previousZoom;goalZoom=previousGoal;precision=previousPrecision;crouched=previousCrouched;
    const auto faceStation=[&](threads::Place site){
        const auto post=site==threads::Place::Camp?
            surveyGround(threads::warningPost(worldThreadSites)):std::optional{worldThreadSites.at(site)};
        require(bool(post),"signal objective has a loaded ground anchor");
        const Vec anchor=*post;
        bool found=false;
        for(const Vec offset:{Vec{0,0,2.6},Vec{0,0,-2.6},Vec{2.6,0,0},Vec{-2.6,0,0}}){
            feet=anchor+offset;
            const auto cell=floorCell(feet);
            if(const auto* roof=world.roof(cell))
                feet.y=roof->height(feet.x-cell.x,feet.z-cell.z)+.04;
            const Vec d=anchor+Vec{0,1.05,0}-camera();
            yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));
            if(aimedSignalStation()==site){found=true;break;}
        }
        require(found,"station has a dry, unobstructed nearby approach");
    };
    travel(threads::Place::Shore);
    faceStation(threads::Place::Shore);
    key(E);
    require(worldThreads.stage[0]==0,"out-of-order receiver does not skip the relay");
    travel(threads::Place::Camp);faceStation(threads::Place::Camp);key(E);
    require(!worldThreads.warningRaised()&&worldThreads.stage[0]==0,
        "reading the warning board early cannot finish the main story");
    travel(threads::Place::Ridge);
    require(worldThreads.stage[0]==0,"walking over a relay cannot activate it");
    faceStation(threads::Place::Ridge);
    const auto facing=yaw;
    yaw+=3.141592653589793;
    key(E);
    require(worldThreads.stage[0]==0,"interact misses when facing away");
    yaw=facing;
    const Vec stand=feet;
    grounded=false;key(E);grounded=true;
    require(worldThreads.stage[0]==0,"airborne interact cannot activate station");
    feet+=Vec{0,0,15};key(E);feet=stand;
    require(worldThreads.stage[0]==0,"out of range interact cannot activate station");
    key(E);key(E);
    require(worldThreads.stage[0]==1,"keyboard powers relay exactly once");
    draw(1280,720);
    auto relay=output;relay+=".relay.ppm";capture(relay);
    travel(threads::Place::Shore);faceStation(threads::Place::Shore);
    controllerInteractOrAscend();
    require(worldThreads.stage[0]==2,"controller uses the real receiver interaction");
    travel(threads::Place::Camp);
    require(!worldThreads.warningRaised()&&progression.balance()==18,"walking back to camp must not light the beacon");
    faceStation(threads::Place::Camp);
    auto darkBeacon=output;darkBeacon+=".beacon-off.ppm";
    auto liveBeacon=output;liveBeacon+=".beacon-lit.ppm";
    const auto oldClock=solarClock;
    solarClock=0.;
    draw(1280,720);capture(darkBeacon);
    controllerInteractOrAscend();
    require(worldThreads.warningRaised()&&worldThreads.claimed(0)&&progression.balance()==36,
        "controller actually lights the camp beacon and pays one story reward");
    draw(1280,720);capture(liveBeacon);
    solarClock=oldClock;
    key(E);
    require(progression.balance()==36,"rereading the warning board cannot pay again");
    travel(threads::Place::Camp);
    require(progression.balance()==36,"revisiting a site cannot pay again");
    key(M);key(Right);key(Right);key(Down);key(Enter);key(Up);key(Up);key(Enter);
    require(fieldKits.installed(fieldkit::Kit::Scout)&&fieldKits.installed(fieldkit::Kit::Trail)&&progression.balance()==0,
        "remaining stories fund scout and trail gear");
    draw(1280,720);
    auto workshop=output;workshop+=".workshop.ppm";capture(workshop);
    key(platform::Escape);
    require(wantsCapture(),"workshop closes without holding movement");
    // Exercise the new land loop using actual rendered props, ray targeting,
    // keyboard and controller interaction. Movement setup is a test fixture.
    require(worldThreadSites.refuge,"default terrain has a dry refuge and crown");
    key(M);key(Right);
    click(field_ui::panel(SurveyPage::Journal,1280,720).row(3,SurveyPage::Journal));
    require(map&&journalRow==3,"fourth story is selectable");
    key(Enter);
    require(!map&&worldThreads.tracking==3,"fourth story pin uses the standard journal action");
    travel(threads::Place::Crown);
    key(E);
    require(worldThreads.stage[3]==0,"walking over the cache out of order does not recover the lens");
    travel(threads::Place::Refuge);
    require(worldThreads.stage[3]==1&&progression.balance()==0,
        "walking to Cedar Refuge discovers the lantern without paying");
    require(keeperTrail.size()>=3,"default seed has a marked land route");
    {
        bool reached=false;
        const auto atRefuge=feet;
        const auto stage=worldThreads.stage;
        const auto credit=progression.balance();
        for(const auto& sign:keeperTrail){
            if(length(atRefuge-sign.foot)>15.)continue;
            world.stream(floorCell(sign.foot),1);
            const auto at=keeperSignGround(sign);
            if(!at)continue;
            for(double radius:{1.6,2.0,2.5}){
                for(int k=0;k<16&&!reached;++k){
                    const double angle=k*Pi/8;
                    const auto foot=surveyGround(*at+Vec{radius*std::sin(angle),0,radius*std::cos(angle)});
                    if(!foot)continue;
                    feet=*foot+Vec{0,1.05,0};
                    if(overlapsField(feet,body()))continue;
                    const auto drop=sweepField(feet,body(),1,-1.5,PlayerHeight);
                    if(drop<=-1.5)continue;
                    feet.y+=drop+.004;
                    const auto aim=*at+Vec{0,1.015,0}-camera();
                    yaw=std::atan2(aim.x,-aim.z);pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
                    reached=!overlapsField(feet,body())&&aimsAtKeeperSign()&&!aimedRefuge();
                }
                if(reached)break;
            }
            if(reached)break;
        }
        require(reached,"an actual dry approach reaches a physical waymark");
        draw(1280,720);
        require(keeperTrailSign.vertices>0,"waymark mesh appears in the native field");
        auto trailProof=output;trailProof+=".keeper-trail.ppm";capture(trailProof);
        const auto before=feet;
        yaw+=Pi;
        require(!aimsAtKeeperSign(),"reading requires facing the physical board");
        yaw-=Pi;
        grounded=false;
        require(!aimsAtKeeperSign(),"airborne players cannot read the board");
        grounded=true;
        status.clear();key(E);
        require(status.find("Keeper's Trail:")==0,"keyboard reads the waymark");
        status.clear();controllerInteractOrAscend();
        require(status.find("Keeper's Trail:")==0,"controller reads the same waymark");
        require(feet==before&&worldThreads.stage==stage&&progression.balance()==credit,
            "waymarks never teleport, pay or advance a quest");
        std::cout<<"PASS Keeper Trail: native board, keyboard/controller read, no travel or quest mutation\n";
    }
    const auto faceRefuge=[&](threads::Place site,double height){
        const auto point=surveyGround(worldThreadSites.at(site));
        require(bool(point),"wayside object is on loaded dry terrain");
        for(double radius:{2.2,1.6,1.1,2.65,3.0})for(int k=0;k<16;++k){
            const double angle=k*Pi/8;
            const Vec offset{radius*std::sin(angle),0,radius*std::cos(angle)};
            feet=*point+offset;
            const auto cell=floorCell(feet);
            if(const auto* roof=world.roof(cell))
                feet.y=roof->height(feet.x-cell.x,feet.z-cell.z)+1.4;
            if(overlapsField(feet,body()))continue;
            // Settle the whole body on the slope, not just the center toe.
            const auto drop=sweepField(feet,body(),1,-2.1,PlayerHeight);
            if(drop<=-2.1)continue;
            feet.y+=drop+.003;
            const Vec d=*point+Vec{0,height,0}-camera();
            yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));
            if(!overlapsField(feet,body())&&aimedRefuge()==site)return;
        }
        require(false,"there is a clear nearby route to the physical interaction");
    };
    travel(threads::Place::Crown);
    faceRefuge(threads::Place::Crown,.49);
    yaw+=Pi;key(E);yaw-=Pi;
    require(worldThreads.stage[3]==1,"turning away blocks the cache interaction");
    draw(1280,720);
    require(crownCache.vertices>0,"crown cache rendered natively");
    auto crownImage=output;crownImage+=".glass-crown.ppm";capture(crownImage);
    controllerInteractOrAscend();key(E);
    require(worldThreads.stage[3]==2&&progression.balance()==0,"controller recovers the lens once");
    travel(threads::Place::Refuge);
    require(worldThreads.stage[3]==2,"walking through with the lens does not auto-fit it");
    faceRefuge(threads::Place::Refuge,1.05);
    const auto earlierLight=solarClock;solarClock=0.;
    draw(1280,720);
    require(refugeFrame.vertices>0,"refuge frame rendered natively");
    auto darkRefuge=output;darkRefuge+=".cedar-dark.ppm";capture(darkRefuge);
    grounded=false;key(E);grounded=true;
    require(worldThreads.stage[3]==2,"airborne interact cannot fit the lens");
    key(E);key(E);
    require(worldThreads.claimed(3)&&worldThreads.tracking==-1&&progression.balance()==24,
        "physical hand-in clears the route and rewards exactly once");
    draw(1280,720);
    auto litRefuge=output;litRefuge+=".cedar-lit.ppm";capture(litRefuge);
    solarClock=earlierLight;
    key(M);key(Enter);key(Right);key(Up);key(Enter);
    require(!map&&personalWaypoint.point,"controller moves and places the map cursor");
    // Selecting a discovered monument snaps to its true horizontal position.
    key(M);key(Enter);
    const auto refugeLocation=worldThreadSites.at(threads::Place::Refuge);
    const auto refugeMarker=surveyChart().locate(refugeLocation);
    require(waypointPicking&&refugeMarker.inside,"discovered Cedar Refuge is chartable");
    settingsClick(plot.x+plot.w*float(refugeMarker.x+.008),
        plot.y+plot.h*float(refugeMarker.z),layoutWidth,layoutHeight);
    require(!map&&personalWaypoint.point&&personalWaypoint.point->x==refugeLocation.x&&
        personalWaypoint.point->z==refugeLocation.z,"pin snaps to the named landmark");
    const auto savedWaypoint=*personalWaypoint.point;
    require(dispatchLead()==keeper_dispatch::Lead::Return&&!dispatchLog.has(keeper_dispatch::Receipt::Archive),
        "five completed leads unlock filing, not automatic payment");
    travel(threads::Place::Camp);
    feet=deskFeet;yaw=deskYaw;pitch=deskPitch;
    require(aimsAtTideDesk(),"the optional main dispatch has a real physical hand-in");
    yaw+=Pi;key(E);yaw-=Pi;
    require(!dispatchLog.has(keeper_dispatch::Receipt::Archive),"cannot file while facing away");
    const auto dispatchTerrain=world.revision();
    const auto handInFeet=feet;
    controllerInteractOrAscend();key(E);
    require(dispatchLead()==keeper_dispatch::Lead::Closed&&progression.balance()==36&&feet==handInFeet,
        "restoring the warning network pays once, without moving the user");
    travel(threads::Place::Camp);
    require(fieldKitService(),"base camp permits optional contract hand-ins");
    key(M);click(mapLayout.tab(3));
    click(dispatchLayout.row(1,SurveyPage::Dispatch));key(Enter);key(Enter);
    require(dispatchLog.has(keeper_dispatch::Receipt::TideChart)&&progression.balance()==44,
        "two real tide-pool observations earn one atlas contract payment");
    using namespace keeper_dispatch;
    click(dispatchLayout.row(2,SurveyPage::Dispatch));
    const auto ironBefore=std::max(bag[Iron],IronBlocks*FullBlock);
    const auto quartzBefore=std::max(bag[Quartz],QuartzBlocks*FullBlock);
    bag[Iron]=ironBefore;bag[Quartz]=quartzBefore;
    click(dispatchLayout.button(SurveyPage::Dispatch));key(Enter);
    require(dispatchLog.has(Receipt::RepairSupply)&&progression.balance()==54&&
        bag[Iron]==ironBefore-IronBlocks*FullBlock&&bag[Quartz]==quartzBefore-QuartzBlocks*FullBlock,
        "supply contract actually consumes the stated blocks and rewards exactly once");
    require(world.revision()==dispatchTerrain&&personalWaypoint.point&&*personalWaypoint.point==savedWaypoint,
        "filing and contracts do not edit the terrain or overwrite a personal waypoint");
    draw(1280,720);
    auto dispatchImage=output;dispatchImage+=".dispatch.ppm";capture(dispatchImage);
    key(M);

    // Confirm normalized exploration data survives along with the mark.
    visited.emplace(campTile,true);visited.emplace(waterTile,true);
    key(M);
    draw(1280,720);
    auto waypointImage=output;waypointImage+=".waypoint.ppm";capture(waypointImage);
    key(M);
    auto temp=output;temp+=".fixture";
    if(!std::filesystem::create_directory(temp))throw std::runtime_error("World threads fixture already exists; use a fresh output file");
    const auto sample=temp/"world.save";
    saveFile=sample;
    gyroVehicleEnabled=true;gyroVehicleSensitivity=1.3;gyroInvertRoll=true;
    gyroDeadzone=.055;advancedTouchEnabled=true;touchSensitivity=1.4;
    require(save(),"existing world save transaction writes quest receipts");
    saveFile.clear();
    {
        Game restored(renderer,data,sample,true,true);
        require(restored.gyroVehicleEnabled&&restored.gyroInvertRoll&&restored.advancedTouchEnabled&&
            std::abs(restored.gyroVehicleSensitivity-1.3)<1.e-6&&std::abs(restored.gyroDeadzone-.055)<1.e-6&&
            std::abs(restored.touchSensitivity-1.4)<1.e-6,"DualSense advanced preferences survive native save/load");
        require(restored.worldThreads.paid==15&&restored.worldThreads.warningRaised()&&
            restored.worldThreads.stage[3]==3&&
            restored.worldThreads.tideLogFiled()&&restored.progression.balance()==54&&
            restored.keelSurvey.stage()==keel_survey::Stage::Calibrated&&
            restored.keelSurvey.swimPower(1.25,1.)==keel_survey::Log::MaxSwimPower&&
            restored.fieldKits.installed(fieldkit::Kit::Trail)&&restored.fieldKits.installed(fieldkit::Kit::Fin)&&
            restored.fieldKits.installed(fieldkit::Kit::Scout),
            "native save roundtrip preserves quest receipts, wallet and all kits");
        std::cout<<"PASS Cedar Refuge: native cache and lantern, optional route, permanent light and one-time reward after reload\n";
        require(restored.personalWaypoint.point&&*restored.personalWaypoint.point==savedWaypoint,
            "personal waypoint coordinates survive the native save transaction");
        std::cout<<"PASS personal waypoint: mouse and controller placement, cancel, clear and world save reload\n";
        require(restored.visited.contains(campTile)&&restored.visited.contains(waterTile),
            "charted land and water survive save reload");
        std::cout<<"PASS Survey Atlas: visited-only terrain, landmark reveal, exact pin snap and chart reload\n";
        std::cout<<"PASS close chart: stepped map zoom, fixed world cursor, charted depth and swimming view\n";
        require(restored.keeperTrail.size()==keeperTrail.size(),"seeded waymarks survive reload");
        for(std::size_t i=0;i<keeperTrail.size();++i)
            require(restored.keeperTrail[i].foot==keeperTrail[i].foot&&
                    restored.keeperTrail[i].onward==keeperTrail[i].onward,"reloading cannot move a waymark");
        require(restored.gardenLog.seen(garden)&&restored.gardenSites[garden]==gardenSites[garden],
            "Lantern Garden observation and its seed anchor survive reload");
        std::cout<<"PASS Lantern Gardens: native reef render, submerged observation, atlas discovery and save reload\n";
        require(restored.tidePoolLog.seen(tideMark)&&restored.tidePoolSites[tideMark]==tidePoolSites[tideMark],
            "Tide-pool discovery and its stable atlas anchor survive reload");
        std::cout<<"PASS Tide-pool marks: scale-gated discovery, optional atlas marker, save reload\n";
        require(!threads::observe(restored.worldThreads,restored.worldThreadSites,
            {feet,1.,true,true,false,false},restored.progression).paid&&
            restored.progression.balance()==54,"refuge reward cannot be paid again after reload");
        require(restored.dispatchLead()==Lead::Closed&&restored.dispatchLog.has(Receipt::TideChart)&&
            restored.dispatchLog.has(Receipt::RepairSupply)&&restored.tidePoolLog.seen(secondMark)&&
            restored.bag[Iron]==bag[Iron]&&restored.bag[Quartz]==bag[Quartz],
            "all dispatch receipts and stock deductions survive the actual save reload");
        const auto restoredBalance=restored.progression.balance();
        restored.dispatchRow=1;restored.activateDispatch();
        restored.dispatchRow=2;restored.activateDispatch();
        require(restored.progression.balance()==restoredBalance,"restored contracts cannot pay twice");
        std::cout<<"PASS Keeper Dispatches: optional physical chain, atlas and supply contracts, receipts and reload\n";
        // This loaded campaign carries two actual reef observations, the
        // recovered recorder and the calibrated keel. File both new branches.
        // The native loader restores position before the first grounding
        // tick. Use the exact same seeded-camp witness setup as travel()
        // above; production still requires the grounded on-foot service.
        restored.feet=restored.worldThreadSites.at(threads::Place::Camp);
        restored.precision=0;restored.zoom=restored.goalZoom=0.;
        restored.level=-1;restored.flying=false;restored.swimming.reset();
        restored.world.stream(floorCell(restored.feet),1);
        require(!restored.world.waterAt(restored.camera()),"restored camp is dry");
        restored.grounded=true;
        require(restored.fieldKitService(),"restored camp permits new expedition hand-in");
        const auto beforeNew=restored.progression.balance();
        restored.dispatchRow=4;restored.activateDispatch();restored.activateDispatch();
        restored.dispatchRow=6;restored.activateDispatch();restored.activateDispatch();
        require(restored.dispatchLog.has(Receipt::DeepLantern)&&restored.dispatchLog.has(Receipt::TrenchChart)&&
            restored.progression.balance()==beforeNew+38&&!restored.dispatchLog.compass(),
            "independent deep chapter and trench contract paid once from real discoveries");
        restored.setSurveyPage(SurveyPage::Dispatch);
        restored.map=true;restored.draw(1280,720);
        auto expanded=output;expanded+=".expanded-dispatch.ppm";restored.capture(expanded);
        // Optional modules use earned credits, are never required, and
        // each purchase can be stowed/re-enabled at camp without a charge.
        const auto moduleBalance=restored.progression.balance();
        for(int i=0;i<rifle_modules::Count;++i){
            const auto mod=rifle_modules::Module(i);
            restored.fieldKitRow=fieldkit::Count+i;restored.buyFieldKit();
            require(restored.rifleModules.owned(mod)&&restored.rifleModules.enabled(mod),"optional pulse module purchased");
            const auto paid=restored.progression.balance();
            restored.buyFieldKit();require(!restored.rifleModules.enabled(mod),"module stows at camp");
            restored.buyFieldKit();require(restored.rifleModules.enabled(mod)&&restored.progression.balance()==paid,"owned module refits free");
        }
        require(restored.progression.balance()==moduleBalance-46,"all three module costs charged exactly once");
        restored.setSurveyPage(SurveyPage::Workshop);restored.map=true;
        restored.draw(1280,720);
        auto workshop=output;workshop+=".pulse-workshop.ppm";restored.capture(workshop);
        restored.map=false;restored.armed=true;restored.aiming=true;restored.sightBlend=1.;
        // Same restored camp, same heading/position. The first-frame photo
        // previously caught a missing stream tile, not a physical shoreline.
        // The diagnostic waits for the real native mesh budget, no teleport
        // or fabricated geometry, and leaves gameplay/saves unchanged.
        const auto renderOnlyRevision=restored.world.revision();
        const auto renderOnlyFeet=restored.feet;
        const auto renderOnlyStock=restored.bag;
        const auto renderOnlyBalance=restored.progression.balance();
        restored.draw(1280,720);
        auto streaming=output;streaming+=".pulse-streaming.ppm";restored.capture(streaming);
        const auto coldPreviews=std::count_if(restored.chunks.begin(),restored.chunks.end(),[](const auto& entry){
            return entry.second.depth<0&&entry.second.streamPreview.vertices>0;
        });
        require(coldPreviews>0,"cold restored camp must submit admitted real roof previews");
        for(const auto& [tile,mesh]:restored.chunks)if(mesh.depth<0&&mesh.streamPreview.vertices){
            require(restored.world.tileReady(tile.x,tile.z) && !restored.world.meshVersion(tile) && !restored.world.exactMeshVersion(tile) &&
                mesh.streamPreview.terrainSurface && mesh.streamPreview.vertices==32*32*6,
                "cold roof preview must use bounded admitted natural terrain geometry");
        }
        restored.world.stream(floorCell(restored.feet),4);
        for(int warm=0;warm<50;++warm){
            restored.draw(320,180);
            if(warm>=15&&std::all_of(restored.chunks.begin(),restored.chunks.end(),
                [](const auto& entry){return entry.second.depth>=0;}))break;
        }
        restored.draw(1280,720);
        auto rifle=output;rifle+=".pulse-modules.ppm";restored.capture(rifle);
        require(restored.world.revision()==renderOnlyRevision&&restored.feet==renderOnlyFeet&&
            restored.bag==renderOnlyStock&&restored.progression.balance()==renderOnlyBalance,
            "restored-camp presentation never edits terrain, pose, stock or receipts");
        for(const auto& [_,mesh]:restored.chunks)
            require(mesh.depth<0||!mesh.streamPreview.vertices,"full art mesh must replace the temporary roof");
        std::cout<<"PASS restored-camp module witness: same camera with actual native stream warm-up; cold roof previews "<<coldPreviews<<"\n";
        restored.armed=restored.aiming=false;restored.sightBlend=0.;
        const auto expandedSave=temp/"dispatch-expanded.save";
        restored.saveFile=expandedSave;require(restored.save(),"save new receipt schema");restored.readOnly();
        Game expandedReload(renderer,data,expandedSave,true,true);expandedReload.readOnly();
        require(expandedReload.dispatchLog.has(Receipt::DeepLantern)&&expandedReload.dispatchLog.has(Receipt::TrenchChart)&&
            expandedReload.progression.balance()==beforeNew+38-46,"new optional ocean receipts survive campaign reload");
        for(int i=0;i<rifle_modules::Count;++i)require(expandedReload.rifleModules.owned(rifle_modules::Module(i))&&
            expandedReload.rifleModules.enabled(rifle_modules::Module(i)),"pulse module survives actual native campaign save");
        std::cout<<"PASS optional pulse modules: camp purchase, free swap, native workshop and save reload\n";
        std::cout<<"PASS expanded Keeper Dispatches: deep chapter, trench chart, UI and schema-2 reload\n";
    }
    {
        std::ofstream fixture(sample,std::ios::binary);
        fixture<<"FRONTIER 7\r\nmode 1\r\npos 0.5 29 -7.1 0 0 0\r\n"
            <<"bag "<<int(Dirt)<<" "<<(1000000LL*FullBlock)<<"\r\nend\r\n";
        fixture.close();
        Game portable(renderer,data,sample,true,true);
        require(!portable.saveFile.empty()&&portable.bag[Dirt]==999999LL*FullBlock&&!portable.dispatchLog.has(Receipt::Archive)&&
            !portable.dispatchLog.has(Receipt::TideChart)&&!portable.dispatchLog.has(Receipt::RepairSupply)&&
            !portable.rifleModules.owned(rifle_modules::Module::Optic),
            "Windows newlines and above-cap stored inventory survive loading");
        portable.readOnly();
    }
    {
        bool missingReturnProtected=false, completeReturnNormal=false, upgradedMagazineRestored=false,
            invalidReputationProtected=false;
        {
            const std::string damaged="FRONTIER 7\nmode 1\nmicro 0 1 24.5 5.01 5 0 0 0\nend\n";
            {std::ofstream fixture(sample,std::ios::binary);fixture<<damaged;}
            {
                Game recovered(renderer,data,sample,true,true);
                missingReturnProtected=recovered.saveRecovery&&recovered.saveFile.empty()&&recovered.level==1;
                recovered.ascend();
                missingReturnProtected=missingReturnProtected&&recovered.level==0&&
                    !recovered.layer(0,0).overlaps(recovered.innerFeet,recovered.innerSize(),recovered.hullHeight());
            }
            std::ifstream fixture(sample,std::ios::binary);
            missingReturnProtected=missingReturnProtected&&
                std::string(std::istreambuf_iterator<char>(fixture),{})==damaged;
        }
        {
            {std::ofstream fixture(sample);fixture<<"FRONTIER 7\nmode 1\n"
                <<"micro 0 1 24.5 5.01 5 0 0 0\nrope 0 24.5 5.01 5 0 0 0\nend\n";}
            Game complete(renderer,data,sample,true,true);
            completeReturnNormal=!complete.saveRecovery&&!complete.saveFile.empty()&&complete.level==1;
            complete.readOnly();
        }
        {
            {std::ofstream fixture(sample);fixture<<"FRONTIER 7\nmode 1\n"
                <<"rifleloaded 22\nriflemods 3 1 0\nbag "<<int(PulseRounds)<<" "<<30LL*FullBlock<<"\nend\n";}
            Game restored(renderer,data,sample,true,true);
            upgradedMagazineRestored=!restored.saveRecovery&&restored.magazineCapacity()==24&&restored.rifleLoaded==22;
            restored.readOnly();
        }
        {
            std::ostringstream record;
            record<<"FRONTIER 7\nmode 1\ngoblinreputation";
            for(std::size_t faction=0;faction<goblinReputation.size();++faction)record<<" 42";
            record<<"\ngoblinreputation 41 broken\nend\n";
            const std::string damaged=record.str();
            {std::ofstream fixture(sample,std::ios::binary);fixture<<damaged;}
            {
                Game recovered(renderer,data,sample,true,true);
                invalidReputationProtected=recovered.saveRecovery&&recovered.saveFile.empty()&&
                    std::all_of(recovered.goblinReputation.begin(),recovered.goblinReputation.end(),
                                [](int trust){return trust==42;});
            }
            std::ifstream fixture(sample,std::ios::binary);
            invalidReputationProtected=invalidReputationProtected&&
                std::string(std::istreambuf_iterator<char>(fixture),{})==damaged;
        }
        std::cout<<"Campaign recoveries: missing realm return "<<missingReturnProtected
                 <<", complete realm return "<<completeReturnNormal<<", upgraded magazine "<<upgradedMagazineRestored
                 <<", invalid faction reputation "<<invalidReputationProtected<<'\n';
        require(missingReturnProtected&&completeReturnNormal&&upgradedMagazineRestored&&invalidReputationProtected,
                "native realm, upgraded ammo and faction-state recovery");
    }
    {
        const std::string valid="FRONTIER 7\nmode 0\ngoblin 0 40 29 40 0 1 1\nend\n";
        const std::string duplicate="FRONTIER 7\nmode 0\ngoblin 0 40 29 40 0 1 1 1\n"
            "goblin 0 60 29 60 110 0 0 0\nend\n";
        const std::string malformed="FRONTIER 7\nmode 0\ngoblin 0 40 29 40 0 1 1 broken\nend\n";
        const auto verifyGuard=[&](const std::string& save,bool protect,bool expectGuard,bool witness){
            {std::ofstream fixture(sample,std::ios::binary);fixture<<save;}
            bool passed;
            {
                Game loaded(renderer,data,sample,true,true);
                const auto& guard=loaded.guards[0];
                passed=loaded.saveRecovery==protect&&loaded.saveFile.empty()==protect&&guard.ready==expectGuard&&
                    (!expectGuard||(guard.health==0&&guard.looted&&guard.fallenToWitness==witness));
                if(!protect)loaded.readOnly();
            }
            std::ifstream fixture(sample,std::ios::binary);
            return passed&&std::string(std::istreambuf_iterator<char>(fixture),{})==save;
        };
        const bool validSaved=verifyGuard(valid,false,true,false);
        const bool duplicateSaved=verifyGuard(duplicate,true,true,true);
        const bool malformedSaved=verifyGuard(malformed,true,false,false);
        std::cout<<"Goblin restore: legacy flags "<<validSaved<<", duplicate record "<<duplicateSaved
                 <<", damaged final flag "<<malformedSaved<<'\n';
        require(validSaved&&duplicateSaved&&malformedSaved,"goblin restore preserves looted guards and damaged saves");
    }
    {
        const auto verifyRoll=[&](std::string lines,bool protect,std::uint64_t expected,double wait){
            const std::string bytes="FRONTIER 7\nmode 0\n"+lines+"end\n";
            {std::ofstream fixture(sample,std::ios::binary);fixture<<bytes;}
            bool passed;
            {
                Game loaded(renderer,data,sample,true,false);
                passed=loaded.saveRecovery==protect&&loaded.saveFile.empty()==protect&&
                    loaded.lootState==expected&&loaded.rollCooldown==wait;
                if(!protect)loaded.readOnly();
            }
            std::ifstream fixture(sample,std::ios::binary);
            return passed&&std::string(std::istreambuf_iterator<char>(fixture),{})==bytes;
        };
        constexpr std::uint64_t defaultRoll=0x045e2e74bca829d3ULL;
        const bool legacy=verifyRoll("",false,defaultRoll,0.);
        const bool valid=verifyRoll("roll 18446744073709551615 1.25\n",false,
            std::numeric_limits<std::uint64_t>::max(),1.25);
        const bool duplicate=verifyRoll("roll 42 1.25\nroll 99 0\n",true,42,1.25);
        const bool partial=verifyRoll("roll 99 broken\n",true,defaultRoll,0.);
        const bool negative=verifyRoll("roll -1 0\n",true,defaultRoll,0.);
        const bool trailing=verifyRoll("roll 99 1 extra\n",true,defaultRoll,0.);
        std::cout<<"Reward roll restore: legacy "<<legacy<<", valid "<<valid<<", duplicate "<<duplicate
                 <<", incomplete "<<partial<<", negative "<<negative<<", trailing "<<trailing<<'\n';
        require(legacy&&valid&&duplicate&&partial&&negative&&trailing,"reward roll restore preserves damaged saves");
    }
    bool constructionChecks=true;
    {
        const std::string header="FRONTIER 7\nmode 0\nrigmode 1\n";
        const auto verifyConstruction=[&](std::string lines,bool protect,int expected){
            const std::string save=header+lines+"end\n";
            {std::ofstream fixture(sample,std::ios::binary);fixture<<save;}
            bool passed;
            {
                Game loaded(renderer,data,sample,true,true);
                const auto placed=loaded.devices.find(Cell{14,29,14});
                passed=loaded.saveRecovery==protect&&loaded.saveFile.empty()==protect&&
                    (expected==0 ? placed==loaded.devices.end() :
                    placed!=loaded.devices.end()&&placed->second.id==expected)&&!loaded.devices.contains(Port);
                if(!protect)loaded.readOnly();
            }
            std::ifstream fixture(sample,std::ios::binary);
            return passed&&std::string(std::istreambuf_iterator<char>(fixture),{})==save;
        };
        const std::string cell="dev 14 29 14 ";
        const std::string lamp=cell+std::to_string(Lamp)+" 1 0 1 0\n";
        const std::string retired="dev 0 29 11 "+std::to_string(Lamp)+" 1 0 1 0\n";
        const bool legacy=verifyConstruction(lamp+retired,false,Lamp);
        const bool conflict=verifyConstruction(lamp+cell+std::to_string(Cable)+" 1 0 1 0\n",true,Lamp);
        const bool invalid=verifyConstruction(cell+std::to_string(Lamp)+" 1 0 0 0\n",true,0);
        bool liveReload=false;
        {
            const std::string save=header+lamp+"end\n";
            {std::ofstream fixture(sample,std::ios::binary);fixture<<save;}
            Game loaded(renderer,data,sample,true,true);
            const Cell point{14,29,14};
            loaded.devices.insert_or_assign(point,Device{Cable});
            loaded.load();
            liveReload=!loaded.saveRecovery&&!loaded.saveFile.empty()&&loaded.devices.at(point).id==Lamp;
            if(!loaded.saveRecovery)loaded.readOnly();
        }
        std::cout<<"Construction restore: legacy "<<legacy<<", duplicate "<<conflict<<", invalid mount "<<invalid
                 <<", live reload "<<liveReload<<'\n';
        constructionChecks=legacy&&conflict&&invalid&&liveReload;
    }
    {
        const auto verifyGate=[&](std::string lines,bool protect,int anchor){
            const std::string save="FRONTIER 7\nmode 0\n"+lines+"end\n";
            {std::ofstream fixture(sample,std::ios::binary);fixture<<save;}
            bool passed;
            {
                Game loaded(renderer,data,sample,true,true);
                const auto& gate=loaded.gates[0];
                passed=loaded.saveRecovery==protect&&loaded.saveFile.empty()==protect&&
                    (anchor==0 ? !gate : gate&&gate->x==anchor);
                if(!protect)loaded.readOnly();
            }
            std::ifstream fixture(sample,std::ios::binary);
            return passed&&std::string(std::istreambuf_iterator<char>(fixture),{})==save;
        };
        const bool valid=verifyGate("gate 0 0\n",false,0);
        const bool conflict=verifyGate("gate 0 1 55 30 45\ngate 0 0\n",true,55);
        const bool invalid=verifyGate("gate 0 1 55 30 45\ngate 1 3 40 30 45\n",true,55);
        std::cout<<"Portal restore: removed "<<valid<<", duplicate "<<conflict<<", invalid presence "<<invalid<<'\n';
        require(constructionChecks&&valid&&conflict&&invalid,"native construction and portal restore preserve damaged saves");
    }
    bool recoveryCaptured=false;
    for(const auto damaged:{
            "FRONTIER 7\nmode 1\nscout1 invalid\nend\n",
            "FRONTIER 7\nmode 1\nrifle_modules 1 1 2\nend\n",
            "FRONTIER 7\nmode 1\nrifle_modules 1 1 1\nrifle_modules 1 2 2\nend\n",
            "FRONTIER 7\nmode 1\nkeeper_dispatch 1 8\nend\n",
            "FRONTIER 7\nmode 1\nkeeper_dispatch 1 1\nkeeper_dispatch 1 2\nend\n",
            "FRONTIER 7\nmode 1\npos broken\nend\n",
            "FRONTIER 7\nmode 1\nseed -1\nend\n",
            "FRONTIER 7\nmode 1\nedit broken\nend\n",
            "FRONTIER 7\nmode 1\nend extra\n",
            "FRONTIER 7\nmode 1\nend\nbag 1 16777216\n",
            "FRONTIER 7\nmode 1\nmode 0\nend\n",
            "FRONTIER 7\nmode 1\nstate 1 0 incomplete\nend\n",
            "FRONTIER 7\nmode 1\nmicro 0 1 nowhere\nend\n",
            "FRONTIER 7\nmode 1\nrope 0 2 2 2 0 0 0\nrope 0 4 2 4 0 0 0\nend\n",
            "FRONTIER 7\nmode 1\ntiny 0 0 2 2 2 broken\nend\n",
            "FRONTIER 7\nmode 1\ntinyarch 0 0 1 broken\nend\n",
            "FRONTIER 7\nmode 1\nbag 2 16777216\nbag 2 0\nend\n"}){
        {std::ofstream fixture(sample);fixture<<damaged;}
        {Game recovered(renderer,data,sample,true,true);
         require(recovered.saveFile.empty()&&recovered.saveRecovery,"damaged save opened in visible recovery");
         recovered.statusTime=0;
         require(recovered.saveRecovery,"recovery warning does not expire with the ordinary toast");
         if(!recoveryCaptured){
             recovered.enableWorldPicker("Recovered world");
             recovered.paused=true;
             recovered.draw(640,360);
             auto notice=output;notice+=".recovery.ppm";recovered.capture(notice);
             recoveryCaptured=true;
         }}

        std::ifstream file(sample);
        require(std::string(std::istreambuf_iterator<char>(file),{})==damaged,
            "damaged world is preserved byte-for-byte after shutdown");
    }
    std::filesystem::remove_all(temp);
    key(M);key(Right);
    draw(1280,720);
    capture(output);
    draw(320,180);
    auto compact=output;compact+=".compact.ppm";capture(compact);
    const auto compactLayout=field_ui::panel(SurveyPage::Journal,320,180);
    const auto compactClose=compactLayout.close();
    settingsClick(compactClose.x+compactClose.w*.5f,compactClose.y+compactClose.h*.5f,320,180);
    require(wantsCapture(),"compact journal close button agrees with drawable scale");
    std::cout<<"PASS Keel Survey: optional second dive, real plate and desk interactions, permanent trim and reload\n";
    std::cout<<"PASS native field stations, wreck and moving shoals, optional stories, workshop purchases and save receipts; Small Road rubbing persistent camp warning beacon and chart desk log\n";
}

void Game::verifyCampaignScout(){
    const auto check=[](bool yes,const char* why){if(!yes)throw std::runtime_error(why);};
    const auto wet=[&](Vec at){return world.waterAt(at);};
    const auto clear=[&](Box area){return scoutClear(area);};
    const auto path=[&](Vec a,Vec b){return scoutPath(a,b);};
    const auto before=world.revision();
    const auto start=[&]()->std::optional<Vec>{
        // Scan the real default seeded campaign, not a fake game texture
        // or a water volume added for the test.
        for(Vec center:{Vec{},Vec{96,0,0},Vec{-96,0,0},Vec{0,0,96},Vec{0,0,-96}}){
            world.stream(floorCell(center+Vec{0,23,0}),2);
            for(int r=4;r<=44;r+=4)
                for(int ix=-r;ix<=r;ix+=4)for(int iz=-r;iz<=r;iz+=4){
                    if(std::max(std::abs(ix),std::abs(iz))!=r)continue;
                    const Vec p=center+Vec{ix+.5,22.02,iz+.5};
                    if(!wet(p+Vec{0,1.03,0}) || overlapsField(p,1))continue;
                    campaign_sub::State probe;
                    if(campaign_sub::moor(probe,p,0,wet,clear,path))return p;
                }
        }
        return {};
    }();
    check(start.has_value(),"no navigable water near the seeded campaign test regions");
    feet=*start;yaw=0;pitch=0;
    movement(1./60.,{});
    check(swimming.active && scoutSub.position.has_value(),"campaign swimmer did not find a scout");
    const Vec dock=*scoutSub.position;
    const auto startingSwim=feet;
    // Swim normally to the interaction radius. Do not teleport to the hatch.
    for(int i=0;i<500 && !campaign_sub::canBoard(scoutSub,feet,path);++i){
        const Vec heading=unit(dock-feet);
        yaw=std::atan2(heading.x,-heading.z);
        Motion stroke;stroke.ahead=1.;
        movement(1./60.,stroke);
    }
    check(length(feet-startingSwim)>.2&&swimming.active,"failed to swim to scout hull");
    draw(800,480);
    check(scoutHull.vertices>0,"scout hull did not upload");
    controllerInteractOrAscend();
    check(scoutSub.piloting && !swimming.active,"controller interact did not board from campaign swimming");
    // Exercise the actual vehicle control adapter, using the real
    // boarded Scout. Restore test setup before ordinary helm checks.
    const double oldYaw=yaw,oldPitch=pitch;const bool oldVehicle=gyroVehicleEnabled;
    gyroVehicleEnabled=true;
    check(gyroVehicleAllowed()&&!gyroAimAllowed(),"Scout gyro context overlaps weapon aim");
    applyGyroVehicle(.04,-.07,.03);
    check(std::abs(std::remainder(yaw-oldYaw,2.*Pi))>.045&&gyroDiveTrim<-.1,
          "gyro yaw/roll steering and pitch trim not connected");
    resetGyroVehicle();check(gyroDiveTrim==0.,"lost gyro context leaves thrust trim");
    gyroVehicleEnabled=oldVehicle;yaw=oldYaw;pitch=oldPitch;
    const auto helmStart=*scoutSub.position;
    for(int i=0;i<60;++i)movement(1./60.,{});
    check(length(*scoutSub.position-helmStart)>.008 &&
          std::abs(scoutSub.position->y-helmStart.y)<1e-8 &&
          length(scoutSub.velocity)<.72,"idle helm did not drift at safe egress speed");
    Motion pilot;pilot.ahead=-.42;pilot.rise=-.4;
    for(int i=0;i<100;++i)movement(1./60.,pilot);
    check(length(*scoutSub.position-dock)>.35 && world.waterAt(*scoutSub.position) &&
          scoutClear(campaign_sub::hull(*scoutSub.position)),"helm did not move the scout in clear water");
    key(platform::E);
    check(scoutSub.piloting,"a moving scout permitted unsafe exit");
    draw(800,480);
    check(scoutHelm.vertices>0,"scout helm did not upload");
    for(int i=0;i<150;++i)movement(1./60.,{});
    controllerInteractOrAscend();
    movement(1./60.,{});
    check(!scoutSub.piloting&&swimming.active&&!overlapsField(feet,1.),"controller exit did not return to a safe swim");
    check(before==world.revision(),"scout gameplay edited the native campaign terrain");
    const auto directory=std::filesystem::temp_directory_path()/
        ("scale-scout-save-check-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(directory),"cannot reserve a disposable scout test save");
    struct Cleanup { std::filesystem::path path; ~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);} } cleanup{directory};
    saveFile=directory/"scout-test.save";
    const Vec parked=*scoutSub.position,swimmer=feet;
    const double heading=scoutSub.yaw;
    check(save(),"failed to save a parked scout");
    scoutSub.reset();
    load();
    check(scoutSub.position && length(*scoutSub.position-parked)<1e-7 &&
        std::abs(scoutSub.yaw-heading)<1e-8 && !scoutSub.piloting && length(feet-swimmer)<1e-7,
        "parked scout position or player swim position did not survive reload");
    // A remotely parked scout must not be invalidated before the player
    // returns to locally loaded water.
    feet=Vec{0.5,29,-7.1};
    checkRestoredScout();
    check(scoutSub.awaitingWaterCheck && scoutSub.position,"distant craft disappeared before its tiles loaded");
    feet=swimmer;
    world.stream(floorCell(feet),1);
    movement(1./60.,{});
    check(!scoutSub.awaitingWaterCheck && scoutSub.position,"nearby restored hull did not revalidate");
    key(platform::M);
    check(map,"Survey Map did not open after scout reload");
    check(canBoardScout(),"scout hatch guide must agree with the available board action");
    key(platform::Enter);
    check(scoutReturnTracked&&!map,"keyboard or controller can pin the parked scout");
    key(platform::M);
    draw(800,480);
    const auto toggle=field_ui::panel(SurveyPage::Map,800,480,true,surveyReady).scoutButton();
    surveyClick(toggle.x+toggle.w*.5f,toggle.y+toggle.h*.5f,800,480);
    check(!scoutReturnTracked&&map,"mouse can hide the scout without touching the quest pin");
    key(platform::Enter);
    check(scoutReturnTracked&&!map,"return beacon can be repinned");
    draw(800,480);
    key(platform::E);
    check(scoutSub.piloting,"keyboard did not board restored scout");
    const auto bareExit=scoutSaveFeet();
    auto obstacle=floorCell(bareExit);
    if(bareExit.y-obstacle.y>=.92)++obstacle.y;
    check(!devices.contains(obstacle),"scout test furniture position already occupied");
    devices.emplace(obstacle,Device{Plank,false});
    check(!world.overlaps(bareExit,1.,PlayerHeight)&&overlapsField(bareExit,1.,PlayerHeight),
          "scout test fixture did not obstruct the original egress with a placed plank");
    const auto safeExit=scoutSaveFeet();
    check(length(safeExit-*scoutSub.position)>campaign_sub::HullRadius,"helm save wrote the pilot seat as player spawn");
    check(!overlapsField(safeExit,1.,PlayerHeight),"helm save chose a spawn intersecting placed furniture");
    check(save(),"failed to save while aboard");
    load();saveFile.clear();
    check(scoutSub.position && !scoutSub.piloting && length(*scoutSub.position-parked)<1e-7 &&
          length(feet-safeExit)<1e-7 && !overlapsField(feet,1.),"helm reload did not separate swimmer and hull");
    std::cout<<"PASS scout save: parked pose, deferred remote validation, Survey Map, and safe helm reload\n";
    std::cout<<"PASS native scout: seeded water at "<<start->x<<","<<start->y<<","<<start->z
             <<"; swim, draw hull, controller board, pilot, draw helm, guarded exit, swim\n";
}

void Game::verifyModern(const std::filesystem::path& data){
    using namespace platform;
    auto check=[](bool condition,const char* name){if(!condition)throw std::runtime_error(std::string("v0.6.0 test: ")+name);};
    check(modernWorld && world.seed && bag[PulseRifle]==FullBlock &&
        devices.at({-2,29,-4}).id==North,"starter rifle, North and procedural seed");
    check(!bag[QuartzSight] && !visibleRecipe(19),"starter does not require a separate sight");

    // Regression: the CPU hit ray and the shader camera basis must agree
    // throughout the supported vertical range, including yaw wrap.
    for(int h=-180;h<=180;h+=3)for(int v=-154;v<=154;v+=2){
        const double heading=h*Pi/180.,slope=v*.01;
        const auto f=aimFrame(heading,slope);
        const auto ray=viewDirection(heading,slope);
        check(std::abs(length(f.forward)-1)<1e-12 &&
              std::abs(length(f.right)-1)<1e-12 &&
              std::abs(length(f.up)-1)<1e-12,"aim basis unit length");
        check(std::abs(dot(ray,f.right))<1e-12 &&
              std::abs(dot(ray,f.up))<1e-12 &&
              std::abs(dot(ray,f.forward)-1)<1e-12,"camera ray projects to screen center");
        check(length(cross(f.right,f.forward)-f.up)<1e-12,"camera basis handedness");
    }
    {
        double h=Pi-.01,v=1.53;
        check(applyAimDelta(h,v,.03,.1) && h<0 && v==AimPitchLimit,
              "aim wraps yaw and saturates upward pitch");
        check(applyAimDelta(h,v,-.03,-.02) && h>0 && v<AimPitchLimit,
              "aim immediately leaves pitch limit when reversed");
        const double savedH=h,savedV=v;
        check(!applyAimDelta(h,v,std::numeric_limits<double>::infinity(),0) &&
              h==savedH && v==savedV,"invalid input cannot poison the camera");
    }

    key(X);check(armed && weapon==PulseRifle && sightOn,"starter rifle has an integrated sight");
    key(Z);check(sightOn,"permanent sight cannot be removed");
    check(rifleLoaded==std::min(RifleMagazineCapacity,int(bag[PulseRounds]/FullBlock)),
          "starter rifle magazine does not claim more loaded rounds than inventory");
    const auto testAmmo=bag[PulseRounds];
    const int testLoaded=rifleLoaded;
    rifleLoaded=0;
    fire();check(rifleLoaded==0 && bag[PulseRounds]==testAmmo,"empty rifle cannot fire before reload");
    controllerContextAction();
    check(rifleReloadRemaining>0 && bag[PulseRounds]==testAmmo,"controller X starts real ammo-conserving reload");
    rifleReloadRemaining=.01;update(.02,{});
    check(rifleLoaded==std::min(RifleMagazineCapacity,int(testAmmo/FullBlock)),
          "rifle reload uses actual available ammunition");
    rifleLoaded=testLoaded;bag[PulseRounds]=testAmmo;
    key(X);check(!armed,"rifle can still be holstered");
    controllerContextAction();
    check(crafting,"controller X opens camp crafting when rifle is holstered");
    crafting=false;
    flying=true;
    wheel(0.5);movement(1.0/60,{});
    check(precision==0,"partial scroll waits for a complete detent");
    wheel(0.5);movement(1.0/60,{});
    check(precision==1 && body()==0.25,"one complete scroll selects the first discrete tier");
    wheel(20);movement(1.0/60,{});
    check(precision==FineDepth && body()*subdivisions(FineDepth)==1 &&
        World::playerBox({},body()).hi.y*subdivisions(FineDepth)==1.5,
        "Delbert's standing collider is one and a half blocks at the deepest tier");
    const double scaled=mobility::scaledSpeed(body(),false,true,false,true);
    const double walk=mobility::scaledSpeed(body(),false,true,false,false);
    check(scaled/walk<1.9 && scaled/body()<11,"tiny sprint has no absolute speed boost");
    wheel(-20);movement(1.0/60,{});
    check(precision==0 && body()==1,"wheel returns to the normal tier");
    flying=false;
    const auto previous=lootState;
    key(G);check(lootState!=previous && rollCooldown>0,"G rolls a reward");
    const auto rolled=lootState;
    key(G);check(lootState==rolled,"roll cooldown is respected");

    bool grassChecked=false;
    for(int z=-13;z<=16 && !grassChecked;z++)for(int x=-18;x<=18 && !grassChecked;x++){
        const auto* grass=world.roof({x,0,z});
        if(!grass)continue;
        const int y=int(std::ceil(grass->high()))-1;
        if(world.sample(0,{x,y,z}).id!=Grass)continue;
        const double height=grass->height(0.31,0.58);
        const Vec point{x+0.31,height,z+0.58};
        const auto pick=world.ray(point+Vec{0,0.35,0},{0,-1,0},0,0.70);
        auto step=world.sweep(point+Vec{0,0.10,0},0.001,1,-0.20);
        check(pick && pick->id==Grass && std::abs(pick->distance-0.35)<1e-7 &&
            std::abs(step+0.10)<0.001 && !world.overlaps(point+Vec{0,0.01,0},0.001),
            "starter grass uses its rendered height for picking and movement");
        grassChecked=true;
    }
    check(grassChecked,"the starter area has a contoured grass test surface");

    world.stream({320,45,319},2);
    const auto* original=world.roof({319,0,319});
    const auto* next=world.roof({320,0,319});
    check(original && next && std::abs(original->height(1,0.37)-next->height(0,0.37))<1e-9,
         "continuous terrain shares boundary vertices across chunks");
    const Vec originalSpot{319.38,original->height(.38,.28),319.28};
    const Cell originalStart=floorCell(originalSpot+Vec{0,.42,0});
    if(world.treeThroughRoof(originalStart)){
        const auto obstruction=world.ray(originalSpot+Vec{0,.42,0},{0,-1,0},0,.84);
        check(obstruction && obstruction->id==Timber && obstruction->distance==0,
              "the original slope fixture starts inside rooted timber");
    }
    // The modern forest can occupy the old fixed slope fixture. Select an
    // exposed soil patch from authoritative material and roof ownership,
    // independently of the ray/sweep results being tested below.
    Cell column{};
    const TerrainRoof* profile=nullptr;
    for(int z=300;z<=340 && !profile;++z){
        const Cell candidate{319,0,z};
        const auto* roof=world.roof(candidate);
        if(!roof || roof->high()-roof->low()<.02)continue;
        bool clear=true;
        for(double u:{.38,.58}){
            const double height=roof->height(u,.28);
            const int bed=int(std::floor(std::nextafter(height,-1e30)));
            const Cell ground{candidate.x,bed,z};
            const auto part=world.sample(0,ground);
            if(!part.solid() || world.leafRoof({ground,0,part.id})!=roof)clear=false;
            for(int y=bed-1;y<=int(std::ceil(height+.9));++y){
                const Cell cell{candidate.x,y,z};
                const auto material=world.sample(0,cell).id;
                if(world.naturalTree(cell) || material==Timber || material==Leaves || material==Water)
                    clear=false;
                if(y>bed && material!=Air && world.leafRoof({cell,0,material})!=roof)
                    clear=false;
            }
        }
        if(clear){column=candidate;profile=roof;}
    }
    check(profile!=nullptr,"seeded seam has an unobstructed contoured slope");
    const double h=profile->height(0.38,0.28);
    const Vec spot{column.x+.38,h,column.z+.28};
    std::cout<<"Exposed slope witness: "<<spot.x<<" "<<spot.y<<" "<<spot.z<<"\n";
    const auto ray=world.ray(spot+Vec{0,0.42,0},{0,-1,0},0,0.84);
    check(ray && std::abs(ray->distance-0.42)<2e-7,"mining ray reaches the rendered slope");
    check(world.overlaps(spot-Vec{0,0.05,0},0.01) && !world.overlaps(spot+Vec{0,0.05,0},0.01),
        "the movement hull agrees with the visible slope");
    const auto floor=world.sweep(spot+Vec{0,0.45,0},0.006,1,-0.9);
    check(floor<-.44 && floor>-.46,"downward collision lands on the slope");
    std::optional<Hit> detail;
    const double cellSize=1.0/subdivisions(FineDepth);
    detail=world.ray(spot+Vec{0,cellSize*2,0},{0,-1,0},FineDepth,cellSize*4);
    check(detail && std::abs(detail->distance-cellSize*2)<1e-7,"a fine ray resolves the same slope");
    check(world.apply({detail->level,detail->cell,Air})<0 &&
        !world.sample(detail->level,detail->cell).amount,"small edits remove the targeted solid cell");
    const Vec adjacent{column.x+.58,profile->height(0.58,0.28),column.z+.28};
    const auto intact=world.ray(adjacent+Vec{0,0.42,0},{0,-1,0},0,0.84);
    check(intact && std::abs(intact->distance-0.42)<2e-7 &&
        !world.overlaps(adjacent+Vec{0,0.05,0},0.01),"a microscopic cut leaves the surrounding slope intact");
    check(world.apply({detail->level,detail->cell,Quartz})>0 &&
        world.sample(detail->level,detail->cell).id==Quartz,"the excavated chip accepts a placed material");

    // The old crystal test assumed air at a fixed canopy coordinate.
    // Select a genuinely empty 7-cell stencil independently of shape/ray.
    const auto emptyStencil=[&](Cell p){
        if(world.sample(0,p).id!=Air)return false;
        for(const auto side:Sides)if(world.sample(0,p+side).id!=Air)return false;
        return true;
    };
    Cell stone{318,61,317};
    if(!emptyStencil(stone)){
        bool found=false;
        for(int y=60;y<=63 && !found;++y)for(int z=300;z<=340 && !found;++z)
            for(int x=312;x<=326 && !found;++x)
                if(emptyStencil({x,y,z})){stone={x,y,z};found=true;}
        check(found,"isolated crystal has an unobstructed physical stencil");
    }
    world.apply({0,stone+Cell{0,-1,0},Stone});
    world.apply({0,stone,Quartz});
    check(world.shapedPiece({stone,0,Quartz}).has_value(),"an isolated quartz block forms a shaped crystal");
    const Vec corner=stone.v()+Vec{0.04,0.91,0.04};
    check(!world.ray(corner+Vec{0,0.17,0},{0,-1,0},0,0.20) && !world.overlaps(corner,0.03),
        "mining and collision pass through a beveled crystal corner");
    const Vec inside=stone.v()+Vec{0.51,0.50,0.51};
    check(world.ray(inside+Vec{0,0.72,0},{0,-1,0},0,0.95).has_value() &&
        world.overlaps(inside,0.04),"the visible core of the crystal remains solid");

    // Encounter with the physical miniature citadel, not the old metre-sized
    // surface fortress. All positions, ranges and combat are tier-eight.
    const double fortUnit=settlement::Fortress::cell;
    // This legacy encounter predates streamed settlement construction.
    // Build the same fixed deterministic territory used by the patrol
    // witness, then exercise the actual guard update and combat paths.
    settlement::Territories::installVillage(world,*world.seed,0);
    territoryReady=true;territoryBuildStage=1;territoryOrder[0]=0;
    activeGoblinVillage=0;
    feet=settlement::Fortress::point(18,1.01,17,*world.seed);
    zoom=goalZoom=FineDepth;precision=FineDepth;witness.active=false;
    world.stream(floorCell(feet),2);
    for(int i=0;i<130;i++)updateGoblin(1.0/60);
    auto& guard=goblin();
    check(guard.alert && length(guard.feet-guardChest())<2.1*fortUnit,
        "tier-eight goblin guards its chest when a shrunken player approaches");
    auto aim=[&](Vec point){
        const auto d=point-camera();
        yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));focus();
    };
    aim(guardChest()+Vec{0,0.34*fortUnit,0});
    check(useGoblinChest() && !guard.looted,"nearby living goblin locks its chest");
    weapon=PulseRifle;armed=true;
    aim(guard.feet+Vec{0,0.8*fortUnit,0});
    // Exercise the actual interaction path at the same clear, microscopic
    // encounter used by the ballistic regression. No parser-only substitute.
    {
        const auto savedStone=bag[Stone],savedIron=bag[Iron];
        const bool priorDefending=guard.defending;
        armed=false;guard.defending=false;
        bag[Stone]=3*FullBlock;bag[Iron]=0;
        check(goblinSocialTarget()==guardId(0),"peaceful interaction targets the living guardian");
        using goblin_social::Kind;
        key(platform::E);
        check(guard.socialPending&&guard.socialGesture.kind==Kind::Welcome&&
              status.find("Sentinel: Hands where I can see them.")==0&&
              bag[Stone]==3*FullBlock&&bag[Iron]==0,"keyboard greeting offers trade without charging");
        armed=true;key(platform::E);
        check(!guard.socialPending&&guard.socialGesture.kind==Kind::None&&bag[Iron]==0,
              "drawing a weapon cancels the pending deal and pose, not the inventory");
        armed=false;controllerInteractOrAscend();
        check(guard.socialPending&&guard.socialGesture.kind==Kind::Welcome&&bag[Iron]==0,
              "controller can greet again after holstering");
        controllerInteractOrAscend();
        check(!guard.socialPending && guard.socialGesture.kind==Kind::Deal &&
              bag[Stone]==0 && bag[Iron]==FullBlock,"confirmed goblin exchange credits North-compatible iron");
        key(platform::E);
        check(status.find("Sentinel: I know those footsteps.")==0,
              "a successful trade earns a familiar greeting");
        key(platform::E);
        check(guard.socialGesture.kind==Kind::Decline&&bag[Iron]==FullBlock,
              "unfunded repeat produces a declined gesture without duplicate reward");
        check(goblinReputation[settlement::Territories::faction(0)]==3,
              "greeting and trade advance bounded faction reputation");
        std::cout<<"PASS goblin social gestures: keyboard greeting, armed cancellation, controller trade and refusal\n";
        bag[Stone]=savedStone;bag[Iron]=savedIron;
        guard.defending=priorDefending;guard.socialUntil=0.;guard.socialPending=false;guard.socialGesture.cancel();
        armed=true;
    }
    check(rifleLoaded>=2 && bag[PulseRounds]>=2*FullBlock,"guard encounter has two loaded rounds");
    const auto guardShotStart=shotSequence;
    const auto guardAmmoStart=bag[PulseRounds];
    const int previousGuardDamageLevel=damageLevel;
    damageLevel=0;
    check(guard.health==110,"recoil scenario starts with an unwounded guard");
    fire();
    check(guard.health==25 && length(guard.impact.pose(guard.visualClock+.045))>.9 &&
          length(guard.impact.pose(guard.visualClock+.28))==0.,
          "nonlethal rifle hit starts and recovers directional guard recoil");
    fire();
    damageLevel=previousGuardDamageLevel;
    check(guard.impact.at<0.,"lethal hit clears recoil for the fall animation");
    check(shotSequence==guardShotStart+2 && bag[PulseRounds]==guardAmmoStart-2*FullBlock &&
          guard.health==0,"rifle shots defeat the chest guard");
    armed=false;
    // The chest now has a three-guardian party. Preserve the old primary
    // rifle-hit test and explicitly mark the other two defeated before looting.
    goblin(1).health=goblin(2).health=0;
    aim(guardChest()+Vec{0,0.34*fortUnit,0});
    check(useGoblinChest() && guard.looted,"the chest opens after the guard is defeated");
    const auto ammo=bag[PulseRounds];
    useGoblinChest();
    check(bag[PulseRounds]==ammo,"the chest pays out once");
    auto& hold=layer(0,6);
    check(settlement::site(6)==nullptr && hold.at({42,6,35})!=Lodestone,
        "deepest realm no longer contains the miniature goblin fortress");
    // Use the actual entry point, not a fixed position that can be solid
    // in the inhabited realm generator. Recovering from an overlap resets
    // the requested zoom; verify the fixture is clear before wheel input.
    level=6;family=0;innerFeet=micro::Arrival;innerZoom=innerGoal=0;
    check(!hold.overlaps(innerFeet,innerSize(),hullHeight()),
          "deepest realm arrival is clear");
    check(wantsCapture(),"hidden realm accepts gameplay input");
    flying=true;wheel(3);
    check(innerGoal==3,"three scroll detents request three hidden realm tiers");
    moveMicro(1.0/60,{});
    check(realmTier()==3 && innerSize()*subdivisions(realmTier())==1,
        "hidden realms use the same exact scale-size ratio");

    family=level=-1;flying=false;zoom=goalZoom=3;precision=3;
    for(int gate=0;gate<2;gate++){
        if(!gates[gate])gates[gate]=micro::Entrances[gate];
        feet=*gates[gate];
        check(descend(false) && family==gate && level==0 && realmTier()==0,
            "the surface portal enters the correct fresh hidden realm");
        for(int depth=0;depth<6;depth++){
            if(settlement::site(depth)){
                innerFeet=settlement::Pocket.guard+Vec{0,0.01,0};
                for(int i=0;i<210;i++)updateGoblin(1.0/60);
                check(goblin().alert && length(goblin().feet-settlement::Pocket.chest)<2.1,
                    "each hidden camp guard reaches its own chest");
            }
            innerFeet=micro::Descent;
            innerZoom=innerGoal=1;
            check(descend(false) && level==depth+1 && realmTier()==0,
                "a fresh expedition can descend through all seven layers");
        }
        check(!descend(false) && level==6,"the deepest realm stays playable at its final portal");
        family=level=-1;
    }

    zoom=goalZoom=0;precision=0;
    level=family=-1;flying=false;feet={40.5,61.001,88.5};yaw=Pi/2;pitch=0;
    world.stream(floorCell(feet),2);
    for(int x=47;x<=52;x++)for(int z=86;z<=90;z++)world.apply({0,{x,60,z},Stone});
    witness={};witness.family=family;witness.level=level;witness.active=true;
    witness.feet={49.5,64,88.5};
    // Frozen failing fixture: log actual geometry before making any correction.
    const auto terraTrace=[&](const char* stage){
        const double width=4.15*body();
        const auto box=World::playerBox(witness.feet,width,2.25/4.15);
        const auto tile=parent(floorCell(witness.feet),32);
        std::cerr<<"TERRA "<<stage<<" seed="<<*world.seed<<" feet="<<witness.feet.x<<","<<witness.feet.y<<","<<witness.feet.z
            <<" scale="<<body()<<" witnessScale="<<witness.scale<<" dt="<<1.0/60<<" fallSpeed="<<witness.fallSpeed
            <<" falling="<<witness.falling<<" active="<<witness.active<<" climbing="<<witness.climbing
            <<" groundedPose="<<witness.groundedPose<<" immortal=true"<<" capture="<<wantsCapture()
            <<" hull="<<box.lo.x<<","<<box.lo.y<<","<<box.lo.z<<" -> "<<box.hi.x<<","<<box.hi.y<<","<<box.hi.z
            <<" overlap="<<overlapsField(witness.feet,width,2.25/4.15)
            <<" sweep="<<sweepField(witness.feet,width,1,-19.0/7200*body(),2.25/4.15)
            <<" worldRevision="<<world.revision()<<" macro="<<world.meshVersion(tile)<<" exact="<<world.exactMeshVersion(tile)<<"\n";
        world.visitMatter(box,[&](Leaf leaf){
            std::cerr<<"TERRA hull leaf "<<leaf.position.x<<","<<leaf.position.y<<","<<leaf.position.z
                <<" tier="<<leaf.level<<" id="<<materialName(leaf.material)
                <<" roof="<<bool(world.leafRoof(leaf))<<" shaped="<<bool(world.shapedPiece(leaf))
                <<" edited="<<world.altered(parent(leaf.position,subdivisions(leaf.level)))<<"\n";
            return true;
        });
        for(double dx:{-.9,0.,.9})for(double dz:{-.9,0.,.9}){
            const auto hit=world.ray(witness.feet+Vec{dx*body(),.01*body(),dz*body()},{0,-1,0},0,6*body());
            std::cerr<<"TERRA support "<<dx<<","<<dz<<" "<<(hit?materialName(hit->id):"miss")
                <<" distance="<<(hit?hit->distance:-1)<<"\n";
        }
    };
    terraTrace("original occupied fixture");
    check(overlapsField(witness.feet,4.15,2.25/4.15) &&
          sweepField(witness.feet,4.15,1,-.002,2.25/4.15)==0,
          "the original falling fixture intersects generated forest matter");
    // The prior authored fixtures were open air before the tall seeded forest.
    // Construct the controlled air volume explicitly, in this temporary
    // acceptance world only. Never remove these trees in the live generator.
    const auto clearTestVolume=[&](Cell lo,Cell hi){
        for(int z=lo.z;z<=hi.z;++z)for(int x=lo.x;x<=hi.x;++x)
            for(int y=lo.y;y<=hi.y;++y)
                if(world.sample(0,{x,y,z}).amount)world.apply({0,{x,y,z},Air});
    };
    clearTestVolume({38,61,84},{54,70,93});
    for(int x=47;x<=52;x++)for(int z=86;z<=90;z++)
        world.apply({0,{x,60,z},Stone,{},true});
    check(!overlapsField(witness.feet,4.15,5./4.15),
          "falling witness starts with clear standing hull");
    check(std::abs(sweepField(witness.feet,4.15,1,-.002,2.25/4.15)+.002)<1e-10,
          "unsupported witness has no immediate downward obstruction");
    terraTrace("clear before");
    updateWitness(1.0/60);
    terraTrace("clear after");
    check(witness.falling && witness.feet.y<64,"unsupported witness starts falling");
    for(int i=0;i<90;i++)updateWitness(1.0/60);
    check(!witness.falling && std::abs(witness.feet.y-61)<0.0001,
        "the witness lands on the ledge without entering solid terrain");

    // The seeded Terra-scale gameplay fixture above already proved real
    // presence and collision. Exercise its production damage entry point,
    // independent of the obsolete metre-sized guardian fixture in verifyHorror.
    {
        const auto live=witness;
        const double caution=witnessCaution;
        for(int event=0;event<1000000;++event){
            const int amount=event%4==0?85:event%4==1?185:event%4==2?24:2147483647;
            damageWitness(amount);
            check(witness.active && witness.feet==live.feet &&
                  witness.horror.mode==live.horror.mode &&
                  std::isfinite(witness.rage) && witness.rage>=0 && witness.rage<=1 &&
                  std::isfinite(witnessCaution) && witnessCaution>=0 && witnessCaution<=1,
                  "modern immortal Witness survives repeated gameplay damage without losing presence");
        }
        witness=live;witnessCaution=caution;
        std::cout<<"Immortality: 1000000 gameplay impact events passed.\n";
    }

    feet={99.5,59.001,97.5};yaw=-Pi/2;
    world.stream(floorCell(feet),2);
    // Explicit authored corridor, rather than assuming the modern canopy
    // leaves the old fixed low-ceiling navigation fixture empty.
    clearTestVolume({97,59,86},{138,66,106});
    for(int x=103;x<=136;x++)for(int z=88;z<=104;z++){
        world.apply({0,{x,58,z},Stone,{},true});
        world.apply({0,{x,62,z},Stone,{},true});
    }
    witness.feet={132.5,59.001,97.5};witness.heading=-Pi/2;
    double distanceWalked=0;
    for(int i=0;i<45;i++){
        const Vec previous=witness.feet;
        updateWitness(1.0/60);
        distanceWalked+=length(witness.feet-previous);
        if(!witness.crouched || witness.climbing || witness.falling || world.overlaps(witness.feet,4.15,2.25/4.15)){
            std::cerr<<"Crouch frame "<<i<<" stance "<<witness.crouched<<" climbing "<<witness.climbing
                <<" falling "<<witness.falling<<" contact "<<witness.groundedPose<<" blocked "
                <<world.overlaps(witness.feet,4.15,2.25/4.15)<<" feet "<<witness.feet.x<<","<<witness.feet.y
                <<","<<witness.feet.z<<"\n";
            check(false,"low ceiling keeps the walking witness crouched and out of solid terrain");
        }
    }
    check(distanceWalked>2.5 && witness.groundedPose,
        "the crouching witness advances and maintains limb contacts through the low passage");

    // The roof leaves crawling clearance but prevents a climb over the wall.
    // Start against it and require a continuous route past one of its ends.
    feet={108.5,58.001,135.5};yaw=Pi/2;pitch=0;
    world.stream(floorCell(feet),2);
    clearTestVolume({70,58,124},{110,66,148});
    for(int x=72;x<=91;x++)for(int z=126;z<=146;z++){
        world.apply({0,{x,57,z},Stone,{},true});
        world.apply({0,{x,61,z},Stone,{},true});
        if(x==79 && z>=132 && z<=139)
            for(int y=58;y<=60;y++)world.apply({0,{x,y,z},Stone,{},true});
    }
    double longestPause=0;
    for(int hz:{30,60,120}){
        witness={};witness.active=true;witness.level=level;witness.family=family;
        witness.feet={77.98,58.001,135.5};witness.heading=Pi/2;
        bool rounded=false;
        double pause=0;
        for(int frame=0;frame<hz*7 && witness.feet.x<81.5;frame++){
            const Vec previous=witness.feet;
            updateWitness(1.0/hz);
            const double speed=length(witness.feet-previous)*hz;
            pause=speed<0.12?pause+1.0/hz:0;
            longestPause=std::max(longestPause,pause);
            const bool overlap=world.overlaps(witness.feet,4.15,2.25/4.15);
            if(speed>=14 || overlap)std::cerr<<"Detour witness hz="<<hz<<" frame="<<frame
                <<" speed="<<speed<<" overlap="<<overlap<<" feet="<<witness.feet.x<<","<<witness.feet.y<<","<<witness.feet.z
                <<" previous="<<previous.x<<","<<previous.y<<","<<previous.z<<" blocked="<<witness.blockedTime
                <<" detour="<<witness.detourLeft<<" pace="<<witness.pace<<" falling="<<witness.falling<<"\n";
            check(speed<14 && !overlap,
                  "blocked crawler detours without tunnelling or teleporting");
            rounded|=witness.feet.z<131.01 || witness.feet.z>140.99;
        }
        check(rounded && witness.feet.x>=81.5,"crawler clears the end of a roofed wall and resumes approach");
    }
    check(longestPause<0.08,"detour planning does not pause the crawler");
    std::cout<<"Roofed wall at 30, 60 and 120 Hz: longest pause "<<longestPause<<" seconds.\n";

    feet={97,60.0,94.5};
    for(int x=95;x<101;x++)for(int z=93;z<=95;z++)world.apply({0,{x,58,z},Dirt});
    const Vec bed{96.95,59,94.5},pile{98.5,59,94.5};
    bag[Dirt]=0;selectMaterial(Dirt);aim(bed);
    // Record real target/material and obstruction at the failed scoop
    // coordinates. Correct only independently demonstrated canopy intrusion.
    const auto scoopTrace=[&](const char* phase){
        const Vec eye=camera();
        std::cerr<<"TERRA scoop "<<phase<<" feet="<<feet.x<<","<<feet.y<<","<<feet.z
            <<" eye="<<eye.x<<","<<eye.y<<","<<eye.z<<" tier="<<precision
            <<" capture="<<wantsCapture()<<" armed="<<armed<<" overlap="<<overlapsField(feet,body())
            <<" target="<<(target?materialName(target->id):"miss")
            <<" distance="<<(target?target->distance:-1)<<" dirt="<<bag[Dirt]
            <<" revision="<<world.revision()<<" status="<<status<<"\n";
    };
    scoopTrace("original");
    const bool forestObstruction=target && (target->id==Timber || target->id==Leaves);
    if(forestObstruction || overlapsField(feet,body())){
        const auto hull=World::playerBox(feet,body(),hullHeight());
        world.visitMatter(hull,[&](Leaf leaf){
            std::cerr<<"TERRA scoop hull "<<leaf.position.x<<","<<leaf.position.y<<","<<leaf.position.z
                <<" "<<materialName(leaf.material)<<"\n";return true;
        });
        // Test-only: restore the old open-air authored dirt-bed fixture.
        clearTestVolume({94,59,91},{102,65,97});
        aim(bed);
        scoopTrace("cleared");
    }
    check(target && harvestMaterial(target->id)==Dirt && !overlapsField(feet,body()),
          "dirt scoop uses unobstructed actual dirt target");
    const auto editStart=std::chrono::steady_clock::now();
    const auto priorEdit=world.revision();
    button(1);
    check(miningStroke.target.has_value()&&world.revision()==priorEdit&&bag[Dirt]==0,
          "mining starts with intact matter and unchanged inventory");
    advanceMining(.05);
    check(miningStroke.stage()==0&&world.revision()==priorEdit,"first visible fracture does not edit world");
    drainMiningProof();
    const auto editUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-editStart).count();
    scoopTrace("after");
    std::cerr<<"TERRA input-to-edit CPU us="<<editUs<<" revisionBefore="<<priorEdit
        <<" revisionAfter="<<world.revision()<<"\n";
    const auto gathered=bag[Dirt];
    check(gathered==FullBlock,"primary action scoops one whole unit of dirt into inventory");
    aim(pile);button(3);
    const auto pileHit=world.ray(pile+Vec{0,1,0},{0,-1,0},0,2);
    check(bag[Dirt]==gathered-FullBlock && pileHit && pileHit->distance<0.85,
          "secondary action spends gathered dirt and raises a mound");

    const Vec seam{96.5,59,93.5};
    world.apply({0,{96,58,93},IronOre});
    bag[Pick]=bag[IronPick]=0;aim(seam);
    const auto oreStart=bag[IronOre];
    const auto revision=world.revision();
    button(1);drainMiningProof();
    check(world.revision()==revision && bag[IronOre]==oreStart,
          "surface ore still requires a pick");
    bag[Pick]=FullBlock;pickUses=2;button(1);drainMiningProof();
    const auto exposed=world.ray(seam+Vec{0,1,0},{0,-1,0},0,2);
    check((!exposed || exposed->distance>1.20) && !world.sample(0,{96,58,93}).amount &&
          bag[IronOre]==oreStart+FullBlock && pickUses==1,"mining ore removes one unit and consumes one pick use");

    // A controlled physical stockpile is used only in this temporary native
    // acceptance world. Every inventory unit below comes from actual gather
    // input, every recipe from the UI, and every building edit from place().
    const Cell homesteadBase{115,60,100},homesteadDoor{115,61,101};
    clearTestVolume({111,59,97},{121,66,114});
    for(int x=114;x<=118;++x)for(int z=99;z<=103;++z)
        world.apply({0,{x,59,z},Stone,{},true}); // the test site's ground, not the house
    bag[Timber]=bag[Door]=bag[Seat]=bag[Plank]=0;
    armed=false;constructionMode=false;crouched=false;precision=0;zoom=goalZoom=0;
    const int pickBeforeHome=pickUses;
    for(int i=0;i<36;++i){
        const Cell source{112+i%6,60,108+i/6};
        world.apply({0,source,Timber,{},true});
        feet=source.v()+Vec{.56,1.001,.5};
        aim(source.v()+Vec{.5,.95,.5});
        if(i==0){
            bag[Timber]=homestead::MaxStock;
            const auto revision=world.revision();
            key(I);drainMiningProof();button(1);drainMiningProof();
            check(bag[Timber]==homestead::MaxStock && world.revision()==revision &&
                  world.sample(0,source).amount==FullVolume,
                  "full timber inventory rejects exact and ordinary gathering without removing terrain");
            bag[Timber]=0;
        }
        const auto prior=bag[Timber];
        key(I);drainMiningProof();
        check(bag[Timber]==prior+FullBlock && !world.sample(0,source).amount,
              "homestead gather uses one actual timber block");
    }
    check(pickUses==pickBeforeHome,"gathering timber does not damage a mining pick");
    const auto craftHome=[&](int wanted){
        key(C);check(crafting && visibleRecipe(wanted),"field workbench exposes the shelter recipe");
        for(int i=0;i<int(recipes.size()) && recipe!=wanted;++i)key(recipe<wanted?Down:Up);
        check(recipe==wanted,"shelter recipe is reachable by ordinary menu navigation");
        key(Enter);key(C);
    };
    craftHome(21);craftHome(22);craftHome(24);
    {
        const auto planks=bag[Plank],timberStock=bag[Timber];
        bag[Plank]=homestead::MaxStock-3*FullBlock;
        craftHome(24);
        check(bag[Plank]==homestead::MaxStock-3*FullBlock && bag[Timber]==timberStock,
              "four-plank recipe refuses overflow before consuming ingredients");
        bag[Plank]=planks;
    }
    check(bag[Door]==FullBlock && bag[Seat]==FullBlock && bag[Plank]==4*FullBlock &&
          bag[Timber]==31*FullBlock,"field shelter crafting conserves the gathered timber");
    // Select grid mode through the Materials UI before exercising the actual
    // right-click placement path. Move the test camera between reachable faces
    // without running an expensive walking simulation for every individual cube.
    key(H);
    const int timberIndex=int(std::find(buildPalette.begin(),buildPalette.end(),Timber)-buildPalette.begin());
    for(int i=0;i<int(buildPalette.size()) && picker!=timberIndex;++i)key(picker<timberIndex?Right:Left);
    key(Enter);check(constructionActive(),"materials menu enables grid building");
    const auto putHome=[&](Cell cell,Cell face,int item){
        selectMaterial(item);
        const Vec surface=(cell-face).v()+Vec{.5,.5,.5}+face.v()*.5;
        const Vec eye=surface+face.v()*2.8+Vec{face.y?.18:0,face.y?0:.05,0};
        feet=eye-Vec{0,EyeHeight,0};
        aim(surface-face.v()*.005);
        if(item==Door){
            // A two-cell door must reject the original camera position:
            // its player hull intersects the upper half. Stand on the
            // exterior ground and aim at the exposed floor instead.
            check(!constructionReady(cell,item),"door rejects player overlap");
            feet=cell.v()+Vec{-.8,-.999,.5};
            aim(surface-face.v()*.005);
        }
        const auto snap=constructionCell();
        if(!snap || *snap!=cell || !constructionReady(cell,item)){
            std::cerr<<"Homestead placement failed at "<<cell.x<<","<<cell.y<<","<<cell.z
                     <<" item="<<item<<" face="<<face.x<<","<<face.y<<","<<face.z<<"\\n";
        }
        check(snap && *snap==cell && constructionReady(cell,item),"preview identifies the actual clear placement");
        const auto before=bag[item];
        button(3);
        check(bag[item]==before-FullBlock,"construction spends exactly one real item");
        if(!furniture(item))check(world.sample(0,cell).id==item &&
            world.architectural({cell,0,item}),"snapped wall or floor is real architectural matter");
    };
    for(int x=0;x<3;++x)for(int z=0;z<3;++z)
        putHome(homesteadBase+Cell{x,0,z},homestead::DoorUp,Timber);
    for(int y=1;y<=2;++y)for(int x=0;x<3;++x)for(int z=0;z<3;++z){
        if(x==1 && z==1)continue;
        if(x==0 && z==1)continue; // full-height west door
        if(x==2 && z==1 && y==2)continue; // open window
        putHome(homesteadBase+Cell{x,y,z},homestead::DoorUp,Timber);
    }
    selectMaterial(Door);constructionTurn=0;key(Z);
    putHome(homesteadDoor,homestead::DoorUp,Door);
    check(devices.at(homesteadDoor).doorPart==1 &&
          devices.at(homesteadDoor+homestead::DoorUp).doorPart==2 &&
          devices.at(homesteadDoor).quarterTurn==1,"one crafted door places two aligned physical halves");
    putHome(homesteadBase+Cell{1,3,0},homestead::DoorUp,Timber);
    putHome(homesteadBase+Cell{1,3,1},{0,0,1},Timber);
    putHome(homesteadBase+Cell{2,3,1},{1,0,0},Timber);
    for(int x=0;x<3;++x)for(int z=0;z<3;++z){
        if((x==1 && (z==0 || z==1)) || (x==2 && z==1))continue;
        if(x==0 && z==1)putHome(homesteadBase+Cell{x,3,z},{-1,0,0},Timber);
        else putHome(homesteadBase+Cell{x,3,z},homestead::DoorUp,Timber);
    }
    check(!bag[Timber],"entire 31-block cabin spends the collected wall/floor/roof stock");
    feet={113.6,61.001,101.5};aim({115.5,61.5,101.5});
    const double shut=sweepField(feet,1,0,2.9,PlayerHeight);
    key(E);
    check(!devices.at(homesteadDoor).closed &&
          !devices.at(homesteadDoor+homestead::DoorUp).closed,"interacting opens both door halves together");
    check(shut<2 && sweepField(feet,1,0,2.9,PlayerHeight)>2.7 &&
          !overlapsField({116.5,61.001,101.5},1,PlayerHeight),
          "standing player can enter the roofed cabin through the open door");
    putHome({114,60,103},homestead::DoorUp,Seat);
    putHome({114,60,102},homestead::DoorUp,Plank);
    check(!bag[Seat] && bag[Plank]==3*FullBlock,"crafted furnishing and porch panel consume actual items");
    constructionMode=false;
    std::cout<<"PASS: gathered 36 timber, field-crafted furnishings, constructed an inhabitable cabin and opened its rotated door.\\n";
    const Cell authoredAir=Cell{125,60,99}*subdivisions(FineDepth)+Cell{7,8,9};
    world.apply({FineDepth,authoredAir,Stone,{},true},false);
    check(world.apply({FineDepth,authoredAir,Air})==-1,"native generated block removed by player");
    // Actual campaign-file witness: choose four genuine stone cells of the
    // already installed capital which are naturally air before installation.
    // Different level-7 parents keep the three edits and control independent.
    const auto preservationSeed=*world.seed;
    const auto preservationFocus=settlement::Territories::NoFocus;
    const int fineN=subdivisions(FineDepth);
    const Cell siteStart=floorCell(settlement::Territories::origin(0,preservationSeed,preservationFocus)*fineN);
    std::array<Cell,4> siteCells{};
    std::array<std::size_t,4> sitePhases{};
    {
        World virgin(data);
        virgin.setSeed(preservationSeed);virgin.sculptedTerrain=true;
        int count=0;
        using F=settlement::Fortress;
        for(int z=0;z<F::depth && count<4;++z)for(int x=0;x<F::width && count<4;++x)
            for(int y=F::height-1;y>=1 && count<4;--y){
                if(F::material(x,y,z)!=Stone)continue;
                const Cell p=siteStart+Cell{x,y,z};
                if(world.sample(FineDepth,p).id!=Stone)continue;
                const Cell root=parent(p,fineN),tile=parent(root,32);
                virgin.require(tile.x,tile.z);
                if(virgin.sample(FineDepth,p).amount)continue;
                bool distinct=true;
                for(int i=0;i<count;++i)distinct&=parent(siteCells[i],4)!=parent(p,4);
                if(!distinct)continue;
                siteCells[count]=p;
                // The actual village slice cursor: row order and blueprint
                // phase 96 of 98. This tests the production regeneration path.
                sitePhases[count]=(std::size_t(z)*F::width+x)*(F::height+4)*98+
                                  std::size_t(y+4)*98+96;
                ++count;
            }
        check(count==4,"preservation witness located four naturally clear authored stone cells");
    }
    check(world.apply({FineDepth,siteCells[0],Air})<0,"mine real authored settlement stone");
    world.apply({FineDepth,siteCells[1],Timber,{},true});
    const Cell coarseOwner=parent(siteCells[2],4);
    world.apply({FineDepth-1,coarseOwner,Clay,{},true});
    check(world.sample(FineDepth,siteCells[1]).id==Timber &&
          world.sample(FineDepth,siteCells[2]).id==Clay &&
          !world.sample(FineDepth,siteCells[0]).amount &&
          world.sample(FineDepth,siteCells[3]).id==Stone,
          "live campaign contains explicit air, player timber, coarser clay and a generated control");


    const auto serial=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path=std::filesystem::temp_directory_path()/("frontier-v060-"+std::to_string(serial)+".save");
    saveFile=path;
    check(save(),"v0.6.0 campaign saves");
    saveFile.clear();
    // Use an actual saved campaign, not a parser-only fixture. Replace its
    // compatibility fields with the dead state accepted by older releases.
    {
        std::ifstream input(path);
        std::string legacy((std::istreambuf_iterator<char>(input)),{});
        input.close();
        const auto change=[&](const std::string& before,const std::string& after){
            const auto position=legacy.find(before);
            check(position!=std::string::npos,"mortality compatibility field missing");
            legacy.replace(position,before.size(),after);
        };
        change("witnesshealth 1800\n","witnesshealth -2147483648\n");
        change("witnesshpv2 1800\n","witnesshpv2 0\n");
        change("witnessrespawn 0\n","witnessrespawn 60\n");
        // Actual pre-Lifebloom saves omit the additive progression record.
        const auto progressLine=legacy.find("lifebloom_progress ");
        check(progressLine!=std::string::npos,"new progression record exists in native save");
        legacy.erase(progressLine,legacy.find('\n',progressLine)-progressLine+1);
        std::ofstream output(path,std::ios::trunc);
        output<<legacy;output.close();
        check(bool(output),"historical dead campaign fixture written");
    }
    {
        Game loaded(renderer,data,path);
        loaded.readOnly();
        check(loaded.world.playerOwned(FineDepth,authoredAir) &&
              loaded.world.sample(FineDepth,authoredAir).id==Air &&
              loaded.world.apply({FineDepth,authoredAir,Stone,{},true},false)==0,
              "actual campaign load preserves mined procedural Air");
        std::cout<<"PASS: native campaign explicit Air replay and procedural protection.\n";
        check(loaded.world.architectural({homesteadBase,0,Timber}) &&
              loaded.world.sample(0,homesteadBase+Cell{1,3,1}).id==Timber &&
              loaded.devices.at(homesteadDoor).doorPart==1 &&
              loaded.devices.at(homesteadDoor+homestead::DoorUp).doorPart==2 &&
              loaded.devices.at(homesteadDoor).quarterTurn==1 &&
              !loaded.devices.at(homesteadDoor).closed &&
              !loaded.devices.at(homesteadDoor+homestead::DoorUp).closed &&
              loaded.bag[Timber]==bag[Timber] && loaded.bag[Plank]==bag[Plank],
              "cabin geometry, rotated linked door and spent inventory survive a real save/reload");
        // Load has run through the actual FRONTIER file parser above. The
        // settlement is not installed yet. Explicit air must remain journaled
        // even when its pre-generation target is naturally empty.
        bool airIntent=false;
        for(const auto& [chunk,records]:loaded.world.saveChunks())
            for(const auto& e:records)
                airIntent|=e.level==FineDepth && e.position==siteCells[0] && e.id==Air;
        check(airIntent,"campaign reload retained explicit Air before regeneration");
        for(auto phase:sitePhases){
            settlement::Territories::installVillageSlice(loaded.world,preservationSeed,0,
                preservationFocus,phase,1);
        }
        check(!loaded.world.sample(FineDepth,siteCells[0]).amount,
              "actual campaign reload preserves mined wall through settlement regeneration");
        check(loaded.world.sample(FineDepth,siteCells[1]).id==Timber &&
              loaded.world.architectural({siteCells[1],FineDepth,Timber}),
              "actual campaign reload preserves same-scale construction");
        check(loaded.world.sample(FineDepth-1,coarseOwner).id==Clay &&
              loaded.world.sample(FineDepth-1,coarseOwner).amount==volume(FineDepth-1) &&
              loaded.world.architectural({coarseOwner,FineDepth-1,Clay}),
              "actual campaign reload preserves coarse authored matter against finer generation");
        check(loaded.world.sample(FineDepth,siteCells[3]).id==Stone,
              "unowned neighboring authored settlement cell still generates");
        std::cout<<"PASS: real campaign save/load retains explicit Air, same-tier and mixed-tier building intent during settlement regeneration.\\n";
        const auto savedOre=loaded.world.ray(seam+Vec{0,1,0},{0,-1,0},0,2);
        check(bool(savedOre)==bool(exposed) && (!savedOre || std::abs(savedOre->distance-exposed->distance)<1e-8) &&
              loaded.bag[IronOre]==bag[IronOre],"ore surfaces and gathered volume survive reloading");
        const auto savedPile=loaded.world.ray(pile+Vec{0,1,0},{0,-1,0},0,2);
        check(savedPile && std::abs(savedPile->distance-pileHit->distance)<1e-8 && loaded.bag[Dirt]==bag[Dirt],
              "saved dirt facets and inventory match after restarting");
        check(loaded.goblinReputation==goblinReputation,"goblin reputation survives real campaign save/reload");
        check(loaded.modernWorld && loaded.world.seed==world.seed && loaded.lootState==lootState &&
            loaded.guards[0].looted && loaded.guards[0].health==0,
            "v0.6.0 reload preserves campaign mode, seed, random state and chest state");
        check(loaded.progression.balance()==0 && loaded.progression.completedWave(0,0)==0,
              "pre-Lifebloom campaign migrates without inventing rewards");
        check(loaded.progression.claimWave(0,0,1,17) && loaded.progression.spend(3),
              "shared economy records a realm reward and trade debit");
        loaded.saveFile=path;
        check(loaded.save(),"legacy mortality campaign migration saves");
        loaded.readOnly();
        std::ifstream migrated(path);
        const std::string contents((std::istreambuf_iterator<char>(migrated)),{});
        check(contents.find("witnesshealth 1800\n")!=std::string::npos &&
              contents.find("witnesshpv2 1800\n")!=std::string::npos &&
              contents.find("witnessrespawn 0\n")!=std::string::npos &&
              contents.find("witnesshpv2 0\n")==std::string::npos,
              "legacy mortality is normalized while preserving campaign contents");
        std::cout<<"PASS: actual dead legacy campaign migrates without losing terrain, inventory or chest state.\n";
    }
    {
        Game loaded(renderer,data,path);
        loaded.readOnly();
        check(loaded.progression.balance()==14 && loaded.progression.completedWave(0,0)==1 &&
              !loaded.progression.claimWave(0,0,1,17),
              "real campaign reload preserves shared currency and rejects duplicate wave reward");
        std::cout<<"PASS: Lifebloom native campaign progression migration and replay protection.\n";
    }
    // Revenant: exercise the actual gameplay payout path and FRONTIER parser.
    // Controlled enemy fixtures isolate the transaction from unrelated combat.
    {
        const auto waveRoot=std::filesystem::temp_directory_path()/("frontier-revenant-"+std::to_string(serial));
        check(std::filesystem::create_directory(waveRoot),"create isolated Revenant campaign");
        struct Cleanup {std::filesystem::path root;~Cleanup(){std::error_code ec;std::filesystem::remove_all(root,ec);}} cleanup{waveRoot};
        const auto wavePath=waveRoot/"world.save";
        const auto persist=[&](Game& game){
            game.saveFile=wavePath;
            const bool saved=game.save();game.readOnly();
            check(saved,"Revenant campaign save commits");
        };
        int target=-1;
        Vec savedPosition{};
        decltype(bag) paidInventory{};
        {
            Game encounter(renderer,data,{},false,true);
            encounter.family=0;encounter.level=0;encounter.innerFeet=micro::Arrival;
            encounter.innerZoom=encounter.innerGoal=0;encounter.combatEnabled=true;
            encounter.updateExpedition(0);
            auto& mobs=encounter.wildlife(0,0);
            check(mobs.wave.enabled && !mobs.wave.active && mobs.defeated.all() &&
                  mobs.wave.wait==8.0,"new realm has peaceful preparation");
            encounter.updateExpedition(7);
            check(!mobs.wave.active && mobs.wave.wait==1.0,"preparation does not spawn early");
            encounter.updateExpedition(1);
            check(mobs.wave.active && !mobs.defeated.all(),"preparation starts actual horde");
            for(int id=0;id<expedition::Hostiles;++id)if(!mobs.defeated[id]){target=id;break;}
            check(target>=0,"valid zombie spawn");
            // Leave one actual live slot; other hostiles represent prior defeats.
            mobs.defeated.set();mobs.defeated.reset(target);
            const auto center=mobs.enemies[target].feet+Vec{0,.79,0};
            double contact=0;
            check(mobs.hit(center-Vec{0,0,.1},{0,0,1},.2,contact,15) &&
                  mobs.enemies[target].health==45 && mobs.wave.kills==0,"nonlethal hit before interruption");
            savedPosition=mobs.enemies[target].feet;
            persist(encounter);
        }
        {
            Game encounter(renderer,data,wavePath,true,true);
            check(encounter.saveFile==wavePath,"active encounter is readable");
            encounter.readOnly();encounter.combatEnabled=true;
            check(encounter.family==0 && encounter.level==0,"active realm survives restart");
            auto& mobs=encounter.wildlife(0,0);
            check(mobs.wave.active && mobs.wave.number==1 && !mobs.defeated[target] &&
                  mobs.enemies[target].health==45 && length(mobs.enemies[target].feet-savedPosition)<1e-7,
                  "interrupted wave restores live enemy health and position");
            const auto center=mobs.enemies[target].feet+Vec{0,.79,0};
            double contact=0;
            check(mobs.hit(center-Vec{0,0,.1},{0,0,1},.2,contact,85) &&
                  mobs.defeated.all() && mobs.wave.kills==1,"actual final hostile hit records clear");
            check(encounter.progression.earn(lifebloom::Progression::MaxCredits),"wallet capacity fixture");
            const auto before=encounter.bag;
            encounter.updateExpedition(0);
            check(mobs.wave.active && mobs.wave.number==1 && encounter.bag==before &&
                  encounter.progression.completedWave(0,0)==0,"full wallet cannot consume or partially pay wave");
            check(encounter.progression.spend(6),"make wallet capacity for first wave");
            encounter.bag[Timber]=999999LL*FullBlock;
            const auto full=encounter.bag;
            encounter.updateExpedition(0);
            check(mobs.wave.active && mobs.wave.kills==1 && encounter.bag==full &&
                  encounter.progression.completedWave(0,0)==0 &&
                  encounter.progression.balance()==lifebloom::Progression::MaxCredits-6,
                  "full material storage cannot consume credits or partially pay materials");
            persist(encounter);
        }
        {
            Game encounter(renderer,data,wavePath,true,true);
            check(encounter.saveFile==wavePath,"pending payout is readable");
            encounter.readOnly();encounter.combatEnabled=true;
            auto& mobs=encounter.wildlife(0,0);
            check(mobs.wave.active && mobs.wave.number==1 && mobs.wave.kills==1 &&
                  mobs.defeated.all() && encounter.progression.completedWave(0,0)==0 &&
                  encounter.bag[Timber]==999999LL*FullBlock,"pending reward survives real restart");
            encounter.bag[Timber]=0;
            auto expected=encounter.bag;
            const auto reward=revenant::rewardFor(1);
            expected[Timber]+=reward.timber*FullBlock;expected[Stone]+=reward.stone*FullBlock;
            expected[Iron]+=reward.iron*FullBlock;expected[Copper]+=reward.copper*FullBlock;
            expected[Quartz]+=reward.quartz*FullBlock;expected[PulseRounds]+=reward.rounds*FullBlock;
            expected[PulseCrystal]+=reward.crystals*FullBlock;
            encounter.updateExpedition(0);
            check(!mobs.wave.active && mobs.wave.number==2 && mobs.wave.wait==12 &&
                  encounter.bag==expected && encounter.progression.completedWave(0,0)==1 &&
                  encounter.progression.balance()==lifebloom::Progression::MaxCredits,
                  "real gameplay retry pays exact inventory and credits together once");
            encounter.family=1;encounter.updateExpedition(0);
            check(encounter.wildlife(1,0).wave.number==1 &&
                  encounter.progression.completedWave(1,0)==0 && encounter.bag==expected,
                  "other realm has independent wave and no accidental payout");
            encounter.family=0;encounter.updateExpedition(0);
            check(encounter.bag==expected && mobs.wave.number==2,"returning to cleared realm does not repay");
            paidInventory=expected;
            persist(encounter);
            // Block the actual temporary save path. The previously committed
            // inventory and receipt must survive an unsuccessful new write.
            const auto readBytes=[&](){
                std::ifstream in(wavePath,std::ios::binary);
                return std::string((std::istreambuf_iterator<char>(in)),{});
            };
            const auto committed=readBytes();
            check(!committed.empty(),"committed wave save bytes exist");
            auto blocked=wavePath;blocked+=".tmp";
            check(std::filesystem::create_directory(blocked),"create save-write failure fixture");
            check(encounter.progression.spend(1),"simulate uncommitted purchase");
            encounter.bag[PulseRounds]-=FullBlock;
            encounter.saveFile=wavePath;
            const bool saved=encounter.save();encounter.readOnly();
            check(!saved && readBytes()==committed,"failed temporary write preserves committed campaign bytes");
            check(std::filesystem::remove(blocked),"remove save-write failure fixture");
        }
        {
            Game encounter(renderer,data,wavePath,true,true);
            check(encounter.saveFile==wavePath,"paid campaign is readable");
            encounter.readOnly();encounter.combatEnabled=true;
            auto& mobs=encounter.wildlife(0,0);
            const auto paidBag=encounter.bag;
            check(mobs.wave.number==2 && !mobs.wave.active && paidBag==paidInventory &&
                  encounter.progression.completedWave(0,0)==1 &&
                  encounter.progression.balance()==lifebloom::Progression::MaxCredits,
                  "paid wave, exact inventory and receipt survive failed save and restart");
            // Deliberate stale encounter snapshot with an already committed receipt.
            mobs.wave.number=1;mobs.wave.begin(24,5);mobs.wave.killed();mobs.defeated.set();
            persist(encounter);
            encounter.updateExpedition(0);
            check(!mobs.wave.active && mobs.wave.number==2 && encounter.bag==paidBag &&
                  encounter.progression.balance()==lifebloom::Progression::MaxCredits,
                  "stale receipt cannot duplicate materials or currency");
        }
        {
            Game encounter(renderer,data,wavePath,true,true);
            check(encounter.saveFile==wavePath,"stale snapshot is readable");
            encounter.readOnly();encounter.combatEnabled=true;
            auto& mobs=encounter.wildlife(0,0);
            check(encounter.bag==paidInventory,"stale encounter save preserves paid inventory");
            encounter.updateExpedition(0);
            check(!mobs.wave.active && mobs.wave.number==2 && encounter.bag==paidInventory &&
                  encounter.progression.completedWave(0,0)==1 &&
                  encounter.progression.balance()==lifebloom::Progression::MaxCredits,
                  "real stale snapshot reload repairs wave without duplicate payment");
        }
        std::cout<<"PASS: Revenant actual gameplay payout, capacity retry, interrupted encounters and receipt replay.\n";
    }
    std::filesystem::remove(path);
    std::cout<<"Verified v0.6.0 starter gear, discrete scale, edited slopes, hidden routes, goblin chests, witness gravity and crouch, and campaign saves.\n";
}

void Game::benchmark(){
    using Clock=std::chrono::steady_clock;
    const auto measure=[&](const char* name,bool traversal=false){
        const double heading=yaw;
        constexpr int frames=90;
        for(int i=0;i<30;i++)draw(1280,720);
        renderer.settle();
        std::vector<double> samples;
        samples.reserve(frames);
        for(int i=0;i<frames;i++){
            const auto start=Clock::now();
            yaw=heading+std::sin(i*0.09)*0.6;
            if(traversal){
                if(i%30==0)wheel(i%60==0?12:-12);
                update(1.0/60,{1,0,0,true,false,false});
            }
            draw(1280,720);
            renderer.settle();
            samples.push_back(std::chrono::duration<double>(Clock::now()-start).count());
        }
        const double seconds=std::accumulate(samples.begin(),samples.end(),0.0);
        std::sort(samples.begin(),samples.end());
        std::cout<<name<<"   "<<number(frames/seconds,1)<<" FPS   "<<number(samples[85]*1000,1)
            <<" ms p95 at 1280 x 720, "<<renderer.renderScale()<<"% 3D\n";
    };
    feet={0.5,29,14.7};yaw=Pi;pitch=-0.08;
    world.stream(floorCell(feet),2);measure("Surface");
    feet={74.8,17.01,23.6};yaw=Pi/2;pitch=0.05;precision=3;zoom=goalZoom=3;
    world.stream(floorCell(feet),2);measure("Shrunk quarry");
    family=0;level=expedition::Village;innerFeet={24.5,5.02,16.5};yaw=Pi-0.3;pitch=0;
    measure("Elderbough");
    family=level=-1;flying=true;
    feet={54.8,17.08,23.5};yaw=Pi/2;pitch=-0.12;
    zoom=goalZoom=0;precision=0;
    world.stream(floorCell(feet),2);recoverPosition();measure("Shrink traversal",true);
}

// Deterministic full-scene benchmark; no gameplay save and no per-frame
// forced GPU drain. Swap and driver backpressure are part of the measurement.
// Phase bins are CPU intervals (including any implicit driver waits).
void Game::benchmarkCampaign(int width,int height,const std::function<void()>& present){
    using Clock=std::chrono::steady_clock;
    if(!modernWorld||!world.seed||!surveyReady||!worldThreadSites.coast)
        throw std::runtime_error("Campaign benchmark requires a seeded coastal world.");
    if(!horizon::profile.enabled)
        throw std::runtime_error("Set SCALE_HORIZON_PROFILE=1 for fence timing.");
    readOnly();level=family=-1;combatEnabled=false;witness.active=false;
    armed=night=flashlight=crouched=false;flying=true;swimming.reset();
    const auto site=worldThreadSites.at(threads::Place::Shore);
    world.stream(floorCell(site),2);
    const auto station=surveyGround(site);
    if(!station)throw std::runtime_error("Campaign benchmark shoreline anchor missing.");
    // The legacy benchmark stood at the receiver's origin, inside its mesh.
    // Keep that diagnostic opt-in only so prior timing series remain reproducible.
    const char* pose=std::getenv("SCALE_CAMPAIGN_BENCHMARK_POSE");
    const std::string_view scene=pose?pose:"land";
    if(scene!="land" && scene!="coast" && scene!="legacy")
        throw std::runtime_error("Campaign benchmark pose must be land, coast or legacy.");
    const auto lookAt=worldThreadSites.at(scene=="coast"?threads::Place::Sounding:threads::Place::Camp);
    const auto lookHeading=[&](Vec at){const Vec d=lookAt-at;return std::atan2(d.x,-d.z);};
    Vec ground=*station;
    std::array<Vec,3> standing{};
    if(scene!="legacy"){
        std::optional<Vec> approach;
        for(double radius:{4.,6.,8.,10.,12.,16.,20.,24.}){
            for(int k=0;k<16&&!approach;++k){
                const double angle=double(k)*Pi/8.;
                const auto candidate=surveyGround(*station+Vec{radius*std::sin(angle),0,radius*std::cos(angle)});
                if(!candidate)continue;
                // Avoid known landmark meshes even when they're not colliders.
                bool propsClear=true;
                for(std::size_t j=0;j<worldThreadSites.point.size();++j){
                    const auto d=worldThreadSites.point[j]-*candidate;
                    if(std::hypot(d.x,d.z)<3.){propsClear=false;break;}
                }
                if(!propsClear)continue;
                bool dryClear=true;
                const double heading=lookHeading(*candidate);
                std::size_t slot=0;
                for(int tier:{0,2,5}){
                    const double size=std::pow(.25,tier);
                    // The macro roof interpolation alone does not guarantee
                    // contact with a tiny player's exact support geometry.
                    // Sweep the actual hull down from a clear nearby height.
                    Vec stand=*candidate+Vec{0,.45+size,0};
                    if(overlapsField(stand,size,PlayerHeight)){dryClear=false;break;}
                    const double drop=sweepField(stand,size,1,-(1.+size),PlayerHeight);
                    if(drop<=-(1.+size)+1e-6){dryClear=false;break;}
                    stand.y+=drop+.004*size;
                    const Vec eye=stand+Vec{0,EyeHeight*size,0};
                    if(overlapsField(stand,size,PlayerHeight)||world.waterAt(eye)){
                        dryClear=false;break;
                    }
                    standing[slot++]=stand;
                    // Verify the animation sweep doesn't intersect nearby
                    // terrain in the viewing direction at any tested size.
                    for(double turn:{-.18,0.,.18})
                        if(world.ray(eye,aimFrame(heading+turn,-.16).forward,tier,.85*size)){
                            dryClear=false;break;
                        }
                    if(!dryClear)break;
                }
                if(dryClear)approach=*candidate;
            }
            if(approach)break;
        }
        if(!approach)throw std::runtime_error("Campaign benchmark: no safe dry shoreline approach.");
        ground=*approach;
    }
    const double heading=lookHeading(ground);
    // FXAA exercises the actual post-composition path at native resolution.
    // All other selected preset settings remain unchanged.
    renderer.graphics().aa=1;
    constexpr int frames=300,warmup=90;
    CampaignGpuTimers gpu(frames);
    const auto* captureDirectory=std::getenv("SCALE_CAMPAIGN_CAPTURE_DIR");
    if(captureDirectory && !std::filesystem::is_directory(captureDirectory))
        throw std::runtime_error("Campaign capture directory must already exist.");
    std::cout<<"CAMPAIGN seed="<<*world.seed<<" pose="<<scene<<" shore="<<ground.x<<","<<ground.y<<","<<ground.z
             <<" output="<<width<<"x"<<height<<" render_scale="<<renderer.renderScale()
             <<" shadows="<<renderer.graphics().shadows<<" foliage="<<renderer.graphics().foliage
             <<" aa="<<renderer.graphics().aa<<"\n";
    const auto mean=[](const auto& a){return std::accumulate(a.begin(),a.end(),0.)/a.size();};
    const auto percentile=[](auto a,double p){
        std::sort(a.begin(),a.end());
        return a[std::min(a.size()-1,std::size_t(std::ceil(p*a.size())-1))];
    };
    std::size_t poseSlot=0;
    for(int tier:{0,2,5}){
        precision=tier;zoom=goalZoom=double(tier);
        feet=scene=="legacy"?ground+Vec{0,body()*.22,0}:standing[poseSlot];
        ++poseSlot;
        if(scene=="legacy")recoverPosition();
        else if(overlapsField(feet,body())||world.waterAt(camera()))
            throw std::runtime_error("Campaign benchmark camera pose became obstructed.");
        const Vec anchor=feet;
        solarClock=solarcycle::CycleSeconds*.5;playTime=0.;
        world.stream(floorCell(feet),2);
        auto drawFrame=[&](int i,bool capture=false){
            // Steady rendering and fixed 120 Hz animation cadence. Keep the
            // camera on its real dry anchor; do not simulate a forced quest.
            feet=anchor;playTime=i/120.;
            yaw=heading+std::sin(i*.019)*.18;pitch=-.16;
            endPhase(FramePhase::Simulation);
            draw(width,height);
            if(capture)renderer.screenshot(std::filesystem::path(captureDirectory)/("zoom-"+std::to_string(tier)+".ppm"));
            present();
            endPhase(FramePhase::Drain);
        };
        for(int i=0;i<warmup;++i)drawFrame(i);
        renderer.settle();
        std::array<double,frames> elapsed{},fences{},fallback{};
        std::array<PhaseRow,frames> phases{};
        int nearFirstFrames=0;
        const auto initialTimeouts=horizon::profile.fenceTimeouts;
        const auto initialFailures=horizon::profile.fenceFailures;
        const auto initialCreationFailures=horizon::profile.fenceCreationFailures;
        const auto allStart=Clock::now();
        for(int i=0;i<frames;++i){
            const auto wait=horizon::profile.milliseconds[horizon::GpuFenceWait];
            const auto drain=horizon::profile.milliseconds[horizon::GpuFenceDrain];
            FrameBreakdown breakdown;
            if(gpu.enabled()){gpu.begin(std::size_t(i));breakdown.gpu=&gpu;}
            const auto start=Clock::now();
            {MeasureFrame sample(breakdown);drawFrame(i+warmup);}
            elapsed[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            phases[i]=breakdown.elapsed;
            nearFirstFrames+=breakdown.terrainNearFirst;
            fences[i]=horizon::profile.milliseconds[horizon::GpuFenceWait]-wait;
            fallback[i]=horizon::profile.milliseconds[horizon::GpuFenceDrain]-drain;
        }
        renderer.settle();
        const double total=std::chrono::duration<double,std::milli>(Clock::now()-allStart).count();
        const auto hits=std::count_if(elapsed.begin(),elapsed.end(),[](double v){return v<=1000./120.;});
        std::cout<<std::fixed<<std::setprecision(4)
            <<"CAMPAIGN zoom="<<tier<<" anchor="<<std::setprecision(10)<<anchor.x<<","<<anchor.y<<","<<anchor.z<<std::setprecision(4)
            <<" frames="<<frames<<" completed_fps="<<1000.*frames/total
            <<" mean_ms="<<mean(elapsed)<<" p95_ms="<<percentile(elapsed,.95)
            <<" p99_ms="<<percentile(elapsed,.99)<<" budget_hits="<<hits
            <<" terrain_near_first_frames="<<nearFirstFrames
            <<" fence_timeouts="<<horizon::profile.fenceTimeouts-initialTimeouts
            <<" fence_failures="<<horizon::profile.fenceFailures-initialFailures
            <<" fence_creation_failures="<<horizon::profile.fenceCreationFailures-initialCreationFailures<<"\n";
        for(std::size_t p=0;p<phaseNames.size();++p){
            std::array<double,frames> bucket{};
            for(int i=0;i<frames;++i)bucket[i]=phases[i][p];
            std::cout<<"phase "<<phaseNames[p]<<" mean_ms="<<mean(bucket)<<" p95_ms="<<percentile(bucket,.95)<<"\n";
        }
        if(gpu.enabled()){
            std::array<PhaseRow,frames> timings{};
            bool valid=true;
            for(std::size_t i=0;i<timings.size();++i)valid=gpu.readFrame(i,timings[i])&&valid;
            if(valid){
                for(std::size_t p=0;p<CampaignGpuTimers::Passes;++p){
                    std::array<double,frames> bucket{};
                    for(std::size_t i=0;i<timings.size();++i)bucket[i]=timings[i][p];
                    std::cout<<"gpu_stream "<<phaseNames[p]<<" mean_ms="<<mean(bucket)<<" p95_ms="<<percentile(bucket,.95)<<"\n";
                }
            }else std::cout<<"GPU_TIMERS invalid (clock reset or incomplete timestamps)\n";
        }
        if(captureDirectory)drawFrame(warmup+frames-1,true);
        std::cout<<"phase gpu_fence_wait mean_ms="<<mean(fences)<<" p95_ms="<<percentile(fences,.95)<<"\n"
                 <<"phase gpu_fence_fallback mean_ms="<<mean(fallback)<<" p95_ms="<<percentile(fallback,.95)<<"\n"<<std::flush;
    }
}

void Game::benchmarkGoblins(){
    if(!modernWorld || !world.seed)throw std::runtime_error("Goblin benchmark requires seeded terrain");
    using Clock=std::chrono::steady_clock;
    readOnly();level=family=-1;witness.active=false;combatEnabled=false;
    const auto seed=*world.seed;
    constexpr double budget=1000./120.;
    constexpr int frames=240;
    settlement::Territories::installVillage(world,seed,0);
    territoryReady=true;territoryBuildStage=1;territoryOrder[0]=0;
    activeGoblinVillage=0;
    zoom=goalZoom=FineDepth;precision=FineDepth;armed=false;night=false;flashlight=false;
    solarClock=solarcycle::CycleSeconds*.40;
    feet=settlement::Fortress::point(18,1.01,17,seed);
    world.stream(floorCell(feet),2);
    const auto drawFrame=[&](int i){
        playTime+=1./120.;
        const auto npcStart=Clock::now();
        updateGoblin(1./120.);
        const auto afterNpc=Clock::now();
        const Vec focus=goblin().feet+Vec{0,.76*goblinScale(),0}-camera();
        yaw=std::atan2(focus.x,-focus.z)+std::sin(i*.021)*.055;
        pitch=std::atan2(focus.y,std::hypot(focus.x,focus.z));
        endPhase(FramePhase::Simulation);
        draw(1280,720);
        renderer.settle(); // Wait for actual rendering; don't time submission alone.
        endPhase(FramePhase::Drain);
        return std::chrono::duration<double,std::milli>(afterNpc-npcStart).count();
    };
    for(int i=0;i<60;++i)drawFrame(i);
    std::array<double,frames> times{},brains{};
    std::array<PhaseRow,frames> phases{};
    int visibleFrames=0,peakSubmitted=0,budgetHits=0;
    for(int i=0;i<frames;++i){
        benchmarkGoblinSubmissions=0;
        const auto start=Clock::now();
        FrameBreakdown breakdown;
        {
            MeasureFrame sample(breakdown);
            brains[i]=drawFrame(i+60);
        }
        phases[i]=breakdown.elapsed;
        times[i]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        visibleFrames+=benchmarkGoblinSubmissions>0;
        peakSubmitted=std::max(peakSubmitted,benchmarkGoblinSubmissions);
        budgetHits+=times[i]<=budget;
        benchmarkGoblinSubmissions=-1;
    }
    if(visibleFrames==0)throw std::runtime_error("Goblin benchmark invalid: no guard submitted");
    const double total=std::accumulate(times.begin(),times.end(),0.);
    std::sort(times.begin(),times.end());std::sort(brains.begin(),brains.end());
    const auto percentile=[](const auto& v,double p){return v[std::size_t(std::ceil(p*v.size())-1)];};
    std::cout<<std::fixed<<std::setprecision(3)
        <<"Goblin citadel: frames="<<frames<<" visible_guard_frames="<<visibleFrames
        <<" max_guards_submitted="<<peakSubmitted<<" resolution=1280x720 scale_3D="<<renderer.renderScale()
        <<"% avg_fps="<<frames*1000./total<<" p95_ms="<<percentile(times,.95)<<" p99_ms="<<percentile(times,.99)
        <<" npc_p95_ms="<<percentile(brains,.95)<<" frames_within_120fps_budget="<<budgetHits<<"/"<<frames<<"\n";
    // Draw calls are asynchronous: these are CPU submission and wait bins,
    // not GPU pass timings. Driver waits can happen inside any draw bin.
    for(std::size_t phase=0;phase<phaseNames.size();++phase){
        std::array<double,frames> bucket{};
        for(int i=0;i<frames;++i)bucket[i]=phases[i][phase];
        std::sort(bucket.begin(),bucket.end());
        std::cout<<"frame_phase "<<phaseNames[phase]<<" median_ms="<<percentile(bucket,.5)
            <<" p95_ms="<<percentile(bucket,.95)<<" p99_ms="<<percentile(bucket,.99)<<"\n";
    }
}

void modelTests(const std::filesystem::path& data){
    auto require=[](bool ok,const char* label){if(!ok)throw std::runtime_error(std::string("Test failed: ")+label);};
    {
        World blocks([](Cell cell){return cell.y==8?int(Timber):int(Air);});
        contact::Rig rig;
        contact::Frame frame{{.5,9.000001,.5},1,0};
        contact::Queries scene;
        scene.cast=[&](Vec p,Vec dir,double reach)->std::optional<contact::Surface>{
            const auto hit=blocks.ray(p,dir,0,reach);
            if(!hit)return {};
            return contact::Surface{p+dir*hit->distance,hit->normal.v()};
        };
        const auto pose=[&]{rig.update(frame,false,false,false,{},5,1.0/60,scene);};
        pose();
        const Vec plant=rig.limbs[0].support.point;
        require(rig.pose.legs[0].planted && rig.pose.legs[1].planted,"IK plants both feet on world geometry");
        frame.origin.x+=0.10;frame.heading=0.10;pose();
        const auto& leg=rig.pose.legs[0];
        require(leg.planted && length(frame.point(leg.tip)-(plant+Vec{0,leg.pad,0}))<1e-7 &&
            std::abs(length(leg.joint-leg.root)-rig.anatomy.leg.upper)<1e-8 &&
            std::abs(length(leg.tip-leg.joint)-rig.anatomy.leg.lower)<1e-8,
            "a planted foot holds position and bone lengths while its root translates and turns");
        blocks.apply({0,floorCell(plant-Vec{0,0.01,0}),Air});pose();
        require(!rig.pose.legs[0].planted,"an excavated support releases the foot");
        blocks.apply({0,{0,12,1},Timber});
        frame.heading=0;frame.origin.x=.75;rig.ready=false;pose();
        require(rig.pose.arms[0].planted && rig.limbs[2].support.normal.z<-.9,
            "an outstretched palm touches a real wall face");
    }
    {
        World blocks([](Cell){return int(Air);});
        const Cell root{31,5,31},child=root*4;
        blocks.apply({1,child,Timber});blocks.apply({1,child+Cell{1,0,0},Timber});
        Geometry mesh;
        terrain::editedRoot(mesh,blocks,root,root.v(),{1,1,1},false);
        // Six outer surfaces remain after greedy merging; each now has four
        // inward-facing geological facets rather than two coplanar triangles.
        require(mesh.points.size() >= 72,
            "two adjacent edited cells share six watertight chipped exterior surfaces");
        require(blocks.meshVersion({1,0,1})==blocks.revision(),"corner edits invalidate the diagonal proxy");
    }
    World world(data);
    require(world.validAssets(),"all 128 real row files");
    World first(data),repeat(data),different(data);
    first.setSeed(8420);repeat.setSeed(8420);different.setSeed(8421);
    first.stream({384,33,384},0);repeat.stream({384,33,384},0);different.stream({384,33,384},0);
    bool varied=false;
    for(int z=386;z<416;z+=4)for(int x=386;x<416;x+=4)for(int y=16;y<58;y++){
        const auto material=first.sample(0,{x,y,z}).id;
        require(material==repeat.sample(0,{x,y,z}).id,"seed replay is deterministic");
        varied|=material!=different.sample(0,{x,y,z}).id;
    }
    require(varied,"different seeds reshape the frontier");
    world.stream({0,28,0},2);
    require(world.sample(0,{0,28,-7}).id==CampTile,"starting floor");
    const Cell coarse{-3,30,-4};
    require(world.sample(0,coarse).id==Timber,"supply bay");
    const Cell chip=coarse*4+Cell{1,3,2};
    const Cell grit=chip*4+Cell{2,3,2};
    require(world.apply({2,grit,Air})==-volume(2),"remove one grain");
    require(world.sample(0,coarse).amount==FullVolume-volume(2),"parent carries removal");
    require(world.sample(2,grit).amount==0,"grain stays deleted");
    require(world.sample(2,grit+Cell{1,0,0}).id==Timber,"adjacent grain stays present");
    require(world.apply({2,grit,Timber})==volume(2),"restoration costs exact amount");
    require(world.sample(0,coarse).amount==FullVolume,"no duplicated material");
    require(world.apply({1,chip,Air})==-volume(1),"one child removed");
    auto hit=world.ray({-2.625,32,-3.375},{0,-1,0},1,5);
    require(hit && hit->cell==chip-Cell{0,1,0},"ray enters mined hole");
    constexpr int deep=FineDepth;
    constexpr int n=subdivisions(deep);
    constexpr double tiny=1.0/n;
    const Cell empty{5,59,-8};
    require(world.sample(0,empty).id==Air,"fixture air cell");
    const Cell seed=empty*n+Cell{96,24,154};
    require(world.apply({deep,seed,Stone})==volume(deep),"place one tiny stone");
    require(world.sample(0,empty).amount==1 && world.editedChildren(empty),"parent records one deepest child");
    Geometry smallMesh;
    terrain::editedRoot(smallMesh,world,empty,empty.v(),{1,1,1},!world.sculptedTerrain);
    using Corner=std::array<float,3>;
    std::map<std::pair<Corner,Corner>,int> edges;
    for(std::size_t i=0;i<smallMesh.points.size();i+=3)for(int j=0;j<3;j++){
        const auto& a=smallMesh.points[i+j];const auto& b=smallMesh.points[i+(j+1)%3];
        Corner first{a.x,a.y,a.z},next{b.x,b.y,b.z};
        ++edges[std::minmax(first,next)];
    }
    require(!edges.empty() && std::all_of(edges.begin(),edges.end(),[](const auto& e){return e.second==2;}),
            "single child has a closed two-manifold surface");
    Geometry tinyFacet;
    const double sampleSize=1.0/subdivisions(FineDepth);
    tinyFacet.triangle({},{sampleSize*0.02,0,0},{0,sampleSize*0.02,0},Stone,{1,1,1});
    require(tinyFacet.points.size()==3 && tinyFacet.points[0].nz>0.99f,
            "tiny facets retain stable normals at maximum shrink");
    const auto meshBox=geometryBounds(smallMesh);
    const auto expected=Leaf{seed,deep,Stone}.bounds();
    for(int axis=0;axis<3;axis++)require(meshBox.lo[axis]>=expected.lo[axis]-empty[axis]-1e-9 &&
        meshBox.hi[axis]<=expected.hi[axis]-empty[axis]+1e-9 && meshBox.hi[axis]-meshBox.lo[axis]>.5*tiny,
        "faceted stone fits its leaf at the smallest scale");
    const auto center=(expected.lo+expected.hi)*0.5;
    require(!world.overlaps(empty.v()+Vec{0.87,0.18,0.12},0.5),"empty side of a partially occupied parent is walkable");
    require(!world.ray(empty.v()+Vec{0.87,1.2,0.12},{0,-1,0},0,1.3),"coarse ray misses empty part of a sparse parent");
    for(int res=0;res<=deep;res++){
        const auto exact=world.ray(center+Vec{0,0.7,0},{0,-1,0},res,1.3);
        require(exact && exact->level==deep && exact->cell==seed,"all pick resolutions target the same tiny placement");
    }
    const Vec left={expected.lo.x-0.42,center.y-0.001,center.z};
    const double body=0.0016;
    const double move=world.sweep(left,body,0,2.5);
    require(move>0.41 && move<0.42,"swept motion hits the real leaf, not the parent");
    require(!world.overlaps(left+Vec{move,0,0},body),"sweep ends outside thin voxel");
    require(world.sweep(left+Vec{move,0,0},body,0,0.30)<1e-6,"a second frame cannot tunnel through the leaf");
    require(world.sweep(left+Vec{0,0,0.10},body,0,2.5)>2.4,"a sweep beside the leaf passes through parent air");

    const Cell carved{8,59,-8};
    world.apply({0,carved,Stone});
    const Cell hole=carved*n+Cell{70,n-1,122};
    require(world.apply({deep,hole,Air})==-1,"remove tiny cube from top of large cube");
    const auto voidBox=Leaf{hole,deep,Air}.bounds();
    const auto holeCenter=(voidBox.lo+voidBox.hi)*0.5;
    auto throughHole=world.ray(holeCenter+Vec{0,0.5,0},{0,-1,0},0,1);
    require(throughHole && throughHole->distance>0.5 && throughHole->level==deep &&
            throughHole->cell==hole+Cell{0,-1,0},"grown cursor reaches the physical bottom of the pore");
    Geometry holeMesh;
    terrain::editedRoot(holeMesh,world,carved,carved.v(),{1,1,1},!world.sculptedTerrain);
    const Vec probe=holeCenter-carved.v();
    bool cap=false,bottom=false;
    for(std::size_t i=0;i<holeMesh.points.size();i+=3){
        const auto& a=holeMesh.points[i];const auto& b=holeMesh.points[i+1];const auto& c=holeMesh.points[i+2];
        const bool covers=std::min({a.x,b.x,c.x})<probe.x && std::max({a.x,b.x,c.x})>probe.x &&
            std::min({a.z,b.z,c.z})<probe.z && std::max({a.z,b.z,c.z})>probe.z;
        if(covers && a.y==b.y && b.y==c.y){
            cap|=a.y==1;
            bottom|=a.y==1-tiny;
        }
    }
    require(!cap && bottom,"chunk mesh leaves the opening uncovered at normal scale");

    const Cell boundary{31,59,-8};
    const auto macroRevision=world.meshVersion({1,0,-1});
    world.apply({deep,boundary*n+Cell{n-1,0,64},Dirt});
    require(world.meshVersion({1,0,-1})==macroRevision,
        "nanoscopic edit must not invalidate neighboring 32-meter macro chunks");
    require(world.detailVersion({boundary*n,boundary*n+Cell{4,4,4}},deep)==world.revision(),
        "nanoscopic edit must invalidate only matching detailed meshes");
    const Bounds nearby{{0,120,0},{8,128,8}};
    const auto beforeRemoteEdit=world.detailVersion(nearby,1);
    require(world.apply({0,{65,58,65},Quartz})>0,"remote detail edit fixture");
    require(world.detailVersion(nearby,1)==beforeRemoteEdit,"remote edit leaves nearby detail cache valid");
    require(world.apply({0,{12,58,12},Quartz})!=0,"same-tile remote edit fixture");
    require(world.detailVersion(nearby,1)==beforeRemoteEdit,"same-tile remote edit leaves fine geometry cached");
    require(world.apply({0,{-1,32,0},Quartz})!=0,"neighbor detail edit fixture");
    require(world.detailVersion(nearby,1)==world.revision(),"detail mesh includes its padded neighbor");
    world.stream({-500,29,-500},2);
    world.stream({0,29,0},2);
    require(world.sample(deep,seed).id==Stone && world.sample(deep,hole).id==Air,
            "both sparse edits survive chunk eviction and return");
    world.stream({65,17,23},2);
    require(world.overlaps({67.5,17.01,23.5},1.0),"tunnel blocks normal body");
    require(!world.overlaps({67.5,17.01,23.5},0.16),"shrunk body fits tunnel");
    std::unordered_map<Cell,Device,CellHash> circuit{{{0,29,12},{Switch,true,{0,1,0}}},{{0,29,13},{Lamp,true,{0,1,0}}}};
    auto net=solveNetwork(circuit,{0,29,11});
    require(std::abs(net.conductance-1/8.64)<1e-10,"circuit resistance");
    circuit[{0,29,12}].closed=false;
    require(solveNetwork(circuit,{0,29,11}).conductance==0,"switch cuts power");
    GeneratorState loaded,open;
    double loadSpeed=0,openSpeed=0,delivered=0;
    for(int i=0;i<900;i++){
        loaded.advance(1.0/180,net.conductance);open.advance(1.0/180,0);
        if(i>=300){loadSpeed+=loaded.speed;openSpeed+=open.speed;delivered+=loaded.gridWatts;}
    }
    require(loadSpeed<openSpeed && delivered>0,"power and braking");
    std::cout<<"Verified exact chunk geometry, sparse holes and placements, swept collision, chunk seams, ray picking and generator.\n";
}

void Game::verifySession(const std::filesystem::path& data){
    using namespace platform;
    combatEnabled=false;
    auto check=[](bool passed,const std::string& part){if(!passed)throw std::runtime_error("Play test: "+part);};
    auto aim=[&](Vec where){
        const auto dir=where-camera();
        const double heading=std::atan2(dir.x,-dir.z),slope=std::atan2(dir.y,std::hypot(dir.x,dir.z));
        look(std::remainder(heading-yaw,2*Pi)/0.0025,(pitch-slope)/0.0025);
        focus();
    };
    auto walk=[&](double x,double z,int count=1100){
        for(int i=0;i<count && std::hypot(feet.x-x,feet.z-z)>0.10;i++){
            aim({x,camera().y,z});
            update(1.0/45,{1,0,0,false,false});
        }
    };
    auto go=[&](double z){
        walk(0.5,z);
        check(std::abs(feet.z-z)<0.25,"reach trail at "+std::to_string(z)+" (at "+std::to_string(feet.z)+")");
    };
    auto mine=[&](int x,int y,int z){
        aim(Vec{double(x)+0.5,double(y)+0.5,double(z)+0.5});
        key(I);drainMiningProof();
    };
    auto bay=[&](int x,int y,int z){
        for(int dx=0;dx<3;dx++)for(int dz:{0,-1,1})mine(x+(x<0?-dx:dx),y,z+dz);
    };
    auto make=[&](int index,int repeats=1){
        if(machineRecipe(recipes[index].makes)){
            aim(CampStation.v()+Vec{0.5,0.54,0.5});key(E);
        }else key(C);
        check(crafting && visibleRecipe(index),"open the appropriate recipe station");
        for(int tries=0;recipe!=index && tries<int(recipes.size());tries++)key(recipe>index?Up:Down);
        check(recipe==index,"navigate to the expected recipe");
        for(int i=0;i<repeats;i++)key(Enter);
        const int product=recipes[index].makes;
        check(product==Generator?built:bag[product]>0,std::string("craft ")+recipes[index].label+" ("+status+")");
        if(crafting)key(C);
    };
    go(-4);
    bay(-3,30,-4);
    go(1);
    bay(-3,30,1);
    check(bag[Timber]>=FullBlock*6ll && bag[Stone]>=FullBlock*7ll,"gather starter timber and stone");
    make(0);
    go(-4);bay(3,30,-4);
    go(1);bay(3,30,1);
    go(5);bay(-3,30,5);bay(3,30,5);
    make(1);
    go(14);
    for(int x:{-4,-5,-6})for(int z=13;z<=16;z++)mine(x,29,z);
    make(2,2);make(3,2);make(4);make(5);make(6);make(7);
    check(built && atGenerator(),"assemble the generator at camp");
    make(2,2);make(8);
    go(15);
    aim({0.5,28.99,12.5});button(3);
    check(devices.contains({0,29,12}),"mount cable beside generator");
    make(9);
    aim({0.5,28.99,13.5});button(3);
    check(devices.contains({0,29,13}),"mount lamp after cable");
    for(int i=0;i<180;i++)update(1.0/90,{});
    check(lightAt({0,29,13})>0.25 && wired,"field lamp receives power");
    go(24);
    walk(56,23.5);
    check(std::abs(feet.x-56)<0.45 && feet.y<21,"follow the trail down to the quarry");
    walk(75,23.5,440);
    check(feet.x<67,"tunnel blocks full-sized player");
    wheel(4);
    for(int i=0;i<45;i++)update(1.0/45,{});
    walk(76,23.5,3400);
    check(feet.x>74 && crawled,"shrink to enter the quartz chamber");
    wheel(3);
    for(int i=0;i<70;i++)update(1.0/45,{});
    aim(feet-Vec{0,0.5,0});
    check(target.has_value() && target->level>=2,"pick a fine block on chamber floor");
    const auto piece=*target;
    const auto before=bag[harvestMaterial(piece.id)];
    key(I);drainMiningProof();
    check(world.sample(piece.level,piece.cell).amount==0
          && bag[harvestMaterial(piece.id)]==before+FullBlock,"harvest a full resource from a fine block");
    check(world.sample(0,parent(piece.cell,subdivisions(piece.level))).amount==FullVolume-volume(piece.level),
          "keep larger block and preserve mined void");
    const auto serial=std::chrono::steady_clock::now().time_since_epoch().count();
    saveFile=std::filesystem::temp_directory_path()/("frontier-qa-"+std::to_string(serial)+".save");
    save();
    const auto temporary=std::exchange(saveFile,{});
    check(std::filesystem::exists(temporary),"write native save");
    world.clearEdits();bag.fill(0);devices.clear();built=false;
    saveFile=temporary;load();saveFile.clear();
    std::filesystem::remove(temporary);
    check(world.sample(piece.level,piece.cell).amount==0
          && bag[harvestMaterial(piece.id)]==before+FullBlock,"reload fine edit and full harvest reward");
    check(built && devices.contains({0,29,13}),"reload generator and field wiring");
    const double oldY=feet.y;
    key(V);
    for(int i=0;i<14;i++)update(1.0/45,{0,0,1,false,false,true});
    check(flying && feet.y>oldY+0.03,"flight raises the player at reduced scale");
    const double peak=feet.y;
    for(int i=0;i<14;i++)update(1.0/45,{0,0,-1,false,false,true});
    check(feet.y<peak-0.025,"flight descends with Q motion");
    key(V);
    check(!flying,"flight toggles off");
    key(E);
    check(level<0 && !ownsWeapon(),"portal rejects travelers without a pistol or rifle");
    bag[PulseRifle]=FullBlock;
    key(E);
    check(level==0 && family==1,"enter the quarry portal while shrunk");
    auto innerWalk=[&](double x,double z){
        for(int frame=0;frame<900 && std::hypot(innerFeet.x-x,innerFeet.z-z)>0.12;frame++){
            aim({x,camera().y,z});
            update(1.0/45,{1,0,0,false,false});
        }
        check(std::hypot(innerFeet.x-x,innerFeet.z-z)<0.20,"navigate hidden world "+std::to_string(level+1));
    };
    for(int depth=0;depth<micro::Count-1;depth++){
        innerWalk(micro::Descent.x,micro::Descent.z-0.4);
        wheel(4);
        for(int i=0;i<40 && level==depth;i++)update(1.0/45,{});
        check(level==depth+1,"shrink through gate to hidden world "+std::to_string(depth+2));
    }
    bag[PulseRifle]=0;
    innerWalk(27.5,5);
    auto& atomic=layer(family,level);
    bool mined=false;
    Cell stolen{};
    for(int x=29;x<32 && !mined;x++)for(int y=5;y<10 && !mined;y++)
        for(int z=4;z<9 && !mined;z++){
            const Cell cell{x,y,z};
            aim(cell.v()+Vec{0.5,0.5,0.5});
            if(!target || target->cell!=cell || protectedMaterial(target->id))continue;
            const int id=harvestMaterial(target->id);
            const auto count=bag[id];
            key(I);drainMiningProof();
            if(atomic.at(cell)==Air && bag[id]==count+FullBlock){mined=true;stolen=cell;}
        }
    check(mined && level==6,"harvest an atom site for a full resource");

    saveFile=temporary;save();
    for(auto& set:nests)for(auto& room:set)room.reset();
    level=family=-1;
    load();saveFile.clear();
    std::filesystem::remove(temporary);
    check(level==6 && family==1 && layer(family,level).at(stolen)==Air,"reload atomic world and depleted site");
    for(int depth=micro::Count-1;depth>=0;depth--){
        key(B);check(level==depth-1,"ascend each nested layer");
    }
    check(entrance()==1,"return to the same quarry entrance");
    feet={24.50,61.0002,-10.50};
    world.stream(floorCell(feet),2);
    for(int x=23;x<=25;x++)for(int z=-12;z<=-10;z++)world.apply({0,{x,60,z},Stone});
    zoom=goalZoom=3.15;precision=3;vertical.reset();flying=false;
    aim({feet.x+0.067,60.99,feet.z});
    check(target && target->level==3 && target->id==Stone,"aim at a small part of a full cube");
    const Hit chipCut=*target;
    const auto balance=bag[Stone];
    key(I);drainMiningProof();
    check(bag[Stone]==balance+FullBlock && !world.sample(chipCut.level,chipCut.cell).amount,
        "exact mining of small stone gives a whole inventory block");
    aim({feet.x+0.094,60.99,feet.z+0.05});
    check(target && target->normal==Cell{0,1,0},"aim to place on empty floor-facing cell");
    const Cell placed=target->previous;
    const Cell outer=parent(placed,subdivisions(3));
    check(!world.sample(0,outer).amount,"small placement starts in an otherwise empty cube");
    key(Two);
    button(3,true);
    check(bag[Stone]==balance && world.sample(3,placed).id==Stone &&
          world.sample(0,outer).amount==volume(3),"exact placement adds only a small cube and consumes one inventory block");
    const Vec placeOrigin=outer.v();
    Geometry beforeGrow;
    terrain::editedRoot(beforeGrow,world,outer,placeOrigin,{1,1,1},!world.sculptedTerrain);
    feet.x-=0.5;
    wheel(-99);
    for(int frame=0;frame<45;frame++)update(0.05,{});
    check(zoom<0.001,"grow completely after moving away from placement");
    Geometry afterGrow;
    terrain::editedRoot(afterGrow,world,outer,placeOrigin,{1,1,1},!world.sculptedTerrain);
    check(!beforeGrow.points.empty() && beforeGrow.points.size()==afterGrow.points.size() &&
        length(geometryBounds(beforeGrow).hi-geometryBounds(afterGrow).hi)<1e-12 &&
        world.sample(3,chipCut.cell).amount==0,"mesh dimensions and removed cell stay unchanged after growth");
    const Cell oreRoot{25,60,-11};
    world.apply({0,oreRoot,CopperOre});
    feet={25.42,61.0002,-10.50};
    zoom=goalZoom=3.15;precision=3;
    aim({feet.x+0.064,60.99,feet.z});
    check(target && target->id==CopperOre && target->level==3,"aim at tiny ore");
    const Cell oreHole=target->cell;
    const auto oreCount=bag[CopperOre];
    key(I);drainMiningProof();
    check(bag[CopperOre]==oreCount+FullBlock,"a tiny ore drop is one whole block");
    feet={24.30,61.0002,-10.48};
    wheel(-100);
    for(int frame=0;frame<90;frame++)update(1.0/45,{});
    check(zoom<0.001,"return to full size with mined ore in backpack");
    // Selected Stone is at picker index 1; move to Copper ore at index 4.
    key(H);key(Down);key(Down);key(Left);key(Enter);
    check(placement[selected]==CopperOre,"build palette selects harvested ore");
    aim({23.45,60.90,-11.12});
    check(target && target->level==0 && target->normal==Cell{0,1,0},"aim to place a full ore block");
    const auto oe=target->previous;
    button(3,true);
    check(bag[CopperOre]==oreCount && world.sample(0,oe).id==CopperOre &&
        world.sample(0,oe).amount==FullVolume && world.sample(3,oreHole).amount==0,
        "ore collected at tiny scale can place a full block without filling the mined hole");
    const Cell mixed{24,61,-12};
    const Cell shard=mixed*4+Cell{1,0,3};
    world.apply({1,shard,Stone});
    world.apply({1,mixed*4+Cell{2,0,3},Dirt});
    const auto stoneBefore=bag[Stone],dirtBefore=bag[Dirt];
    aim(Leaf{shard,1,Stone}.bounds().lo+Vec{0.125,0.125,0.125});
    check(target && target->level==1 && target->cell==shard,"coarse aim hits a real shard");
    key(I);drainMiningProof();
    check(world.sample(1,shard).id==Stone && bag[Stone]==stoneBefore &&
          bag[Dirt]==dirtBefore,"mixed fragments cannot be exchanged for a full-size resource");
    const double floorHeight=feet.y;
    for(int i=0;i<60;i++){
        wheel(i%2?100:-100);
        for(int step=0;step<7;step++){
            update(0.12,{});
            check(!world.overlaps(feet,body()),"rapid scroll keeps player hull clear");
        }
    }
    check(std::abs(feet.y-floorHeight)<0.002,"rapidly shrinking does not sink below the floor");

    // Legacy builds could save the sole a few centimeters into the support.
    feet.y=60.982;
    update(1.0/30,{});
    check(!world.overlaps(feet,body()) && feet.y>=61,"recover a legacy position partly inside the floor");
    feet={67.5,17.0002,23.5};
    world.stream(floorCell(feet),2);
    precision=3;zoom=goalZoom=3.15;vertical.reset();
    wheel(-100);
    for(int i=0;i<100;i++){
        update(0.10,{});
        check(!world.overlaps(feet,body()),"growth stops short of tunnel roof");
    }
    check(zoom>0 && zoom<1.0 && feet.y>16.999 && world.overlaps(feet,body()*1.02),
        "tunnel permits safe growth only as far as it fits (zoom "+number(zoom,4)+")");
    const auto eye=camera();
    const Vec clearance{0.02*body(),0.02*body(),0.02*body()};
    check(world.visitMatter({eye-clearance,eye+clearance},[](Leaf leaf){return leaf.material==Water;}),
        "collider protects the view point from the ceiling too");
    saveFile=temporary;save();
    world.clearEdits();bag.fill(0);load();saveFile.clear();
    std::filesystem::remove(temporary);
    check(world.sample(3,placed).id==Stone && world.sample(0,outer).amount==volume(3) &&
        world.sample(3,chipCut.cell).amount==0 && world.sample(3,oreHole).amount==0 &&
        world.sample(0,oe).id==CopperOre,"reload at another scale preserves the little block, both holes and the full ore block");
    {
        const std::string interrupted="FRONTIER 3\nstate 1 0 0 0 6 0 1\n";
        std::ofstream legacy(temporary);
        legacy<<interrupted;
        legacy.close();
        saveFile=temporary;load();save();
        std::ifstream kept(temporary);
        const std::string original((std::istreambuf_iterator<char>(kept)),{});
        check(original==interrupted && saveFile.empty(),"interrupted legacy save remains untouched");
        kept.close();std::filesystem::remove(temporary);
    }
    // Exercise the new workshop recipes and complete an electrical mining cycle.
    feet={0.5,29,13.5};zoom=goalZoom=0;precision=0;
    world.stream(floorCell(feet),2);
    bag[Iron]=132LL*FullBlock;
    bag[Timber]=20LL*FullBlock;
    bag[Quartz]=2LL*FullBlock;
    workshop=Workshop::Workbench;
    recipe=11;craft();
    check(bag[IronPick]==FullBlock,"iron pick recipe");
    workshop=Workshop::Machine;
    recipe=12;craft();
    check(bag[Fabricator]==FullBlock,"machine crafter recipe");
    const Cell crafter{2,29,13};
    devices.emplace(crafter,Device{Fabricator});
    recipe=13;craft();
    check(bag[Quarry]==FullBlock,"quarry recipe near crafter");
    recipe=14;craft();
    check(bag[North]==FullBlock,"craft North at the Machine Crafter");
    recipe=28;
    const auto ironBeforeWell=bag[Iron];craft();
    check(bag[ResourceWell]==FullBlock && ironBeforeWell-bag[Iron]==5*FullBlock,"resource generator costs five iron");
    check(!visibleRecipe(21) && visibleRecipe(15),"machine crafter offers machines and keeps furniture out");
    const Cell mineCell{1,29,11},deposit{2,27,11};
    devices[mineCell]=Device{Quarry,true,{0,1,0},IronOre,0};
    world.apply({0,deposit,IronOre});
    refreshGrid();
    check(network.quarries.contains(mineCell),"quarry adds a connected electrical load");
    const auto ironOreBefore=bag[IronOre];
    aim(mineCell.v()+Vec{0.5,0.25,0.5});
    key(E);
    check(machineConsole==mineCell && !wantsCapture(),"E opens Quarry controls and releases the mouse");
    const Cell northCell{1,29,14},wellCell{0,29,16};
    devices[northCell]=Device{North};
    bag[North]=0;
    devices[wellCell]=Device{ResourceWell,false};
    for(int i=0;i<120 && devices.at(mineCell).energy<=0;i++)update(1.0/60,{});
    const auto quarryProgress=devices.at(mineCell).energy;
    const auto cycleBudget=devices.at(mineCell).cycleEnergy;
    check(quarryProgress>0 && quarryProgress<cycleBudget,"Quarry charges toward a fixed cycle budget");
    key(Enter);
    check(!network.quarries.contains(mineCell),"paused Quarry removes its electrical load");
    for(int i=0;i<180;i++)update(1.0/60,{});
    check(devices.at(mineCell).energy==quarryProgress && bag[IronOre]==ironOreBefore,
        "pausing preserves progress and prevents mining");
    key(platform::Escape);
    check(wantsCapture(),"closing Quarry controls restores look");
    const auto beforeNorth=bag[Iron];
    recipe=14;craft();
    check(!bag[North] && bag[Iron]==beforeNorth,"cannot craft a second North");
    aim(northCell.v()+Vec{0.5,1.36,0.5});
    button(3);
    check(northTerminal && !machineConsole && devices.contains(northCell),"North interaction opens armory terminal");
    // Real North purchases consume inventory and survive world serialization.
    bag[Iron]+=50LL*FullBlock;bag[Copper]+=25LL*FullBlock;bag[Quartz]+=20LL*FullBlock;
    const auto ironBeforeUpgrade=bag[Iron],copperBeforeUpgrade=bag[Copper];
    northShopRow=0;key(Enter);
    check(magazineLevel==1 && magazineCapacity()==16 &&
          bag[Iron]==ironBeforeUpgrade-4*FullBlock &&
          bag[Copper]==copperBeforeUpgrade-2*FullBlock,
          "North magazine purchase spends real resources and adds four slots");
    northShopRow=1;key(Enter);
    check(damageLevel==1,"North upgrades rifle damage");
    northShopRow=2;key(Enter);
    check(autoFireEnabled,"North unlocks automatic fire");
    const auto roundsBeforeNorth=bag[PulseRounds];
    northShopRow=3;key(Enter);
    check(bag[PulseRounds]==roundsBeforeNorth+12*FullBlock,"North sells a dozen real rounds");
    // Restore pre-shop ammo for the later crafting and firing contract tests.
    bag[PulseRounds]=roundsBeforeNorth;
    const auto stockBeforeCosmetics=bag;
    const auto wardrobeBeforeTest=wardrobe;
    const auto progressionBeforeShopTest=progression;
    wardrobe={};
    bag[Timber]=12*FullBlock;bag[Copper]=4*FullBlock;
    northShopRow=4;key(Enter);
    check(wardrobe.mesh()==1 && bag[Timber]==0,"North unlocks and equips sleeve for actual timber");
    key(Enter);key(Enter);
    check(wardrobe.mesh()==1 && bag[Timber]==0,"Unlocked clothing switches free without spending resources again");
    northShopRow=5;key(Enter);
    check(wardrobe.mesh()==3 && bag[Copper]==0,"North equips independent glove slot");
    northShopRow=6;key(Enter);
    check(bag[Copper]==0 && bag[Timber]==0,"North rejects insufficient stock");
    bag[Timber]=20*FullBlock;
    key(Enter);
    check(bag[Copper]==FullBlock && bag[Timber]==0,"North exchange consumes timber for copper");
    const auto creditsBeforeTrade=progression.balance();
    bag[Stone]=30*FullBlock;northShopRow=8;
    key(Enter);key(Enter);key(Enter);
    check(progression.balance()==creditsBeforeTrade+6 && bag[Stone]==0,"North sells gathered stone for campaign credits");
    northShopRow=9;const auto ammoBeforeCredits=bag[PulseRounds];key(Enter);
    check(progression.balance()==creditsBeforeTrade && bag[PulseRounds]==ammoBeforeCredits+12*FullBlock,
          "North spends shared campaign credits for ammunition");
    progression=progressionBeforeShopTest;
    bag=stockBeforeCosmetics;
    key(platform::Escape);check(!northTerminal,"North terminal closes with Escape");
    feet={0.5,29.001,15.15};
    aim(wellCell.v()+Vec{0.5,0.44,0.5});
    key(E);
    check(machineConsole==wellCell,"focus opens resource generator controls (aimed "+
        (deviceTarget?std::to_string(deviceTarget->x)+","+std::to_string(deviceTarget->y)+","+std::to_string(deviceTarget->z):"terrain")+")");
    key(Left);key(Left);
    check(devices.at(wellCell).material==Quartz,"choose generated resource");
    key(Enter);
    const auto quartzBefore=bag[Quartz];
    workWells(0.25);workWells(0.50);
    check(bag[Quartz]==quartzBefore,"resource generator waits until a full second");
    workWells(0.25);workWells(0.40);
    check(bag[Quartz]==quartzBefore+FullBlock,"resource generator produces exactly one resource per second");
    key(platform::Escape);
    saveFile=temporary;
    save();
    {
        Game restored(renderer,data,temporary);
        restored.readOnly();
        const auto& quarry=restored.devices.at(mineCell);
        const auto& well=restored.devices.at(wellCell);
        check(!quarry.closed && std::abs(quarry.energy-quarryProgress)<1e-7 && quarry.cycleEnergy==cycleBudget,
            "Quarry pause, energy and fixed budget survive reload");
        check(restored.devices.contains(northCell) && well.closed && well.material==Quartz && std::abs(well.energy-0.4)<1e-7,
            "North location and resource production settings survive reload");
        check(restored.magazineLevel==1 && restored.damageLevel==1 && restored.autoFireEnabled &&
              restored.magazineCapacity()==16,"North rifle upgrades survive reload");
        check(restored.wardrobe.mesh()==3 && restored.wardrobe.owns(identity::Sleeve,1) &&
              restored.wardrobe.owns(identity::Gloves,1),"North wardrobe unlocks and equipment survive world reload");
    }
    saveFile.clear();
    // The armory upgrade persisted correctly; restore baseline weapon behavior
    // for subsequent preexisting semi-auto damage and crafting regression checks.
    magazineLevel=damageLevel=0;autoFireEnabled=false;wardrobe=wardrobeBeforeTest;
    {
        std::ofstream legacy(temporary);
        // v0.5.4 initially saved the target and joules without a budget or job.
        legacy<<"FRONTIER 3\nstate 1 0 0 0 6 0 1\n"
              <<"dev 1 29 11 "<<int(Quarry)<<" 1 0 1 0 "<<int(IronOre)<<" 2\n"
              <<"dev 1 29 14 "<<int(North)<<" 1 0 1 0 "<<int(Stone)<<" 0\nend\n";
    }
    {
        Game legacy(renderer,data,temporary);
        legacy.readOnly();
        check(legacy.devices.at(mineCell).energy==2 && legacy.devices.at(mineCell).material==IronOre,
            "legacy Quarry energy and material load");
        check(legacy.devices.at(northCell).id==North,
            "legacy North material remains compatible");
    }
    std::filesystem::remove(temporary);
    aim(mineCell.v()+Vec{0.5,0.25,0.5});
    key(E);key(Enter);key(platform::Escape);
    check(network.quarries.contains(mineCell),"resumed Quarry reconnects its electrical load");
    const auto field=generator.field;
    generator.field=0;
    update(1.0/60,{});
    check(devices.at(mineCell).energy==quarryProgress,"power cutoff never spends smoothed voltage as real energy");
    generator.field=field;
    for(int i=0;i<1200 && bag[IronOre]==ironOreBefore;i++)update(1.0/60,{});
    check(bag[IronOre]==ironOreBefore+FullBlock && !world.sample(0,deposit).amount,
        "powered Quarry removes a matching physical deposit");
    bag[Iron]=40LL*FullBlock;bag[Copper]=30LL*FullBlock;bag[Quartz]=18LL*FullBlock;
    bag[Coal]=8LL*FullBlock;bag[Timber]=20LL*FullBlock;
    workshop=Workshop::Machine;recipe=15;craft();
    check(bag[PrismPress]==FullBlock,"craft Prism Press through camp machine crafter");
    workshop=Workshop::Press;recipe=17;craft();
    check(!bag[PulseCrystal],"pulse crystals require a mounted press");
    const Cell press{2,29,15};
    devices[press]=Device{PrismPress};
    recipe=16;craft();
    recipe=17;craft();
    recipe=18;craft();
    recipe=19;craft();
    check(!visibleRecipe(19) && !bag[QuartzSight],"obsolete separate sight cannot be crafted");
    recipe=27;craft();
    workshop=Workshop::Machine;recipe=20;craft();
    check(!visibleRecipe(16) && bag[PulsePistol]==0 && bag[PulseRifle]==FullBlock &&
        bag[PulseRounds]==5LL*FullBlock && !bag[QuartzSight] && bag[PowerPack]==FullBlock,
        "retired pistol cannot be crafted; rifle has permanent optic and five rounds");
    recipe=29;craft();
    check(bag[HouseBuilder]==FullBlock,"craft a House Builder");
    workshop=Workshop::House;
    const Cell builder{0,29,10};
    devices[builder]=Device{HouseBuilder};
    workshopCell=builder;
    recipe=24;craft();
    check(!bag[Plank],"House Builder needs connected power");
    refreshGrid();generator.rms2=5;
    recipe=24;craft();recipe=25;craft();
    check(housePower(builder)>0.025 && bag[Plank]==4LL*FullBlock && bag[RoofTile]==4LL*FullBlock,
        "powered House Builder crafts furnishings exclusively");
    bag[IronPick]=0;bag[Pick]=FullBlock;pickUses=5;
    workshop=Workshop::Workbench;recipe=26;craft();
    check(!bag[Pick] && bag[IronPick]==FullBlock,"temper a worn stone pick into an infinite iron pick");
    key(X);key(Z);
    check(armed && weapon==PulseRifle && sightOn,"only rifle equipped with its integrated sight");
    key(X);check(!armed,"rifle can be holstered");
    key(X);key(Z);check(armed && weapon==PulseRifle && sightOn,"holstered rifle can be re-equipped");
    // The legacy play-test predates magazines. Five crafted rounds in the
    // inventory do not establish that the newly crafted rifle is loaded.
    std::cout<<"Legacy combat witness: magazine="<<rifleLoaded
             <<" total="<<bag[PulseRounds]/FullBlock<<'\n';
    if(rifleLoaded==0){
        const auto emptyAmmo=bag[PulseRounds];
        const auto emptySequence=shotSequence;
        fire();
        check(bag[PulseRounds]==emptyAmmo && shotSequence==emptySequence,
              "empty magazine cannot emit a round");
        key(R);
        check(rifleReloadRemaining>0,"reload crafted rifle through actual input");
        for(int frame=0;frame<60;frame++)update(1.0/60,{});
        check(rifleReloadRemaining==0 && bag[PulseRounds]==emptyAmmo,
              "timed reload preserves total ammunition");
    }
    check(rifleLoaded==5,"legacy combat fixture has five loaded rounds");
    generator.rms2=10;
    for(int i=0;i<18;i++)updateExpedition(1.0/60);
    check(battery>0,"camp generator recharges wearable battery");
    const double charged=battery;
    aiming=true;sightBlend=1;
    family=0;level=0;innerFeet=micro::Arrival;innerZoom=innerGoal=0;
    updateExpedition(1.0/60);
    check(battery<charged,"powered quartz sight draws charge outside camp");
    for(int set=0;set<2;set++)for(int depth=0;depth<micro::Count;depth++){
        auto& critters=wildlife(set,depth);
        std::set<Cell> spawns;
        for(const auto& creature:critters.enemies)spawns.insert(floorCell(creature.feet));
        check(critters.defeated.none() && spawns.size()==expedition::Hostiles,"20 unique crawler spawns per layer");
    }
    auto& village=layer(0,expedition::Village);
    const Cell villageDoor{13,5,11};
    const Vec doorway{13.50,5.001,11.52};
    check(village.at(villageDoor)==Door && village.overlaps(doorway,1),"village includes a functional closed door");
    check(village.set(villageDoor,OpenDoor) && !village.overlaps(doorway,1),"open door leaves a clear passage");
    const Vec childPosition=micro::Arrival+Vec{4,2,-1};
    const Vec mapped=micro::toParent(0,expedition::Village,childPosition);
    check(length(mapped-micro::Descent-(childPosition-micro::Arrival)*micro::parentScale(expedition::Village))<1e-12,
        "layer coordinates retain measured parent-space offsets");

    combatEnabled=true;
    auto& critters=wildlife(family,level);
    critters.defeated.set();critters.defeated.reset(0);
    auto& crawler=critters.enemies[0];
    crawler.feet={24.5,5.001,8.5};crawler.health=60;
    const double farSeparation=length(crawler.feet-innerFeet);
    updateExpedition(0.12);
    check(length(crawler.feet-innerFeet)<farSeparation,"crawler navigates toward Delbert");
    crawler.feet={24.5,5.001,5.51};crawler.attack=0;
    updateExpedition(0.015);
    check(health==80,"crawler inflicts exactly 20 melee damage");
    crawler.feet={24.5,5.001,8.5};
    const Cell shield{24,6,6};
    auto& combatRoom=layer(family,level);
    check(combatRoom.set(shield,Stone),"place a test shield in crawler arena");
    aim(crawler.feet+Vec{0,0.79,0});
    const auto shotBefore=shotSequence;
    button(1);drainMiningProof();
    check(shotSequence==shotBefore+1 && rifleLoaded==4 && bag[PulseRounds]==4LL*FullBlock,
          "shielded shot emits one round and conserves magazine accounting");
    check(!critters.defeated[0] && crawler.health==60,"terrain stops a fired round");
    combatRoom.set(shield,Air);
    button(1);drainMiningProof();
    check(shotSequence==shotBefore+2 && rifleLoaded==3 &&
          critters.defeated[0] && bag[PulseRounds]==3LL*FullBlock,
          "one click fires one round and defeats the targeted crawler");
    std::cout<<"PASS: shielded and exposed crawler, two rounds, magazine and inventory agree\n";
    saveFile=temporary;save();saveFile.clear();
    {
        Game restored(renderer,data,temporary);
        restored.readOnly();
        check(restored.health==80 && restored.armed && restored.sightOn &&
            std::abs(restored.battery-battery)<1e-7,"Delbert equipment and health survive reload");
        check(restored.wildlife(0,0).defeated[0] && restored.layer(0,expedition::Village).at(villageDoor)==OpenDoor,
            "defeated crawlers and village door changes survive reload");
    }
    std::filesystem::remove(temporary);
    const double oldSurface=std::pow(0.25,mobility::PreviousSurfaceZoom);
    const double oldRealm=std::pow(0.42,mobility::PreviousRealmZoom);
    combatEnabled=false;
    family=level=-1;
    feet={21.52,59.001,-13.25};
    zoom=goalZoom=mobility::PreviousSurfaceZoom;
    flying=true;smoothInput={};vertical.reset();grounded=false;
    world.stream(floorCell(feet),2);
    wheel(100);
    for(int i=0;i<45;i++)update(1.0/60,{});
    check(std::abs(body()-oldSurface*std::pow(0.25,mobility::ExtraSteps*mobility::SurfaceStep))<1e-12 && precision==FineDepth,
        "surface scroll reaches ten more detents and exposes the eighth detail tier");
    const Vec start=feet;
    for(int i=0;i<60;i++)update(1.0/60,{1,0,0,false,false,false});
    const double walking=length(feet-start);
    feet=start;smoothInput={};
    for(int i=0;i<60;i++)update(1.0/60,{1,0,0,false,false,true});
    check(length(feet-start)>0.012 && length(feet-start)>6*walking && !overlapsField(feet,body()),
        "Ctrl restores brisk traversal at the smallest scale");
    feet=start;smoothInput={};
    const double surfaceCell=1.0/subdivisions(FineDepth);
    const Cell surfaceSeed=floorCell((camera()+Vec{0.00009,0,0})/surfaceCell);
    check(world.apply({FineDepth,surfaceSeed,Stone})==1,"plant smallest surface cell");
    aim((surfaceSeed.v()+Vec{0.5,0.5,0.5})*surfaceCell);
    const auto surfaceBalance=bag[Stone];
    armed=false;
    key(I);drainMiningProof();
    check(!world.sample(FineDepth,surfaceSeed).amount && bag[Stone]==surfaceBalance+FullBlock,
        "mine the eighth-tier surface target for a whole resource");

    family=1;level=micro::Count-1;
    innerZoom=innerGoal=mobility::PreviousRealmZoom;
    innerFeet={24.53,5.04,7.75};smoothInput={};vertical.reset();
    wheel(100);
    for(int i=0;i<45;i++)update(1.0/60,{});
    check(std::abs(innerSize()-oldRealm*std::pow(0.42,mobility::ExtraSteps*mobility::RealmStep))<1e-12 && realmTier()==6,
        "hidden realm scroll reaches ten more detents and exposes the sixth detail tier");
    const Vec origin=innerFeet;
    for(int i=0;i<60;i++)update(1.0/60,{0,0,1,false,false,true});
    check(innerFeet.y-origin.y>1.5 && !layer(family,level).overlaps(innerFeet,innerSize()),
        "tiny realm flight traverses an entire cell in one second");
    innerFeet=origin;smoothInput={};
    const double realmCell=1.0/subdivisions(6);
    const Cell grain=floorCell((camera()+Vec{0.0018,0,0})/realmCell);
    auto& realm=layer(family,level);
    check(realm.setDetail(6,grain,Quartz),"place a fine quartz grain in a realm");
    aim((grain.v()+Vec{0.5,0.5,0.5})*realmCell);
    const auto realmBalance=bag[Quartz];
    key(I);drainMiningProof();
    check(!realm.blocks().sample(6,grain).amount && bag[Quartz]==realmBalance+FullBlock,
        "realm selection mines a tiny grain without removing the entire parent");
    const Cell rest=grain+Cell{0,3,0};
    check(realm.setDetail(6,rest,Quartz),"place a persistent tiny grain");
    saveFile=temporary;save();saveFile.clear();
    {
        Game restored(renderer,data,temporary);
        restored.readOnly();
        check(restored.level==micro::Count-1 && std::abs(restored.innerSize()-oldRealm*std::pow(0.42,mobility::ExtraSteps*mobility::RealmStep))<1e-10 &&
            restored.layer(1,micro::Count-1).blocks().sample(6,rest).id==Quartz,
            "reload the smallest scale and preserve real tiny realm placement");
    }
    std::filesystem::remove(temporary);
    level=family=-1;
    feet={0.5,62.1,0.5};zoom=goalZoom=0;precision=0;flying=false;
    world.stream(floorCell(feet),2);
    witness={};witness.active=true;witness.family=family;witness.level=level;
    witness.feet=feet+Vec{14,0,0};witness.heading=-Pi/2;
    yaw=Pi/2;pitch=0;
    const auto firstSeen=witness.feet;
    for(int i=0;i<72;i++){
        const Vec previous=witness.feet;
        updateWitness(1.0/60);
        check(witness.observed && length(witness.feet-previous)>0.001,
              "watching the open-ground stalk never suspends its stride");
    }
    check(length(witness.feet-firstSeen)>0.5 && health==80,"\"god.\" stalks continuously in direct view without harming Delbert");
    combatEnabled=true;witness.stareTime=0;witnessCueCooldown=0;
    for(int i=0;i<6;i++)updateWitness(0.1);
    check(witness.observed && witness.stareTime>0.59 && witnessCueCooldown>16,
        "sustained sight triggers the witness audio once");
    const double cooldown=witnessCueCooldown;
    const Vec whileWatching=witness.feet;
    for(int i=0;i<6;i++)updateWitness(0.1);
    check(witnessCueCooldown<cooldown && length(witness.feet-whileWatching)>0.3,"continued sight keeps the crawler moving without retriggering the cue");
    combatEnabled=false;
    key(Tab);
    check(inventory && !wantsCapture(),"Tab opens inventory and releases the pointer");
    key(Tab);
    check(!inventory && wantsCapture(),"Tab closes inventory");
    key(F);
    check(flashlight,"F toggles the flashlight");
    key(F);
    check(!flashlight,"F turns the flashlight off");
    const Vec atShot=witness.feet;
    aim(witness.rig.frame.point(witness.rig.pose.chest));armed=true;
    const auto ammo=bag[PulseRounds];
    button(1);drainMiningProof();
    const auto& absorbed=bolts[(nextBolt+bolts.size()-1)%bolts.size()];
    check(absorbed.absorbed && length(absorbed.to-camera())<15 && bag[PulseRounds]==ammo &&
        witness.feet==atShot,"\"god.\" absorbs a fired round without reacting");
    armed=false;
    yaw=-Pi/2;pitch=0;
    for(int i=0;i<24;i++)updateWitness(0.10);
    const double separation=length(witness.feet-feet);
    check(witness.feet!=atShot && separation>=10 && separation<=20,"\"god.\" relocates while out of view");
    zoom=goalZoom=0.5;precision=mobility::surfaceDetail(zoom);updateWitness(0.1);
    check(witness.scale==body(),"\"god.\" scales with Delbert");
    {
        const auto saved=witness;
        const auto savedPrecision=precision;
        witness.feet={39.5,61.000001,39.5};
        witness.scale=1;witness.heading=0;precision=1;
        world.stream(floorCell(witness.feet),2);
        const std::array<Vec,4> stance={{{-.35,0,-.89},{.35,0,-.89},{-.68,0,1.53},{.68,0,1.53}}};
        for(const auto offset:stance){
            const auto point=witness.feet+offset;
            world.apply({0,floorCell({point.x,60,point.z}),Stone});
        }
        const Cell raised=floorCell((witness.feet+stance[2])*4);
        world.apply({1,raised,Stone});
        witness.crouched=true;witness.climbing=witness.falling=witness.rig.ready=false;
        updateWitnessRig(0);
        for(int i=0;i<4;i++){
            const auto& limb=witness.rig.limbs[i];
            check(limb.phase==contact::Phase::Stance && std::abs(limb.support.point.y-(i==2?61.25:61))<0.001,
                "all four crouched limbs plant independently on an uneven ledge");
        }
        world.apply({1,raised,Air});
        updateWitnessRig(1.0/60);
        const auto& hand=witness.rig.limbs[2];
        check(hand.phase!=contact::Phase::Stance || hand.support.point.y<61.001,
            "a removed handhold releases on the next update");
        witness=saved;precision=savedPrecision;refreshWitnessMesh(0);
        world.stream(floorCell(feet),2);
    }
    zoom=goalZoom=0;precision=0;
    witness.feet=feet+Vec{26,0,0};witness.scale=1;
    yaw=Pi/2;pitch=0;
    const auto distant=witness.feet;
    updateWitness(0.1);
    check(length(witness.feet-distant)>0 && length(witness.feet-distant)<0.6 && witness.step==1,
        "\"god.\" walks visibly when outside stalking range");
    witness.feet=feet+Vec{2,0,0};witness.wait=0;yaw=-Pi/2;
    updateWitness(0.1);
    check(length(witness.feet-feet)>=10,"\"god.\" can relocate after Delbert comes within three blocks");

    feet={68.5,59.001,79.5};yaw=-Pi/2;
    world.stream(floorCell(feet),2);
    for(int z=74;z<=84;z++)for(int x=35;x<=47;x++){
        world.apply({0,{x,58,z},Stone});
        if(x>=40)for(int y=59;y<=61;y++)world.apply({0,{x,y,z},Stone});
    }
    witness.feet={38.94,59.001,79.5};witness.heading=Pi/2;witness.climbing=false;
    bool climbed=false,crested=false;
    for(int frame=0;frame<160 && !crested;frame++){
        const auto before=witness.feet;
        updateWitness(1.0/60);
        check(length(witness.feet-before)<0.33,"climbing advances smoothly without teleporting");
        check(!world.overlaps(witness.feet,4.15,2.25/4.15),"climber keeps its hull outside the wall");
        climbed|=witness.climbing && witness.feet.y>59.5;
        crested=climbed && !witness.climbing && witness.feet.x>39.8 && witness.feet.y>=61.999;
    }
    check(climbed && crested,"\"god.\" scales a three-block wall and steps onto its top");

    {
        const auto saved=witness;
        witness.feet={42,72,79};witness.heading=0;witness.scale=1;
        witness.crouched=witness.climbing=witness.rig.ready=false;witness.falling=true;
        updateWitnessRig(0);
        const auto origin=witness.feet+Vec{0,0.25,2};
        check(witnessHit(origin,{0,0,-1},4)==4,"shots pass through the space between the legs");

        witness.feet={38.94,59.001,79.5};witness.heading=Pi/2;
        witness.climbing=witness.crouched=true;witness.climbDirection={1,0,0};
        witness.falling=witness.rig.ready=false;
        updateWitnessRig(0);
        const auto& palm=witness.rig.limbs[2];
        check(palm.phase==contact::Phase::Stance,"the raised palm finds the wall");
        const auto start=palm.support.point+palm.support.normal*0.16;
        const auto ray=palm.support.normal*-1;
        check(witnessHit(start,ray,0.20)<0.20,"the rendered palm absorbs a shot at its wall contact");
        witness.feet.z+=2;witness.rig.ready=false;
        updateWitnessRig(0);
        check(witnessHit(start,ray,0.20)==0.20,"the prior palm position clears when the body moves");
        witness=saved;refreshWitnessMesh(0);
    }

    const Cell powerSource{12,58,12},powerLamp{13,58,12};
    auto savedDevices=std::exchange(devices,{});
    const bool oldLegacy=legacyRig;
    legacyRig=false;night=false;
    devices[powerLamp]=Device{Lamp};
    devices[powerSource]=Device{CrankGenerator};
    refreshGrid();
    const double crank=lightAt(powerLamp);
    devices[powerSource].id=SolarPanel;refreshGrid();
    check(crank>0 && std::abs(lightAt(powerLamp)-crank*2)<1e-8,"solar provides twice the crank output in daylight");
    night=true;refreshGrid();
    check(lightAt(powerLamp)==0,"solar stops generating at night");
    night=false;legacyRig=oldLegacy;devices=std::move(savedDevices);refreshGrid();

    feet={111.5,62.0002,95.5};zoom=goalZoom=0;precision=0;
    world.stream(floorCell(feet),2);
    world.apply({0,{111,61,95},Stone});
    world.apply({0,{111,63,95},Stone});
    check(world.overlaps(feet,body(),PlayerHeight) && !world.overlaps(feet,body(),CrouchHeight),
        "standing and crouched Delbert hulls have their intended heights");
    stance(true);stance(false);
    check(crouched,"releasing crouch under a low ceiling keeps the smaller hull");
    world.apply({0,{111,63,95},Air});stance(false);
    check(!crouched,"Delbert stands after clearing the ceiling");

    const Cell floor{113,62,95};
    world.apply({0,floor,CampTile});
    world.apply({0,{112,61,95},Stone});
    aim(floor.v()+Vec{0.25,0.55,0.5});
    bag[IronPick]=0;button(1);drainMiningProof();
    check(world.sample(0,floor).id==CampTile,"ordinary mining preserves camp flooring");
    bag[IronPick]=FullBlock;const auto campBalance=bag[CampTile];key(I);drainMiningProof();
    check(!world.sample(0,floor).amount && bag[CampTile]==campBalance+FullBlock,"iron pick recovers camp flooring");
    const auto oldGates=gates;
    gates[0]=Vec{114.5,62,95.5};
    aim(*gates[0]+Vec{0,1.19,0});
    button(1);drainMiningProof();
    check(!gates[0] && bag[MeadowGate]==FullBlock,"iron pick recovers a portal into the build inventory");
    world.apply({0,{113,61,95},Stone});
    selectMaterial(MeadowGate);aim({113.47,61.99,95.55});button(3);
    check(gates[0] && floorCell(*gates[0])==Cell{113,62,95} && !bag[MeadowGate],
        "portal can be mounted on another supported surface");
    saveFile=temporary;save();saveFile.clear();
    {
        Game restored(renderer,data,temporary);
        restored.readOnly();
        check(restored.gates==gates,"relocated portal coordinates survive save and reload");
    }
    std::filesystem::remove(temporary);gates=oldGates;

    input::Bindings remapped(temporary);
    check(remapped.assign(0,platform::I) && remapped.physical(W)==I && remapped.physical(I)==W && remapped.save(),
        "binding conflict swaps controls and saves the change");
    const input::Bindings reopened(temporary);
    check(reopened.physical(W)==I && reopened.logical(W)==I,"controls persist across sessions");
    std::filesystem::remove(temporary);
    {
        std::ofstream blocked(temporary);
        blocked<<"original test data";
    }
    saveFile=temporary/"world.save";
    paused=true;enableWorldPicker("Test world");
    key(W);
    check(paused && !requestsWorldPicker(),"a failed save keeps the current world open");
    saveFile.clear();
    std::filesystem::remove(temporary);
    std::cout<<"Verified tutorial, scale transitions, v0.6.0 shrink range, tiny movement and mining, layered saves, workshop, combat, encounter behavior and bindings.\n";
}

micro::Area& Game::layer(int set,int depth){
    auto& area=nests[set][depth];
    if(!area)area=std::make_unique<micro::Area>(set,depth,world.seed,modernWorld);
    return *area;
}
int Game::entrance() const {
    for(int i=0;i<int(gates.size());i++)if(gates[i] && length(feet-*gates[i])<2.7)return i;
    return -1;
}
bool Game::descend(bool shortcut){
    const int gate=level<0?entrance():family;
    const int child=level+1;
    if(gate<0 || child>=micro::Count)return false;
    if(level>=0 && length(innerFeet-micro::Descent)>3.1)return false;
    if(level<0 && (shortcut?zoom<0.75:zoom<2.6 || goalZoom<2.6))return false;
    if(level>=0 && (shortcut?innerZoom<0.28:innerZoom<0.72 || innerGoal<0.72))return false;
    if(!ownsWeapon()){
        if(shortcut || statusTime<=0)message("Carry a pistol or rifle to enter a portal");
        return shortcut;
    }
    if(!shortcut && !modernWorld){
        const double matched=std::log(micro::parentScale(child))/std::log(level<0?0.25:0.42);
        double& localGoal=level<0?goalZoom:innerGoal;
        const double localZoom=level<0?zoom:innerZoom;
        if(localZoom+0.018<matched){
            localGoal=std::max(localGoal,matched);
            portalZoom=true;
            return false;
        }
    }
    if(level<0){surfaceYaw=yaw;surfacePitch=pitch;}
    else rope[level]={innerFeet,yaw,pitch,innerZoom};
    // A successful portal crossing ends the previous realm's audio session.
    resetWorldAudio();footstepGait.reset();ambientGain=0;witnessDread=witnessStance=0.;miningStroke.cancel();
    clearFractal();
    family=gate;level=child;
    innerFeet=micro::Arrival;
    innerZoom=innerGoal=0;
    vertical.reset();grounded=false;smoothInput={};previousJump=false;portalZoom=false;
    for(auto& bolt:bolts)bolt.age=1;
    for(auto& chip:toolChips)chip.age=1;
    layer(family,level);
    message(std::string("Entered ")+micro::details(level).name);
    return true;
}
void Game::ascend(){
    if(level<0)return;
    const int previous=level;
    const double scale=innerSize()*micro::parentScale(previous);
    const Vec parentPoint=micro::toParent(family,previous,innerFeet)+
        (previous==0?gateAnchor(family)-micro::Entrances[family]:Vec{});
    resetWorldAudio();footstepGait.reset();ambientGain=0;witnessDread=witnessStance=0.;miningStroke.cancel();
    level--;
    vertical.reset();grounded=false;smoothInput={};previousJump=false;portalZoom=false;
    for(auto& bolt:bolts)bolt.age=1;
    for(auto& chip:toolChips)chip.age=1;
    if(level<0){
        feet=parentPoint;
        family=-1;
        zoom=std::clamp(std::log(scale)/std::log(0.25),0.0,mobility::SurfaceZoom);
        if(modernWorld)zoom=std::clamp(std::round(zoom),0.0,double(FineDepth));
        goalZoom=modernWorld?0:0.55;
        precision=surfaceTier();
        world.stream(floorCell(feet),2);
        recoverPosition();
        message("Returned to the surface");
    }else{
        auto& room=layer(family,level);
        innerZoom=std::clamp(std::log(scale)/std::log(modernWorld?0.25:0.42),0.0,mobility::RealmZoom);
        if(modernWorld)innerZoom=std::clamp(std::round(innerZoom),0.0,6.0);
        innerFeet=parentPoint;
        if(room.overlaps(innerFeet,innerSize(),hullHeight())){
            const Vec anchored=micro::Descent+Vec{0,0.08,0};
            innerFeet=room.overlaps(anchored,innerSize(),hullHeight())?rope[level].feet:anchored;
        }
        innerGoal=modernWorld?0:std::min(0.46,rope[level].zoom);
        recoverPosition();
        message(std::string("Rose out of ")+micro::details(previous).name);
    }
    focus();
}

void Game::moveMicro(double dt,const Motion& controls){
    auto& region=layer(family,level);
    if(region.overlaps(innerFeet,innerSize(),hullHeight()))recoverPosition();
    const double request=std::lerp(innerZoom,innerGoal,1-std::exp(-11*dt));
    const double wanted=modernWorld?innerGoal:std::abs(request-innerGoal)<0.002?innerGoal:request;
    const auto fits=[&](double value){return !region.overlaps(innerFeet,std::pow(modernWorld?0.25:0.42,value),hullHeight());};
    if(modernWorld)innerZoom=mobility::fitTier(int(innerZoom),int(innerGoal),fits);
    else innerZoom=fitZoom(innerZoom,wanted,fits);
    if(wanted<innerZoom-1e-5 && statusTime<=0)message("Move clear of the material to grow");
    const double size=innerSize();
    const Vec beforeStep=innerFeet;
    const Vec ahead{std::sin(yaw),0,-std::cos(yaw)};
    const Vec right{std::cos(yaw),0,std::sin(yaw)};
    Vec wish=ahead*controls.ahead+right*controls.across;
    if(flying)wish.y=controls.rise;
    moveInput(dt,wish);
    const auto speed=modernWorld?mobility::scaledSpeed:mobility::speed;
    const Vec move=smoothInput*(dt*speed(size,true,flying,controls.crouch,controls.brisk));
    const auto body=World::playerBox(innerFeet,size,hullHeight());
    constexpr double edge=0.015;
    if((move.x<0 && body.lo.x<1+edge) || (move.x>0 && body.hi.x>micro::Width-1-edge) ||
       (move.z<0 && body.lo.z<1+edge && innerFeet.z<micro::Arrival.z-1.7) ||
       (move.z>0 && body.hi.z>micro::Depth-1-edge) ||
       (move.y>0 && body.hi.y>micro::Height-1-edge)){
        ascend();return;
    }
    const int detail=realmTier();
    const double step=std::clamp(1.0001/subdivisions(detail),size*0.32,size*1.35);
    mobility::advance(innerFeet,size,move,dt,step,modernWorld?size:std::max(size,0.045),flying,controls.jump,
        previousJump,grounded,vertical,[&](Vec p,double hull,int axis,double distance){
            return region.sweep(p,hull,axis,distance,hullHeight());
        });
    const double actual=std::hypot(innerFeet.x-beforeStep.x,innerFeet.z-beforeStep.z);
    if(footstepGait.advance(actual,size,dt,grounded&&!flying,controls.crouch,controls.brisk)){
        const int detail=std::clamp(realmTier(),0,FineDepth);
        const double subdivision=subdivisions(detail);
        const int material=resonance::contactMaterial(innerFeet,size,[&](Vec at){
            return region.blocks().sample(detail,floorCell(at*subdivision));
        });
        footstepSound(material,controls.crouch?.44:controls.brisk?.85:.64,++footstepAlternation,size);
    }
    descend(false);
}

void Game::drawMicro(){
    auto& region=layer(family,level);
    if(meshFamily!=family || meshLevel!=level){
        for(auto& tile:realmTiles)tile.revision=~std::uint64_t{};
        for(auto& cache:realmDetails)cache.valid=false;
        meshFamily=family;meshLevel=level;
    }
    const auto& info=micro::details(level);
    const auto frame=aimFrame(yaw,pitch);
    const auto eye=camera(),dir=frame.forward,right=frame.right;
    View view{eye,dir,right,frame.up};
    view.fov*=std::array<float,5>{1.25f,1.111111f,1.f,.909091f,.833333f}[renderer.graphics().fovScale];
    if(armed&&!scoutSub.piloting)view.fov*=rifleModules.projection(level<0?body():innerSize(),sightBlend);
    view.ambient=modernWorld?(level==0?.76f:.80f):(level>=4?.84f:.86f);
    // The room uses a stable local light direction rather than the surface
    // world's day/night clock. Only local terrain casts these shadows.
    view.forestLighting=modernWorld;view.shadowWeight=.78f;
    view.sun=view.shadowSun=unit({.38,.82,.43});
    view.sky=info.sky;view.near=0.025*innerSize();view.fog=level==6?53:82;
    if(modernWorld && level==0)view.sky={.29f,.39f,.32f};
    view.detailBody=innerSize();
    const double parentRatio=1/micro::parentScale(level);
    view.far=std::max(160.0,parentRatio*20);
    std::array<Light,8> lights={{{micro::Descent+Vec{0,1,0},1.6f},{micro::Arrival+Vec{0,1,-1.7},1.3f}}};
    if(level==expedition::Village){
        lights[2]={{19.6,7,20.5},1.22f};
        lights[3]={{28.4,7,20.5},1.22f};
    }
    view.torchRange=flashlight?float(25*innerSize()):0;
    view.microTorch=true;
    flashLight(lights);
    view.effectTime=playTime;view.gateLightCount=2;
    view.gateLights={micro::Arrival+Vec{0,1,-2},micro::Descent+Vec{0,1,0}};
    witnessAtmosphere(view);
    renderer.start(view,fieldWidth,fieldHeight,lights);
    if(sceneryFamily!=family || sceneryLevel!=level)makeParentScenery();
    const int local=realmTier();
    std::array<Cut,FineDepth> cuts{};
    const int visibleDepth=prepareMatterDetails(region.blocks(),realmDetails,eye,local,
        std::abs(innerGoal-innerZoom)>0.10?1:2,cuts);
    const Cut* closeCut=visibleDepth?&cuts[0]:nullptr;
    const double aspect=double(fieldWidth)/fieldHeight;
    struct NearbyTile {int index;double distance;};
    std::array<NearbyTile,micro::TileCount> visible;
    int count=0;
    for(int index=0;index<micro::TileCount;index++){
        const auto portion=micro::tileBounds(index);
        const Box bounds{portion.lo.v()-Vec{0.25,0.25,0.25},portion.hi.v()+Vec{0.25,0.25,0.25}};
        if(!view.sees(bounds,aspect,view.fog+4))continue;
        const auto dx=std::max({bounds.lo.x-eye.x,eye.x-bounds.hi.x,0.0});
        const auto dz=std::max({bounds.lo.z-eye.z,eye.z-bounds.hi.z,0.0});
        visible[count++]={index,std::hypot(dx,dz)};
    }
    std::sort(visible.begin(),visible.begin()+count,[](auto a,auto b){return a.distance<b.distance;});
    int remaining=modernWorld?4:micro::TileCount;
    for(int i=0;i<count;i++){
        const int index=visible[i].index;
        auto& tile=realmTiles[index];
        const auto revision=region.tileVersion(index);
        if(tile.revision!=revision){
            // Collision reads the live matter immediately. Only initially unseen
            // tiles wait for a budget slot after the player edits nearby terrain.
            if(tile.revision==~std::uint64_t{} && remaining<=0)continue;
            --remaining;
            const auto portion=micro::tileBounds(index);
            micro::TerrainMeshes geometry;
            region.drawMeshes(geometry,portion);
            tile.solid.uploadTerrain(geometry.solid);tile.close.upload(geometry.close);tile.distant.upload(geometry.distant);
            tile.fixtures.upload(geometry.fixtures);tile.fixtureProxy.upload(geometry.fixtureProxy);
            tile.exact.uploadTerrain(geometry.exact);
            tile.roof.upload(geometry.roof);tile.roofProxy.upload(geometry.roofProxy);
            tile.trees.upload(geometry.trees);tile.trees.terrainSurface=true;tile.sprigs.upload(geometry.sprigs);
            tile.sprigs.terrainSurface=true;tile.sprigs.twoSidedLeaf=true;
            if(tile.roofProxy.vertices)tile.roofBounds=geometryBounds(geometry.roofProxy);
            tile.revision=revision;
        }
    }
    if(modernWorld && renderer.graphics().shadows>0){
        std::uint64_t revision=0x5245414c4d000000ull+std::uint64_t(family*micro::Count+level);
        for(int i=0;i<micro::TileCount;i++)if(realmTiles[i].revision!=~std::uint64_t{})
            revision+=std::uint64_t(mix(std::uint32_t(i)^(std::uint32_t(realmTiles[i].revision)*173u+131u)))*0x9e3779b97f4a7c15ull;
        if(renderer.beginCanopy(revision)){
            for(int i=0;i<micro::TileCount;i++){
                const auto& tile=realmTiles[i];if(tile.revision==~std::uint64_t{})continue;
                const auto origin=micro::tileBounds(i).lo.v();
                renderer.shadowTree(tile.solid,{});renderer.shadowTree(tile.exact,origin);
                renderer.shadowTree(tile.trees,origin);renderer.shadowTree(tile.roof,{});
            }
            renderer.endCanopy();
        }
        if(witness.active && witness.rig.ready && witness.family==family && witness.level==level &&
            length(witness.feet-eye)<42*witness.scale && renderer.beginCreatureShadow(witness.feet+Vec{0,2,0}*witness.scale,7*witness.scale)){
            witnessBody.upload(true);witnessMantle.upload(true);
            for(const auto& part:witnessPose())renderer.shadowCreature(part.mesh->render,part.origin,witness.scale,part.heading,part.tilt);
            renderer.endCreatureShadow();
        }
    }
    renderer.faceCulling(true);
    for(int i=0;i<count;i++){
        const auto& tile=realmTiles[visible[i].index];
        if(tile.revision==~std::uint64_t{})continue;
        renderer.draw(tile.solid,{},1,0,closeCut);
        const auto origin=micro::tileBounds(visible[i].index).lo.v();
        renderer.draw(tile.exact,origin);renderer.draw(tile.trees,origin);
        if(tile.roofProxy.vertices){
            const auto& box=tile.roofBounds;
            const Vec gap{std::max({box.lo.x-eye.x,eye.x-box.hi.x,0.0}),std::max({box.lo.y-eye.y,eye.y-box.hi.y,0.0}),
                std::max({box.lo.z-eye.z,eye.z-box.hi.z,0.0})};
            const bool near=length(gap)<7.2;
            renderer.draw(near?tile.roof:tile.roofProxy,{},1,0,closeCut,0,0,near?0:0.35f);
        }
    }
    renderer.faceCulling(false);
    for(int i=0;i<count;i++){
        const auto& tile=realmTiles[visible[i].index];
        if(tile.revision==~std::uint64_t{})continue;
        const bool nearFixtures=visible[i].distance<(innerZoom>0.75?4.0:10.0);
        renderer.draw(nearFixtures?tile.fixtures:tile.fixtureProxy);
        if(renderer.graphics().foliage>0 && (visible[i].distance<17 || renderer.graphics().foliage>=3))
            renderer.draw(tile.sprigs,micro::tileBounds(visible[i].index).lo.v());
        if(level==micro::Count-1){
            const bool near=visible[i].distance<(innerZoom>0.75?4:8);
            renderer.draw(near?tile.close:tile.distant,{},1,0,closeCut,0,0,near?0:1.2f);
        }
    }
    drawMatterDetails(realmDetails,visibleDepth,cuts);
    drawGate(micro::Arrival-Vec{0,0,2},1);
    drawGate(micro::Descent,1.3,level==micro::Count-1);
    drawExpedition(view,aspect);
    drawGoblin(view);
    drawWitness(view);
    drawHorror(view);
    renderer.distanceFog(modernWorld?42.0:std::max(130.0,parentRatio*13));
    renderer.faceCulling(true);
    renderer.draw(parentScenery,{},1,0,nullptr,0,0,1.45f);
    renderer.faceCulling(false);
    renderer.distanceFog(view.fog);
    if(constructionActive() && wantsCapture())drawConstructionPreview();
    else if(target && (local<=2 || furniture(target->id))){
        const int depth=furniture(target->id)?0:local;
        const auto block=parent(target->cell,subdivisions(target->level-depth));
        drawTerrainSelection(region.blocks(),block,depth,target->id,0.92f);
    }
}

void Game::saveMicro(std::ostream& out) const {
    out<<"flight "<<flying<<"\n";
    for(int set=0;set<2;++set)for(int depth=0;depth<micro::Count;++depth){
        const auto& encounter=fauna[set][depth];
        if(!encounter || !encounter->wave.enabled)continue;
        const auto& w=encounter->wave;
        out<<"revenantwave "<<set<<" "<<depth<<" "<<w.number<<" "<<w.active<<" "<<w.kills<<" "
            <<w.wait<<" "<<w.anchorX<<" "<<w.anchorZ<<"\n";
        if(w.active)for(int id=0;id<expedition::Hostiles;id++){
            if(encounter->defeated[id])continue;
            const auto* mob=encounter->initialized?&encounter->enemies[id]:
                encounter->restoredWaveMobs[id]?&*encounter->restoredWaveMobs[id]:nullptr;
            if(!mob)continue;
            out<<"revenantmob "<<set<<" "<<depth<<" "<<id<<" "<<mob->feet.x<<" "<<mob->feet.y<<" "
                <<mob->feet.z<<" "<<mob->health<<" "<<mob->yaw<<" "<<mob->stride<<" "<<mob->attack<<"\n";
        }
    }
    if(level>=0){
        out<<"micro "<<family<<" "<<level<<" "<<innerFeet.x<<" "<<innerFeet.y<<" "<<innerFeet.z<<" "
            <<yaw<<" "<<pitch<<" "<<innerZoom<<"\n";
        for(int depth=0;depth<level;depth++){
            const auto& p=rope[depth];
            out<<"rope "<<depth<<" "<<p.feet.x<<" "<<p.feet.y<<" "<<p.feet.z<<" "
                <<p.yaw<<" "<<p.pitch<<" "<<p.zoom<<"\n";
        }
    }
    for(int group=0;group<2;group++)for(int depth=0;depth<micro::Count;depth++){
        if(!nests[group][depth])continue;
        for(const auto& [pos,id]:nests[group][depth]->edits)
            out<<"tiny "<<group<<" "<<depth<<" "<<pos.x<<" "<<pos.y<<" "<<pos.z<<" "<<id<<"\n";
        for(const auto& [chunk,edits]:nests[group][depth]->blocks().saveChunks()){
            for(const auto& edit:edits){
                if(edit.level>0){
                    out<<"tinyfine "<<group<<" "<<depth<<" ";
                    writeTerrainEdit(out,edit);
                }
                if(edit.architectural){
                    out<<"tinyarch "<<group<<" "<<depth<<" ";
                    writeTerrainEdit(out,edit);
                }
            }
        }
    }
}

void Game::verifyWitnessRecoil(){
    const auto check=[](bool condition,const char* text){if(!condition)throw std::runtime_error(text);};
    check(modernWorld && world.seed.has_value(),"Witness recoil test needs a seeded world");
    readOnly();
    level=family=-1;zoom=goalZoom=0;precision=0;feet={.5,86.001,.5};
    world.stream(floorCell(feet),2);
    for(int x=-15;x<=15;x++)for(int z=-5;z<=24;z++)world.apply({0,{x,85,z},Stone});
    witness={};witness.active=true;witness.family=family;witness.level=level;
    witness.feet={.5,86.001,6.5};witness.heading=Pi;witness.crouched=true;
    witness.sight.observe(camera(),0,1);
    for(int i=0;i<24;i++)updateWitnessRig(1./60);
    const auto aimAt=[&](Vec point){const Vec v=point-camera();yaw=std::atan2(v.x,-v.z);pitch=std::atan2(v.y,std::hypot(v.x,v.z));};
    aimAt(witness.rig.frame.point(witness.rig.pose.neck)+Vec{0,.12,0});
    check(witnessHit(camera(),viewDirection(yaw,pitch),25)<25,"Live mesh was not hittable");
    bag[PulseRounds]=6*FullBlock;rifleLoaded=6;armed=true;weapon=PulseRifle;
    const auto before=bag;const int hp=health;const Vec position=witness.feet;
    fire();
    check(bag[PulseRounds]==before[PulseRounds],"Witness failed to refund round");
    check(std::accumulate(bag.begin(),bag.end(),std::int64_t{})-std::accumulate(before.begin(),before.end(),std::int64_t{})==FullBlock,"Witness reward was not exactly one resource");
    auto& impact=bolts[(nextBolt+bolts.size()-1)%bolts.size()];
    check(impact.absorbed && witness.feet==position && health==hp,"Shot harmed or moved the Witness or player");
    check(impact.impact==pulsefx::Impact::Witness,"Witness collision did not create its distinct visual impact");
    check(witness.hitRecoil.age==0.,"mesh hit did not initiate Witness recoil");
    const auto shotRecoil=witness.hitRecoil;
    const auto restingRig=witness.rig;
    updateWitnessRig(.065);
    const auto deflected=witness.rig.pose;
    const auto deflectedHead=witnessPose()[1].origin;
    witness.rig=restingRig;
    witness.hitRecoil={};
    updateWitnessRig(.065);
    const auto steady=witness.rig.pose;
    const Vec offset=witness.rig.frame.vector(deflected.neck-steady.neck);
    check(length(offset)>.10 && dot(offset,unit(shotRecoil.impulse))>.10,
          "absorbed round did not move the actual head away from the impact");
    check(length(deflectedHead-witnessPose()[1].origin-offset*witness.scale)<1e-8,
          "rendered skull and hit mesh diverged from the recoil pose");
    for(int i=0;i<2;++i){
        check(length(steady.legs[i].tip-deflected.legs[i].tip)<1e-8 &&
              length(steady.arms[i].tip-deflected.arms[i].tip)<1e-8,
              "head recoil displaced a foot or hand");
    }
    witness.hitRecoil=shotRecoil;
    updateWitnessRig(.34);
    check(length(witness.hitRecoil.advance(0.))==0. &&
          witness.feet==position && witness.active,
          "Witness recoil did not settle without translating the body");
    std::cout<<"PASS: live Pulse hit moved the Witness head while its hands and feet stayed planted; shared mesh and recovery verified\n";
}

void Game::verifyHorrorGenerated(){
    const auto check=[](bool condition,const char* text){if(!condition)throw std::runtime_error(text);};
    check(modernWorld && world.seed.has_value(),"Generated horror test needs a seeded world");
    readOnly();
    const auto seed=*world.seed;
    // Exercise normal, unmodified starter terrain before using the isolated
    // collision test platform. No artificial floor or relocated guards.
    const auto startingGuards=guards;const auto startingBag=bag;
    const auto priorTerritoryOrder=territoryOrder;
    const int priorTerritoryStage=territoryBuildStage,priorActiveVillage=activeGoblinVillage;
    const bool priorTerritoryReady=territoryReady;
    // Install the same seeded citadel used by the native patrol test, then
    // enter at its real player scale. No test-authored floor or guard teleports.
    constexpr double u=settlement::Fortress::cell;
    settlement::Territories::installVillage(world,seed,0,territoryFocus);
    territoryReady=true;territoryBuildStage=1;territoryOrder[0]=0;activeGoblinVillage=0;
    witness.active=false;level=family=-1;zoom=goalZoom=FineDepth;precision=FineDepth;
    armed=false;
    feet=settlement::Fortress::point(18,1.01,17,seed);
    world.stream(floorCell(feet),2);
    const auto chest=guardChest();
    std::array<Vec,3> initial{};
    for(int role=0;role<guardCount();++role){
        auto& guard=goblin(role);
        check(guard.ready && !guard.alert && guard.health>0 &&
              settlement::Territories::near(guard.feet,0,seed,35,territoryFocus),
              "Seeded citadel did not spawn its own healthy, initially neutral guardian");
        initial[role]=guard.feet;
    }
    for(int frame=0;frame<160;++frame)updateGoblin(.05);
    for(int role=0;role<guardCount();++role){
        const auto& guard=goblin(role);
        const Vec post=chest+Vec{role==1?1.45:role==2?-1.45:0.,0,role==1?1.3:role==2?-1.3:0.}*u;
        check(guard.alert && guard.health>0 && !guard.defending,
              "Generated citadel guard did not prepare chest defense without aggression");
        check(!world.overlaps(guard.feet,goblinScale(),1.44),"Generated guard remained buried in terrain");
        check(dread::horizontal(guard.feet-post)<dread::horizontal(initial[role]-post)+.05*u,
              "Generated guard moved away from its own chest-side post");
    }
    const double initialGap=dread::horizontal(initial[0]-chest),finalGap=dread::horizontal(goblin().feet-chest);
    std::cout<<"Generated microscopic citadel: sentinel walked "<<initialGap/u<<" -> "<<finalGap/u
             <<" local units from chest; all three guards stayed alive and non-aggressive.\n";
    check(finalGap<2.1*u && finalGap<initialGap-.5*u,
          "Sentinel did not actually reach its chest on generated terrain");
    // Micro-scale residents are real, but the Witness does not initiate a
    // hunt while the player is microscopic. Restore normal player scale for
    // a separate encounter with the same unmodified generated guard. Candidate
    // spawns must have real support and an unobstructed ray. No forced hunt.
    zoom=goalZoom=0;precision=0;
    if(const auto* roof=world.roof(floorCell(feet)))
        feet.y=roof->height(feet.x-std::floor(feet.x),feet.z-std::floor(feet.z))+.01;
    bool naturalHunt=false;
    const double scale=body();
    int supportedStarts=0,visibleStarts=0,huntStarts=0;
    for(int attempt=0;attempt<48 && !naturalHunt;++attempt){
        const auto readyGuards=guards;const auto readyBag=bag;
        const Vec home=goblin().feet;
        const double angle=attempt*2.3999632297;
        const double radius=3.7+double(attempt%5)*.85;
        Vec point=home+Vec{std::sin(angle)*radius,0,std::cos(angle)*radius}*scale;
        const auto* roof=world.roof(floorCell(point));
        if(!roof)continue;
        point.y=roof->height(point.x-std::floor(point.x),point.z-std::floor(point.z))+1.3*scale;
        if(world.overlaps(point,4.15*scale,2.25/4.15))continue;
        const double drop=world.sweep(point,4.15*scale,1,-2.8*scale,2.25/4.15);
        if(drop<=-2.799*scale)continue;
        point.y+=drop+.001*scale;
        ++supportedStarts;
        const Vec eye=point+Vec{0,1.77*scale,0};
        const Vec ray=home+Vec{0,1.25*goblinScale(),0}-eye;
        if(witnessRay(eye,unit(ray),std::max(0.,length(ray)-.05*scale)))continue;
        ++visibleStarts;
        witness={};witness.active=true;witness.crouched=true;witness.family=family;witness.level=level;
        witness.scale=scale;witness.feet=point;
        witness.heading=std::atan2(home.x-point.x,home.z-point.z);updateWitnessRig(0);
        bool beganHunt=false;
        for(int frame=0;frame<500;++frame){
            updateGoblin(.05);updateWitness(.05);
            beganHunt|=witness.horror.mode==dread::Mode::Hunt;
            if(witness.horror.mode==dread::Mode::Feed && witness.horror.prey.kind==dread::Kind::Goblin){
                naturalHunt=true;break;
            }
        }
        huntStarts+=beganHunt;
        guards=readyGuards;bag=readyBag;
    }
    std::cout<<"Generated approaches: "<<supportedStarts<<" supported, "<<visibleStarts<<" visible, "<<huntStarts<<" hunts started.\n";
    check(naturalHunt,"No successful guardian hunt in the unmodified generated citadel");
    std::cout<<"Generated microscopic citadel: guardian hunt reached feeding without a forced hunt state.\n";
    guards=startingGuards;bag=startingBag;witness={};learnedVoices.reset();rememberedVoice=-1;
    territoryReady=priorTerritoryReady;territoryBuildStage=priorTerritoryStage;
    territoryOrder=priorTerritoryOrder;activeGoblinVillage=priorActiveVillage;
    zoom=goalZoom=0;precision=0;
}

void Game::verifyHorror(const std::filesystem::path& path){
    const auto check=[](bool condition,const char* text){if(!condition)throw std::runtime_error(text);};
    check(modernWorld && world.seed.has_value(),"Horror test needs a seeded world");
    // First exercise the actual forest population, not a hand-placed test
    // animal. The real terrain collision must support every resting deer.
    const auto seed=*world.seed;
    verifyHorrorGenerated();
    double trail=44;
    while(trail<100 && (!natural::trailLand(0,trail,seed) || !natural::trailLand(0,trail+5,seed)))trail+=2;
    const auto trailPoint=[&](double z){const double x=natural::trailX(0,z,seed);return Vec{x,natural::surfaceHeight(x,z,seed)+.01,z};};
    feet=trailPoint(trail);world.stream(floorCell(feet),2);
    if(const auto* roof=world.roof(floorCell(feet)))feet.y=roof->height(feet.x-std::floor(feet.x),feet.z-std::floor(feet.z))+.01;
    yaw=Pi;pitch=0;witness.active=false;
    for(int i=0;i<60;i++)updateForestLife(.05);
    check(forestDeer.size()<=1,"Rare wildlife cap exceeded");
    int supported=0;
    for(const auto& [id,deer]:forestDeer){
        if(deer.fallSpeed>.1)continue;
        check(world.sweep(deer.feet,1.5,1,-.15,1.2)>-.149,"A resting deer floated above the ground");++supported;
    }
    check(forestDeer.empty() || supported>0,"No grounded woodland animal");
    std::cout<<"Natural forest: "<<forestDeer.size()<<" resident animals, "<<supported<<" supported at rest.\n";
    forestDeer.clear();
    // Real collision and shot tests on an isolated high platform. No user
    // world is opened, and the artificial terrain is never distributed.
    level=family=-1;zoom=goalZoom=0;precision=0;feet={.5,86.001,.5};
    world.stream(floorCell(feet),2);
    for(int x=-15;x<=15;x++)for(int z=-5;z<=24;z++)world.apply({0,{x,85,z},Stone});
    witness={};witness.active=true;witness.family=family;witness.level=level;
    witness.feet={.5,86.001,6.5};witness.heading=Pi;witness.crouched=true;
    witness.sight.observe(camera(),0,1);
    for(int i=0;i<24;i++)updateWitnessRig(1./60);
    const auto aimAt=[&](Vec point){const Vec v=point-camera();yaw=std::atan2(v.x,-v.z);pitch=std::atan2(v.y,std::hypot(v.x,v.z));};
    aimAt(witness.rig.frame.point(witness.rig.pose.neck)+Vec{0,.12,0});
    check(witnessHit(camera(),viewDirection(yaw,pitch),25)<25,"Live mesh was not hittable");
    bag[PulseRounds]=6*FullBlock;armed=true;weapon=PulseRifle;
    const auto before=bag;const int hp=health;const Vec position=witness.feet;
    fire();
    check(bag[PulseRounds]==before[PulseRounds],"Witness failed to refund round");
    check(std::accumulate(bag.begin(),bag.end(),std::int64_t{})-std::accumulate(before.begin(),before.end(),std::int64_t{})==FullBlock,"Witness reward was not exactly one resource");
    auto& impact=bolts[(nextBolt+bolts.size()-1)%bolts.size()];
    check(impact.absorbed && witness.feet==position && health==hp,"Shot harmed or moved the Witness or player");
    check(impact.impact==pulsefx::Impact::Witness,"Witness collision did not create its distinct visual impact");
    // Exercise the real gameplay impact entry point, not a second model of it.
    const auto stressMode=witness.horror.mode;
    const double stressRage=witness.rage,stressCaution=witnessCaution;
    for(int event=0;event<1000000;++event){
        const int amount=event%4==0?85:event%4==1?185:event%4==2?24:2147483647;
        damageWitness(amount);
        check(witness.active && witness.feet==position && witness.horror.mode==stressMode,
              "Immortal Witness lost presence, position or behavior through damage");
        check(std::isfinite(witness.rage) && witness.rage>=0 && witness.rage<=1 &&
              std::isfinite(witnessCaution) && witnessCaution>=0 && witnessCaution<=1,
              "Witness impact response escaped bounded state");
    }
    // Do not bias the following behavioral acceptance scenarios.
    witness.rage=stressRage;witnessCaution=stressCaution;
    std::cout<<"Immortality: 1000000 gameplay impact events passed.\n";

    // Age is absolute since firing. Sample relative to the actual shot's
    // distance-based flight time, not a fixed frame that can miss the glow.
    impact.age=impact.flight+pulsefx::ImpactGlow*.25;
    std::array<Light,8> lights{};flashLight(lights);
    check(lights[0].strength>0,"No impact light during the flash");
    impact.age=impact.flight+pulsefx::ImpactGlow+.001;
    lights={};flashLight(lights);check(lights[0].strength==0,"Impact light persisted");
    const auto afterHit=bag;
    for(int x=-2;x<=2;x++)for(int y=86;y<=90;y++)world.apply({0,{x,y,3},Stone});
    fire();check(!bolts[(nextBolt+bolts.size()-1)%bolts.size()].absorbed && bag[PulseRounds]==afterHit[PulseRounds]-FullBlock,"Blocked shot awarded a refund");
    check(bolts[(nextBolt+bolts.size()-1)%bolts.size()].impact==pulsefx::Impact::Terrain,
          "Terrain-blocked round did not produce a terrain impact");
    check(std::accumulate(afterHit.begin(),afterHit.end(),std::int64_t{})-std::accumulate(bag.begin(),bag.end(),std::int64_t{})==FullBlock,"Blocked shot awarded resources");
    for(int x=-2;x<=2;x++)for(int y=86;y<=90;y++)world.apply({0,{x,y,3},Air});
    pitch=1.54;const auto miss=bag[PulseRounds];fire();check(bag[PulseRounds]==miss-FullBlock,"Missed shot refunded");
    check(bolts[(nextBolt+bolts.size()-1)%bolts.size()].impact==pulsefx::Impact::None,
          "An empty-air miss generated a false collision effect");
    for(auto& shot:bolts)shot.age=1;
    armed=false;aimAt(witness.feet+Vec{0,1.5,0});
    // Place one real living surface resident in reach. The normal game AI,
    // not the test, must select it, catch it and transition to feeding.
    const Cell preyID{0,0,0};forestDeer.emplace(preyID,Deer{{.5,86.001,4.85},0,0,1});
    witness.horror.cooldown=0;witness.horror.scan=0;
    const auto resources=bag;
    for(int i=0;i<10 && witness.horror.mode!=dread::Mode::Feed;i++)updateWitness(1./60);
    check(witness.horror.mode==dread::Mode::Feed && consumedDeer.contains(preyID) && forestDeer.empty(),"AI did not consume the living prey");
    check(learnedVoices[4] && rememberedVoice==4,"Prey voice was not learned");
    double minimum=1e9;int overlapFrames=0;bool lifted=false;
    for(int i=0;i<int(dread::FeedDuration/.065)+5;i++){
        updateWitness(.065);
        if(witness.horror.mode!=dread::Mode::Feed)break;
        const auto& pose=witness.rig.pose;
        const std::array chains={pose.legs[0],pose.legs[1],pose.arms[0],pose.arms[1]};
        bool overlap=false;
        for(int a=0;a<4;a++)for(int b=a+1;b<4;b++){
            const double gap=contact::limbClearance(chains[a],a>=2,chains[b],b>=2);
            minimum=std::min(minimum,gap);overlap|=gap<-.005;
        }
        overlapFrames+=overlap;
        lifted|=!pose.arms[1].planted && pose.arms[1].tip.y>.55;
    }
    check(witness.horror.mode==dread::Mode::Watch && bag==resources && health==hp,"Feeding failed to finish harmlessly");
    check(lifted,"Feeding hand did not lift");
    std::cout<<"Live feeding limb minimum clearance: "<<minimum<<", overlapping frames: "<<overlapFrames<<"\n";
    check(overlapFrames==0,"Feeding introduced limb intersections");
    const auto originalGuard=goblin();
    auto& preyGuard=goblin();preyGuard.feet={.5,86.001,4.85};preyGuard.health=110;
    witness.feet={.5,86.001,6.5};witness.rig.ready=false;
    witness.horror.finish(0);witness.horror.scan=0;updateWitnessRig(0);
    for(int i=0;i<120 && witness.horror.mode!=dread::Mode::Feed;i++)updateWitness(1./60);
    check(witness.horror.mode==dread::Mode::Feed && witness.horror.prey.kind==dread::Kind::Goblin && preyGuard.health==0,
          "Witness did not hunt and defeat a real goblin");
    bool opened=false,closed=false,dropped=false;
    for(int i=0;i<int(dread::FeedDuration/.05)+5 && witness.horror.mode==dread::Mode::Feed;i++){
        updateWitness(.05);const auto parts=witnessPose();const double angle=parts[2].tilt-parts[1].tilt;
        opened|=angle<-.18;closed|=angle>.10;
        for(const auto& drop:witness.horror.droppings)dropped|=drop.ready;
    }
    check(opened && closed && dropped && health==hp && bag==resources,"Jaw/drop animation or non-hostility failed");
    std::cout<<"Goblin hunted and defeated; articulated jaw opened and closed; mouth debris reached terrain.\n";
    // Two surviving classes must retaliate after the first completed feeding.
    // Actual hit geometry is exercised through their timed attack state, not
    // through a synthetic inventory increment.
    const auto savedCrossbow=goblin(1),savedSword=goblin(2);
    const auto fullSizeWitness=witness;
    const auto fullSizePlayer=feet;
    const auto previousOrder=territoryOrder;
    const auto previousStage=territoryBuildStage;
    const auto previousReady=territoryReady;
    const auto previousVillage=activeGoblinVillage;
    // The victim's completed feeding above supplies the real alarm.
    // Exercise retaliation in the seeded citadel, where the modern surface
    // defenders can actually reach a Witness and move within their bounds.
    constexpr double localUnit=settlement::Fortress::cell;
    territoryReady=true;territoryBuildStage=1;territoryOrder[0]=0;activeGoblinVillage=0;
    zoom=goalZoom=FineDepth;precision=FineDepth;
    feet=settlement::Fortress::point(18,1.01,17,seed);
    world.stream(floorCell(feet),2);
    const auto center=settlement::Fortress::point(19,1.01,18,seed);
    witness.feet=center;witness.scale=body();witness.rig={};witness.hitRecoil={};
    witness.rage=0.;witness.crouched=true;witness.falling=witness.climbing=false;
    updateWitnessRig(0.);
    auto& crossbow=goblin(1);auto& sword=goblin(2);
    crossbow={};crossbow.ready=true;crossbow.feet=center+Vec{4.1,0,.7}*localUnit;
    sword={};sword.ready=true;sword.feet=center+Vec{-1.5,0,.8}*localUnit;
    crossbow.yaw=std::atan2(-4.1,-.7);sword.yaw=std::atan2(1.5,-.8);
    const auto beforeGuardHits=bag;
    for(int frame=0;frame<100;frame++){updateGoblin(.05);updateWitnessRig(.05);}
    check(crossbow.defending && sword.defending,"Surviving guardians did not retaliate together");
    check(bag[PulseRounds]>beforeGuardHits[PulseRounds] && witness.rage>0,"Guardian strikes did not return ammunition or provoke the witness");
    for(int i=0;i<ItemLimit;i++)if(i!=PulseRounds)check(bag[i]==beforeGuardHits[i],"Guardian strike incorrectly awarded a resource");
    check(health==hp,"Guardian strikes harmed the player");
    std::cout<<"Coordinated retaliation: "<<(bag[PulseRounds]-beforeGuardHits[PulseRounds])/FullBlock<<" rounds, no materials; rage="<<witness.rage<<".\n";
    bag=beforeGuardHits;crossbow=savedCrossbow;sword=savedSword;preyGuard=originalGuard;
    territoryOrder=previousOrder;territoryBuildStage=previousStage;
    territoryReady=previousReady;activeGoblinVillage=previousVillage;
    feet=fullSizePlayer;zoom=goalZoom=0;precision=0;
    witness=fullSizeWitness;updateWitnessRig(0.);
    // Observe a nearby changed location, then inspect it once the player
    // has left. It does not consume any player-built matter.
    witness.horror.cooldown=0;witness.horror.scan=0;
    const Vec changed{-3,86.5,6.0};noticeWitness(changed);
    check(witness.horror.interesting(),"Visible activity was not remembered");
    updateWitness(.016);
    check(witness.horror.mode==dread::Mode::Inspect && witness.horror.goal==changed,"Curiosity failed to enter inspect mode");
    // Obstruction-aware retreat planning with a real stone wall and real
    // collision support. Travel itself uses the usual locomotion sweeps.
    witness.horror.finish(0);witness.horror.scan=0;witness.horror.interestKnown=false;
    witness.stareTime=1;
    for(int z=2;z<=9;z++)for(int y=86;y<=90;y++)world.apply({0,{4,y,z},Stone});
    const auto fits=[&](Vec p,double height){return !overlapsField(p,4.15,height/4.15);};
    const auto grounded=[&](Vec p){p.y=86.001;return p;};
    const auto blocked=[&](Vec a,Vec b){const Vec d=b-a;return length(d)>.03 && witnessRay(a,unit(d),length(d)-.025).has_value();};
    const Vec observer=camera();
    const auto head=witness.rig.frame.point(witness.rig.pose.neck);
    check(horrorPlan(.016,true,true,observer,head,fits,grounded,blocked) && witness.horror.mode==dread::Mode::Retreat,"No retreat behind actual wall found");
    const Vec goal=witness.horror.goal;
    check(blocked(observer,goal+Vec{0,1.05,0}) && blocked(observer,goal+Vec{0,1.85,0}),"Retreat destination was exposed");
    // Move through the actual sweeps, never warp the creature to the goal.
    bool concealed=false,returned=false;double maxStep=0;
    for(int i=0;i<410;i++){
        const Vec prior=witness.feet;updateWitness(.065);
        maxStep=std::max(maxStep,length(witness.feet-prior));
        concealed|=witness.horror.mode==dread::Mode::Concealed;
        returned|=witness.horror.mode==dread::Mode::Reappear;
        if(returned && witness.horror.mode==dread::Mode::Watch)break;
        if(!concealed && witness.horror.mode==dread::Mode::Watch)break;
    }
    std::cout<<"Retreat reached cover="<<concealed<<", returned="<<returned<<", max movement per frame="<<maxStep<<"\n";
    check(concealed && returned && maxStep<.8,"Retreat failed to walk into concealment and return");
    // One protected villager and the maximum single loss in this village.
    family=0;level=expedition::Village;
    dread::Prey protectedElf{dread::Kind::Elf,{},0},elf{dread::Kind::Elf,{},2},another{dread::Kind::Elf,{},1};
    check(!consumePrey(protectedElf) && consumePrey(elf) && !consumePrey(another),"Village protection failed");
    check(learnedVoices[2] && learnedVoices[4] && wildlife(family,level).missingElves.count()==1,"Multiple voices or elf persistence failed");
    level=family=-1;saveFile=path.string()+"-temporary.save";
    check(save(),"Horror save failed");
    // Inject historical zero health and extreme values into a real save, before its terminator.
    {
        std::ifstream old(saveFile);
        std::string legacy((std::istreambuf_iterator<char>(old)),{});
        old.close();
        const auto terminator=legacy.rfind("end\n");
        check(terminator!=std::string::npos,"Missing save terminator");
        legacy.insert(terminator,"witnesshealth -2147483648\nwitnesshpv2 0\nwitnessrespawn 60\n");
        std::ofstream modified(saveFile,std::ios::trunc);
        modified<<legacy;
        modified.close();
        check(bool(modified),"Legacy mortality fixture write failed");
    }
    consumedDeer.clear();learnedVoices.reset();rememberedVoice=-1;fauna[0][expedition::Village]->missingElves.reset();
    load();
    check(consumedDeer.contains(preyID) && learnedVoices[2] && learnedVoices[4] && fauna[0][expedition::Village]->missingElves[2],"Horror state failed to reload");
    check(save(),"Migrated horror save failed");
    {
        std::ifstream migrated(saveFile);
        std::string data((std::istreambuf_iterator<char>(migrated)),{});
        check(data.find("witnesshpv2 1800\n")!=std::string::npos &&
              data.find("witnessrespawn 0\n")!=std::string::npos &&
              data.find("witnesshpv2 0\n")==std::string::npos,
              "Legacy mortality survived save migration");
    }
    std::filesystem::remove(saveFile);saveFile.clear();
    std::cout<<"Live mesh hit/refund, terrain-blocked shot, miss, flash expiry, consumption, curiosity, false retreat and persistent village/voice state passed.\n";

    // In-engine visual inspection on an unmodified natural trail, well away
    // from the artificial platform. The test positions the actor deliberately.
    bool visual=false;
    for(double z=trail;z<trail+32 && !visual;z+=2){
        if(!natural::trailLand(0,z,seed) || !natural::trailLand(0,z+6,seed))continue;
        world.stream(floorCell(trailPoint(z)),2);
        const auto snap=[&](Vec p,double width,double height)->std::optional<Vec>{
            const auto* roof=world.roof(floorCell(p));if(!roof)return {};
            p.y=roof->height(p.x-std::floor(p.x),p.z-std::floor(p.z))+1.3;
            if(world.overlaps(p,width,height))return {};
            const double drop=world.sweep(p,width,1,-2.8,height);
            if(drop<=-2.799)return {};
            return p+Vec{0,drop+.001,0};
        };
        auto p=snap(trailPoint(z),1,PlayerHeight),w=snap(trailPoint(z+5.4),4.15,2.25/4.15),d=snap(trailPoint(z+3.9),1.5,1.2);
        if(!p || !w || !d)continue;
        feet=*p;
        const Vec ray=*w+Vec{0,1.6,0}-camera();
        if(witnessRay(camera(),unit(ray),length(ray)-.1))continue;
        witness={};witness.active=true;witness.family=family;witness.level=level;witness.crouched=true;
        witness.feet=*w;witness.heading=std::atan2(feet.x-w->x,feet.z-w->z);
        witness.sight.observe(camera(),0,1);
        for(int i=0;i<30;i++)updateWitnessRig(1./60);
        aimAt(witness.rig.frame.point(witness.rig.pose.neck));
        forestDeer.clear();forestDeer.emplace(Cell{0,0,7},Deer{*d,witness.heading+Pi*.45,0,1});
        solarClock=solarcycle::CycleSeconds*.5;night=false;armed=false;flashlight=false;statusTime=0;
        for(int i=0;i<3;i++)draw(1280,720);
        capture(path.string()+"-wildlife.ppm");
        const auto oldFeet=feet; const auto oldYaw=yaw,oldPitch=pitch;
        const double deerYaw=forestDeer.begin()->second.heading;
        feet=*d+Vec{std::sin(deerYaw)*1.4+std::cos(deerYaw)*2.8,.15,std::cos(deerYaw)*1.4-std::sin(deerYaw)*2.8};
        aimAt(*d+Vec{0,1.08,0});
        for(int i=0;i<3;i++)draw(1280,720);
        capture(path.string()+"-deer-close.ppm");feet=oldFeet;yaw=oldYaw;pitch=oldPitch;
        witness.horror.cooldown=0;witness.horror.scan=0;
        for(int i=0;i<12 && witness.horror.mode!=dread::Mode::Feed;i++)updateWitness(.03);
        if(witness.horror.mode!=dread::Mode::Feed)continue;
        for(int i=0;i<85;i++){updateWitness(.05);
            if(i>8 && dread::biteProgress(witness.horror.age)>.65 && dread::biteProgress(witness.horror.age)<.95)break;
        }
        aimAt(witness.rig.frame.point(witness.rig.pose.chest));
        for(int i=0;i<3;i++)draw(1280,720);
        capture(path.string()+"-feeding.ppm");
        armed=true;weapon=PulseRifle;bag[PulseRounds]=6*FullBlock;
        aimAt(witness.rig.frame.point(witness.rig.pose.neck)+Vec{0,.12,0});fire();
        auto& shot=bolts[(nextBolt+bolts.size()-1)%bolts.size()];
        if(!shot.absorbed)continue;
        shot.age=.10;recoil=.1;
        for(int i=0;i<3;i++)draw(1280,720);
        capture(path.string()+"-flash.ppm");
        visual=true;
    }
    if(visual)std::cout<<"Natural trail feeding and flash render captured.\n";
    else std::cout<<"Natural trail visual setup did not find a valid pose; logic tests already passed.\n";
}

// Fractal sites are spatial overlays, not realms: feet, camera, macro matter,
// world time and the existing streaming owner never change coordinate systems.
void Game::clearFractal(){
    clearNestedFractal();
    fractalColony.reset();
    for(auto* cache:{&fractalFaunaModels,&fractalFaunaShadows})for(auto& poses:*cache)for(auto& model:poses)if(model.vertices)model.clear();
    fractalActive=fractalRelicTarget=false;fractalDeferred.reset();
    fractalRestoreOwner.reset();fractalRestoreNested=false;
    fractalSite.reset();fractalScan.reset();fractalRevision=0;
    if(fractalStone.vertices)fractalStone.clear();
    if(fractalRelic.vertices)fractalRelic.clear();
    fractalClueScan.reset();
    if(fractalClueMesh.vertices)fractalClueMesh.clear();
}
bool Game::fractalOverlaps(Box box,double size) const{
    if(!fractalActive||!fractalSite||!fractal::collisionTier(size))return false;
    const bool found=fractalJournal.contains(fractalSite->anchor);
    if(!fractalNestedActive||!fractalNested)
        return fractal::overlaps(*fractalSite,box,found,&fractalDeferred);
    const auto mask=fractal::parentMask(fractalDeferred,fractalNested,true,size);
    if(fractal::overlaps(*fractalSite,box,found,&mask))return true;
    const auto& child=fractalNested->chamber;
    return fractal::nestedCollisionTier(size)&&fractal::overlaps(child,box,
        fractalNestedJournal.contains(child.anchor),&fractalNestedDeferred);
}
double Game::fractalSweep(Box box,double size,int axis,double distance) const{
    if(!fractalActive||!fractalSite||!fractal::collisionTier(size))return distance;
    const bool found=fractalJournal.contains(fractalSite->anchor);
    if(!fractalNestedActive||!fractalNested)
        return fractal::sweep(*fractalSite,box,axis,distance,size,found,&fractalDeferred);
    const auto mask=fractal::parentMask(fractalDeferred,fractalNested,true,size);
    double allowed=fractal::sweep(*fractalSite,box,axis,distance,size,found,&mask);
    const auto& child=fractalNested->chamber;
    if(fractal::nestedCollisionTier(size))
        allowed=fractal::sweep(child,box,axis,allowed,size,fractalNestedJournal.contains(child.anchor),&fractalNestedDeferred);
    return allowed;
}
std::vector<fractal::Anchor> Game::nearbyFractalAnchors(Vec at) const{
    std::vector<fractal::Anchor> result;
    if(!world.seed||!world.sculptedTerrain)return result;
    const auto tile=parent(floorCell(at),32);
    // Only inspect tiles adjacent to a seam when the bounded query reaches it.
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        const Cell k{tile.x+dx,0,tile.z+dz};
        if(!world.tileReady(k.x,k.z))continue;
        if(at.x<k.x*32.-2.||at.x>(k.x+1)*32.+2.||
           at.z<k.z*32.-2.||at.z>(k.z+1)*32.+2.)continue;
        for(const auto& p:shorestory::places(world,k.x,k.z,*world.seed)){
            if(p.kind!=shorestory::Kind::Boulder&&p.kind!=shorestory::Kind::Waystone)continue;
            if(std::hypot(p.base.x-at.x,p.base.z-at.z)>2.)continue;
            result.push_back({p.kind==shorestory::Kind::Boulder?fractal::Kind::Coast:fractal::Kind::Waystone,p.base,p.key});
        }
    }
    const Cell c=floorCell(at);
    for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){
        const Cell col{c.x+dx,0,c.z+dz};
        // Fixed 3 m owner lattice: neighboring roots cannot offer overlapping
        // miniature layouts and never duplicate the same discovery.
        if(col.x-divFloor(col.x,3)*3!=1||col.z-divFloor(col.z,3)*3!=1)continue;
        const auto* roof=world.roof(col);if(!roof)continue;
        const int y=int(roof->height(.5,.5));
        for(int rise=0;rise<=2;++rise){
            const Cell root{col.x,y+rise,col.z};
            if(world.uneditedTreeMaterial(root)!=Timber)continue;
            const auto key=fractal::rootKey(root,unsigned(*world.seed)^unsigned(*world.seed>>32));
            // One seeded hollow per owner, not a world of overlapping courts.
            {
                const int turn=int(key&3);
                const Vec side=shorestory::polar(turn*Pi*.5);
                Vec point=Vec{col.x+.5,double(y),col.z+.5}+side*.87;
                point.y=shorestory::roofAt(world,point);
                if(std::isfinite(point.y)&&std::hypot(point.x-at.x,point.z-at.z)<=2.)
                    result.push_back({fractal::Kind::Root,point,mix(key^unsigned(turn))});
            }
            break;
        }
    }
    std::sort(result.begin(),result.end(),[&](const auto& a,const auto& b){
        const double da=length(a.base-at),db=length(b.base-at);
        if(da!=db)return da<db;
        return fractal::identity(a)<fractal::identity(b);
    });
    return result;
}
std::optional<fractal::Site> Game::admitFractal(fractal::Anchor anchor) const{
    // Follow the real roof at nine points and never excavate/replace a macro
    // block. Reject steep, submerged or player-authored ground.
    double low=1e9,high=-1e9;
    for(double z:{-.23,0.,.295})for(double x:{-.23,0.,.23}){
        Vec p=anchor.base+Vec{x,0,z};
        const double y=shorestory::roofAt(world,p);
        if(!std::isfinite(y)||world.waterAt({p.x,y+.008,p.z}))return {};
        const auto c=floorCell(Vec{p.x,y-.006,p.z});
        if(world.altered(c)||world.editedChildren(c))return {};
        const auto contact=world.ray({p.x,y+.18,p.z},{0,-1,0},0,.24);
        if(!contact||contact->id==Timber||std::abs(.18-contact->distance)>.025)return {};
        low=std::min(low,y);high=std::max(high,y);
    }
    if(high-low>.26)return {};
    auto site=fractal::conform(anchor,[&](double x,double z){
        return shorestory::roofAt(world,{x,0,z});
    });
    if(!site)return {};
    // Reject all above-roof obstructions except the floor foundation, which
    // intentionally beds into the existing terrain. No macro matter is edited.
    const std::size_t firstWall=site->count-9; // eight new perimeter panels, then relic
    for(std::size_t i=0;i<site->count;++i){
        // Existing host admission must remain byte-for-byte in spirit: an
        // exterior embellishment must never invalidate an old discovered site.
        if(i>=firstWall&&i<site->count-1)continue;
        const auto& part=site->parts[i];
        auto box=fractal::global(*site,part);
        if(i<fractal::TerraceCount)box.lo.y=box.hi.y-.00015; // top of each terrace
        if(world.overlaps(box))return {};
        const auto foundation=fractal::global(*site,part);
        for(int z=int(std::floor(box.lo.z));z<=int(std::floor(box.hi.z));++z)
            for(int x=int(std::floor(box.lo.x));x<=int(std::floor(box.hi.x));++x)
                for(int y=int(std::floor(foundation.lo.y-.01));y<=int(std::floor(box.hi.y));++y){
                    const Cell occupied{x,y,z};
                    if(devices.contains(occupied)||world.altered(occupied)||world.editedChildren(occupied))return {};
                }
    }
    // New peripheral wall panels bed into the actual sloping terrain just
    // like terraces. Reject only the individual conflicting embellishment,
    // never the already-admitted parent identity or any user-built matter.
    const auto relic=site->parts[site->count-1];
    const auto end=site->count-1;
    std::size_t write=firstWall;
    for(std::size_t i=firstWall;i<end;++i){
        auto panel=site->parts[i];auto b=fractal::global(*site,panel);
        double roof=-1e9;
        bool valid=true;
        for(int x=0;x<=4;++x)for(int z=0;z<=4;++z){
            const double y=shorestory::roofAt(world,{std::lerp(b.lo.x,b.hi.x,x/4.),0,
                std::lerp(b.lo.z,b.hi.z,z/4.)});
            if(!std::isfinite(y)){valid=false;continue;}
            roof=std::max(roof,y);
        }
        if(!valid)continue;
        b.lo.y=std::max(b.lo.y,roof+.001);
        if(b.lo.y>=b.hi.y||world.overlaps(b))continue;
        for(int z=int(std::floor(b.lo.z));z<=int(std::floor(b.hi.z));++z)
            for(int x=int(std::floor(b.lo.x));x<=int(std::floor(b.hi.x));++x)
                for(int y=int(std::floor(roof-.01));y<=int(std::floor(b.hi.y));++y){
                    const Cell cell{x,y,z};
                    if(devices.contains(cell)||world.altered(cell)||world.editedChildren(cell))valid=false;
                }
        if(!valid)continue;
        panel.box.lo.y=b.lo.y-site->anchor.base.y;
        site->parts[write++]=panel;
    }
    site->parts[write++]=relic;site->count=write;
    return site;
}
void Game::refreshFractal(){
    if(!modernWorld||!world.seed||!world.sculptedTerrain||level>=0||
       scoutSub.piloting||zoom<fractal::WarmTier){
        if(fractalSite||fractalScan)clearFractal();
        return;
    }
    const auto c=floorCell(feet*2.);
    const auto t=parent(floorCell(fractalSite?fractalSite->anchor.base:feet),32);
    // Local terrain/structure revisions only, not global simulation churn.
    const auto stamp=[&](Cell owner){
        std::uint64_t rev=0;
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
            Cell k{owner.x+dx,0,owner.z+dz};
            rev+=world.meshVersion(k)*17+world.exactMeshVersion(k)*31+
                (world.tileReady(k.x,k.z)?std::uint64_t(CellHash{}(k)):0);
        }
        return rev;
    };
    auto rev=stamp(t);
    if(fractalSite&&(!fractalSite->near(feet,fractal::LeaveRadius)||rev!=fractalRevision)){
        clearFractal();rev=stamp(parent(floorCell(feet),32));
    }
    bool restoringParent=false,restoringChild=false;
    if(!fractalSite&&(!fractalScan||*fractalScan!=c||rev!=fractalRevision||fractalRestoreOwner)){
        fractalScan=c;fractalRevision=rev;
        const auto candidates=nearbyFractalAnchors(feet);
        const auto admit=[&](const fractal::Anchor& a,double range){
            if(length(a.base-feet)>range)return false;
            if(auto site=admitFractal(a)){
                fractalSite=std::move(site);
                fractalRevision=stamp(parent(floorCell(fractalSite->anchor.base),32));
                return true;
            }
            return false;
        };
        // Reconstitute the saved exact owner through ordinary admission, not
        // a nearest-site guess. A mined/invalid host is never resurrected.
        if(fractalRestoreOwner&&zoom>=fractal::RevealTier){
            for(const auto& a:candidates)
                if(fractal::identity(a)==*fractalRestoreOwner&&admit(a,fractal::LeaveRadius)){
                    restoringParent=true;restoringChild=fractalRestoreNested;break;
                }
        }
        fractalRestoreOwner.reset();fractalRestoreNested=false;
        if(!fractalSite)for(const auto& a:candidates)if(admit(a,fractal::LeaveRadius-.07))break;
    }
    if(!fractalSite)return;
    const auto rebuild=[&]{fractalStone.clear();fractalRelic.clear();};
    if(zoom<fractal::RevealTier){
        clearNestedFractal();
        fractalActive=false;fractalRelicTarget=false;
        if(fractalDeferred.any()){fractalDeferred.reset();rebuild();}
        return;
    }
    // The world reveals even when the player is standing inside a proposed
    // slab or prop. Hold only intersecting parts out of both draw and collision;
    // admit them as soon as the player clears. Never nudge the player.
    if(!fractalActive&&(restoringParent||fractalSite->near(feet,fractal::EnterRadius))){
        fractalActive=true;
        fractalDeferred=fractal::occupiedParts(*fractalSite,World::playerBox(feet,body(),hullHeight()),
            fractalJournal.contains(fractalSite->anchor));
        if(fractalDeferred.any())rebuild();
        message(std::string(fractal::name(fractalSite->anchor.kind))+"  |  A world within the world");
    }else if(fractalActive&&fractalDeferred.any()){
        const auto keep=fractalDeferred & fractal::occupiedParts(*fractalSite,World::playerBox(feet,body(),hullHeight()),
            fractalJournal.contains(fractalSite->anchor));
        if(keep!=fractalDeferred){fractalDeferred=keep;rebuild();}
    }
    refreshNestedFractal(restoringChild);
}
void Game::drawFractalClues(){
    if(!modernWorld||!world.seed||!world.sculptedTerrain||level>=0||
       scoutSub.piloting||zoom>=fractal::RevealTier)return;
    // This cache belongs to the nearby render neighborhood, never a map
    // atlas or per-frame scan. Residency stamps include neighboring tiles
    // and edits, so old ornaments cannot outlive their admitted host.
    const Cell scan=floorCell(feet*2.);
    const Cell tile=parent(floorCell(feet),32);
    std::array<std::uint64_t,36> revisions{};
    std::size_t slot=0;
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        const Cell k{tile.x+dx,0,tile.z+dz};
        revisions[slot++]=world.tileReady(k.x,k.z);
        revisions[slot++]=world.meshVersion(k);
        revisions[slot++]=world.exactMeshVersion(k);
        revisions[slot++]=world.treeVersion(k);
    }
    if(!fractalClueScan||*fractalClueScan!=scan||fractalClueRevisions!=revisions){
        fractalClueScan=scan;fractalClueRevisions=revisions;
        fractalClueOrigin=scan.v()*.5;
        const Vec center=fractalClueOrigin+Vec{.25,.25,.25};
        Geometry marks;
        fractal::clues::build(marks,nearbyFractalAnchors(center),
            [&](const auto& anchor){return admitFractal(anchor);},world,fractalClueOrigin,center);
        fractalClueMesh.upload(marks);
    }
    if(fractalClueMesh.vertices)renderer.draw(fractalClueMesh,fractalClueOrigin);
}
void Game::drawFractal(){
    if(!fractalSite||zoom<fractal::WarmTier)return;
    const bool masonry=renderer.graphics().detail==3;
    if(fractalFancyMesh!=masonry){
        fractalStone.clear();fractalRelic.clear();fractalNestedStone.clear();fractalNestedRelic.clear();fractalFancyMesh=masonry;
    }
    if(!fractalStone.vertices){
        Geometry structure,relic;
        const auto mask=fractal::parentMask(fractalDeferred,fractalNested,fractalNestedActive,body());
        for(std::size_t i=0;i<fractalSite->count;++i){
            if(mask.test(i))continue;
            const auto& p=fractalSite->parts[i];
            if(fractal::rootheart::altarCap(*fractalSite,p)){
                fractal::rootheart::build(structure,p,masonry);
                continue;
            }
            Color shade=p.material==Quartz?Color{.58f,.93f,.93f}:
                p.material==Timber?Color{.58f,.42f,.28f}:
                p.material==Leaves?Color{.36f,.65f,.27f}:
                p.material==Copper?Color{.83f,.56f,.30f}:
                p.material==Enamel?Color{.47f,.65f,.73f}:Color{.76f,.79f,.75f};
            const auto first=structure.points.size();
            if(masonry&&!p.relic&&i<fractal::TerraceCount){
                fractal::terraceFaces(*fractalSite,i,mask,[&](fractal::TerraceFace wall){
                    const auto b=wall.box;
                    const int axis=wall.side/2,u=(axis+1)%3,v=(axis+2)%3;
                    Vec a=b.lo;if(wall.side%2)a[axis]=b.hi[axis];
                    Vec q=a,r=a,t=a;q[u]=r[u]=b.hi[u];r[v]=t[v]=b.hi[v];
                    if(wall.side%2)structure.quad(a,q,r,t,p.material,shade,2.);
                    else structure.quad(a,t,r,q,p.material,shade,2.);
                });
            }else (p.relic?relic:structure).box(p.box.lo,p.box.hi,p.material,shade);
            if(masonry&&!p.relic)fractal::vaultart::markBoxFaces(structure,first);
        }
        fractal::vaultart::build(structure,*fractalSite);
        fractalStone.upload(structure);fractalRelic.upload(relic);
    }
    if(!fractalActive)return;
    renderer.draw(fractalStone,fractalSite->anchor.base);
    if(!fractalJournal.contains(fractalSite->anchor))
        renderer.draw(fractalRelic,fractalSite->anchor.base,1.,0.,nullptr,1.1f);
    drawNestedFractal();
}
bool Game::useFractal(){
    if(!fractalActive||!fractalSite)return false;
    focus();
    if(fractalNestedRelicTarget&&fractalNestedActive&&fractalNested){
        const auto a=fractalNested->chamber.anchor;
        if(fractalNestedJournal.discover(a)){
            message(std::string("Rare survey relic: ")+fractal::nestedName(a.kind)+(a.kind==fractal::Kind::Root?" / The living root shelters a whole colony.":" / A smaller echo of the keeper's mark."));
            fractalNestedRelicTarget=false;return true;
        }
    }
    if(!fractalRelicTarget||!fractalJournal.discover(fractalSite->anchor))return false;
    const auto kind=fractalSite->anchor.kind;
    const char* inscription=kind==fractal::Kind::Coast?" / The tide carries the warning inland.":
        kind==fractal::Kind::Root?" / Beneath the root, the warning sleeps in amber.":" / The waymark joins the tide and root signs.";
    message(std::string("Discovered: ")+fractal::name(kind)+inscription);
    fractalRelicTarget=false;
    return true;
}

// The parent altar is replaced by its own chamber only while the
// second layer is resident. The underlying macro roof is never altered.
void Game::clearNestedFractal(){
    if(fractalNestedActive){fractalStone.clear();fractalRelic.clear();}
    fractalNestedActive=fractalNestedRelicTarget=false;
    fractalNestedDeferred.reset();fractalNested.reset();
    if(fractalNestedStone.vertices)fractalNestedStone.clear();
    if(fractalNestedRelic.vertices)fractalNestedRelic.clear();
}
void Game::refreshNestedFractal(bool restoring){
    if(!fractalActive||!fractalSite||zoom<fractal::NestedWarmTier){
        if(fractalNested)clearNestedFractal();
        return;
    }
    if(!fractalNested)fractalNested=fractal::nest(*fractalSite);
    if(!fractalNested)return;
    const auto release=[&]{
        if(fractalNestedActive){fractalStone.clear();fractalRelic.clear();}
        fractalNestedActive=fractalNestedRelicTarget=false;
        fractalNestedDeferred.reset();
        fractalNestedStone.clear();fractalNestedRelic.clear();
    };
    if(!fractalNested->near(feet,fractal::NestedLeave)){
        if(fractalNestedActive||fractalNestedStone.vertices||fractalNestedRelic.vertices)release();
        return;
    }
    if(zoom<fractal::NestedRevealTier){
        if(fractalNestedActive)release();
        return;
    }
    const auto& child=fractalNested->chamber;
    const bool found=fractalNestedJournal.contains(child.anchor);
    if(!fractalNestedActive&&(restoring||fractalNested->near(feet,fractal::NestedEnter))){
        // Defer any occupied volume atomically in both renderer and solver.
        fractalNestedActive=true;
        fractalNestedDeferred=fractal::occupiedParts(child,World::playerBox(feet,body(),hullHeight()),found);
        fractalStone.clear();fractalRelic.clear();
        if(fractalNestedDeferred.any()){fractalNestedStone.clear();fractalNestedRelic.clear();}
        message(std::string(fractal::nestedName(child.anchor.kind))+"  |  A world within a world");
    }else if(fractalNestedActive&&fractalNestedDeferred.any()){
        const auto keep=fractalNestedDeferred&fractal::occupiedParts(child,World::playerBox(feet,body(),hullHeight()),found);
        if(keep!=fractalNestedDeferred){fractalNestedDeferred=keep;fractalNestedStone.clear();fractalNestedRelic.clear();}
    }
}
void Game::drawNestedFractal(){
    if(!fractalNested||!fractalNested->near(feet,fractal::NestedLeave))return;
    const auto& child=fractalNested->chamber;
    if(!fractalNestedStone.vertices){
        Geometry architecture,relic;
        for(std::size_t i=0;i<child.count;++i){
            if(fractalNestedDeferred.test(i))continue;
            const auto& p=child.parts[i];
            Color shade=p.material==Quartz?Color{.48f,.92f,.86f}:
                p.material==Timber?Color{.41f,.34f,.23f}:
                p.material==Leaves?Color{.3f,.57f,.25f}:
                p.material==Copper?Color{.88f,.53f,.20f}:
                p.material==Enamel?Color{.36f,.51f,.61f}:Color{.69f,.73f,.79f};
            const auto first=architecture.points.size();
            (p.relic?relic:architecture).box(p.box.lo,p.box.hi,p.material,shade);
            if(renderer.graphics().detail==3&&!p.relic)
                for(std::size_t v=first;v<architecture.points.size();++v)architecture.points[v].id+=fractal::CourtStoneTag;
        }
        fractal::vaultart::build(architecture,child);
        fractalNestedStone.upload(architecture);fractalNestedRelic.upload(relic);
    }
    if(!fractalNestedActive)return;
    renderer.draw(fractalNestedStone,child.anchor.base);
    if(!fractalNestedJournal.contains(child.anchor))
        renderer.draw(fractalNestedRelic,child.anchor.base,1.,0.,nullptr,1.65f);
}

void Game::verifyFractal(const std::filesystem::path& data,const std::filesystem::path& output){
    readOnly();level=family=-1;zoom=goalZoom=0;precision=0;
    witness.active=armed=flashlight=crouched=flying=false;swimming.reset();
    const auto require=[](bool pass,const char* why){
        if(!pass)throw std::runtime_error(std::string("Fractal: ")+why);
    };
    require(world.seed.has_value()&&world.sculptedTerrain,"seeded campaign required");
    std::array<std::optional<fractal::Site>,3> sites;
    const auto select=[&](fractal::Anchor a){
        auto& slot=sites[std::size_t(a.kind)];if(slot)return;
        if(auto s=admitFractal(a)){
            // Same literal feet coordinate must fit at 1.5 m and at 2.34 cm.
            Vec start=s->anchor.base+Vec{0,.006,.335};
            double top=shorestory::roofAt(world,start);
            for(double dx:{-.24,0.,.24})for(double dz:{-.24,0.,.24})
                top=std::max(top,shorestory::roofAt(world,start+Vec{dx,0,dz}));
            start.y=top+.005;
            if(!world.overlaps(start,1.,PlayerHeight)&&!world.waterAt(start)&&
                !fractal::overlaps(*s,World::playerBox(start,fractal::RevealSize),false))
                {
                    const auto choices=nearbyFractalAnchors(start);
                    for(const auto& candidate:choices){
                        if(length(candidate.base-start)>fractal::LeaveRadius-.07)continue;
                        if(auto admitted=admitFractal(candidate)){
                            if(fractal::identity(admitted->anchor)==fractal::identity(s->anchor))slot=std::move(s);
                            break;
                        }
                    }
                }
        }
    };
    // Search only the real procedural world, never manufacture a test host.
    for(int ring=0;ring<=5&&(!sites[0]||!sites[1]||!sites[2]);++ring)
        for(int z=-ring;z<=ring;++z)for(int x=-ring;x<=ring;++x){
            if(std::max(std::abs(x),std::abs(z))!=ring)continue;
            world.require(x,z);
            for(const auto& p:shorestory::places(world,x,z,*world.seed)){
                if(p.kind==shorestory::Kind::Boulder||p.kind==shorestory::Kind::Waystone)
                    select({p.kind==shorestory::Kind::Boulder?fractal::Kind::Coast:fractal::Kind::Waystone,p.base,p.key});
            }
            if(!sites[1]){
                for(int iz=2;iz<30&&!sites[1];++iz)for(int ix=2;ix<30&&!sites[1];++ix){
                    Vec p{x*32.+ix+.5,0,z*32.+iz+.5};
                    p.y=shorestory::roofAt(world,p);
                    if(!std::isfinite(p.y))continue;
                    const Cell root=floorCell(p);
                    if(world.uneditedTreeMaterial(root)!=Timber&&
                        world.uneditedTreeMaterial(root+Cell{0,1,0})!=Timber)continue;
                    for(const auto& a:nearbyFractalAnchors(p))if(a.kind==fractal::Kind::Root)select(a);
                }
            }
        }
    constexpr const char* labels[]{"coastal-boulder","root-hollow","waystone"};
    const char* fastProof=std::getenv("SCALE_FRACTAL_VERIFY_FAST");
    renderer.graphics().preset(fastProof&&std::string_view(fastProof)=="1"?2:3);
    for(std::size_t kind=0;kind<sites.size();++kind){
        require(bool(sites[kind]),labels[kind]);
        const auto site=*sites[kind];
        clearFractal();feet=site.anchor.base+Vec{0,.006,.335};yaw=0;
        status.clear();statusTime=0.;
        pitch=kind==1?-.78:-1.14;
        double top=shorestory::roofAt(world,feet);
        for(double dx:{-.24,0.,.24})for(double dz:{-.24,0.,.24})
            top=std::max(top,shorestory::roofAt(world,feet+Vec{dx,0,dz}));
        feet.y=top+.005;
        zoom=goalZoom=0;precision=0;vertical.reset();smoothInput={};grounded=false;
        world.stream(floorCell(feet),2);
        const Vec fixed=feet;const auto revision=world.revision();
        const double macroSweep=sweepField(feet,1.,2,-.10);
        for(int i=0;i<15;++i)draw(480,270);
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-macro.ppm");
        require(!fractalSite&&!fractalActive&&!fractalStone.vertices&&!fractalNestedStone.vertices,"macro has no miniature architecture allocation");
        const int clueVertices=fractalClueMesh.vertices;
        require(clueVertices>0&&clueVertices<=int(fractal::clues::Limit*fractal::clues::Dashes*6),
                "eligible macro host has only bounded visual tells");
        std::cout<<"PASS fractal macro clue "<<labels[kind]<<": "<<clueVertices/6<<" grounded dashes\n";
        wheel(2);movement(0.,{});
        require(feet==fixed&&zoom==2.&&fractalSite&&!fractalActive,"warm tier remains in place and nonphysical");
        require(fractal::identity(fractalSite->anchor)==fractal::identity(site.anchor),"runtime resolves same seeded host");
        draw(320,180);renderer.settle();
        require(fractalStone.vertices>0,"bounded mesh prewarmed");
        pitch=-.19;
        draw(1280,720);renderer.settle();
        capture(output.string()+"-"+labels[kind]+"-warm.ppm");
        const auto start=std::chrono::steady_clock::now();
        wheel(1);movement(0.,{});
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        require(feet==fixed&&zoom==3.&&fractalActive&&!overlapsField(feet,body()),"in-place reveal without collision");
        const auto firstFrameStart=std::chrono::steady_clock::now();
        draw(1280,720);renderer.settle();
        const double firstFrame=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-firstFrameStart).count();
        std::array<double,7> frameTimes{};
        for(auto& ms:frameTimes){
            const auto begin=std::chrono::steady_clock::now();
            draw(1280,720);renderer.settle();
            ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        }
        std::sort(frameTimes.begin(),frameTimes.end());
        capture(output.string()+"-"+labels[kind]+"-micro.ppm");
        const auto size=body();
        auto stand=[&](double x,double z){
            Vec p=site.anchor.base+Vec{x,.30,z};
            p.y+=sweepField(p,size,1,-.48);
            return p+Vec{0,.0002,0};
        };
        const Vec court=stand(0,.13);
        require(!overlapsField(court,size),"court floor has headroom");
        feet=court;yaw=0;pitch=.12;
        for(int i=0;i<3;++i)draw(480,270);
        draw(1280,720);renderer.settle();
        capture(output.string()+"-"+labels[kind]+"-court-interior.ppm");

        if(const char* proof=std::getenv("SCALE_VERIFY_FRACTAL_FAUNA");proof&&std::string_view(proof)=="1")
            verifyFractalFaunaAtCourt(court,output.string()+"-"+labels[kind]+"-fauna.ppm");
        const double step=sweepField(court,size,2,-.4);
        require(step>-.4&&step<0.,"court wall physically stops movement");
        const double down=sweepField(court,size,1,-.1);
        require(down>-.004&&down<=0.,"micro paving supports the player");
        // Same actual collision path used by play: cross an open side, then grow.
        const Vec exit=stand(0,.004);
        require(!overlapsField(exit,size),"side passage is open at real roof height");
        feet=court;grounded=true;vertical.reset();smoothInput={};
        Motion walking;walking.ahead=1.;
        const Vec before=feet;
        for(int step=0;step<55;++step){
            movement(1./60.,walking);
            require(!overlapsField(feet,size),"walking collision never penetrates miniature terrain");
        }
        require(length(feet-before)>.002,"ordinary movement can explore the court");
        const Vec aim=site.anchor.base+site.relic;
        bool aimed=false;
        for(int k=0;k<8&&!aimed;++k){
            const Vec offset=shorestory::polar(k*Pi/4.)*.046;
            feet=aim+offset-Vec{0,EyeHeight*size,0};
            if(overlapsField(feet,size))continue;
            const Vec dir=unit(aim-camera());
            yaw=std::atan2(dir.x,-dir.z);pitch=0;focus();aimed=fractalRelicTarget;
        }
        require(aimed,"real focus ray reaches discovery from a clear approach");
        key(platform::E);require(fractalJournal.contains(site.anchor),"normal interact records discovery");
        require(!fractalRelicTarget,"collected relic disappears");
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-explored.ppm");

        // Nested scenario begins at the real parent altar, whose original
        // plinth remains a collider at 2.34cm. Keep the identical literal
        // feet and aim through the 5.86mm warm and 1.46mm reveal tiers.
        const auto nested=fractal::nest(site);
        require(nested.has_value(),"seeded parent has a bounded recursive host");
        // Reach the perch with normal controls, from the real court floor.
        // No flight or coordinate correction during the staircase climb.
        feet=court;yaw=0;pitch=0;vertical.reset();grounded=true;smoothInput={};
        Motion altarWalk;altarWalk.ahead=1;
        for(int t=0;t<1000&&feet.z>nested->center.z+.009;++t){
            movement(1./60.,altarWalk);
            require(!overlapsField(feet,size),"parent altar approach remains physically clear");
        }
        const Vec perch=feet;
        require(perch.z<=nested->center.z+.010&&std::abs(perch.y-nested->host.hi.y)<.002&&
            !overlapsField(perch,size),"ordinary movement climbed the actual parent altar stairs");
        yaw=0;pitch=-1.10;vertical.reset();grounded=false;smoothInput={};
        for(int i=0;i<3;++i)draw(480,270);
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-nested-parent.ppm");
        wheel(1);movement(0.,{});
        require(feet==perch&&zoom==4.&&fractalNested&&!fractalNestedActive,"nested warm tier keeps parent solid and feet fixed");
        draw(480,270);renderer.settle();
        require(fractalNestedStone.vertices>0,"nested geometry prewarmed");
        const auto nestedStart=std::chrono::steady_clock::now();
        wheel(1);movement(0.,{});
        const double nestedMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-nestedStart).count();
        require(feet==perch&&zoom==5.&&fractalNestedActive&&!overlapsField(feet,body()),"nested reveal at identical feet");
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-nested-reveal.ppm");
        const double tiny=body();
        for(int frame=0;frame<240&&!grounded;++frame){
            movement(1./60.,{});
            require(!overlapsField(feet,tiny),"fall into recursive floor cannot interpenetrate");
        }
        require(grounded&&feet.y<perch.y-.004,"fell naturally into nested chamber");
        const Vec within=feet;
        wheel(-1);movement(0.,{});
        require(feet==within&&zoom==5.&&fractalNestedActive,"grow refuses to restore host through player");
        wheel(1);movement(0.,{}); // cancel blocked growth, continue exploration
        pitch=0;yaw=0;grounded=true;smoothInput={};vertical.reset();
        Motion tinyWalk;tinyWalk.ahead=1.;
        for(int frame=0;frame<120;++frame){
            movement(1./60.,tinyWalk);
            require(!overlapsField(feet,tiny),"actual nested walking stays collision-safe");
        }
        require(length(feet-within)>.001,"tiny avatar can walk inside chamber");
        for(int i=0;i<3;++i)draw(480,270);
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-nested-inside.ppm");
        const Vec gem=nested->chamber.anchor.base+nested->chamber.relic;
        bool nestedAim=false;
        for(int k=0;k<8&&!nestedAim;++k){
            feet=gem+shorestory::polar(k*Pi/4.)*.0035-Vec{0,EyeHeight*tiny,0};
            if(overlapsField(feet,tiny))continue;
            const Vec dir=unit(gem-camera());
            yaw=std::atan2(dir.x,-dir.z);pitch=0;focus();nestedAim=fractalNestedRelicTarget;
        }
        require(nestedAim,"tiny survey relic is reachable with normal focus ray");
        key(platform::E);
        require(fractalNestedJournal.contains(nested->chamber.anchor)&&!fractalNestedRelicTarget,"nested relic collected through normal interaction");
        draw(1280,720);renderer.settle();capture(output.string()+"-"+labels[kind]+"-nested-discovered.ppm");
        auto nestedSave=output;nestedSave+=std::string("-")+labels[kind]+".nested-temp-save";
        require(!std::filesystem::exists(nestedSave),"nested temporary save path unused");
        saveFile=nestedSave;require(save(),"real save within nested tier");readOnly();
        {
            Game restored(renderer,data,nestedSave,true,true);restored.readOnly();
            require(restored.feet==feet&&restored.zoom==5.&&restored.fractalActive&&restored.fractalNestedActive&&restored.fractalSite&&
                fractal::identity(restored.fractalSite->anchor)==fractal::identity(site.anchor),
                "native nested save reload preserves same position and both resident layers");
            require(restored.fractalJournal.found==fractalJournal.found&&
                restored.fractalNestedJournal.found==fractalNestedJournal.found,"both discovery journals restore");
        }
        std::filesystem::remove(nestedSave);
        // In the annular retained-residency band the saved identity must
        // re-open the same host even though a fresh entry would not occur.
        if(kind==2){
            const Vec savedInside=feet;
            bool clearBand=false;
            for(int i=0;i<8&&!clearBand;++i){
                Vec p=nested->center+shorestory::polar(i*Pi/4.)*.101+Vec{0,.025,0};
                if(!overlapsField(p,tiny)){feet=p;clearBand=true;}
            }
            require(clearBand&&nested->near(feet,fractal::NestedLeave)&&!nested->near(feet,fractal::NestedEnter),"real safe nested hysteresis pose");
            refreshFractal();require(fractalNestedActive,"local hysteresis held nested chamber");
            auto bandSave=output;bandSave+=".nested-band-temp-save";
            require(!std::filesystem::exists(bandSave),"band test path unused");
            saveFile=bandSave;require(save(),"native save in retained band");readOnly();
            {
                Game restored(renderer,data,bandSave,true,true);restored.readOnly();
                require(restored.feet==feet&&restored.fractalNestedActive&&restored.fractalSite&&
                    fractal::identity(restored.fractalSite->anchor)==fractal::identity(site.anchor),
                    "nested retained owner and exit-band survive reload");
            }
            std::filesystem::remove(bandSave);
            feet=savedInside;refreshFractal();
        }
        // The original south bypass is a distinct physical route. Do not
        // let new decorative enclosures silently close a previous escape.
        feet={nested->center.x+.038,nested->host.lo.y+.018,nested->host.hi.z-.006};
        feet.y+=sweepField(feet,tiny,1,-.03);feet.y+=.00006;
        require(!overlapsField(feet,tiny),"nested south bypass has clear footing");
        yaw=Pi;pitch=0;grounded=true;smoothInput={};vertical.reset();
        Motion south; south.ahead=1.;
        for(int frame=0;frame<600&&feet.z<nested->host.hi.z+.006;++frame){
            movement(1./60.,south);
            require(!overlapsField(feet,tiny),"south bypass walking remains clear");
        }
        require(feet.z>=nested->host.hi.z+.006,"south bypass stays open behind vault walls");
        require(!overlapsField(feet,1./256.)&&!overlapsField(feet,fractal::RevealSize),
                "south bypass leaves room to grow safely");
        std::cout<<"PASS nested south bypass "<<labels[kind]<<std::endl;
        // Reach the opening through normal movement, then release the second
        // layer only after the full prospective parent body can fit.
        feet={nested->center.x+.014,nested->host.lo.y+.018,nested->host.lo.z+.006};
        feet.y+=sweepField(feet,tiny,1,-.03);feet.y+=.00006;
        require(!overlapsField(feet,tiny),"nested north exit has actual free footing");
        yaw=0;pitch=0;grounded=true;smoothInput={};vertical.reset();
        Motion leave;leave.ahead=1;
        for(int frame=0;frame<600&&feet.z>nested->host.lo.z-.006;++frame){
            movement(1./60.,leave);
            require(!overlapsField(feet,tiny),"nested exit collision remains clear");
        }
        require(feet.z<=nested->host.lo.z-.006,"ordinary movement exited miniature host");
        const Vec outOfHost=feet;
        wheel(-1);movement(0.,{});
        require(feet==outOfHost&&zoom==4.&&!fractalNestedActive&&fractalActive,"reverse growth restores parent host without relocation");
        wheel(-1);movement(0.,{});
        require(zoom==3.&&!fractalNested&&fractalActive,"second tier fully releases before parent");
        std::cout<<"NESTED "<<labels[kind]<<" parts "<<nested->chamber.count
            <<" reveal "<<nestedMs<<" ms, same feet, physical entrance and exit, nested save reload"<<std::endl;

        feet=fixed;wheel(-3);movement(0.,{});
        require(feet==fixed&&zoom==0.&&!fractalSite&&!fractalActive&&!fractalStone.vertices,"in-place grow releases geometry and collision");
        require(world.revision()==revision,"dimension never edits macro matter");
        require(sweepField(feet,1.,2,-.1)==macroSweep,"grown macro sweep remains identical");
        // Also test a direct three-tier step without prewarm; the same geometry
        // is admitted synchronously, with no positional correction.
        const auto coldStart=std::chrono::steady_clock::now();
        wheel(3);movement(0.,{});
        const double cold=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-coldStart).count();
        require(feet==fixed&&fractalActive,"direct reveal remains in place");
        wheel(-3);movement(0.,{});
        require(feet==fixed&&!fractalSite,"direct grow frees the site");
        // Start at an actual solid miniature volume while it is absent.
        // Reveal around the same player and defer only intersecting parts.
        bool heldCase=false;
        for(std::size_t i=fractal::TerraceCount;i<site.count&&!heldCase;++i){
            const auto b=fractal::global(site,site.parts[i]);
            const Vec here=(b.lo+b.hi)*.5-Vec{0,.006,0};
            if(world.overlaps(here,.0625,PlayerHeight)||world.overlaps(here,size,PlayerHeight))continue;
            clearFractal();feet=here;zoom=goalZoom=2.;precision=2;refreshFractal();
            if(!fractalSite||fractal::identity(fractalSite->anchor)!=fractal::identity(site.anchor))continue;
            wheel(1);movement(0.,{});
            if(!fractalDeferred.any())continue;
            require(feet==here&&fractalActive&&!overlapsField(feet,size),"occupied reveal holds intersecting parts, without moving player");
            feet=fixed;refreshFractal();require(fractalDeferred.none(),"cleared parts rejoin render and collision");
            heldCase=true;
        }
        require(heldCase,"native occupied-reveal scenario exercised");
        feet=fixed;zoom=goalZoom=0;precision=0;clearFractal();
        std::cout<<"FRACTAL "<<labels[kind]<<" anchor "<<site.anchor.base.x<<","<<site.anchor.base.y<<","<<site.anchor.base.z
            <<" parts "<<site.count<<" warm shrink "<<elapsed<<" ms, cold admission "<<cold
            <<" ms, first 720p frame "<<firstFrame<<" ms, median "<<frameTimes[3]<<" ms"<<std::endl;
    }
    // Exercise the real save writer/reader, using an isolated test pathname.
    auto scratch=output;scratch+=".temporary-save";
    require(!std::filesystem::exists(scratch),"test save path must not already exist");
    // Repeat save while shrunk at the last admitted entrance, not only after growing.
    wheel(3);movement(0.,{});require(fractalActive&&zoom==3.,"last miniature reopened before save");
    saveFile=scratch;require(save(),"real campaign save");readOnly();
    {
        Game restored(renderer,data,scratch,true,true);restored.readOnly();
        require(restored.fractalJournal.found==fractalJournal.found,"reopened discoveries survive native save/load");
        require(restored.feet==feet&&restored.zoom==zoom&&restored.fractalActive,
            "ordinary position, zoom and physical miniature reconstructed after reopen");
    }
    std::filesystem::remove(scratch);
    std::cout<<"PASS fractal seeded host discovery, same coordinates, authoritative floor/walls, side exits, native journal and macro release\n";
    std::cout<<"PASS nested fractal three hosts, two physical tiers, no teleport, safe grow and native journal reload\n";
    const auto evidence=dispatchEvidence();
    require(evidence.discovered(keeper_dispatch::Coast|keeper_dispatch::Root|keeper_dispatch::Waystone)&&
        (evidence.nested&keeper_dispatch::Root)&&
        keeper_dispatch::ready(keeper_dispatch::Receipt::HiddenRoad,evidence)&&
        keeper_dispatch::ready(keeper_dispatch::Receipt::HabitatSurvey,evidence)&&
        keeper_dispatch::ready(keeper_dispatch::Receipt::WaystoneRepair,evidence),
        "all three physical miniature discoveries count for the optional dispatch branches");
    std::cout<<"PASS physical fractal relics satisfy hidden-road, habitat and waystone contract evidence\n";
}


// Local terrain-owned animal presentation. The simulation asks actual
// occupied matter and Layer 1 admitted parts, but never writes any of them.
void Game::updateFractalFauna(double dt){
    const auto* site=fractalActive&&fractalSite&&level<0&&zoom>=fractal::RevealTier&&!scoutSub.piloting?
        &*fractalSite:nullptr;
    if(!site){
        fractalColony.update(nullptr,fractalDeferred,false,dt,feet,false,[](Box){return true;},[](Vec){return false;});
        for(auto* cache:{&fractalFaunaModels,&fractalFaunaShadows})for(auto& poses:*cache)for(auto& mesh:poses)if(mesh.vertices)mesh.clear();
        return;
    }
    const Vec eye=camera(),direction=viewDirection(yaw,pitch);
    const bool discovered=fractalJournal.contains(site->anchor);
    fractalColony.update(site,fractalDeferred,discovered,dt,feet,flashlight,
        [&](Box box){return !world.overlaps(box);},
        [&](Vec aim){
            const Vec path=aim-eye;const double range=length(path);
            if(range<=.002||dot(path/range,direction)<.86)return false;
            return !world.ray(eye,path/range,FineDepth,range-.001)&&
                   !fractal::ray(*site,eye,path/range,range-.001,discovered,&fractalDeferred);
        });
}
void Game::drawFractalFauna(){
    using namespace fractal_fauna;
    if(!fractalActive||!fractalSite||zoom<fractal::RevealTier||level>=0||
       fractalColony.siteID!=fractal::identity(fractalSite->anchor))return;
    static_assert(fractal_fauna_art::GaitFrames==std::tuple_size_v<decltype(fractalFaunaModels)::value_type>);
    for(const auto& a:fractalColony.animals)if(a.alive){
        const bool glow=a.kind==Species::Mote;
        const double cycles=a.clock*(a.kind==Species::Springtail?4.4+2.4*a.alarm:a.kind==Species::TideMite?5.2+1.7*a.alarm:6.2);
        const auto frame=std::size_t(std::fmod(cycles,1.)*fractal_fauna_art::GaitFrames)%fractal_fauna_art::GaitFrames;
        auto& pose=fractalFaunaModels[std::size_t(a.kind)][frame];
        if(!pose.vertices){
            // Lazily admit only the phases actually shown; keep one draw per
            // animal and bound the first frame to the six resident actors.
            const double phase=2.*Pi*double(frame)/fractal_fauna_art::GaitFrames;
            Geometry art;
            if(a.kind==Species::Springtail)fractal_fauna_art::springtail(art,phase);
            else if(a.kind==Species::TideMite)fractal_fauna_art::tideMite(art,phase);
            else fractal_fauna_art::mote(art,phase);
            pose.upload(art);
        }
        // Contact-only shadow receiver: actual admitted floor belonging to
        // this animal's terrace. Keep the full footprint inside that owner
        // tile (a shadow may never float across a cliff or a removed tile).
        if(const auto ground=fractal_fauna_art::shadowGround(*fractalSite,fractalDeferred,a.feet)){
                auto& shadow=fractalFaunaShadows[std::size_t(a.kind)][frame];
                if(!shadow.vertices){
                    Geometry art;fractal_fauna_art::contactShadow(art,a.kind,2.*Pi*double(frame)/fractal_fauna_art::GaitFrames);
                    shadow.upload(art);
                }
                const double lift=poseLift(a);
                const float opacity=glow?.56f:float(1.-.65*std::clamp(lift/.0035,0.,1.));
                renderer.translucent(true);
                renderer.draw(shadow,{a.feet.x,*ground,a.feet.z},1.,a.heading,nullptr,opacity);
                renderer.translucent(false);
        }
        // The authored feet sit just above their admitted collision anchor.
        // Presentation can settle that 0.2mm visual gap without moving AI.
        renderer.draw(pose,a.feet+Vec{0,poseLift(a)-(glow?0.:.00020),0},1.,a.heading,
            nullptr,glow?float(.16+.12*a.alarm+.04*std::sin(a.clock*6.)):0.f,0,0,false,
            glow?.24*std::sin(a.clock*4.):0.);
    }
}


void Game::verifyFractalFaunaAtCourt(Vec court,const std::filesystem::path& output){
    const auto require=[](bool pass,const char* why){
        if(!pass)throw std::runtime_error(std::string("Fractal fauna: ")+why);
    };
    const Vec oldFeet=feet;const auto oldYaw=yaw,oldPitch=pitch;
    const bool oldLamp=flashlight;
    require(fractalActive&&fractalSite,"an actually admitted parent court is required");
    feet=court;
    const auto revision=world.revision();
    for(int i=0;i<200;++i)updateFractalFauna(fractal_fauna::Tick);
    int actors=0;
    std::optional<Vec> visible;
    std::optional<Vec> closeStand;
    std::optional<std::size_t> chosenAnimal;
    int choiceScore=-1;
    double nearest=.24;
    for(std::size_t index=0;index<fractalColony.animals.size();++index){
        const auto& animal=fractalColony.animals[index];
        if(!animal.alive)continue;
        ++actors;
        auto box=fractal_fauna::hull(animal.feet,animal.kind);
        box.hi.y+=fractal_fauna::poseLift(animal);
        require(!world.overlaps(box)&&!fractal::overlaps(*fractalSite,box,
            fractalJournal.contains(fractalSite->anchor),&fractalDeferred),"agent enters solid matter");
        const Vec target=animal.feet+Vec{0,fractal_fauna::height(animal.kind)*.5+fractal_fauna::poseLift(animal),0};
        const bool specialist=animal.kind==fractal_fauna::homeSpecies(fractalSite->anchor.kind);
        auto clearAim=[&](Vec eye){
            const Vec path=target-eye;const double d=length(path);
            return d>.008&&d<.24&&!world.ray(eye,unit(path),FineDepth,d-.002)&&
                !fractal::ray(*fractalSite,eye,unit(path),d-.002,
                    fractalJournal.contains(fractalSite->anchor),&fractalDeferred);
        };
        // Real nearby viewpoint, admitted terrace + normal player collision
        // checks. This simply places the native test camera for a close photo.
        bool closer=false;
        for(double r:{.016,.024,.035})for(int k=0;k<8&&!closer;++k){
            Vec stand=animal.feet+shorestory::polar(k*Pi/4.)*r;
            const auto tile=fractal_fauna::terrace(*fractalSite,stand,fractalDeferred);
            if(!tile)continue;
            stand.y=fractal::global(*fractalSite,fractalSite->parts[*tile]).hi.y+.0003;
            if(overlapsField(stand,body()))continue;
            const Vec eye=stand+Vec{0,EyeHeight*body(),0};
            if(!clearAim(eye))continue;
            const int score=2+int(specialist)*2;
            const double d=length(target-eye);
            if(score>choiceScore||(score==choiceScore&&d<nearest)){
                choiceScore=score;visible=target;closeStand=stand;chosenAnimal=index;nearest=d;closer=true;
            }
        }
        const int score=int(specialist);
        const double d=length(target-camera());
        if((score>choiceScore||(score==choiceScore&&d<nearest))&&clearAim(camera())){
            choiceScore=score;visible=target;closeStand.reset();chosenAnimal=index;nearest=d;
        }
    }
    require(actors>=3&&actors<=int(fractal_fauna::Count),"populated court count is out of bounds");
    require(world.revision()==revision&&feet==court,"fauna modified matter or player position");
    if(visible){
        if(closeStand)feet=*closeStand;
        const Vec path=*visible-camera();
        yaw=std::atan2(path.x,-path.z);pitch=std::atan2(path.y,std::hypot(path.x,path.z));
        flashlight=true;draw(1280,720);renderer.settle();capture(output);
        if(chosenAnimal){
            const auto initial=fractalColony.animals[*chosenAnimal];
            for(int tick=0;tick<6;++tick)updateFractalFauna(fractal_fauna::Tick);
            const auto reacted=fractalColony.animals[*chosenAnimal];
            if(length(initial.feet-feet)<.07)
                require(reacted.alarm>.5,"actual camera proximity reacts within fixed ticks");
            // Genuine motion follow-up at the same camera, no invented pose.
            auto follow=output;follow+=".reacted.ppm";
            draw(1280,720);renderer.settle();capture(follow);
        }
        feet=court;
    }
    const auto oldZoom=zoom;
    zoom=fractal::RevealTier-1;updateFractalFauna(fractal_fauna::Tick);zoom=oldZoom;
    require(!fractalColony.siteID,"growth retained a colony");
    feet=oldFeet;yaw=oldYaw;pitch=oldPitch;flashlight=oldLamp;
    std::cout<<"PASS FRACTAL FAUNA "<<fractal::name(fractalSite->anchor.kind)
             <<": "<<actors<<" actors clear of admitted boxes and actual macro world, growth releases; visible="
             <<bool(visible)<<std::endl;
}
