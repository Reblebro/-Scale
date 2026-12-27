#pragma once
#include "field-panel.hpp"
#include "survey-navigation.hpp"
#include "survey-atlas.hpp"
#include "resonance.hpp"
#include "daylight.hpp"
#include "player-identity.hpp"
#include "lifebloom-progression.hpp"
#include "witness-cover.hpp"
#include "witness-horror.hpp"
#include "render.hpp"
#include "pulse-vfx.hpp"
#include "mining-stroke.hpp"
#include "north-art.hpp"
#include "world.hpp"
#include "net-session.hpp"
#include "lobby-browser.hpp"
#include "coop-ui.hpp"
#include "voice-device.hpp"
#include "micro.hpp"
#include "expedition.hpp"
#include "movement.hpp"
#include "campaign-swim.hpp"
#include "campaign-water-sensory.hpp"
#include "campaign-sub.hpp"
#include "world-threads.hpp"
#include "field-kits.hpp"
#include "rifle-modules.hpp"
#include "keel-survey.hpp"
#include "coastal-shoal.hpp"
#include "lantern-gardens.hpp"
#include "tide-pool-marks.hpp"
#include "keeper-dispatch.hpp"
#include "keeper-trail.hpp"
#include "fractal-dimensions.hpp"
#include "fractal-nested.hpp"
#include "fractal-fauna.hpp"
#include "controls.hpp"
#include "gamepad-bindings.hpp"
#include "settlement.hpp"
#include "horizon-performance.hpp"
#include "goblin-rig.hpp"
#include "atmosphere.hpp"
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <set>

struct Motion { double ahead{},across{},rise{}; bool crouch{},jump{},brisk{},aim{},fire{}; };
struct Device {
    int id{};
    bool closed=true;
    Cell normal{0,1,0};
    int material=Stone;
    double energy{},cycleEnergy{},probeDelay{};
    int doorPart{}; // 0 legacy single, 1 lower, 2 upper (Homestead pair)
    int quarterTurn{};
};
struct Electrical {
    double conductance{};
    std::unordered_map<Cell,double,CellHash> lamps,quarries,houses;
    int connected{};
};
struct GeneratorState {
    double angle{},speed{},voltage{},current{},gridWatts{},rms2{};
    double rpm=90,field=0.08;
    int turns=32;
    bool test=true;
    void advance(double dt,double load);
};
struct Chunks {
    bool proxyOnly=false,streamPreviewRejected=false;
    Mesh streamPreview; // exact dry natural roof while the full art mesh is pending
    Mesh terrain,proxy,exact,contours,shoreTaper,trees,leafSprigs,openCrown,openSprigs,crownFlourishes,groundCover,shoreStories,trailPosts,trailSuspended,trailFlames,trailGlass;
    std::vector<Vec> lanternPivots;
    std::uint64_t version=0,treeVersion=0,exactVersion=0;
    std::chrono::steady_clock::time_point lastTerrainUpload{};
    bool treeReady=false,treeDetail=false;
    int treeCrownTier=0; // one cached rich crown: 3 High or 4 Ultra
    int depth=-1;
    int groundCoverTier=-1;
    unsigned shoreWaterFaces{},coastalOpticsVertices{};
    std::vector<GroundContact> rootContacts,postContacts;
};
struct DetailMesh {
    Bounds area;
    Mesh geometry;
    // Keep the voxel stencil allocation across rapid mining redraws.
    struct RenderCell {std::uint8_t material{};bool exact{};};
    std::vector<RenderCell> scratch;
    std::uint64_t revision=0;
    // Throttle refresh while thousands of micro-settlement edits stream in.
    // Collision/voxel state stays immediate; only the visible mesh can lag.
    std::chrono::steady_clock::time_point lastUpload{};
    bool valid=false;
};
class Game {
    Renderer& renderer;
    World world;
    // Allocated only by explicit host/join actions, never ordinary launch.
    std::unique_ptr<scale::net::Session> coopSession,coopDiscovery,coopPendingGuest;
    std::unique_ptr<scale::net::LobbyBrowser> coopBrowser;
    std::unique_ptr<scale::net::DiscordRpc> coopDiscord;
    std::unique_ptr<scale::voice::Devices> coopLoopback;
    scale::voice::Settings coopDraftVoice{scale::voice::Mode::Listen,"",true,1.f,1.f};
    bool coopDrawer=false,coopShell=false,coopDirect=false,coopSelectAll=false;
    bool coopListed=true,coopAdvanced=false,coopPendingStun=false;
    int coopFocus=0,coopTextField=-1,coopLanChoice=0,coopMicChoice=0;
    std::string coopEndpoint,coopKeyPath,coopNotice,coopHostName,coopLobbyName,coopSearchQuery;
    struct CoopWanHost {
        bool active=false;int stage=0;uint64_t nextAt=0,startAt=0,punchNonce=0;std::string error;
    } coopWanHost;
    struct CoopWanGuest {
        bool active=false;int stage=0;uint64_t nextAt=0,startAt=0,joinNonce=0;
        std::string lobbyId,peerId,error;scale::net::Address target{};
    } coopWanGuest;
    std::vector<scale::net::DiscoveredHost> coopRows;
    std::vector<std::string> coopMicNames;
    std::optional<scale::net::Address> coopAdvertised;
    uint64_t coopMenuClock=0,coopScanAt=0,coopDiscordAt=0,coopLoopbackAt=0;
    unsigned coopDiscordCount=0;
    uint64_t coopLoopbackMixed=0;
    scale::voice::SpatialMixer coopLoopbackMixer;
    scale::radio::Filter coopLoopbackFilter;
    void coopEditField(int);
    std::string& coopFieldRef(int);
    unsigned coopFieldCap(int) const;
    void coopSyncBrowser();
    void coopRefreshRows();
    void coopJoinRow(int);
    void coopUpdateHostInfo();
    void coopStartWanHost();
    void coopStopWanHost();
    void coopStartWanJoin(const scale::net::DiscoveredHost&);
    void coopCancelWanJoin();
    void coopWanTick();
    void closeCoopDrawer();
    void stopCoopLoopback();
    bool beginLanScan(scale::net::Address);
    void coopControl(scale::coopui::Control,int delta=0);
    void coopDrawerKey(int);
    void coopDrawerClick(float,float,int,int);
    void drawCoopDrawer();
    unsigned coopSignal()const;
    bool coopUiInput()const{return coopDrawer;}

