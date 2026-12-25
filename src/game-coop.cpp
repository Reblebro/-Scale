#include "game.hpp"
#include "homestead.hpp"
#include "shore-story.hpp"
#include "atmosphere.hpp"
#include <chrono>
#include <thread>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <random>
using namespace scale::net;
namespace {
bool coopProofHideActors=false; // isolated native capture only
bool equalEdit(const Edit& a,const Edit& b){return a.level==b.level&&a.position==b.position&&a.id==b.id&&a.surface==b.surface&&a.architectural==b.architectural;}
SharedWorld sharedWorld(const World& w,const std::unordered_map<Cell,Device,CellHash>& devices){
    SharedWorld result{w.seed.value_or(0),w.edits(),{}};
    result.devices.reserve(devices.size());
    for(const auto& [cell,d]:devices)result.devices.push_back({cell,d.normal,d.id,d.material,d.closed,d.doorPart,d.quarterTurn});
    return result;
}
uint64_t worldStamp(const World& world,const std::unordered_map<Cell,Device,CellHash>& devices){
    // Commutative keyed fingerprint avoids depending on unordered-map
    // iteration order. Revision changes include roof and voxel mutations.
    uint64_t hash=world.revision()*0x9e3779b97f4a7c15ULL+devices.size();
    for(const auto& [cell,d]:devices){
        uint64_t n=CellHash{}(cell);
        for(int field:{d.id,d.material,int(d.closed),d.doorPart,d.quarterTurn,d.normal.x,d.normal.y,d.normal.z})
            n=(n^uint32_t(field))*1099511628211ULL;
        hash^=n^(n>>23);
    }
    return hash;
}
}
Avatar Game::coopAvatar() const{
    Avatar a{};
    a.slot=coopSession&&coopSession->localSlot()<4?coopSession->localSlot():0;
    a.feet=feet;a.yaw=std::remainder(yaw,2*Pi);a.pitch=std::clamp(pitch,-Pi/2,Pi/2);
    a.height=std::clamp(PlayerHeight*body(),MinHeight,PlayerHeight);
    a.posture=scoutSub.piloting?Posture::Pilot:swimming.active?Posture::Swim:crouched?Posture::Crouch:Posture::Stand;
    a.tool=uint8_t(std::clamp(armed?weapon:coopSelectedMaterial(),0,int(ItemLimit)-1));a.torch=flashlight;return a;
}
SharedScene Game::coopScene() const{
    SharedScene s{};s.solarClock=solarClock;s.scoutPresent=bool(scoutSub.position);s.scoutPiloted=scoutSub.piloting;
    if(scoutSub.position)s.scout=*scoutSub.position;
    s.scoutYaw=std::remainder(scoutSub.yaw,2*Pi);
    s.witnessPresent=witness.active&&witness.level<0;s.witness=witness.feet;
    s.witnessYaw=std::remainder(witness.heading,2*Pi);s.witnessScale=std::clamp(witness.scale,.001,64.);
    s.northPresent=bool(northHome);s.north=northFeet;s.northYaw=std::remainder(northHeading,2*Pi);
    if(northHome)s.northHome=northHome->v();
    s.northAnomaly=s.northPresent&&s.witnessPresent&&length(s.witness-s.north)<12.;
    s.witnessCrouched=witness.crouched;s.witnessClimbing=witness.climbing;s.witnessObserved=witness.observed;s.witnessStep=witness.step;
    s.chestPresent=bool(coopChest);if(coopChest)s.chest=*coopChest;s.chestStock=coopChestStock;
    return s;
}
bool Game::startCoopHost(Address bind,uint64_t token,bool direct){
    if(coopSession||!modernWorld||!world.seed||level>=0||zoom>5.)return false;
    auto next=std::make_unique<Session>();
    if(!next->host(bind,token,true,direct))return false;
    next->gates([this](const Avatar& before,const Avatar& after){
        const double scale=after.height/PlayerHeight;
        if(world.overlaps(after.feet,scale,after.posture==Posture::Crouch?CrouchHeight:PlayerHeight))return false;
        // Sweep each component against the authoritative terrain, rather than
        // accepting a pose that tunnels through a wall between valid endpoints.
        Vec p=before.feet;const Vec delta=after.feet-p;
        for(int axis:{1,0,2}){
            auto allowed=world.sweep(p,scale,axis,delta[axis],after.posture==Posture::Crouch?CrouchHeight:PlayerHeight);
            if(std::abs(allowed-delta[axis])>std::max(1e-5,scale*.002))return false;
            p[axis]+=allowed;
        }
        return true;
    },[this](const Avatar& actor,const Edit& requested){
        // Host accepts bounded, line-of-sight terrain edits only. Guest
        // inventory is host-owned and never sourced from a client packet.
        if(actor.slot==0||actor.slot>=4||requested.surface||requested.level>FineDepth)return false;
        if(coopClock-coopEditAt[actor.slot]<300)return false;
        const double scale=actor.height/PlayerHeight;
        const Vec eye=actor.feet+Vec{0,EyeHeight*scale,0};
        const auto hit=world.ray(eye,viewDirection(actor.yaw,actor.pitch),requested.level,5.*std::pow(scale,.65));
        if(!hit||hit->level!=requested.level)return false;
        auto& stock=coopStocks[actor.slot];
        const double width=1./subdivisions(requested.level);
        if(requested.id==Air){
            if(hit->cell!=requested.position||!sculptable(hit->id)||protectedMaterial(hit->id)||requiresPick(hit->id))return false;
            const auto item=harvestMaterial(hit->id);
            if(item<=Air||item>=ItemLimit||!homestead::canReceive(stock[item]))return false;
            if(world.apply({requested.level,requested.position,Air})>=0)return false;
            stock[item]+=FullBlock;
        }else{
            if(hit->previous!=requested.position||!sculptable(requested.id)||stock[requested.id]<FullBlock)return false;
            const Vec low=requested.position.v()*width;
            Box block{low,low+Vec{width,width,width}};
            for(const auto& peer:coopSession->roster())if(peer&&World::playerBox(peer->feet,peer->height/PlayerHeight).intersects(block))return false;
            if(world.apply({requested.level,requested.position,requested.id,{},requested.architectural})<=0)return false;
            stock[requested.id]-=FullBlock;
        }
        coopEditAt[actor.slot]=coopClock;
        notePlayerTerrainEdit(requested.position.v()*width);
        return true;
    },[this](const Avatar& a,Vec around)->std::optional<Vec>{
        const double s=a.height/PlayerHeight;
        for(double distance:{.8,.4,.15,0.}){
            for(Vec dir:{Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1}}){
                Vec p=around+dir*(distance*std::max(s,.05));
                if(world.overlaps(p,s))continue;
                const double reach=3.;
                const double drop=world.sweep(p,s,1,-reach);
                p.y+=drop;
                if(!world.overlaps(p,s)&&(drop> -reach+1e-5||world.waterAt(p)))return p;
            }
        }
        return {};
    });
    // Shared session chest is host-owned and ephemeral; the existing world
    // save format is not changed. Anchor it near the host on actual terrain.
    for(Vec offset:{Vec{1.4,0,0},Vec{-1.4,0,0},Vec{0,0,1.4},Vec{0,0,-1.4}}){
        Vec p=feet+offset;
        const auto down=world.sweep(p,.45,1,-2.,.6);p.y+=down;
        if(!world.overlaps(p,.45,.6)&&!world.waterAt(p)){coopChest=p;break;}
    }
    next->slotReset([this](uint8_t slot){coopStocks[slot]={};coopEditAt[slot]=0;});
    next->chestGate([this](uint8_t slot,uint8_t material,bool deposit){
        if(slot>=4||material==Air||material>=ItemLimit||!coopChest)return false;
        auto& stock=slot==0?bag[material]:coopStocks[slot][material];
        auto& shared=coopChestStock[material];
        if(deposit){if(stock<FullBlock||shared>=100000)return false;stock-=FullBlock;++shared;}
        else{if(!shared||!homestead::canReceive(stock))return false;--shared;stock+=FullBlock;}
        return true;
    });
    next->teamGates([this](const Avatar& a){return world.waterAt(lifeEye(a.feet,a.height));},
        [this](Vec from,Vec to){
            const Vec diff=to-from;const double reach=length(diff);
            if(reach<1e-6)return true;
            const auto hit=world.ray(from,diff/reach,5,reach);
            return !hit||hit->distance>=reach-.002;
        },[this](TeamAction action,const TeamSite& site){
            if(action==TeamAction::Latch){
                for(int y=0;y<2;++y)world.apply({0,site.origin+Cell{0,y,0},Air});
                return !world.sample(0,site.origin).solid()&&!world.sample(0,site.origin+Cell{0,1,0}).solid();
            }
            if(action==TeamAction::Leverage){
                const auto rubble=site.origin+Cell{0,0,2};
                world.apply({0,rubble,Air});return !world.sample(0,rubble).solid();
            }
            return action==TeamAction::Beacon;
        },feet);
    if(!next->publishWorld(sharedWorld(world,devices)))return false;
    readOnly();coopWorldRevision=worldStamp(world,devices);coopSession=std::move(next);
    message("Co-op host ready | E for crew");return true;
}
bool Game::startCoopGuest(Invite invite,uint64_t nonce){
    if(coopSession||!modernWorld||!saveFile.empty())return false;
    auto next=std::make_unique<Session>();
    if(!next->join({0,0},invite,nonce,0))return false;
    readOnly();coopSession=std::move(next);message("Connecting to host world");return true;
}
bool Game::enableCoopVoice(const scale::voice::Key& key,const scale::voice::Settings& settings){
    if(!coopSession||settings.mode==scale::voice::Mode::Muted||!coopSession->enableVoice(key))return false;
    coopVoice=std::make_unique<scale::voice::Devices>();coopVoice->settings=settings;
    message("Encrypted co-op voice enabled | explicit mic mode");
    return true; // No SDL microphone or playback device opened until active play.
}
void Game::voiceFrame(bool active,bool held){
    if(!coopVoice||!coopSession)return;
    using namespace scale::voice;
    auto& audio=*coopVoice;
    if(!active||!coopSession->ready()||!coopSession->voiceEnabled()||audio.settings.mode==Mode::Muted){
        if(coopVoiceFocused)audio.stop();
        coopVoiceFocused=false;coopVoiceArmed=false;coopVoiceOutputAt=0;coopSession->discardVoice();return;
    }
    if(!coopVoiceFocused){coopVoiceFocused=true;coopVoiceArmed=!held;}
    if(!held)coopVoiceArmed=true;
    const bool capture=audio.settings.mode==Mode::OpenMic||
        (audio.settings.mode==Mode::PushToTalk&&held&&coopVoiceArmed);
    if(audio.capture(capture)){
        for(unsigned i=0;i<3;++i){
            auto pcm=audio.read();if(!pcm)break;
            coopSession->submitVoice(*pcm,coopClock);wipePcm(*pcm);
        }
    }
    while(auto frame=coopSession->takeVoice()){if(frame->slot<4&&frame->route==0)
        audio.jitter[frame->slot].push(*frame,coopClock);wipePcm(frame->pcm);}
    if(!audio.output())return;
    if(!coopVoiceOutputAt)coopVoiceOutputAt=coopClock;
    const auto own=coopSession->localSlot();
    const Vec listener=camera();
    for(unsigned block=0;block<3&&audio.queuedBlocks()<2;++block){
        Stereo mixed{};
        const auto at=std::max(coopClock,coopVoiceOutputAt);
        for(uint8_t slot=0;slot<4;++slot){
            if(slot==own)continue;
            auto actor=coopSession->visual(slot,coopClock);
            if(!actor){audio.jitter[slot].reset();audio.mixers[slot]={};continue;}
            auto frame=audio.jitter[slot].pull(at);if(!frame)continue;
            const Vec source=lifeEye(actor->feet,actor->height),offset=source-listener;
            const double range=length(offset);
            bool blocked=false,cavity=false;
            const double maxRange=radius(actor->height);
            if(range<maxRange){
                const int tier=std::clamp(precision,0,4);
                if(range>1e-5){
                    const auto hit=world.ray(listener,offset/range,tier,range);
                    blocked=hit&&hit->distance<range-std::max(.0005,actor->height*.008);
                }
                const auto ceiling=world.ray(listener,{0,1,0},tier,std::max(.006,body()*.9));
                cavity=bool(ceiling);
            }
            auto ac=spatial(source,listener,yaw,actor->height,world.waterAt(source)||world.waterAt(listener),blocked,cavity,audio.settings.pitch);
            audio.mixers[slot].mix(*frame,mixed,ac);++audio.mixedBlocks;wipePcm(*frame);
        }
        if(!audio.write(mixed))break;
        coopVoiceOutputAt=at+20;
    }
}
void Game::coopTick(double dt){
    goalZoom=std::min(goalZoom,5.); // 1.46 mm is the supported co-op minimum.
    coopClock+=uint64_t(std::max(1.,std::min(100.,dt*1000.)));
    if(coopSession->hosting()&&world.seed){
        const auto stamp=worldStamp(world,devices);
        if(coopWorldRevision!=stamp&&coopSession->publishWorld(sharedWorld(world,devices)))coopWorldRevision=stamp;
    }
    coopSession->tick(coopClock,coopAvatar(),coopScene());
    if(coopGuest()){
        if(auto w=coopSession->takeWorld()){
            const bool append=coopReplicaSeed==w->seed&&coopReplicaEdits.size()<=w->edits.size()&&
                std::equal(coopReplicaEdits.begin(),coopReplicaEdits.end(),w->edits.begin(),equalEdit);
            const std::size_t begin=append?coopReplicaEdits.size():0;
            if(!append){
                clearFractal();world.resetReplica(w->seed);
                chunks.clear();detail={};trailCache.clear();coopReplicaSeed=w->seed;
            }
            for(std::size_t i=begin;i<w->edits.size();++i)world.restoreEdit(w->edits[i]);
            coopReplicaEdits=std::move(w->edits);
            // The guest never shares the host's save file. Apply validated
            // furniture, roofs, doors and devices to the in-memory replica.
            devices.clear();
            for(const auto& d:w->devices){
                Device local{d.id,d.closed,d.normal,d.material};
                local.doorPart=d.doorPart;local.quarterTurn=d.quarterTurn;
                devices.emplace(d.cell,local);
            }
            refreshGrid();
            if(!coopReadyOnce){coopReadyOnce=true;message("Connected | host world synchronized");}
        }
        if(coopSession->ready()){
            const auto& s=coopSession->scene();
            solarClock=s.solarClock;night=solarcycle::at(solarClock).night;
            scoutSub.position=s.scoutPresent?std::optional<Vec>(s.scout):std::nullopt;
            scoutSub.yaw=s.scoutYaw;scoutSub.piloting=false;
            witness.active=s.witnessPresent;witness.feet=s.witness;witness.heading=s.witnessYaw;witness.scale=s.witnessScale;
            witness.level=witness.family=-1;witness.crouched=s.witnessCrouched;witness.climbing=s.witnessClimbing;
            witness.observed=s.witnessObserved;witness.step=s.witnessStep;
            if(s.northPresent){
                northFeet=s.north;northHeading=s.northYaw;
                Cell home=floorCell(s.northHome);
                if(devices.contains(home)&&devices.at(home).id==North)northHome=home;
            }else northHome.reset();
            if(witness.active)updateWitnessRig(0);
        }
    }
    if(coopSession->ready()){
        bool distress=false;
        for(unsigned i=0;i<4;++i)if(coopSession->roster()[i]&&coopSession->scene().life[i].downed)distress=true;
        if(distress&&coopClock-coopSOSAt>=2500){pulseFeedbackSound(7);coopSOSAt=coopClock;}
        if(coopDowned()){miningStroke.cancel();smoothInput={};scoutSub.leave();armed=false;health=0;}
        else if(health==0)health=100;
    }
    if(auto a=coopSession->takeCorrection()){
        if(coopGuest()||coopSession->hosting()){
            const double discrepancy=length(feet-a->feet);
            if(coopDowned()||!coopReadyOnce||discrepancy>.15*std::max(.01,a->height/PlayerHeight)||a->posture==Posture::Perched||a->posture==Posture::Navigator){
                feet=a->feet;vertical.reset();smoothInput={};
            }
            // Scale may still be predicted by our own wheel; host is source of
            // truth when carried or when the host rejects an impossible pose.
            if(a->posture==Posture::Perched||a->posture==Posture::Navigator){
                zoom=goalZoom=std::clamp(-std::log(a->height/PlayerHeight)/std::log(4.),0.,double(FineDepth));
                precision=int(std::round(zoom));
            }
        }
    }
}
bool Game::coopDowned() const{
    if(!coopSession||!coopSession->ready())return false;
    const auto slot=coopSession->localSlot();
    return slot<4&&coopSession->scene().life[slot].downed;
}
bool Game::coopBuildTeamSite(Cell origin){
    if(!coopSession||!coopSession->hosting()||coopSession->scene().team.present||origin.y<2||origin.y>=94)return false;
    const std::array<Cell,3> cells={origin,origin+Cell{0,1,0},origin+Cell{0,0,2}};
    for(const auto& cell:cells){
        const Vec low=cell.v();const Box cube{low,low+Vec{1,1,1}};
        if(world.overlaps(cube)||devices.contains(cell)||!validEdit({0,cell,Stone}))return false;
        for(const auto& avatar:coopSession->roster())if(avatar&&World::playerBox(avatar->feet,avatar->height/PlayerHeight).intersects(cube))return false;
    }
    if(!world.sample(0,origin+Cell{0,-1,0}).solid()||!world.sample(0,origin+Cell{0,-1,2}).solid())return false;
    if(!coopSession->installTeamSite(origin))return false;
    for(const auto& cell:cells)world.apply({0,cell,Stone,{},true});
    // 6.25 cm physical keyhole, open all the way through the stone bulkhead.
    // The 2.34 cm and 1.46 mm bodies fit; the full-size player cannot.
    const int n=subdivisions(2);
    for(int x=0;x<n;++x)world.apply({2,{origin.x*n+x,origin.y*n,origin.z*n+n/2},Air});
    notePlayerTerrainEdit(origin.v());return true;
}
bool Game::coopPlaceTeamSite(){
    if(!coopSession||!coopSession->hosting()||coopDowned()||body()<.94||level>=0)return false;
    if(coopSession->scene().team.present){message("Team gate already installed | E to cooperate");return true;}
    const Vec forward=unit(Vec{std::sin(yaw),0,-std::cos(yaw)});
    for(double distance:{3.,4.,5.}){
        Cell c=floorCell(feet+forward*distance);
        for(int rise:{0,1,-1,2})if(coopBuildTeamSite(c+Cell{0,rise,0})){
            message("Team gate: micro latch / macro rubble and beacon | E");return true;
        }
    }
    message("Find open ground with solid support to install team gate");return true;
}
bool Game::coopTeamAction(){
    if(!coopSession||!coopSession->ready())return false;
    if(coopDowned()){message("SOS active | teammate must revive you");return true;}
    const auto slot=coopSession->localSlot();if(slot>=4||!coopSession->roster()[slot])return false;
    const auto& own=*coopSession->roster()[slot];const auto eye=lifeEye(own.feet,own.height);const auto& scene=coopSession->scene();
    for(const auto& peer:coopSession->roster())if(peer&&peer->slot!=slot&&scene.life[peer->slot].downed&&
        length(eye-lifeEye(peer->feet,peer->height))<=rescueRange(own.height,peer->height)){
        const bool sent=coopSession->requestTeam(TeamAction::Revive,peer->slot,coopClock);
        message(sent?"Revive request / hold near teammate":"Revive blocked by distance or terrain");return true;
    }
    const auto& site=scene.team;if(!site.present)return false;
    if(own.height<=PlayerHeight/64.&&!site.open&&length(eye-site.latch())<=.10){
        coopSession->requestTeam(TeamAction::Latch,0,coopClock);message("Micro latch interaction requested");return true;
    }
    if(own.height>=1.4){
        if(!site.cleared&&length(eye-(site.rubble()+Vec{-.51,0,0}))<=1.65){
            coopSession->requestTeam(TeamAction::Leverage,0,coopClock);message("Macro leverage requested");return true;
        }
        if(!site.beacon&&length(eye-site.beaconPoint())<=1.65){
            coopSession->requestTeam(TeamAction::Beacon,0,coopClock);message("Resonance beacon requested");return true;
        }
    }
    return false;
}
bool Game::coopGuestEdit(bool build){
    if(!coopGuest()||!coopSession->ready()||coopDowned()||level>=0||armed)return false;
    focus();if(!target||deviceTarget||gateTarget)return false;
    Edit e{target->level,build?target->previous:target->cell,build?coopSelectedMaterial():Air,{},build&&constructionActive()};
    if(!coopSession->requestEdit(e,coopClock)){message("Co-op edit unavailable");return false;}
    message("Requested host terrain edit");return true;
}
bool Game::coopAction(){
    if(!coopSession||!coopSession->ready())return false;
    if(coopTeamAction())return true;
    const auto slot=coopSession->localSlot();
    const auto& roster=coopSession->roster();
    if(slot>=4||!roster[slot])return false;
    const auto& own=*roster[slot];
    if(own.posture==Posture::Perched||own.posture==Posture::Navigator){
        coopSession->request(own.posture==Posture::Perched?CrewAction::Dismount:CrewAction::LeaveCrew,coopClock);
        message("Requested safe dismount");return true;
    }
    for(const auto& remote:roster){
        if(!remote||remote->slot==slot||length(remote->feet-own.feet)>2.)continue;
        if((own.height>=1.4&&remote->height<=PlayerHeight/64.)||(own.height<=PlayerHeight/64.&&remote->height>=1.4)){
            coopSession->request(CrewAction::Perch,coopClock);
            message(own.height<=PlayerHeight/64.?"Shoulder perch consent toggled":"Shoulder perch request | micro teammate must consent");return true;
        }
    }
    if(coopChestAction(false))return true;
    if(coopGuest()&&coopSession->scene().scoutPresent&&length(feet-coopSession->scene().scout)<3.2){
        coopSession->request(CrewAction::Navigate,coopClock);message("Requested Scout navigator seat");return true;
    }
    return false;
}
bool Game::coopChestAction(bool deposit){
    if(!coopSession||!coopSession->ready()||coopDowned()||!coopSession->scene().chestPresent||
       length(feet-coopSession->scene().chest)>=2.)return false;
    if(coopSession->requestChest(uint8_t(coopSelectedMaterial()),deposit,coopClock))
        message(deposit?"Shared chest deposit requested":"Shared chest withdrawal requested");
    else message("Shared chest transfer unavailable");
    return true;
}
void Game::drawCoop(){
    if(!coopSession||!coopSession->ready())return;
    if(!coopAvatarMeshes[0].vertices){
        for(unsigned pose=0;pose<3;++pose){
            Geometry g;
            const double h=pose==1?.91:1.5;
            const Color suit{.31f,.39f,.43f},joint{.19f,.24f,.27f},visor{.12f,.65f,.68f};
            const double hip=h*.43,shoulder=h*.73,head=h*.90;
            for(double x:{-.105,.105}){
                g.tube({x,.12,.012},{x+(x>0?.017:-.017),hip*.51,0},.062,SuitWeaveTexture,suit,16);
                g.stone({x,hip*.51,-.018},.068,SuitArmorTexture,joint,8,16);
                g.tube({x,hip*.51,0},{x,hip,0},.083,SuitWeaveTexture,suit,16);
                g.stone({x,.11,-.045},.071,SuitRubberTexture,joint,8,16);
                g.box({x-.068,0,-.13},{x+.068,.095,.075},SuitRubberTexture,joint);
                g.box({x-.055,.13,-.084},{x+.055,hip*.48,-.044},SuitArmorTexture,suit);
            }
            g.tube({0,hip-.035,.015},{0,shoulder+.015,.015},.174,SuitWeaveTexture,suit,18);
            g.stone({0,hip+.06,.012},.15,SuitWeaveTexture,suit,8,18);
            g.box({-.155,hip+.13,-.11},{.155,shoulder+.015,-.065},SuitArmorTexture,suit);
            g.box({-.09,shoulder-.10,-.122},{.09,shoulder-.055,-.11},SuitLightTexture,visor);
            for(double side:{-1.,1.}){
                g.stone({side*.175,shoulder,0},.086,SuitArmorTexture,suit,8,18);
                g.tube({side*.185,shoulder,0},{side*.238,hip+.17,-.018},.05,SuitWeaveTexture,suit,16);
                g.stone({side*.238,hip+.17,-.018},.051,SuitRubberTexture,joint,7,12);
                g.tube({side*.238,hip+.17,-.02},{side*.257,hip+.055,-.045},.048,SuitArmorTexture,suit,16);
                g.stone({side*.257,hip+.045,-.045},.049,SuitRubberTexture,joint,8,14);
            }
            g.tube({0,shoulder+.025,0},{0,head-.08,0},.072,SuitRubberTexture,joint,16);
            g.stone({0,head,0},.135,SuitArmorTexture,suit,13,24);
            g.stone({0,head+.012,-.063},.105,RifleLensTexture,visor,12,24);
            g.box({-.16,hip+.14,.12},{.16,shoulder+.015,.205},SuitArmorTexture,joint);
            for(double side:{-1.,1.}){
                g.tube({side*.112,hip+.13,.199},{side*.112,shoulder+.005,.199},.035,SuitWeaveTexture,suit,12);
                g.box({side*.09-.018,shoulder-.012,.214},{side*.09+.018,shoulder+.025,.23},SuitLightTexture,visor);
            }
            g.tube({-.16,shoulder+.015,.19},{.16,shoulder+.015,.19},.021,SuitArmorTexture,suit,12);
            coopAvatarMeshes[pose].upload(g);
        }
        Geometry beam;
        beam.tube({0,0,0},{0,0,-.24},.025,Stone,{.87f,.95f,.67f},12);
        coopTorchMesh.upload(beam);
        Geometry anomaly;anomaly.box({-.29,.07,-.113},{.29,.48,-.105},NorthGlowTexture,{1.f,.08f,.67f});
        coopNorthAnomaly.upload(anomaly);
        Geometry chest;chest.box({-.32,0,-.23},{.32,.36,.23},Timber,{.4f,.29f,.18f});
        chest.box({-.34,.34,-.25},{.34,.48,.25},Stone,{.27f,.36f,.37f});
        for(double x:{-.2,.2})chest.box({x-.025,.05,-.25},{x+.025,.48,.25},Stone,{.3f,.4f,.43f});
        chest.box({-.045,.23,-.265},{.045,.32,-.23},Stone,{.28f,.95f,.69f});coopChestMesh.upload(chest);
        Geometry tool;tool.tube({0,0,0},{0,.31,0},.022,Timber,{.55f,.34f,.2f},8);
        tool.box({-.12,.27,-.025},{.12,.32,.025},Stone,{.5f,.57f,.58f});coopToolMesh.upload(tool);
        Geometry rifleProxy;rifleProxy.box({-.04,-.025,-.38},{.04,.08,.13},Stone,{.21f,.27f,.29f});
        rifleProxy.tube({0,.045,-.38},{0,.045,-.61},.027,Stone,{.34f,.39f,.41f},10);
        rifleProxy.box({-.03,-.11,-.12},{.03,0,-.065},Stone,{.18f,.25f,.28f});coopRifleMesh.upload(rifleProxy);
        Geometry latch;latch.box({-.012,-.016,-.018},{.012,.016,.018},BrassTexture,{.74f,.48f,.19f});
        latch.tube({0,0,0},{.017,.014,0},.004,GateRuneTexture,{.25f,.85f,.55f},8);coopLatchMesh.upload(latch);
        Geometry beacon;beacon.stone({0,0,0},.026,GateEnergyTexture,{.6f,.96f,.82f},12,20);coopBeaconMesh.upload(beacon);
        Geometry sos;sos.tube({0,0,0},{0,.18,0},.025,NorthGlowTexture,{1,.25f,.18f},12);coopSOSMesh.upload(sos);
    }
    const auto& scene=coopSession->scene();
    if(scene.chestPresent)renderer.draw(coopChestMesh,scene.chest);
    if(scene.northPresent&&scene.northAnomaly)
        renderer.draw(coopNorthAnomaly,scene.northHome+Vec{.5,1.02,.5},1,0,nullptr,.9f);
    if(scene.team.present){
        if(!scene.team.open)renderer.draw(coopLatchMesh,scene.team.latch());
        if(scene.team.beacon)renderer.draw(coopBeaconMesh,scene.team.beaconLight(),1,0,nullptr,1.f);
    }
    if(coopProofHideActors)return;
    for(uint8_t slot=0;slot<4;++slot){
        if(slot==coopSession->localSlot())continue;
        auto a=coopSession->visual(slot,coopClock);if(!a)continue;
        const double s=a->height/PlayerHeight;
        const unsigned pose=scene.life[slot].downed?1:a->posture==Posture::Crouch?1:a->posture==Posture::Swim?2:0;
        renderer.draw(coopAvatarMeshes[pose],a->feet,s,-a->yaw,nullptr,0,0,0,false,a->posture==Posture::Swim?-.9:0.);
        if(scene.life[slot].downed){renderer.draw(coopSOSMesh,a->feet+Vec{0,a->height*.8,0},s,0,nullptr,1.f);continue;}
        if(a->tool)renderer.draw(a->tool==PulseRifle?coopRifleMesh:coopToolMesh,
            a->feet+Vec{std::cos(a->yaw)*.26*s,.67*s,std::sin(a->yaw)*.26*s},s,-a->yaw);
        if(a->torch)renderer.draw(coopTorchMesh,a->feet+Vec{0,1.33*s,0},s,-a->yaw,nullptr,.6f,0,0,false,a->pitch);
    }
}

