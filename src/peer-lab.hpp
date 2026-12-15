#pragma once
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace scalepeer {
struct State { std::uint64_t sequence=0; int x=0,z=0; unsigned buttons=0; };
constexpr int WireLimit=100000;
constexpr int EdgeX=12500, EdgeZ=7500, PadX=8500, PadZ=-3500, Radius=1700;
inline bool valid(const State& v){
 return v.sequence && v.x>=-WireLimit && v.x<=WireLimit &&
   v.z>=-WireLimit && v.z<=WireLimit && v.buttons<=3;
}
inline std::optional<State> parse(std::string_view s){
 if(s.size()>64||!s.starts_with("SCALE1 ")||!s.ends_with('\n'))return {};
 s.remove_prefix(7);s.remove_suffix(1);
 State v;
 auto field=[&](auto& value,bool last){
  const auto cut=s.find(' ');
  if(last!=(cut==s.npos))return false;
  auto token=s.substr(0,cut);
  if(token.empty()||(token.size()>1&&token[0]=='0')||
    (token[0]=='-'&&(token.size()==1||token[1]=='0')))return false;
  const auto result=std::from_chars(token.data(),token.data()+token.size(),value);
  if(result.ec!=std::errc{}||result.ptr!=token.data()+token.size())return false;
  if(!last)s.remove_prefix(cut+1);
  return true;
 };
 if(!field(v.sequence,false)||!field(v.x,false)||!field(v.z,false)||!field(v.buttons,true)||!valid(v))return {};
 return v;
}
inline std::string encode(const State& v){
 if(!valid(v))return {};
 return "SCALE1 "+std::to_string(v.sequence)+" "+std::to_string(v.x)+" "+std::to_string(v.z)+" "+std::to_string(v.buttons)+"\n";
}
inline int pad(const State& s){
 // Use wide intermediates: bounds on wire values exceed int32 squared.
 for(int sign : {-1,1}){
  const auto dx=std::int64_t(s.x)-sign*PadX,dz=std::int64_t(s.z)-PadZ;
  if(dx*dx+dz*dz<=Radius*Radius)return sign;
 }
 return 0;
}
class Arena {
 double x_=0,z_=5500;
 double charge_=0.;
 bool complete_=false;
public:
 State local{};
 void advance(double dt,int horizontal,int vertical,bool interact,const std::optional<State>& peer){
  dt=std::clamp(dt,0.,.05);
  const double speed=7000./std::max(1.,std::hypot(horizontal,vertical));
  x_=std::clamp(x_+horizontal*speed*dt,-double(EdgeX),double(EdgeX));
  z_=std::clamp(z_+vertical*speed*dt,-double(EdgeZ),double(EdgeZ));
  local.x=int(std::round(x_)); local.z=int(std::round(z_));local.buttons=interact?1u:0u;
  const int here=pad(local);
  if(!complete_) {
   if(peer&&here&&pad(*peer)==-here&&(local.buttons&peer->buttons&1u))
    charge_+=dt;
   else charge_=0.;
   complete_=charge_>=1.25;
  }
 }
 bool complete()const{return complete_;}
 double charge()const{return std::min(1.,charge_/1.25);}
};
}