    std::unique_ptr<scale::voice::Devices> coopVoice;
    bool coopVoiceArmed=false,coopVoiceFocused=false;
    uint64_t coopVoiceOutputAt=0;
    std::array<scale::radio::Echo,4> coopEcho;
    std::array<scale::radio::Filter,4> coopRadioFilters;
    std::array<uint8_t,4> coopVoiceRoutes{};
    std::array<uint32_t,4> coopRadioEpoch{};
    std::array<uint64_t,4> coopRadioLast{};
    uint64_t coopEchoAt=0,coopPingAt=0,coopCraftHintUntil=0;
    uint32_t coopPingSeen=0;
    bool coopRadioTx=false,coopEchoOptIn=false;
    int coopRadioRecipe=0;
    std::filesystem::path coopRadioFile;
    std::string coopRadioPrior;
    bool coopRadioKey(int key);
    void closeCoopRadios();
    std::array<Mesh,3> coopRadioMeshes;
    std::array<Mesh,3> coopAvatarMeshes;
    Mesh coopTorchMesh,coopChestMesh,coopToolMesh,coopRifleMesh,coopNorthAnomaly,coopLatchMesh,coopBeaconMesh,coopSOSMesh;
    std::optional<Vec> coopChest;
    std::array<uint32_t,ItemLimit> coopChestStock{};
    std::optional<uint64_t> coopReplicaSeed;
    std::vector<Edit> coopReplicaEdits;
    std::array<std::array<std::int64_t,ItemLimit>,4> coopStocks{};
    std::array<uint64_t,4> coopEditAt{};
    uint64_t coopClock{},coopWorldRevision=~uint64_t{};
    bool coopReadyOnce=false;
    uint64_t coopSOSAt{};
    bool coopDowned() const;
    bool coopTeamAction();
    bool coopBuildTeamSite(Cell origin);
    bool coopPlaceTeamSite();
    int coopSelectedMaterial() const;
    scale::net::Avatar coopAvatar() const;
    scale::net::SharedScene coopScene() const;
    void coopTick(double dt);
    bool coopAction();
    bool coopChestAction(bool deposit);
    void drawCoop();
    bool coopGuest() const{return coopSession&&coopSession->guest();}
    bool coopGuestEdit(bool place);

    fractal::Journal fractalJournal;
    std::optional<fractal::Site> fractalSite;
    std::optional<Cell> fractalScan;
    std::uint64_t fractalRevision{};
    bool fractalActive{},fractalRelicTarget{};
    fractal::Deferred fractalDeferred; // only parts currently intersecting the player are held back
    fractal::Journal fractalNestedJournal;
    std::optional<fractal::Identity> fractalRestoreOwner;
    bool fractalRestoreNested{};
    std::optional<fractal::Nested> fractalNested;
    fractal::Deferred fractalNestedDeferred;
    bool fractalNestedActive{},fractalNestedRelicTarget{};
    Mesh fractalNestedStone,fractalNestedRelic;
    void clearNestedFractal();
    void refreshNestedFractal(bool restoring=false);
    void drawNestedFractal();
    fractal_fauna::Colony fractalColony;
    std::array<std::array<Mesh,8>,3> fractalFaunaModels,fractalFaunaShadows;
    void updateFractalFauna(double dt);
    void drawFractalFauna();
    void verifyFractalFaunaAtCourt(Vec court,const std::filesystem::path& output);
    Mesh fractalStone,fractalRelic,fractalClueMesh;
    std::optional<Cell> fractalClueScan;
    std::array<std::uint64_t,36> fractalClueRevisions{};
    Vec fractalClueOrigin{};
    void drawFractalClues();
    fractal::HostFade fractalHostFade;
    bool fractalFancyMesh{};
    std::optional<fractal::Site> admitFractal(fractal::Anchor anchor) const;
    std::vector<fractal::Anchor> nearbyFractalAnchors(Vec at) const;
    void refreshFractal();
    void clearFractal();
    void drawFractal();
    bool useFractal();
    bool fractalOverlaps(Box box,double size) const;
    double fractalSweep(Box box,double size,int axis,double distance) const;

