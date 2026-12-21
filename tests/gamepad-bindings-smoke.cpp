#include "../src/gamepad-bindings.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

int main(){
    using gamepad::Bindings;
    namespace fs=std::filesystem;
    Bindings defaults;
    assert(defaults.physical(0)==0); // A / Cross
    assert(defaults.physical(15)==104 && defaults.physical(16)==105);
    assert(defaults.physical(6)==6 && defaults.physical(17)==20);
    assert(gamepad::reserved(6) && gamepad::reserved(17));
    assert(!gamepad::validPhysical(5)); // Guide / PS
    assert(!gamepad::validPhysical(6)); // Options / Start
    assert(!gamepad::validPhysical(20)); // Touchpad gesture click
    assert(!defaults.assign(5,13)); // Options is not rebindable.
    assert(!defaults.assign(16,4)); // Physical touchpad fixed.
    assert(!defaults.assign(0,6)); // Cannot steal pause.
    assert(!defaults.assign(100,0)); // Bounds checking.
    assert(!defaults.assign(0,999)); // Invalid physical control.

    // Swapping keeps every physical button unique.
    assert(defaults.assign(0,1));
    assert(defaults.physical(0)==1);
    assert(defaults.physical(1)==0);
    assert(defaults.assign(14,105)); // Aim with RT swaps Fire to LT
    assert(defaults.physical(15)==105);
    assert(defaults.physical(16)==104);
    assert(defaults.physical(6)==6 && defaults.physical(17)==20);

    const auto path=fs::temp_directory_path()/"scale-gamepad-remapping-smoke.cfg";
    defaults.file=path;
    assert(defaults.save());
    Bindings loaded(path);
    assert(loaded.mapping==defaults.mapping);
    {
        std::ifstream saved(path);
        std::string version;saved>>version;
        assert(version=="SCALE-GAMEPAD-1");
    }
    // A future or damaged file with extra data isn't a v1 mapping.
    for(const auto* tail:{" next-field","suffix"}){
        std::ofstream invalid(path);
        invalid<<"SCALE-GAMEPAD-1\n";
        for(std::size_t i=0;i<gamepad::actions.size();++i){
            if(i)invalid<<' ';
            invalid<<defaults.mapping[gamepad::actions[i].role];
        }
        invalid<<tail<<'\n';
        invalid.close();
        Bindings rejected(path);
        assert(rejected.physical(0)==0 && rejected.physical(15)==104);
    }
    // Bad input must not partially replace safe defaults.
    {
        std::ofstream invalid(path);
        invalid<<"SCALE-GAMEPAD-1\n0 0 0\n";
    }
    Bindings bad(path);
    assert(bad.physical(0)==0 && bad.physical(6)==6);
    {
        std::ofstream invalid(path);
        invalid<<"SCALE-GAMEPAD-1\n";
        for(const auto& a:gamepad::actions)
            invalid<<(a.role==6?1:a.defaultCode)<<' ';
    }
    Bindings unsafe(path);
    assert(unsafe.physical(6)==6);
    fs::remove(path);
}
