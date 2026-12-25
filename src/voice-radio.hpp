#pragma once
#include "voice-engine.hpp"
#include <array>
#include <bit>
#include <functional>
#include <sstream>
#include <iomanip>

namespace scale::radio {
enum class Action:uint8_t { Resin, Amber, Pearl, Walkie, Deep, Relay, Channel, Drop, PickUp, Ping, ConsentOn, ConsentOff };
struct Unit {
    uint8_t tier=0,channel=1,resin=0,amber=0,pearl=0;
    bool dropped=false,echo=false;
    uint32_t epoch=0;
    Vec point{};
    double scale=1.;
};
struct Network {
    std::array<Unit,4> units{};
    bool relay=false;
    Vec tower{};
    uint8_t pingSlot=255;
    uint32_t pingSerial=0;
};
inline bool pointValid(Vec p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=2048&&std::abs(p.z)<=2048&&p.y>=0&&p.y<=96;}
inline bool valid(const Network& n){
    if(!pointValid(n.tower)||!(n.pingSlot==255||n.pingSlot<4))return false;
    for(const auto& u:n.units)if(u.tier>2||u.channel<1||u.channel>4||u.resin>99||u.amber>99||u.pearl>99||
        (u.dropped&&!u.tier)||!pointValid(u.point)||!std::isfinite(u.scale)||u.scale<1./1024.||u.scale>1.)return false;
    return true;
}
inline bool watches(const Unit& u,uint8_t channel){return u.tier&&(u.channel==channel||(u.tier==2&&u.channel<=2&&channel<=2));}
inline bool transmit(const Network& n,uint8_t sender,uint8_t channel){
    return sender<4&&channel>=1&&channel<=4&&n.units[sender].tier&&!n.units[sender].dropped&&n.units[sender].channel==channel;
}
inline double rfRange(uint8_t tier){return tier==2?1500.:250.;}
inline double signal(const Network& n,uint8_t tx,uint8_t rx,Vec source,Vec dest){
    const auto range=rfRange(std::min(tx,rx));
    const double distance=length(source-dest);
    if(n.relay&&length(source-n.tower)<=8192.&&length(dest-n.tower)<=8192.)return .96;
    return distance<range?1.-.85*distance/range:0.;
}
struct Path {double strength=0;bool speaker=false;Vec point{};double scale=1.;uint8_t tier=0;};
inline Path path(const Network& n,uint8_t sender,uint8_t listener,uint8_t channel,Vec from,Vec to){
    Path best{};
    if(sender>=4||listener>=4||sender==listener||!transmit(n,sender,channel))return best;
    const auto& tx=n.units[sender];
    const auto& rx=n.units[listener];
    if(!rx.dropped&&watches(rx,channel)){
        const double s=signal(n,tx.tier,rx.tier,from,to);
        if(s>0)best={s,false,to,1.,std::min(tx.tier,rx.tier)};
    }
    for(const auto& u:n.units)if(u.dropped&&watches(u,channel)){
        const double s=signal(n,tx.tier,u.tier,from,u.point)*voice::proximity(length(to-u.point),1.5*u.scale);
        if(s>best.strength)best={s,true,u.point,u.scale,std::min(tx.tier,u.tier)};
    }
    return best;
}
// Strict bounded state, separate from original single-player world saves.
// Only physical hardware/recipe stock is serialized; never speech, consent,
// player admission, session keys, channels being transmitted or ping history.
inline std::string save(const Network& n){
    if(!valid(n))return {};
    std::ostringstream out;out<<std::setprecision(17)<<"SCALE-RADIO-1\n"<<int(n.relay)<<' '<<n.tower.x<<' '<<n.tower.y<<' '<<n.tower.z<<'\n';
    for(unsigned i=0;i<4;++i){auto u=n.units[i];
        if(i){if(!u.dropped)u=Unit{};u.resin=u.amber=u.pearl=0;}
        out<<int(u.tier)<<' '<<int(u.channel)<<' '<<int(u.resin)<<' '<<int(u.amber)<<' '<<int(u.pearl)<<' '<<int(u.dropped)<<' '
           <<u.point.x<<' '<<u.point.y<<' '<<u.point.z<<' '<<u.scale<<'\n';
    }
    return out.str();
}
inline std::optional<Network> restore(std::string_view bytes){
    if(bytes.size()>2048)return {};
    std::istringstream in{std::string(bytes)};std::string header;Network n{};int rel;
    if(!(in>>header>>rel>>n.tower.x>>n.tower.y>>n.tower.z)||header!="SCALE-RADIO-1"||rel<0||rel>1)return {};
    n.relay=bool(rel);
    for(unsigned i=0;i<4;++i){auto& u=n.units[i];int tier,ch,r,a,p,d;
        if(!(in>>tier>>ch>>r>>a>>p>>d>>u.point.x>>u.point.y>>u.point.z>>u.scale)||
            tier<0||tier>2||ch<1||ch>4||r<0||r>99||a<0||a>99||p<0||p>99||d<0||d>1||(i&&((!d&&tier)||r||a||p)))return {};
        u.tier=uint8_t(tier);u.channel=uint8_t(ch);u.resin=uint8_t(r);u.amber=uint8_t(a);u.pearl=uint8_t(p);u.dropped=bool(d);
    }
    if(in>>header||!valid(n))return {};
    return n;
}
// The processing state never leaves the listener. It is cleared on mute,
// disconnect, channel change or consent revocation.
class Echo {
    std::array<voice::Pcm,75> frames_{};
    unsigned head_=0,count_=0,play_=0,remaining_=0;
    uint64_t last_=0;
public:
    ~Echo(){clear();}
    void clear(){if(!count_&&!remaining_&&!last_)return;for(auto& f:frames_)voice::wipePcm(f);head_=count_=play_=remaining_=0;last_=0;}
    void record(const voice::Pcm& f,uint64_t now,bool consent){
        if(!consent){clear();return;}
        if(last_&&(now<last_||now-last_>3000))clear();
        if(remaining_)return;
        frames_[head_]=f;head_=(head_+1)%frames_.size();count_=std::min(unsigned(frames_.size()),count_+1);last_=now;
    }
    bool start(uint64_t now,bool consent){
        if(!consent||!count_||now<last_||now-last_>3000){clear();return false;}
        play_=(head_+frames_.size()-count_)%frames_.size();remaining_=count_;return true;
    }
    std::optional<voice::Pcm> pull(uint64_t now,bool consent){
        if(!consent||now<last_||now-last_>4500){clear();return {};}
        if(!remaining_)return {};
        auto p=frames_[play_];voice::wipePcm(frames_[play_]);play_=(play_+1)%frames_.size();
        if(!--remaining_)clear();
        return p;
    }
    void expire(uint64_t now){if(last_&&(now<last_||now-last_>(remaining_?4500u:3000u)))clear();}
    unsigned size() const{return count_;}
    bool playing() const{return remaining_!=0;}
};
class Filter {
    float low_=0,high_=0;
    unsigned seed_=0x122a65b1,burst_=0;
    bool live_=false;
    voice::Pitch pitch_;
public:
    voice::Pcm process(const voice::Pcm& in,double strength,bool blocked,bool wet,bool deep,bool witness,bool mimic=false){
        voice::Pcm out{};
        const float alphaLow=float(1-std::exp(-2*Pi*3400./voice::Rate));
        const float alphaHigh=float(1-std::exp(-2*Pi*300./voice::Rate));
        const double quality=std::clamp(strength*(deep?1.:blocked?.38:wet?.62:1.),0.,1.);
        const bool dropout=witness&&((++burst_%19)<3);
        for(unsigned i=0;i<voice::Samples;++i){
            float s=float(in[i])/32768.f;
            if(mimic)s=pitch_.process(s,.71);
            low_+=alphaLow*(s-low_);high_+=alphaHigh*(low_-high_);
            if(!deep||mimic)s=low_-high_;
            seed_=1664525u*seed_+1013904223u;
            const float noise=float(double(seed_>>8)/8388607.5-1.);
            const float hiss=float((1-quality)*.075+(witness?.09:0.));
            const float click=!live_&&i<45?float((i<20?1:-1)*.07*(1-i/45.)):0.f;
            float mixed=dropout?noise*.04f:s*float(.42+.58*quality)+noise*hiss+click;
            out[i]=int16_t(std::clamp(mixed,-.999f,.999f)*32767);
        }
        live_=true;return out;
    }
    std::optional<voice::Pcm> release(){
        if(!live_)return {};
        live_=false;voice::Pcm p{};
        for(unsigned i=0;i<52;++i)p[i]=int16_t((i<19?1:-1)*1800.*(1.-double(i)/52.));
        return p;
    }
};
}