void Game::verifyCoopRender(const std::filesystem::path& data,const std::filesystem::path& prefix){
    readOnly();level=family=-1;zoom=goalZoom=0;precision=0;
    witness.active=armed=flashlight=crouched=flying=false;swimming.reset();
    if(!world.seed)throw std::runtime_error("Co-op capture requires seeded surface");
    std::optional<fractal::Anchor> anchor;
    for(int ring=0;ring<=5&&!anchor;++ring)for(int z=-ring;z<=ring&&!anchor;++z)for(int x=-ring;x<=ring&&!anchor;++x){
        if(std::max(std::abs(x),std::abs(z))!=ring)continue;
        world.require(x,z);
        for(const auto& p:shorestory::places(world,x,z,*world.seed)){
            if(p.kind!=shorestory::Kind::Boulder)continue;
            auto a=fractal::Anchor{fractal::Kind::Coast,p.base,p.key};
            if(!admitFractal(a))continue;
            Vec base=a.base+Vec{0,.006,.335};
            double top=shorestory::roofAt(world,base);
            for(double dx:{-.24,0.,.24})for(double dz:{-.24,0.,.24})top=std::max(top,shorestory::roofAt(world,base+Vec{dx,0,dz}));
            base.y=top+.005;
            if(!std::isfinite(top)||world.overlaps(base,1.)||world.waterAt(base))continue;
            anchor=a;feet=base;break;
        }
    }
    if(!anchor)throw std::runtime_error("No natural boulder co-op host found");
    const Vec hostFeet=feet;
    yaw=0;pitch=-.2;solarClock=solarcycle::CycleSeconds*.44;night=false;
    world.stream(floorCell(feet),2);renderer.graphics().preset(3);
    if(!startCoopHost({0x7f000001,0},87654321,false))throw std::runtime_error("Co-op host proof failed to bind");
    // Exercise the production guest Game integration and a real in-memory
    // World, rather than merely proving the intermediate wire message.
    auto guestGame=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
    if(!guestGame->startCoopGuest({*coopSession->local(),87654321},4321))
        throw std::runtime_error("Co-op guest proof failed to join");
    auto tickGames=[&](unsigned count){
        for(unsigned i=0;i<count;++i){
            coopTick(.01);guestGame->coopTick(.01);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    tickGames(85);
    if(!guestGame->coopSession->ready()||guestGame->world.seed!=world.seed)
        throw std::runtime_error("Actual guest Game replica failed to receive host seed");
    const Cell fixture=floorCell((hostFeet+Vec{8,2,8})*subdivisions(3));
    const Edit roof{3,fixture,Stone,SoilHeights{0,128,192,256},true};
    if(world.apply(roof)==0)throw std::runtime_error("Co-op proof fixture roof edit unavailable");
    const Cell fixtureDevice=floorCell(hostFeet+Vec{8,1,8});
    devices.insert_or_assign(fixtureDevice,Device{RoofTile,true,{0,1,0}});
    tickGames(85);
    if(guestGame->world.edits().size()!=world.edits().size()||
       !std::equal(guestGame->world.edits().begin(),guestGame->world.edits().end(),world.edits().begin(),equalEdit)||
       !guestGame->devices.contains(fixtureDevice)||guestGame->devices.at(fixtureDevice).id!=RoofTile)
        throw std::runtime_error("Actual guest world roof/device replica differs from host");
    std::cout<<"PASS native co-op guest Game: host seed, shaped roof edit and mounted roof device replicated without save writes\n";
    // Explicit dummy-only audio path through the production Game objects.
    // No microphone, audio file, or external peer is used.
    SDL_SetHint("SDL_AUDIODRIVER","dummy");
    if(SDL_InitSubSystem(0x10)!=0||!SDL_GetCurrentAudioDriver()||std::string_view(SDL_GetCurrentAudioDriver())!="dummy")
        throw std::runtime_error("Co-op native voice proof requires SDL dummy audio; no capture attempted");
    scale::voice::Key fixtureKey{};fixtureKey[0]=89;fixtureKey[31]=41;
    scale::voice::Settings listen{};listen.mode=scale::voice::Mode::Listen;
    if(!enableCoopVoice(fixtureKey,listen)||!guestGame->enableCoopVoice(fixtureKey,listen))
        throw std::runtime_error("Co-op native voice opt-in failed");
    scale::voice::wipeKey(fixtureKey);
    scale::voice::Pcm fixturePcm{};fixturePcm.fill(900); // numeric dummy input only
    for(unsigned i=0;i<12;++i){
        if(!coopSession->submitVoice(fixturePcm,coopClock))throw std::runtime_error("Co-op native encrypted voice send failed");
        tickGames(2);guestGame->voiceFrame(true,false);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    scale::voice::wipePcm(fixturePcm);
    if(!guestGame->coopVoice->playing()||guestGame->coopVoice->recording()||guestGame->coopVoice->mixedBlocks==0)
        throw std::runtime_error("Native guest did not consume encrypted voice through spatial mixer");
    guestGame->voiceFrame(false,false);
    if(guestGame->coopVoice->playing()||guestGame->coopVoice->recording())
        throw std::runtime_error("Native guest focus-loss audio did not close");
    guestGame->coopVoice.reset();coopVoice.reset();guestGame->coopSession->disableVoice();coopSession->disableVoice();
    SDL_QuitSubSystem(0x10);
    message("Co-op host ready | E for crew");
    std::cout<<"PASS native encrypted co-op voice: production guest, dummy-only listening, spatial frames and focus-loss close\n";
    auto guest=std::move(guestGame->coopSession);
    Avatar small=*coopSession->roster()[1];guestGame.reset();
    const auto pump=[&](unsigned count,bool acceptFeet=true){
        for(unsigned i=0;i<count;++i){
            coopTick(.01);guest->tick(coopClock,small);
            if(auto w=guest->takeWorld()){if(w->seed!=*world.seed)throw std::runtime_error("Co-op proof seed mismatch");}
            if(auto correction=guest->takeCorrection();correction&&acceptFeet)small=*correction;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    pump(80);
    if(!guest->ready()||!coopSession->roster()[1])throw std::runtime_error("Co-op proof snapshot not admitted");
    small.height=PlayerHeight/64.;small.torch=true;
    pump(60,false);
    if(coopSession->roster()[1]->height!=PlayerHeight/64.)throw std::runtime_error("Co-op proof exact micro scale rejected");
    const auto aimAt=[&](Vec point){const Vec d=point-camera();yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));};
    auto shot=[&](const char* label){
        for(unsigned i=0;i<12;++i)draw(480,270);
        draw(1280,720);renderer.settle();capture(prefix.string()+"-"+label+".ppm");
    };
    const auto micro=*coopSession->roster()[1];
    crouched=true;aimAt(micro.feet+Vec{.055,micro.height*.5,0});
    // Matched camera, chest, roster and lighting; only avatar mesh submission
    // is disabled in the control. Do not count a chest/HUD change as a peer.
    coopProofHideActors=true;shot("coop-macro-control");coopProofHideActors=false;
    shot("coop-macro-micro");
    // Real micro guest looking up at the actual macro host from the ground.
    auto authority=std::move(coopSession);coopSession=std::move(guest);
    feet=small.feet;zoom=goalZoom=3.;precision=3;crouched=false;refreshFractal();
    aimAt(hostFeet+Vec{0,.78,0});shot("coop-micro-giant");
    guest=std::move(coopSession);coopSession=std::move(authority);
    feet=hostFeet;zoom=goalZoom=0;precision=0;clearFractal();crouched=false;yaw=0;pitch=0;
    if(!guest->request(CrewAction::Perch,coopClock))throw std::runtime_error("Co-op perch consent failed");
    pump(30,false);
    if(!coopSession->roster()[1]->consent||!coopSession->request(CrewAction::Perch,coopClock))
        throw std::runtime_error("Co-op perch host admission failed");
    pump(30);
    if(small.posture!=Posture::Perched||small.carrier!=0)throw std::runtime_error("Co-op perch pose not replicated");
    authority=std::move(coopSession);coopSession=std::move(guest);
    feet=small.feet;zoom=goalZoom=3.;precision=3;refreshFractal();
    aimAt(hostFeet+Vec{0,1.28,0});shot("coop-shoulder-giant");
    guest=std::move(coopSession);coopSession=std::move(authority);
    feet=hostFeet;zoom=goalZoom=0;precision=0;clearFractal();
    // Third real loopback participant frames both carrier and rider together.
    auto observer=std::make_unique<Session>();
    if(!observer->join({0x7f000001,0},{*coopSession->local(),87654321},4322,coopClock))
        throw std::runtime_error("Co-op overview peer join failed");
    Avatar observerPose=coopAvatar();
    for(unsigned i=0;i<80;++i){
        pump(1);observer->tick(coopClock,observerPose);
        if(auto c=observer->takeCorrection())observerPose=*c;
    }
    if(!observer->ready()||!observer->roster()[0]||!observer->roster()[1]||
       observer->roster()[1]->posture!=Posture::Perched)throw std::runtime_error("Co-op overview roster failed");
    authority=std::move(coopSession);coopSession=std::move(observer);
    // Put the overview camera outside the carrier's body even if every
    // natural standing point around the boulder is underwater or obstructed.
    // It is a framed observer view, not a fabricated or resized avatar.
    bool framed=false;
    const Vec target=hostFeet+Vec{.13,.85,0};
    for(double distance:{2.3,2.8,3.5}){
        if(framed)break;
        for(Vec dir:{Vec{0,0,-1},Vec{1,0,-1},Vec{-1,0,-1},Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1}}){
            Vec p=hostFeet+unit(dir)*distance+Vec{0,.18,0};
            for(double rise:{0.,.5,1.0}){
                Vec at=p+Vec{0,rise,0};Vec eye=at+Vec{0,EyeHeight,0};
                if(world.overlaps(at,1.)||world.waterAt(eye))continue;
                const Vec ray=target-eye;const double range=length(ray);
                auto hit=world.ray(eye,unit(ray),0,range);
                if(hit&&hit->distance<range-.12)continue;
                feet=at;framed=true;break;
            }
            if(framed)break;
        }
    }
    if(!framed)throw std::runtime_error("No clear third-peer overview camera");
    aimAt(target);shot("coop-shoulder-pair");
    observer=std::move(coopSession);coopSession=std::move(authority);observer->close();
    feet=hostFeet;
    if(!guest->request(CrewAction::Dismount,coopClock))throw std::runtime_error("Co-op dismount request failed");
    pump(40);
    if(small.posture!=Posture::Stand)throw std::runtime_error("Co-op safe dismount failed");
    auto actual=*coopSession->roster()[1];crouched=true;aimAt(actual.feet+Vec{.055,actual.height*.5,0});shot("coop-dismounted");
    // After the six existing matched captures, verify an actual authored
    // cooperative bulkhead and narrow passage in the disposable proof world.
    const Cell site{20,61,20};
    for(int x=18;x<=22;++x)for(int z=19;z<=24;++z)
        world.apply({0,{x,60,z},Stone,{},true});
    feet={18.5,61.001,20.5};crouched=false;yaw=0;pitch=0;zoom=goalZoom=0;precision=0;
    pump(10,false);
    if(!coopBuildTeamSite(site))throw std::runtime_error("Native team gate could not be installed");
    const Vec passage{20.5,61.001,20.53125};
    if(!world.overlaps(passage,1.)||world.overlaps(passage,1./64.))
        throw std::runtime_error("Physical keyhole failed macro obstruction or micro clearance");
    feet={19.3,61.001,20.5};pump(5,false);
    if(coopSession->requestTeam(TeamAction::Latch,0,coopClock))
        throw std::runtime_error("Macro player illegally latched gate");
    if(!coopSession->requestTeam(TeamAction::Beacon,0,coopClock))
        throw std::runtime_error("Native macro beacon activation failed");
    feet={19.2,61.001,22.5};pump(5,false);
    if(!coopSession->requestTeam(TeamAction::Leverage,0,coopClock)||world.sample(0,site+Cell{0,0,2}).solid())
        throw std::runtime_error("Native macro leverage did not remove rubble");
    zoom=goalZoom=3;precision=3;
    feet={21.040,61.015,20.53125};pump(5,false);
    if(!coopSession->requestTeam(TeamAction::Latch,0,coopClock)||world.overlaps(passage,1.))
        throw std::runtime_error("Native micro latch failed to open macro route");
    pump(35,false);
    if(!guest->scene().team.open||!guest->scene().team.cleared||!guest->scene().team.beacon)
        throw std::runtime_error("Native team site did not replicate");
    std::cout<<"PASS native asymmetric gate: physical vent clearance, macro beacon, rubble removal, micro latch and shared state\n";
    coopSession->close();guest->close();coopSession.reset();
    std::cout<<"PASS native co-op boulder: actual loopback guest, exact 2.34375 cm, consented shoulder, safe dismount; matched control and five live frames\n";
}