    std::filesystem::path saveFile;
    bool modernWorld{};
    double wheelCarry{},rollCooldown{};
    std::uint64_t lootState=0x045e2e74bca829d3ULL;
    int surfaceTier() const;
    int realmTier() const;
    int awardLoot(int maxCount);
    void rollLoot();
    std::array<std::int64_t,ItemLimit> bag{};
    // Shared economy for realm rewards, goblin trade and North shop.
    lifebloom::Progression progression;
    std::unordered_map<Cell,Device,CellHash> devices;
    std::unordered_map<Cell,Chunks,CellHash> chunks;
    struct TrailCache {std::uint64_t revision{},seed{};std::vector<Vec> posts;};
    std::unordered_map<Cell,TrailCache,CellHash> trailCache;
    const std::vector<Vec>& cachedTrail(Cell tile);
    std::unordered_map<Cell,bool,CellHash> visited;
    survey_atlas::Atlas surveyAtlas;
    struct AtlasLandmark { Vec at; std::string_view name; Color ink; };
    std::vector<AtlasLandmark> surveyLandmarks() const;
    std::optional<AtlasLandmark> nearestSurveyLandmark(const std::vector<AtlasLandmark>& places,
        const survey_nav::Chart& chart,double x,double z,double radius) const;
    std::array<DetailMesh,FineDepth> detail;
    // User-originated terrain edits refresh the local visual mesh sooner;
    // procedural fortress construction keeps its cheaper 90 ms coalescer.
    std::chrono::steady_clock::time_point lastPlayerTerrainAt{};
    Vec lastPlayerTerrainPoint{};
    std::uint64_t lastPlayerTerrainRevision{};
    void notePlayerTerrainEdit(Vec point);
    Electrical network;
    GeneratorState generator;
    Mesh portal,focalPortal,gateMote;
    void drawGate(Vec origin,double scale,bool final=false);
    struct RealmTile {
        Mesh solid,close,distant,fixtures,fixtureProxy,exact,roof,roofProxy,trees,sprigs;
        Box roofBounds;
        std::uint64_t revision=~std::uint64_t{};
    };
    std::array<RealmTile,micro::TileCount> realmTiles;
    std::array<DetailMesh,FineDepth> realmDetails;
    std::array<std::array<std::unique_ptr<micro::Area>,micro::Count>,2> nests;
    int family=-1,level=-1,meshFamily=-1,meshLevel=-1;
    std::array<std::array<std::unique_ptr<expedition::Wildlife>,micro::Count>,2> fauna;
    std::array<Mesh,4> elfModels;
    struct GroveMesh {Mesh full,proxy;};
    std::array<GroveMesh,4> villageGrove;
    Mesh hostileModel,hostileProxy,villagePath,rifle,sightModel,rifleGlow,rifleLens,roundModel,flashModel,parentScenery,northScreen;
    // Shared immutable high-detail VFX meshes, not per-frame uploads.
    Mesh pulseWake,pulseCore,pulseShock,pulseSparks,pulseEmber,pulseScorch,pulseMuzzle;
    Mesh trailHanging,trailWick,trailPane;
    Mesh pulseWoodMark,pulseMetalMark,pulseWaterRing,pulseDroplet;
    std::array<Mesh,rifle_modules::Count> pulseModules;
    Mesh pulseSoil,pulseStone,pulseWood,pulseMetal,pulseCrystal,pulseFlesh;
    std::array<Mesh,2> northModels;
    std::array<northart::Rig,2> northRigs;
    Geometry northPosed;
    std::array<int,2> northPoseTick{-1,-1};
    std::optional<Cell> northHome;
    Vec northFeet{},northTarget{};
    double northWalk{},northStride{},northStepClock{},northHeading{};
    double northCampScan{},northIdle{},northStuck{};
    std::uint32_t northPatrolIndex{};
    std::vector<Vec> northSites;
    bool northMoving{};
    void updateNorth(double dt);
    struct WitnessMesh {
        Geometry geometry;
        Mesh render;
        bool dirty=true;
        Box bounds{};
        void measure(){
            if(geometry.points.empty()){bounds={};return;}
            bounds={{1e30,1e30,1e30},{-1e30,-1e30,-1e30}};
            for(const auto& v:geometry.points){
                const Vec p{v.x,v.y,v.z};
                for(int a=0;a<3;++a){bounds.lo[a]=std::min(bounds.lo[a],p[a]);bounds.hi[a]=std::max(bounds.hi[a],p[a]);}
            }
            const Vec epsilon{1e-5,1e-5,1e-5};bounds.lo=bounds.lo-epsilon;bounds.hi+=epsilon;
        }
        void upload(bool stream=false){
            if(dirty){if(!stream)measure();render.upload(geometry,stream);dirty=false;}
        }
    };
    std::array<WitnessSkin,2> witnessSkins;
    static constexpr int GuardSites=micro::Count*2+settlement::Territories::VillageCount;
    int activeGoblinVillage=0; // Only selects an independent territory slot, not a player-follow target.
    // Session-local micro district, anchored where the player actually shrinks.
    // Structures don't move with the camera. Only a fresh region begins after
    // leaving the previous district by hundreds of microcells.
    Vec territoryFocus=settlement::Territories::NoFocus;
    int territoryBuildStage=0;
    std::array<int,settlement::Territories::VillageCount> territoryOrder{{0,1,2,3,4,5,6,7,8,9,10,11}};
    std::size_t territoryBuildCursor=0; // Resume within a village, not one whole site per frame.
    std::array<std::size_t,8> territoryRoadCursors{}; // Independent, resumable allied road jobs.
    std::array<bool,8> territoryRoadDone{}; // Roads may finish before distant villages.
    bool territoryReady=false;
    void updateMicroDistrict();
    std::array<settlement::Guard,GuardSites*settlement::GuardClasses> guards;
    // The Witness has no mortal health or death/respawn state.
    // Tiny, inspectable behavioral memory. No model runtime or network connection.
    double witnessCaution=0, witnessCuriosity=0;
    void damageWitness(int amount,Vec direction={});
    std::array<Mesh,6> goblinModels;
    std::array<Mesh,2> chestModels;
    std::array<settlement::GoblinRig,6> goblinRigs;
    std::array<std::array<Mesh,dread::Pieces>,6> guardianPieces;
    std::array<std::array<Vec,dread::Pieces>,3> guardianPieceCenter{};

