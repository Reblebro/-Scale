#include "../src/controls.hpp"
#include <array>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

extern "C" const char* SDL_GetScancodeName(int){return "Key";}

int main(){
    using namespace platform;
    namespace fs=std::filesystem;
    input::Bindings modern;
    assert(modern.physical(Control)==Shift);
    assert(modern.physical(Shift)==Control);
    assert(modern.physical(T)==T && modern.physical(K)==K);
    assert(modern.logical(Shift)==Control);
    assert(modern.logical(Control)==Shift);
    assert(modern.logical(229)==Control); // Right Shift also sprints
    assert(modern.logical(RControl)==Shift); // Right Ctrl also crouches
    std::array<Uint8,512> keyboard{};
    keyboard[229]=1;
    assert(modern.down(Control,keyboard.data(),0));
    assert(!modern.down(Shift,keyboard.data(),0));
    keyboard[229]=0;keyboard[RControl]=1;
    assert(modern.down(Shift,keyboard.data(),0));
    keyboard[RControl]=0;

    // The binding list is positional, and adding the two contextual actions
    // must never reshuffle existing saved mappings.
    assert(input::actions[input::LegacyActionCount].first==T);
    assert(input::actions[input::LegacyActionCount+1].first==K);
    const auto path=fs::temp_directory_path()/"scale-keyboard-controls-smoke.cfg";
    auto old=modern.keys;
    for(std::size_t i=0;i<input::LegacyActionCount;i++)
        old[i]=input::actions[i].first; // original Ctrl sprint / Shift crouch
    std::size_t flash=0,map=0;
    for(std::size_t i=0;i<input::LegacyActionCount;i++){
        if(input::actions[i].first==F)flash=i;
        if(input::actions[i].first==M)map=i;
    }
    old[flash]=T; // User already assigned T to Flashlight.
    old[map]=K;   // User already assigned K to Map.
    {
        std::ofstream output(path);
        output<<"SCALE-CONTROLS-3\n";
        for(std::size_t i=0;i<input::LegacyActionCount;i++)output<<old[i]<<' ';
        output<<'\n';
    }
    input::Bindings migrated(path);
    assert(migrated.physical(Control)==Control); // Existing layout preserved
    assert(migrated.physical(Shift)==Shift);
    assert(migrated.physical(F)==T);
    assert(migrated.physical(M)==K);
    assert(migrated.physical(T)==66); // New wheel on free F9
    assert(migrated.physical(K)==67); // New inspection on free F10
    assert(migrated.logical(T)==F);
    assert(migrated.logical(K)==M);

    // Rebinding swaps existing assignments, rather than duplicating keys.
    assert(migrated.assign(input::LegacyActionCount,T));
    assert(migrated.physical(T)==T && migrated.physical(F)==66);
    assert(!migrated.assign(input::actions.size(),V));
    assert(!migrated.assign(input::LegacyActionCount,Escape));
    assert(!migrated.assign(input::LegacyActionCount,G));
    assert(migrated.save());
    {
        std::ifstream saved(path);
        std::string tag;saved>>tag;
        assert(tag=="SCALE-CONTROLS-4");
    }
    input::Bindings restored(path);
    assert(restored.keys==migrated.keys);
    // Malformed files never partially overwrite valid default assignments.
    {
        std::ofstream bad(path);
        bad<<"SCALE-CONTROLS-4\n4 4\n";
    }
    input::Bindings corrupted(path);
    assert(corrupted.physical(Control)==Shift);
    assert(corrupted.physical(T)==T);
    fs::remove(path);
}
