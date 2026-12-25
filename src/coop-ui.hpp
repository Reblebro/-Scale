#pragma once
#include "menu-hit-test.hpp"
#include "discord-presence.hpp"
#include <array>
#include <cmath>
namespace scale::coopui {
enum class Control:int { Endpoint,Host,Direct,Scan,Discovered,JoinLan,JoinIp,Copy,Discord,Leave,KeyFile,LoadKey,Mode,Device,Loopback,Proximity,Radio,Pitch,Close,Count };
constexpr int Count=int(Control::Count);
constexpr uint16_t DefaultPort=34567;
struct Layout {
    float x{},y{},s{},w{},h{};
    menuui::Rect at(float a,float b,float c,float d) const{return {x+a*s,y+b*s,c*s,d*s};}
    menuui::Rect box(Control c)const{
        switch(c){
        case Control::Endpoint:return at(24,88,480,38);
        case Control::Host:return at(24,134,232,38);
        case Control::Direct:return at(264,134,240,38);
        case Control::Scan:return at(24,180,232,38);
        case Control::Discovered:return at(264,180,240,38);
        case Control::JoinLan:return at(24,226,232,38);
        case Control::JoinIp:return at(264,226,240,38);
        case Control::Copy:return at(24,272,232,38);
        case Control::Discord:return at(264,272,240,38);
        case Control::Leave:return at(24,538,480,38);
        case Control::KeyFile:return at(536,88,470,38);
        case Control::LoadKey:return at(536,134,470,38);
        case Control::Mode:return at(536,180,470,38);
        case Control::Device:return at(536,226,470,38);
        case Control::Loopback:return at(536,272,470,46);
        case Control::Proximity:return at(536,366,470,38);
        case Control::Radio:return at(536,412,470,38);
        case Control::Pitch:return at(536,458,470,38);
        case Control::Close:return at(536,538,470,38);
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
inline float slider(menuui::Rect r,float x){
    if(r.w<=0||!std::isfinite(x))return 0;
    return std::clamp((x-r.x-r.w*.5f)/(r.w*.45f),0.f,1.f);
}
inline int step(int row,int delta){return std::clamp(row+delta,0,Count-1);}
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