    Geometry goblinPosed;
    int benchmarkGoblinSubmissions=-1;
    std::array<std::array<Mesh,2>,6> extraGoblinPoses;
    std::array<horizon::PoseSlots<3>,6> goblinPoseCache;
    int goblinSlot() const;
    double goblinScale() const;
    settlement::Guard& goblin(int role=0);
    int guardCount() const {return level<0?settlement::GuardClasses:1;}
    int guardId(int role) const {return goblinSlot()+role*GuardSites;}
    Vec guardChest() const;
    int goblinTarget(Vec eye,Vec ray,double reach,double& hit) const;
    bool goblinStrike(settlement::Guard& guard,int role);
    void updateGoblin(double dt);
    void updateGoblinVillage(double dt);
    std::array<Vec,2> goblinFootTargets(settlement::Guard& guard);
    void drawGoblin(const View& view);
    void drawGoblinVillage(const View& view);
    bool useGoblinSocial();
    int goblinSocialTarget() const;
    std::string goblinSocialPrompt() const;
    std::array<int,settlement::Territories::Factions+1> goblinReputation{};
    bool useGoblinChest();
    bool useGoblinChestVillage();
    double goblinHit(Vec eye,Vec ray,double reach) const;
    Mesh fortressTrim,fortressFlames;
    // Shared untouched skins are reused across all twelve settlements.
    // Only a mined city's *stone facing* gets a site-local replacement.
    std::array<Mesh,3> sharedCityMasonry;
    struct CityMasonryCache {
        Mesh mesh;
        Cell anchor{};
        std::uint64_t revision{};
        bool valid=false;
        std::chrono::steady_clock::time_point lastBuild{};
    };
    std::array<CityMasonryCache,settlement::Territories::VillageCount> cityMasonry;
    std::array<std::uint64_t,settlement::Territories::VillageCount> cityMasonryEdits{};
    std::size_t cityObservedEditCount{};
    Vec cityObservedFocus=settlement::Territories::NoFocus;
    std::uint64_t cityObservedSeed{};
    bool cityFocusInitialized=false;
    void trackCityMasonryEdits();
    // Tiny heraldry meshes are faction-specific; do not replicate the much
    // larger structural meshes four times just to change a banner color.
    std::array<Mesh,settlement::Territories::Factions> citadelHeraldry,outpostHeraldry;
    // East-gate and south-gate outposts have different physical blueprints.
    // Never draw an east-gate facade across a south-gate entrance.
    std::array<Mesh,2> hamletTrim,hamletFlames;
    void makeFortressDetails();
    void makeGoblinModels();
    WitnessMesh witnessBody,witnessFace,witnessJaw,witnessMantle;
    std::array<WitnessMesh,2> witnessEyes;
    std::optional<contact::Pose> lastBodyPose;
    bool witnessProxy=false;
    struct WitnessPart {const WitnessMesh* mesh;Vec origin;double heading,tilt;};
    std::array<WitnessPart,6> witnessPose() const;
    void refreshWitnessMesh(double dt);
    double witnessCueCooldown{},witnessDread{},witnessStance{};
    void witnessAtmosphere(View& view) const;
    struct Deer {Vec feet{};double heading{},stride{},idle{},fallSpeed{};};
    std::map<Cell,Deer> forestDeer;
    std::set<Cell> consumedDeer;
    double deerScan{},deerMotion{},ambientGain=1;
    resonance::CueClock wildlifeCue{29.,0x7f42c189u},northCue{19.,0xace73421u};
    int rememberedVoice=-1,lastMimicVoice=-1;
    std::bitset<6> learnedVoices;
    std::array<Mesh,17> deerModels; // idle plus 16 gait phases
    std::array<std::array<Mesh,dread::Pieces>,7> preyPieces;
    static constexpr int FallFrames=7;
    std::array<Mesh,FallFrames> fallenDeer;
    std::array<Mesh,6> fallenGoblin;
    std::array<double,6> fallenGoblinFloor{};
    std::array<double,FallFrames> fallenDeerFloor{};
    Geometry cleanWitnessFace,cleanWitnessJaw;
    int bloodStage=-1;
    void refreshWitnessStains();
    Mesh bloodDrop,bloodRemnant,fallingGoblin;
    Geometry fallPose;
    Mesh witnessImpact;
    void makeHorrorModels();
    void updateForestLife(double dt);
    void updateHorrorAudio(double dt);
    void drawHorror(const View& view);
    void noticeWitness(Vec point);
    std::optional<dread::Prey> findPrey(Vec head,bool goblinsOnly=false);
    Vec preyPiecePosition(int part) const;
    bool refreshPrey(dread::Prey& prey);
    bool consumePrey(dread::Prey& prey);
    bool horrorPlan(double dt,bool watched,bool hasLine,Vec eye,Vec head,
        const std::function<bool(Vec,double)>& fits,const std::function<Vec(Vec)>& grounded,
        const std::function<bool(Vec,Vec)>& obstructed);
    void flashLight(std::array<Light,8>& lights) const;

