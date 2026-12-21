#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace gamepad {
// The role IDs deliberately match Controller::Button. The unused SDL GUIDE
// slot (5) is not an action and never enters the mapping table.
struct BindingAction { int role; std::string_view label; int defaultCode; };
inline constexpr std::array<BindingAction,17> actions{{
    {0,"Jump / confirm",0},{1,"Interact / back",1},
    {2,"Reload / context",2},{3,"Equip / holster",3},
    {4,"Inventory / wheel hold",4},{6,"Pause / safe cancel",6},
    {7,"Sprint",7},{8,"Crouch",8},
    {9,"Grow",9},{10,"Shrink",10},
    {11,"Map / menu up",11},{12,"Flashlight / menu down",12},
    {13,"Previous material / left",13},{14,"Next material / right",14},
    {15,"Aim / place (trigger)",104},{16,"Fire / mine (trigger)",105},
    {17,"Touchpad click (DualSense)",20}
}};
inline constexpr int TriggerLeft=104,TriggerRight=105;
inline bool reserved(int role){return role==6 || role==17;}
inline bool validPhysical(int code){
    // SDL2: 0..14 are face/shoulder/stick/D-pad buttons. 5 is Guide,
    // 6 is Start, and 20 is the DualSense touchpad click.
    // Guide, Start and the physical touchpad button stay reserved.
    return (code>=0 && code<=14 && code!=5 && code!=6) ||
           code==TriggerLeft || code==TriggerRight;
}
inline std::string physicalName(int code){
    constexpr std::array<std::string_view,15> names{
        "A / Cross","B / Circle","X / Square","Y / Triangle",
        "View / Create","Guide (reserved)","Menu / Options",
        "Left stick click","Right stick click","Left bumper / L1",
        "Right bumper / R1","D-pad up","D-pad down","D-pad left","D-pad right"
    };
    if(code>=0 && code<int(names.size()))return std::string(names[code]);
    if(code==TriggerLeft)return "LT / L2";
    if(code==TriggerRight)return "RT / R2";
    if(code==20)return "Touchpad click";
    return "Unassigned";
}

struct Bindings {
    std::array<int,18> mapping{};
    std::uint64_t revision=0; // changed mappings must not generate new press edges
    std::filesystem::path file;
    explicit Bindings(std::filesystem::path path={}):file(std::move(path)){
        reset();load();
    }
    void reset(){
        mapping.fill(-1);
        for(const auto& a:actions)mapping[a.role]=a.defaultCode;
        ++revision;
    }
    int physical(int role) const {
        return role>=0 && role<int(mapping.size())?mapping[role]:-1;
    }
    bool assign(std::size_t row,int code){
        if(row>=actions.size() || reserved(actions[row].role) || !validPhysical(code))
            return false;
        const int role=actions[row].role;
        if(mapping[role]==code)return true;
        const auto other=std::find(mapping.begin(),mapping.end(),code);
        if(other!=mapping.end()){
            const int otherRole=int(other-mapping.begin());
            if(reserved(otherRole))return false;
            *other=mapping[role]; // swap: never silently duplicate an input
        }
        mapping[role]=code;
        ++revision;
        return true;
    }
    bool save() const {
        if(file.empty())return true;
        std::error_code error;
        if(!file.parent_path().empty())
            std::filesystem::create_directories(file.parent_path(),error);
        if(error)return false;
        auto pending=file;pending+=".tmp";
        std::ofstream output(pending);
        output<<"SCALE-GAMEPAD-1\n";
        for(const auto& action:actions)output<<mapping[action.role]<<' ';
        output<<'\n';output.close();
        if(!output)return false;
        std::filesystem::rename(pending,file,error);
        return !error;
    }
    void load(){
        if(file.empty())return;
        std::ifstream input(file);
        std::string version;
        if(!(input>>version) || version!="SCALE-GAMEPAD-1")return;
        Bindings incoming;
        for(std::size_t i=0;i<actions.size();i++){
            int code=-1;
            if(!(input>>code))return;
            if(reserved(actions[i].role)){
                if(code!=actions[i].defaultCode)return; // recovery controls
            }else if(!validPhysical(code))return;
            incoming.mapping[actions[i].role]=code;
        }
        // The versioned format has exactly one binding per action. Reject
        // a trailing token (including a suffix parsed after the final number).
        input>>std::ws;
        if(input.bad() || !input.eof())return;
        for(std::size_t i=0;i<actions.size();i++)
            for(std::size_t j=i+1;j<actions.size();j++)
                if(incoming.mapping[actions[i].role]==incoming.mapping[actions[j].role])
                    return;
        mapping=incoming.mapping;
        ++revision;
    }
};
} // namespace gamepad
