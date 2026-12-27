#pragma once
#include "menu-hit-test.hpp"
#include "discord-presence.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
namespace scale::coopui {
enum class Control:int {
    Search,
    Lobby0,Lobby1,Lobby2,Lobby3,
    Host,Copy,Discord,
    LobbyName,Listed,
    Leave,Advanced,Close,
    Endpoint,Direct,Scan,Discovered,JoinLan,JoinIp,
    KeyFile,LoadKey,Mode,Device,Loopback,Proximity,Radio,Pitch,
    Count
};
constexpr int Count=int(Control::Count);
constexpr uint16_t DefaultPort=34567;
constexpr int MaxVisibleLobbies=4;
struct Layout {
    float x{},y{},s{},w{},h{};
    menuui::Rect at(float a,float b,float c,float d) const{return {x+a*s,y+b*s,c*s,d*s};}
    menuui::Rect box(Control c)const{
        switch(c){
        case Control::Search:return at(24,56,628,38);
        case Control::Lobby0:return at(24,126,628,42);
        case Control::Lobby1:return at(24,172,628,42);
        case Control::Lobby2:return at(24,218,628,42);
        case Control::Lobby3:return at(24,264,628,42);
        case Control::Host:return at(24,316,200,44);
        case Control::Copy:return at(232,316,200,44);
        case Control::Discord:return at(440,316,212,44);
        case Control::LobbyName:return at(24,368,628,32);
        case Control::Listed:return at(24,406,628,32);
        case Control::Leave:return at(24,446,628,38);
        case Control::Advanced:return at(24,490,628,36);
        case Control::Close:return at(24,532,628,38);
        case Control::Endpoint:return at(676,88,330,36);
        case Control::Direct:return at(676,130,330,34);
        case Control::Scan:return at(676,170,158,34);
        case Control::Discovered:return at(842,170,164,34);
        case Control::JoinLan:return at(676,210,158,34);
        case Control::JoinIp:return at(842,210,164,34);
        case Control::KeyFile:return at(676,250,330,36);
        case Control::LoadKey:return at(676,292,330,34);
        case Control::Mode:return at(676,332,330,34);
        case Control::Device:return at(676,372,330,34);
        case Control::Loopback:return at(676,412,330,40);
        case Control::Proximity:return at(676,460,330,34);
        case Control::Radio:return at(676,500,330,34);
        case Control::Pitch:return at(676,540,330,30);
        default:return {};
        }
    }
};
inline Layout layout(int width,int height){
    float s=menuui::scale(width,height);
    return {(width-1030*s)*.5f,(height-624*s)*.5f,s,1030*s,624*s};
}
inline int hit(float x,float y,int width,int height){
    const auto l=layout(width,height);if(l.s<=0)return -1;
    for(int i=0;i<Count;++i)if(l.box(Control(i)).contains(x,y))return i;
    return -1;
}
inline bool isAdvanced(Control c){
    const int v=int(c);
    return v>=int(Control::Endpoint)&&v<=int(Control::Pitch);
}
inline bool isLobbyRow(Control c){
    const int v=int(c);
    return v>=int(Control::Lobby0)&&v<=int(Control::Lobby3);
}
inline int lobbyIndex(Control c){
    return isLobbyRow(c)?int(c)-int(Control::Lobby0):-1;
}
inline float slider(menuui::Rect r,float x){
    if(r.w<=0||!std::isfinite(x))return 0;
    return std::clamp((x-r.x-r.w*.45f)/(r.w*.45f),0.f,1.f);
}
inline int step(int row,int delta){return std::clamp(row+delta,0,Count-1);}
inline int stepVisible(int row,int delta,bool advanced){
    const int direction=delta<0?-1:1;
    int candidate=row;
    for(int i=0;i<Count;++i){
        candidate=step(candidate,direction);
        if(candidate==row)break;
        if(advanced||!isAdvanced(Control(candidate)))return candidate;
    }
    return row;
}
inline bool textInput(std::string_view s,unsigned limit){
    return s.size()<=limit&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c<127;});
}
inline std::optional<net::Invite> joinAddress(std::string_view input){
    if(auto invite=net::parseJoinSecret(input))return invite;
    if(auto address=net::parseAddress(std::string(input));address&&address->ip&&address->ip!=0xffffffffu)
        return net::Invite{*address,0};
    return {};
}
inline unsigned bars(double strength){
    if(!std::isfinite(strength)||strength<=0)return 0;
    return std::clamp(unsigned(std::ceil(4.*std::clamp(strength,0.,1.))),1u,4u);
}
}