    struct Presence {
        Vec feet{},climbDirection{};
        stalking::SightMemory sight;
        dread::Event horror;
        Vec detour{},progressOrigin{},travelDirection{};
        double detourLeft{},climbRetry{},progressTime{},blockedTime{};
        double gazeYaw{},gazePitch{},eyeYaw{},eyePitch{},pace{},surge{},gripWait{};
        bool gazeReady{};
        double scale=1,heading{},wait{},step{};
        int family=-2,level=-2;
        double stareTime{},crestDistance{},fallSpeed{},dreadPhase{},rage{},stain{};
        Vec coverGoal{},coverLean{};
        double coverRetry{},coverTime{};
        bool seekingCover{},holdingCover{};
        // A rare, time-limited threat display. Normal locomotion stays quadrupedal.
        double uprightCooldown=12.0, uprightTime{};
        bool observed{},active{},crouched{},groundedPose{},climbing{},falling{},macroHostPresence{};
        contact::Rig rig;
        contact::HitRecoil hitRecoil;
    } witness;
    void updateWitness(double dt);
    void drawWitness(const View& view);
    void moveWitness(double dt);
    void updateWitnessRig(double dt);
    int fixtureAt(Cell cell) const;
    int fixtureTurn(Cell cell) const;
    std::optional<Hit> witnessRay(Vec from,Vec dir,double reach);
    double witnessHit(Vec eye,Vec direction,double reach) const;
    void drawNorth(const View& view);
    Vec northOrigin(Cell cell) const;
    int prepareNorth(double range);
    int sceneryFamily=-1,sceneryLevel=-1,villageFamily=-1;
    int health=100;
    double rustleMotion{};
    fieldweather::State frameWeather{};
    bool neutralWeatherProof=false; // private native capture control only
    double hurtCooldown{},battery{},recoil{},walkCycle{},weaponSway{},sightBlend{},frameSeconds{};
    resonance::Gait footstepGait;
    unsigned footstepAlternation{};
    Vec smoothInput{};
    int weapon=PulseRifle;
    static constexpr int RifleMagazineCapacity=12;
    int magazineLevel=0,damageLevel=0;
    bool autoFireEnabled=false;
    int rifleLoaded=RifleMagazineCapacity;
    identity::Wardrobe wardrobe;
    bool wardrobeProfileWarning=false;
    std::array<Mesh,4> wardrobeArms;
    int magazineCapacity() const{return RifleMagazineCapacity+4*magazineLevel;}
    double rifleReloadRemaining{},fireCooldown{};
    bool armed{},sightOn{},crouched{},aiming{},portalZoom{},combatEnabled=true;
    struct Bolt {
        Vec from{},to{};double age=1;bool absorbed{};double scale=1;
        int family=-2,level=-2;
        pulsefx::Impact impact=pulsefx::Impact::None;
        Vec normal{};std::uint32_t seed{};
        pulsefx::SurfaceKind surface=pulsefx::SurfaceKind::Stone;
        double flight=pulsefx::Flight;
        double waterFraction=-1,wetWakeFrom=-1;
        bool hydro{},armorCue{};
    };
    std::uint32_t shotSequence{};
    std::array<Bolt,12> bolts{};
    std::size_t nextBolt{};
    struct ToolChip {
        Vec point{},normal{}; double age=1,scale=1;
        int family=-2,level=-2;
        pulsefx::SurfaceKind surface=pulsefx::SurfaceKind::Stone;
        std::uint32_t seed{};bool settling{};
    };
    std::array<ToolChip,6> toolChips{};
    std::size_t nextToolChip{};
    void noteToolChips(Vec point,Vec normal,int material,bool settling=false);
    void notePlacement(Vec point,Vec normal,int material);
    miningstroke::Stroke miningStroke;
    std::array<std::array<Mesh,3>,5> miningCracks;
    std::array<Mesh,5> miningDust;
    std::optional<miningstroke::Target> miningTarget(bool exact) const;
    void requestMining(bool exact);
    void advanceMining(double dt);
    void drawMiningFracture();
    void drainMiningProof(); // native input acceptance, advances the actual stroke clock
    void drawToolChips();
    struct DepthPoint {Vec feet{};double yaw{},pitch{},zoom{};};
    std::array<DepthPoint,micro::Count> rope{};
    Vec innerFeet{};
    double innerZoom{},innerGoal{};
    double surfaceYaw{},surfacePitch{};
    bool flying{};
    std::array<std::optional<Vec>,2> gates={micro::Entrances[0],micro::Entrances[1]};
    enum class Workshop {Workbench,Machine,Press,House};
    Workshop workshop=Workshop::Workbench;
    std::optional<Cell> workshopCell;
    std::optional<int> gateTarget;
    double hullHeight() const {return crouched?CrouchHeight:PlayerHeight;}
    void stance(bool requested);
    bool interact(bool directKey);
    bool ownsWeapon() const;
    Vec gateAnchor(int index) const {return gates[index].value_or(micro::Entrances[index]);}
    void openWorkshop(Workshop mode,std::optional<Cell> position={});
    bool visibleRecipe(int index) const;
    double housePower(Cell position) const;
    Mesh bench,benchDistant,rotor,coil,grid,fixture,lampGlow,selectedBox,shaftMesh,inspectionMesh;
    Vec feet{0.5,29,-7.1};
    double yaw=Pi,pitch=-0.16,zoom{},goalZoom{},playTime{},fileTimer{};
    double solarClock=solarcycle::InitialClock;
    mobility::Vertical vertical;
    campaign_swim::State swimming;
    campaign_sensory::Cues waterCues;
    Mesh waterBubbleMesh;
    Geometry waterBubbleGeometry;
    double marineSnowClock{}; // transient campaign presentation, never saved
    void drawWaterCues(const View& view);
    campaign_sub::State scoutSub;
    bool scoutReturnTracked{};
    Mesh scoutHull,scoutHelm;
    bool scoutClear(Box b) const;
    bool scoutPath(Vec from,Vec to) const;
    bool scoutInteract();
    bool canBoardScout() const;
    void toggleScoutReturn();
    void checkRestoredScout();
    Vec scoutSaveFeet() const;
    void buildScoutMeshes();
    int precision{},lesson{},recipe{},selected{},picker{},northShopRow{},inventoryFocus{};
    bool grounded{},built{},wired{},crawled{},paused{},crafting{},materials{},electrical{},map{},night{},debug{},northTerminal{};
    bool commandWheelOpenFlag=false,objectInspection=false,inspectionRifle=false;
    int commandWheelIndex=0,inspectionMaterial=Stone;
    double inspectionYaw=.45,inspectionPitch=-.12;
    int gyroAimMode=1; // 0 off, 1 ADS, 2 always while armed
    bool gyroInspectEnabled=false,gyroInvertYaw=false,gyroInvertPitch=false;
    double gyroAimSensitivity=.8,gyroInspectSensitivity=.8;
    bool gyroVehicleEnabled=false,gyroInvertRoll=false,advancedTouchEnabled=true;
    double gyroVehicleSensitivity=.8,gyroDeadzone=.025,touchSensitivity=1.,gyroDiveTrim=0.;
    int dualSenseRow=0;
    bool northTouchCursor=false;
    float northTouchX=.5f,northTouchY=.5f;
    bool previousJump{},dirtyGrid=true,done{},autosaveFailed{};
    int fieldWidth=1280,fieldHeight=720;
    int usedTurns=0, pickUses=96;
    double sensitivity=1.0,joystickSensitivity=1.0;
    int settingsRow=0,pauseSelection=0;
    input::Bindings defaultBindings;
    input::Bindings* bindings=&defaultBindings;
    int settingsPage{},bindingRow{},gamepadRow{},controlTab{},graphicsRow{};
    bool bindingCapture{},gamepadBindingCapture{};
    gamepad::Bindings fallbackGamepadBindings{},*gamepadBindings=&fallbackGamepadBindings;
    bool toggleFullscreenFromMenu{};
    bool touchSurfaceConnected{},gyroSensorConnected{},gyroSensorSampling{},gamepadConnected{};
    float menuMouseX=-1,menuMouseY=-1;

