#pragma once
#include "net-transport.hpp"
#include <charconv>
#include <string_view>
namespace scale::net {
// RPC payload boundary, not a Discord account operation. A real native local
// Discord IPC adapter must publish only on explicit user opt-in.
inline constexpr std::string_view DiscordApplicationId="1585444364585410613";
struct Invite {
    Address address{};
    uint64_t token=0;
    friend bool operator==(const Invite&,const Invite&)=default;
};
inline std::string makeJoinSecret(Invite i){
    if(!i.address.ip||!i.address.port||!i.token)return {};
    char digits[16];auto r=std::to_chars(digits,digits+16,i.token,16);
    return "sc1/"+formatAddress(i.address)+"/"+std::string(digits,r.ptr);
}
inline std::optional<Invite> parseJoinSecret(std::string_view s){
    if(!s.starts_with("sc1/")||s.size()>64)return {};
    s.remove_prefix(4); auto slash=s.find('/');
    if(slash==std::string_view::npos)return {};
    auto a=parseAddress(std::string(s.substr(0,slash)));s.remove_prefix(slash+1);
    if(!a||!a->ip||s.empty()||s.size()>16)return {};
    uint64_t token=0;auto r=std::from_chars(s.data(),s.data()+s.size(),token,16);
    if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!token)return {};
    return Invite{*a,token};
}
}

