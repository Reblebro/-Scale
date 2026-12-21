#pragma once

#include "platform.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace input {
using namespace platform;
constexpr int FirstMouse=512;
constexpr int Primary=513,Sample=514,Secondary=515,WheelUp=520,WheelDown=521;
inline constexpr auto actions=std::to_array<std::pair<int,std::string_view>>({
    {W,"Move forward"}, {S,"Move back"}, {A,"Strafe left"}, {D,"Strafe right"},
    {Control,"Sprint (press to latch)"}, {Shift,"Crouch"}, {Space,"Jump / fly up"}, {Q,"Fly down"},
    {V,"Toggle flight"}, {Plus,"Shrink"}, {Minus,"Grow"}, {B,"Ascend a realm"},
    {Primary,"Mine / fire"}, {Secondary,"Interact / place / aim"}, {Sample,"Sample material"},
    {E,"Interact"}, {F,"Flashlight"}, {G,"Roll loot (fixed)"}, {C,"Open camp workbench"}, {H,"Build palette"},
    {X,"Equip / cycle weapon"}, {Z,"Rifle optic information"}, {I,"Collect targeted material"}, {Tab,"Inventory"},
    {R,"Reload rifle / machine controls"}, {M,"Map"}, {P,"Skip day / night"},
    {LeftBracket,"Previous material"}, {RightBracket,"Next material"},
    {One,"Select dirt"}, {Two,"Select stone"}, {Three,"Select timber"}, {Four,"Select clay"},
    {Five,"Select cable"}, {Six,"Select lamp"}, {Seven,"Select switch"},
    {F3,"Performance display"}, {F7,"Cycle render resolution"}, {F8,"Toggle mouse capture"}, {F11,"Fullscreen"},
    {WheelUp,"Shrink with wheel"}, {WheelDown,"Grow with wheel"},
    // Appended only: serialized binding slots are positional and must not move.
    {T,"Command wheel"}, {K,"Inspect object"}
});
// v1/v2/v3 files have no slots for the two contextual commands.
inline constexpr std::size_t LegacyActionCount=actions.size()-2;
// The menu groups controls without changing their serialized slot order.
inline constexpr std::string_view category(int action){
    switch(action){
        case W:case S:case A:case D:case Control:case Shift:
        case Space:case Q:case V:case B:return "Movement";
        case Primary:case Secondary:case Sample:case E:case F:
        case G:case X:case Z:case I:case R:return "Actions & combat";
        case C:case H:case Plus:case Minus:case LeftBracket:
        case RightBracket:case One:case Two:case Three:case Four:
        case Five:case Six:case Seven:case WheelUp:case WheelDown:
            return "Building & materials";
        case Tab:case M:case P:case T:case K:return "Menus & shortcuts";
        default:return "Display & system";
    }
}
struct Bindings {
    std::array<int,actions.size()> keys{};
    std::filesystem::path file;
    explicit Bindings(std::filesystem::path file={}):file(std::move(file)){reset();load();}
    void reset(){
        for(std::size_t i=0;i<keys.size();i++){
            const int action=actions[i].first;
            // Familiar PC layout for NEW players only. Existing saved controls
            // are loaded unchanged (including their original Ctrl/Shift setup).
            keys[i]=action==Control?Shift:action==Shift?Control:action;
        }
    }
    int physical(int logical) const{
        for(std::size_t i=0;i<keys.size();i++)if(actions[i].first==logical)return keys[i];
        return logical;
    }
    int logical(int physical) const{
        for(std::size_t i=0;i<keys.size();i++)if(keys[i]==physical)return actions[i].first;
        // Right modifiers act as the left counterparts of whichever action
        // currently owns them, even when Sprint and Crouch were swapped.
        if(physical==RControl)return logical(Control);
        if(physical==229)return logical(Shift);
        return 0;
    }
    static bool assignable(int code){
        return (code>=4 && code<512 && code!=Escape && code!=Enter && code!=Up && code!=Down && code!=Left && code!=Right && code!=Backspace) ||
            (code>=Primary && code<=517) || code==WheelUp || code==WheelDown;
    }
    static bool heldAction(int action){
        return action==W || action==S || action==A || action==D || action==Control ||
            action==Shift || action==Space || action==Q || action==Secondary;
    }
    static bool validFor(int action,int physical){
        if(action==G || physical==G)return action==G && physical==G;
        return !heldAction(action) || (physical!=WheelUp && physical!=WheelDown);
    }
    bool assign(std::size_t index,int code){
        if(index>=keys.size() || !assignable(code) ||
           !validFor(actions[index].first,code))return false;
        const auto previous=std::find(keys.begin(),keys.end(),code);
        if(previous!=keys.end()){
            const auto other=std::size_t(previous-keys.begin());
            if(!validFor(actions[other].first,keys[index]))return false;
            *previous=keys[index];
        }
        keys[index]=code;
        return true;
    }
    bool down(int logical,const Uint8* keyboard,Uint32 buttons) const{
        const int code=physical(logical);
        if(code>=Primary && code<=517)return (buttons&(1u<<(code-Primary)))!=0;
        if(code<=0 || code>=FirstMouse)return false;
        if(keyboard[code])return true;
        // The right modifier is an alias only when no action explicitly
        // owns it. Match the key-down event lookup when polling held keys.
        const int alternate=code==Control?RControl:code==Shift?229:0;
        return alternate && keyboard[alternate] && this->logical(alternate)==logical;
    }
    std::string name(int action) const{
        const int code=physical(action);
        if(code==Primary)return "LMB";
        if(code==Secondary)return "RMB";
        if(code==Sample)return "MMB";
        if(code==WheelUp)return "Wheel up";
        if(code==WheelDown)return "Wheel down";
        if(code>=516 && code<=517)return "Mouse "+std::to_string(code-FirstMouse);
        const char* label=SDL_GetScancodeName(code);
        return label && *label?std::string(label):"Key "+std::to_string(code);
    }
    void load(){
        if(file.empty())return;
        std::ifstream config(file);
        std::string tag;
        if(!(config>>tag))return;
        if(tag=="SCALE-CONTROLS-1"){
            auto previous=keys;
            for(std::size_t i=0;i<LegacyActionCount;i++){
                if(actions[i].first==Tab)continue;
                if(!(config>>previous[i]) || !assignable(previous[i]))return;
            }
            const auto oldMine=std::find_if(actions.begin(),actions.end(),[](const auto& row){return row.first==F;});
            const auto miningIndex=std::size_t(oldMine-actions.begin());
            for(std::size_t i=0;i<LegacyActionCount;i++){
                const int action=actions[i].first;
                if(action==F || action==Tab)continue;
                const int code=action==I?(previous[miningIndex]==F?I:previous[miningIndex]):previous[i];
                if(code!=F && code!=Tab && code!=G)assign(i,code);
            }
            return;
        }
        if(tag!="SCALE-CONTROLS-2" && tag!="SCALE-CONTROLS-3" &&
           tag!="SCALE-CONTROLS-4")return;
        auto parsed=keys;
        const std::size_t count=tag=="SCALE-CONTROLS-4"?actions.size():LegacyActionCount;
        for(std::size_t i=0;i<count;i++)
            if(!(config>>parsed[i]) || !assignable(parsed[i]))return;
        config>>std::ws;
        if(config.bad() || !config.eof())return;
        for(std::size_t i=0;i<count;i++)
            if(std::find(parsed.begin(),parsed.begin()+i,parsed[i])!=parsed.begin()+i)return;
        if(tag=="SCALE-CONTROLS-2"){
            const auto g=std::find_if(actions.begin(),actions.end(),[](const auto& row){return row.first==G;});
            const auto old=std::find(parsed.begin(),parsed.end(),G);
            const auto slot=std::size_t(g-actions.begin());
            if(old!=parsed.end() && std::size_t(old-parsed.begin())!=slot){
                const auto other=std::size_t(old-parsed.begin());
                const int action=actions[other].first;
                int replacement=parsed[slot];
                if(!validFor(action,replacement)){
                    replacement=action;
                    if(std::find(parsed.begin(),parsed.end(),replacement)!=parsed.end()){
                        for(int code=4;code<512;code++)if(assignable(code) && validFor(action,code) &&
                            std::find(parsed.begin(),parsed.end(),code)==parsed.end()){
                            replacement=code;
                            break;
                        }
                    }
                }
                parsed[other]=replacement;
            }
            parsed[slot]=G;
        }
        // Old versions let players assign T/K to other actions, because the
        // wheel/inspector were not in the binding menu. Preserve those user
        // choices and give the newly bindable commands free fallback keys.
        for(std::size_t i=count;i<parsed.size();i++){
            if(std::find(parsed.begin(),parsed.begin()+i,parsed[i])!=parsed.begin()+i){
                const auto free=[&](int code){
                    // Don't take a later new action's otherwise free default
                    // while searching for a fallback for an earlier action.
                    return std::find(parsed.begin(),parsed.begin()+i,code)==parsed.begin()+i &&
                           std::find(parsed.begin()+i+1,parsed.end(),code)==parsed.end();
                };
                const int preferred=i==LegacyActionCount?66:67; // F9 / F10
                if(free(preferred))parsed[i]=preferred;
                else {
                    bool found=false;
                    for(int code=4;code<512;code++){
                        if(assignable(code) && free(code)){
                            parsed[i]=code;found=true;break;
                        }
                    }
                    if(!found)return;
                }
            }
        }
        for(std::size_t i=0;i<parsed.size();i++)
            if(!validFor(actions[i].first,parsed[i]))return;
        keys=parsed;
    }
    bool save() const{
        if(file.empty())return true;
        std::error_code error;
        if(!file.parent_path().empty())std::filesystem::create_directories(file.parent_path(),error);
        if(error)return false;
        auto pending=file;
        pending+=".tmp";
        std::ofstream config(pending);
        config<<"SCALE-CONTROLS-4\n";
        for(int key:keys)config<<key<<' ';
        config<<'\n';
        config.close();
        if(!config)return false;
        std::filesystem::rename(pending,file,error);
        return !error;
    }
};
}