    void drawSettings(float scale);
    std::string keyName(int action) const {return bindings->name(action);}
    std::string keyHint(int action) const {return " ["+keyName(action)+"]";}
    std::string status,worldTitle;
    bool pickWorld{},saveRecovery{};
    double statusTime{};
    std::optional<Hit> target;
    Mesh slopeSelection,shovelOutline,buildPreviewValid,buildPreviewBlocked;
    bool constructionMode=false;
    int constructionTurn{};
    bool constructionActive() const;
    Cell constructionFace() const;
    std::optional<Cell> constructionCell() const;
    bool constructionReady(Cell cell,int id);
    void drawConstructionPreview();
    Vec outlineNormal{};
    std::array<double,4> selectionHeights{};
    void drawTerrainSelection(const World& matter,Cell cell,int tier,int material,float glow);
    std::optional<Cell> deviceTarget,machineConsole;
    static constexpr Vec Rig{0.5,29,9.65};
    static constexpr Cell Port{0,29,11};
    static constexpr Cell CraftTable{-2,29,-6};
    static constexpr Cell CampStation{-1,29,13};
    double body() const;
    double timeRate() const;
    Vec camera() const;
    void message(std::string message);
    void movement(double dt,const Motion& controls);
    void recoverPosition();
    void moveMicro(double dt,const Motion& controls);
    double innerSize() const;
    int entrance() const;
    bool descend(bool shortcut);
    void ascend();
    micro::Area& layer(int set,int floor);
    void drawMicro();
    void saveMicro(std::ostream& out) const;
    expedition::Wildlife& wildlife(int set,int depth);
    void updateExpedition(double dt);
    void drawExpedition(const View& view,double aspect);
    void drawWeapon();
    void drawPulseConfirmation(float cx,float cy,float s);
    void fire();
    void reloadRifle();
    void purchaseNorth();
    void drawNorthTerminal(float s);
    void drawCommandWheel(float s);
    void drawInspectionHud(float s);
    void drawInspectionObject();
    void beginInspection();
    void makeExpeditionModels();
    void makeParentScenery();
    void moveInput(double dt,Vec wish);
    bool overlapsField(Vec position,double size,double height) const;
    bool overlapsField(Vec position,double size) const {return overlapsField(position,size,hullHeight());}
    double sweepField(Vec position,double size,int axis,double distance,double height) const;
    double sweepField(Vec position,double size,int axis,double distance) const {
        return sweepField(position,size,axis,distance,hullHeight());
    }
    void focus();
    bool shovel(int material,bool deposit);
    void collect(bool exact=false);
    void place(bool exact=false);
    void toggleSwitch();
    void selectMachineMaterial(Device& machine,int material);
    void operateMachine(int key);
    bool nearCrafter() const;
    void workQuarries(double dt,double sourceEnergy);
    void workWells(double dt);
    std::optional<Cell> findDeposit(Cell machine,int material,int range) const;
    void refreshGrid();
    void makeRig();
    void makeCoil();
    void makeCircuitMesh();
    void craft();
    bool camp() const;
    bool atGenerator() const;
    void drawField();
    void drawHud();
    void drawCraft(float scale);
    void drawMaterials(float scale);
    void drawMachine(float scale) const;
    void selectMaterial(int id);
    threads::Progress worldThreads;
    threads::Sites worldThreadSites;
    fieldkit::Locker fieldKits;
    keel_survey::Log keelSurvey;
    using SurveyPage=field_ui::Page;
    SurveyPage surveyPage=SurveyPage::Map;
    survey_nav::Waypoint personalWaypoint;
    int surveyMapAction{};
    survey_nav::Scale surveyMapScale{survey_nav::Scale::Overview};
    Vec surveyPan{};
    void setSurveyScale(survey_nav::Scale scale);
    std::string surveyWaterReadout(Vec point) const;
    bool waypointPicking{};
    double waypointX=.5,waypointZ=.5;
    survey_nav::Chart surveyChart() const;
    void chooseSurveyAction(int action);
    void commitSurveyWaypoint(double x,double z);
    static constexpr int WorkshopCount=fieldkit::Count+rifle_modules::Count;
    int fieldKitRow{};
    rifle_modules::Locker rifleModules;
    std::string fieldKitNotice;
    bool fieldKitService() const;
    void buyFieldKit();
    void drawFieldWorkshop(float scale);
    int journalRow{};
    int dispatchRow{};
    std::string dispatchNotice;
    keeper_dispatch::Log dispatchLog;
    keeper_dispatch::Lead dispatchLead() const;
    int tideDispatchObservations() const;
    keeper_dispatch::Evidence dispatchEvidence() const;
    double compassScanAt{-1.};
    std::optional<Vec> compassSignal;
    bool compassOcean{};
    bool dispatchActionAvailable() const;
    void activateDispatch();
    double surveyPoll{};
    bool surveyReady{};
    Mesh signalTower,signalReceiver,signalLamp,echoWreck,echoRecorder,echoRecorderGlow,keelPlate;
    Mesh warningFrame,warningLens,warningFlag,tideDesk,tideLog;
    Mesh smallRoadMarker,smallRoadNail,smallRoadNotch,smallRoadSeal;
    Mesh refugeFrame,refugeLens,crownCache,keeperTrailSign;
    keeper_trail::Layout keeperTrail;
    std::array<Mesh,lantern_gardens::Count> gardenStems,gardenLights;
    lantern_gardens::Sites gardenSites{};
    lantern_gardens::Log gardenLog;
    tide_pool_marks::Sites tidePoolSites{};
    tide_pool_marks::Log tidePoolLog;
    std::array<Mesh,tide_pool_marks::Count> tidePoolMeshes;
    bool activeTidePoolMark(int id) const;
    std::optional<int> aimedTidePoolMark() const;
    bool observeTidePoolMark();
    void drawTidePoolMarks(Vec eye);
    std::optional<Vec> submergedGarden(int id) const;
    std::optional<int> aimedGarden() const;
    bool observeGarden();
    void drawLanternGardens(Vec eye);
    coastfish::Shoal echoShoal;
    Mesh coastalFish;
    Geometry coastalFishGeometry;
    unsigned fishMeshRevision{};
    void advanceCoastalFish(double dt);
    void drawCoastalFish(Vec eye);
    void drawEchoWreck(Vec eye);
    bool aimsAtEchoRecorder() const;
    bool aimsAtKeelPlate() const;
    bool recoverKeelPlate();
    Vec keelPlateAt() const;
    std::optional<Vec> keelSurveyGoal() const;
    bool keelRoutePinned() const;
    bool recoverEchoRecorder();
    void drawTideDesk(Vec eye);
    bool aimsAtTideDesk() const;
    bool useTideDesk();
    std::optional<Vec> surveyGround(Vec at) const;
    void drawSmallRoad(Vec eye);
    bool aimsAtSmallRoad() const;
    bool readSmallRoad();
    void drawRefuge(Vec eye);
    std::optional<threads::Place> aimedRefuge() const;
    bool useRefuge();
    std::optional<Vec> keeperSignGround(const keeper_trail::Post& post) const;
    void drawKeeperTrail(Vec eye);
    bool aimsAtKeeperSign() const;
    bool readKeeperSign();
    void drawSignalStations(Vec eye);
    void drawWarningPost(Vec at);
    Vec journalGoal(int story,int stage) const;
    std::optional<threads::Place> aimedSignalStation() const;
    bool useSignalStation();
    void drawMap(float scale);
    void drawJournal(float scale);
    void drawDispatch();
    void updateWorldThreads(double dt);
    std::string routeBearing(int id) const;
    std::string waypointName(threads::Place site) const;
    void returnToCamp();
    void openSurvey();
    void setSurveyPage(SurveyPage page);
    bool journalCanTrack(int row) const;
    void toggleJournalTrack();
    void drawSurveyTabs(const field_ui::Panel& view);
    void surveyClick(float x,float y,int width,int height);