namespace scale::net {
constexpr std::size_t MaxDiscordFrame=16384;
// Discord RPC's wire frame is little-endian opcode + payload length. Payloads
// below use only validated numeric/address/token inputs, never raw user strings.
inline Bytes discordFrame(uint32_t opcode,std::string_view payload){
    if(opcode>4||payload.size()>MaxDiscordFrame)return {};
    Bytes b; b.reserve(8+payload.size());
    for(uint32_t n:{opcode,uint32_t(payload.size())})for(unsigned i=0;i<4;++i)b.push_back(uint8_t(n>>(8*i)));
    b.insert(b.end(),payload.begin(),payload.end());return b;
}
inline std::string discordHandshake(){
    return "{\"v\":1,\"client_id\":\""+std::string(DiscordApplicationId)+"\"}";
}
inline std::string discordActivity(Invite invite,unsigned players,unsigned pid,uint64_t serial){
    auto secret=makeJoinSecret(invite);
    if(secret.empty()||players<1||players>4||!pid||!serial)return {};
    // Invite token is visible to people permitted to inspect/click the activity.
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":"+std::to_string(pid)+
      ",\"activity\":{\"details\":\"Exploring !Scale together\",\"party\":{\"id\":\"scale-"+std::to_string(invite.token)+
      "\",\"size\":["+std::to_string(players)+",4]},\"secrets\":{\"join\":\""+secret+
      "\"},\"instance\":true}},\"nonce\":\""+std::to_string(serial)+"\"}";
}
inline std::string discordSubscribe(uint64_t serial){
    return serial?"{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\""+std::to_string(serial)+"\"}":"";
}
// Parse the limited JSON shape received from Discord without treating arbitrary
// message text as a join command. Duplicate keys, invalid escapes and oversized
// frames are rejected. Unknown fields are skipped with a bounded parser.
struct DiscordJoinParser {
    std::string_view input;std::size_t pos=0;
    void space(){while(pos<input.size()&&(input[pos]==' '||input[pos]=='\r'||input[pos]=='\n'||input[pos]=='\t'))++pos;}
    bool ch(char c){space();if(pos>=input.size()||input[pos]!=c)return false;++pos;return true;}
    std::optional<std::string> string(){
        space();if(pos>=input.size()||input[pos++]!='"')return {};
        std::string out;
        while(pos<input.size()){
            unsigned char c=input[pos++];if(c=='"')return out;
            if(c<32)return {};
            if(c=='\\'){
                if(pos==input.size())return {};
                char e=input[pos++];
                if(e=='"'||e=='\\'||e=='/')c=uint8_t(e);
                else return {}; // Join secret and event are strict ASCII.
            }
            out.push_back(char(c));
        }
        return {};
    }
    bool skip(unsigned depth=0){
        if(depth>12)return false;
        space();if(pos>=input.size())return false;
        if(input[pos]=='"')return bool(string());
        if(input[pos]=='{'||input[pos]=='['){
            const bool object=input[pos++]=='{';char end=object?'}':']';
            if(ch(end))return true;
            do{if(object&&(!string()||!ch(':')))return false;if(!skip(depth+1))return false;if(ch(end))return true;}while(ch(','));
            return false;
        }
        const auto start=pos;
        while(pos<input.size()&&std::string_view(",]} \t\r\n").find(input[pos])==std::string_view::npos)++pos;
        auto value=input.substr(start,pos-start);
        if(value=="true"||value=="false"||value=="null")return true;
        // Unknown numbers are syntax only: no numeric value is consumed.
        // Android NDK libc++ has no floating-point std::from_chars here.
        // Validate the complete JSON number grammar without locale-dependent
        // conversion, NaN/Infinity, leading zeros or partial tokens.
        if(value.empty()||value.size()>128)return false;
        std::size_t i=0;
        const auto digit=[](char c){return c>='0'&&c<='9';};
        if(value[i]=='-')++i;
        if(i==value.size())return false;
        if(value[i]=='0')++i;
        else{
            if(value[i]<'1'||value[i]>'9')return false;
            while(i<value.size()&&digit(value[i]))++i;
        }
        if(i<value.size()&&value[i]=='.'){
            const auto begin=++i;
            while(i<value.size()&&digit(value[i]))++i;
            if(begin==i)return false;
        }
        if(i<value.size()&&(value[i]=='e'||value[i]=='E')){
            ++i;
            if(i<value.size()&&(value[i]=='+'||value[i]=='-'))++i;
            const auto begin=i;
            while(i<value.size()&&digit(value[i]))++i;
            if(begin==i)return false;
        }
        return i==value.size();
    }
    std::optional<Invite> parse(){
        if(input.size()>MaxDiscordFrame||!ch('{'))return {};
        std::optional<std::string> command,event,secret;bool data=false;
        do{
            auto k=string();if(!k||!ch(':'))return {};
            if(*k=="cmd"){if(command||!(command=string()))return {};}
            else if(*k=="evt"){if(event||!(event=string()))return {};}
            else if(*k=="data"){
                if(data||!ch('{'))return {};
                data=true;
                do{
                    auto dk=string();if(!dk||!ch(':'))return {};
                    if(*dk=="secret"){if(secret||!(secret=string()))return {};}
                    else if(!skip())return {};
                    if(ch('}'))break;
                    if(!ch(','))return {};
                }while(true);
            }else if(!skip())return {};
            if(ch('}'))break;
            if(!ch(','))return {};
        }while(true);
        space();
        if(pos!=input.size()||command!="DISPATCH"||event!="ACTIVITY_JOIN"||!secret)return {};
        return parseJoinSecret(*secret);
    }
};
inline std::optional<Invite> parseDiscordJoin(std::string_view payload){return DiscordJoinParser{payload}.parse();}
}

namespace scale::net {
// Optional Discord local IPC integration. No background threads, probing, or
// connecting until an explicit opt-in call. A Join event returns an invite to
// the UI; it never starts a UDP session or captures audio itself.
class DiscordRpc {
    std::uintptr_t handle_=~std::uintptr_t(0);
    Bytes input_,output_;
    std::deque<Invite> joins_;
    bool enqueue(uint32_t,std::string_view);
public:
    DiscordRpc()=default;
    ~DiscordRpc(){close();}
    DiscordRpc(const DiscordRpc&)=delete;
    DiscordRpc& operator=(const DiscordRpc&)=delete;
    bool active() const{return handle_!=~std::uintptr_t(0);}
    // Endpoint overload permits deterministic local fixture tests.
    bool connectEndpoint(const std::string& endpoint);
    bool connectLocal();
    void close();
    bool publish(Invite,unsigned players,unsigned pid,uint64_t serial);
    bool subscribe(uint64_t serial);
    void pump();
    std::optional<Invite> takeJoin();
};
}
