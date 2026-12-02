// W8 independent reproduction of saved World edit replay before settlement generation.
// Uses production World::saveChunks, World::restoreEdit and Territories::installVillageSlice.
// Generated base fixture; not a full campaign file/parser or native gameplay save.
#include "../src/settlement.hpp"
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static constexpr unsigned long long seed=62108432;
static constexpr int village=1;
using settlement::Territories;
static const Vec focus=Territories::NoFocus;
static const Cell start=floorCell(Territories::origin(village,seed,focus)*subdivisions(FineDepth));
static const Cell wall=start+Cell{0,1,0};
static World empty(){return World([](Cell){return int(Air);});}
static void installWall(World& w){
    // Resume the real incremental builder at the authored wall's material phase.
    // No synthetic imitation of procedural writes.
    require(Territories::villageMaterial(village,0,1,0)==Stone,"wall fixture changed");
    std::size_t cursor=std::size_t(1+4)*98+96;
    Territories::installVillageSlice(w,seed,village,focus,cursor,1);
}
static void replay(const World& saved,World& next){
    for(const auto& [chunk,edits]:saved.saveChunks())
        for(const auto& e:edits)next.restoreEdit(e);
}
int main(){
    require(parent(wall,subdivisions(FineDepth)).y>=1,"invalid wall fixture root");
    auto original=empty();installWall(original);
    require(original.sample(FineDepth,wall).id==Stone,"actual generator did not build wall");
    require(original.edits().empty(),"procedural edits entered player save");
    require(original.apply({FineDepth,wall,Air})<0,"player removal not applied");
    require(!original.saveChunks().empty(),"player removal absent from saved edits");
    auto restored=empty();replay(original,restored);
    require(restored.sample(FineDepth,wall).id==Air,"restore changed empty material before regeneration");
    bool airRetained=false;
    for(const auto& [chunk,entries]:restored.saveChunks())for(const auto& e:entries)
        airRetained|=e.level==FineDepth && e.position==wall && e.id==Air;
    installWall(restored);
    const bool airSurvives=restored.sample(FineDepth,wall).id==Air;
    std::cout<<"W8_SAVE_WITNESS explicit_air_record_after_replay="<<airRetained
             <<" air_survives_regeneration="<<airSurvives<<"\n";

    auto built=empty();
    require(built.apply({FineDepth,wall,Timber,{},true})>0,"player timber not placed");
    auto restoredBuilt=empty();replay(built,restoredBuilt);
    require(restoredBuilt.sample(FineDepth,wall).id==Timber,"timber replay failed before generation");
    installWall(restoredBuilt);
    const bool timberSurvives=restoredBuilt.sample(FineDepth,wall).id==Timber;
    std::cout<<"W8_SAVE_WITNESS same_tier_timber_survives="<<timberSurvives<<"\n";

    auto mixed=empty();
    const Cell coarse=parent(wall);
    require(mixed.apply({FineDepth-1,coarse,Quartz,{},true})>0,"coarse player placement failed");
    auto restoredMixed=empty();replay(mixed,restoredMixed);
    require(restoredMixed.sample(FineDepth,wall).id==Quartz,"mixed scale replay failed before generation");
    installWall(restoredMixed);
    const bool ancestorSurvives=restoredMixed.sample(FineDepth,wall).id==Quartz;
    std::cout<<"W8_SAVE_WITNESS coarse_player_edit_survives_fine_generation="<<ancestorSurvives<<"\n";
    // Unrelated neighboring procedural cells must still be writable.
    auto control=empty();installWall(control);
    require(control.sample(FineDepth,wall).id==Stone,"unmodified control failed");
    const bool preserved=airRetained&&airSurvives&&timberSurvives&&ancestorSurvives;
    std::cout<<"W8_SAVE_WITNESS control_generated=1 preserved_all="<<preserved<<"\n";
    return preserved?0:2;
}