    void updateLesson();
    bool streamPreviewMesh(Chunks& mesh,Cell chunk);
    void terrainMesh(Chunks& mesh,Cell chunk,int depth,bool proxyOnly);
    void groundCoverMesh(Chunks& mesh,Cell chunk,bool proxyOnly);
    void finerMesh(const World& matter,DetailMesh& mesh,Bounds area,int level,std::uint64_t revision);
    double lightAt(Cell location) const;
    int prepareMatterDetails(const World& matter,std::array<DetailMesh,FineDepth>& cache,
                             Vec eye,int detail,int limit,std::array<Cut,FineDepth>& cuts);
    void drawMatterDetails(const std::array<DetailMesh,FineDepth>& cache,int detail,
                          const std::array<Cut,FineDepth>& cuts);
public:
    void verifyGoblinPatrol();
    void verifyCampaignScout();
    bool startCoopHost(scale::net::Address bind,uint64_t token,bool direct);
    bool startCoopGuest(scale::net::Invite invite,uint64_t nonce);
    bool enableCoopVoice(const scale::voice::Key&,const scale::voice::Settings&);
    bool configureCoopRadios(const std::filesystem::path&);
    bool cooperative() const{return bool(coopSession);}
    bool voicePTT() const{return coopVoice&&coopVoice->settings.mode==scale::voice::Mode::PushToTalk;}
    void voiceFrame(bool active,bool held);
    void openCoopDrawer(bool shell=false);
    void coopCommsFrame(bool focused,double dt);
    void coopText(std::string_view);
    void coopPaste();
    void coopSelectAllText(){if(coopTextActive())coopSelectAll=true;}
    bool coopTextActive()const{return coopDrawer&&coopTextField>=0;}

    void verifyCoopRender(const std::filesystem::path& data,const std::filesystem::path& prefix);
    void verifyWorldThreads(const std::filesystem::path& data,const std::filesystem::path& output);
    void previewFortress(const std::filesystem::path& prefix);
    void previewMicroDistrict(const std::filesystem::path& prefix);
    bool flashlight{},inventory{},legacyRig=true;
    Game(Renderer& renderer,std::filesystem::path data,std::filesystem::path save,bool load=true,bool modern=false);
    ~Game();
    void look(double x,double y,bool controller=false);
    void wheel(double amount);
    void key(int key);
    void controllerContextAction();
    void controllerInteractOrAscend();
    void setDaytime(bool daytime);
    void shiftSolarTime(int halfHours);
    void button(int button,bool crouchOverride=false);
    void useBindings(input::Bindings& active){bindings=&active;}
    void useGamepadBindings(gamepad::Bindings& active){gamepadBindings=&active;}
    void setGamepadConnected(bool connected){gamepadConnected=connected;}
    void setTouchpadAvailable(bool available){touchSurfaceConnected=available;}
    void setGyroStatus(bool available,bool sampling){
        gyroSensorConnected=available;gyroSensorSampling=sampling;
    }
    // Contextual inputs have keyboard, mouse and ordinary gamepad fallbacks.
    bool commandWheelOpen() const{return commandWheelOpenFlag;}
    bool inspectingObject() const{return objectInspection;}
    bool northTerminalOpen() const{return northTerminal;}
    bool gyroAimAllowed() const{return !scoutSub.piloting && gyroAimMode!=0 && armed && !objectInspection && wantsCapture();}
    bool gyroAimActive(bool ads) const{return gyroAimAllowed() && (gyroAimMode==2 || ads);}
    bool gyroYawInverted() const{return gyroInvertYaw;}
    bool gyroPitchInverted() const{return gyroInvertPitch;}
    bool gyroInspectionAllowed() const{return gyroInspectEnabled && objectInspection;}
    double gyroAimGain() const{return gyroAimSensitivity;}
    double gyroInspectGain() const{return gyroInspectSensitivity;}
    double gyroDeadZone() const{return gyroDeadzone;}
    bool gyroVehicleAllowed() const{return gyroVehicleEnabled&&scoutSub.piloting&&wantsCapture();}
    double gyroVehicleGain() const{return gyroVehicleSensitivity;}
    bool gyroRollInverted() const{return gyroInvertRoll;}
    void applyGyroVehicle(double yaw,double pitch,double roll);
    void resetGyroVehicle(){gyroDiveTrim=0.;}
    bool advancedTouch() const{return advancedTouchEnabled;}
    double touchGain() const{return touchSensitivity;}
    bool surveyTouchActive() const{return map&&surveyReady&&!northTerminal;}
    void touchGesture(int zoom,float panX,float panY);
    bool touchTab(int direction);
    bool touchQuickPing();
    void openCommandWheel();
    void selectCommandWheel(int index);
    void pointCommandWheel(float x,float y);
    void executeCommandWheel();
    void cancelCommandWheel(){commandWheelOpenFlag=false;}
    void rotateInspection(double dx,double dy);
    void applyGyroAim(double yawDelta,double pitchDelta);
    void setNorthTouchCursor(bool down,float x,float y);
    bool remapping() const {return bindingCapture || gamepadBindingCapture;}
    bool controllerRemapping() const{return gamepadBindingCapture;}
    void bindGamepadInput(int physical);
    bool navigating() const {return paused || inventory || crafting || materials || electrical || map || machineConsole || northTerminal || commandWheelOpenFlag || objectInspection;}
    void bindInput(int physical);
    void settingsClick(float x,float y,int width,int height);
    void menuHover(float x,float y){menuMouseX=x;menuMouseY=y;}
    void menuScroll(int steps);
    bool pauseMenuVisible() const{return paused || settingsPage!=0;}
    void showGraphicsForProof(){paused=true;settingsPage=3;graphicsRow=26;}
    bool consumeFullscreenMenuToggle(){bool requested=toggleFullscreenFromMenu;toggleFullscreenFromMenu=false;return requested;}
    void menuInput(int physical,int logical);
    void renderMessage(std::string text){message(std::move(text));}
    void mouseMode(bool recenter){message(recenter?"Mouse recentering mode [F8]":"Relative mouse mode [F8]");}
    void update(double dt,const Motion& controls,double elapsed=-1);
    void draw(int width,int height);
    void frameDuration(double elapsed);
    bool save(bool durable=true);
    void load();
    void readOnly(){saveFile.clear();}
    void capture(std::filesystem::path path);
    void smoke(std::filesystem::path prefix);
    void benchmark();
    void benchmarkGoblins();
    void benchmarkCampaign(int width,int height,const std::function<void()>& present);
    void verifyModern(const std::filesystem::path& data);
    void verifyFractal(const std::filesystem::path& data,const std::filesystem::path& output);
    void previewWitness(const std::filesystem::path& path);
    void previewGoblin(const std::filesystem::path& path);
    void previewNorth(const std::filesystem::path& path);
    void verifyWitnessRecoil();
    void verifyHorrorGenerated();
    void verifyHorror(const std::filesystem::path& path);
    void previewRealms(const std::filesystem::path& path);
    void previewModern(const std::filesystem::path& path);
    void previewGraphics(const std::filesystem::path& path);
    void verifySession(const std::filesystem::path& data);
    bool wantsCapture() const {return !paused && !inventory && !crafting && !materials && !electrical && !map && !machineConsole && !northTerminal && !commandWheelOpenFlag && !objectInspection && !done;}
    bool finished() const {return done;}
    void enableWorldPicker(std::string title){worldTitle=std::move(title);}
    bool requestsWorldPicker() const {return pickWorld;}
};
void modelTests(const std::filesystem::path& data);

void terrainStressTests(const std::filesystem::path& data);
