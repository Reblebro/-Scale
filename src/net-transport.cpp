#include "net-transport.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket=SOCKET;
using SockLen=int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket=int;
using SockLen=socklen_t;
#endif
namespace scale::net {
namespace {
constexpr uint32_t Magic=0x53434f50; // SCOP
void put(Bytes& b,uint64_t v,unsigned n){for(unsigned i=n;i>0;--i)b.push_back(uint8_t(v>>((i-1)*8)));}
uint64_t get(std::span<const uint8_t> b,unsigned start,unsigned n){uint64_t r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[start+i];return r;}
bool valid(const Packet& p){
    return unsigned(p.channel)<3 && unsigned(p.kind)<3 && p.session!=0 &&
        p.payload.size()<=MaxPayload &&
        (p.kind==Kind::Data ? p.sequence!=0 : p.payload.empty()) &&
        (p.kind!=Kind::Ack || (p.channel==Channel::Control && p.sequence!=0)) &&
        (p.kind!=Kind::Keepalive || (p.channel==Channel::Control && p.sequence==0));
}
bool newer(uint32_t a,uint32_t b){return a!=b && uint32_t(a-b)<0x80000000u;}
uint32_t advance(uint32_t n){++n;return n?n:1;}
sockaddr_in address(Address a){sockaddr_in s{};s.sin_family=AF_INET;s.sin_port=htons(a.port);s.sin_addr.s_addr=htonl(a.ip);return s;}
Address from(const sockaddr_in& s){return {ntohl(s.sin_addr.s_addr),ntohs(s.sin_port)};}
void closeSocket(Socket s){
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
}
}
Bytes encode(const Packet& p){
    if(!valid(p))return {};
    Bytes b; b.reserve(HeaderBytes+p.payload.size());
    put(b,Magic,4);put(b,1,1);put(b,unsigned(p.channel),1);put(b,unsigned(p.kind),1);put(b,0,1);
    put(b,p.session,8);put(b,p.sequence,4);put(b,p.payload.size(),2);put(b,0,2);
    b.insert(b.end(),p.payload.begin(),p.payload.end());return b;
}
std::optional<Packet> decode(std::span<const uint8_t> b){
    if(b.size()<HeaderBytes || b.size()>HeaderBytes+MaxPayload || get(b,0,4)!=Magic ||
        b[4]!=1 || b[7]!=0 || get(b,22,2)!=0 || get(b,20,2)!=b.size()-HeaderBytes)return {};
    Packet p{Channel(b[5]),Kind(b[6]),get(b,8,8),uint32_t(get(b,16,4)),Bytes(b.begin()+HeaderBytes,b.end())};
    if(!valid(p))return {};
    return p;
}
std::optional<Address> parseAddress(const std::string& s){
    std::array<unsigned,5> a{};std::size_t begin=0;
    for(unsigned i=0;i<5;++i){
        const auto end=i==4?s.size():s.find(i==3?':':'.',begin);
        if(end==std::string::npos||end==begin)return {};
        auto r=std::from_chars(s.data()+begin,s.data()+end,a[i]);
        if(r.ec!=std::errc{}||r.ptr!=s.data()+end||a[i]>(i==4?65535u:255u))return {};
        begin=end+1;
    }
    if(!a[4])return {};
    return Address{(a[0]<<24)|(a[1]<<16)|(a[2]<<8)|a[3],uint16_t(a[4])};
}
std::string formatAddress(Address a){
    return std::to_string(a.ip>>24)+"."+std::to_string((a.ip>>16)&255)+"."+std::to_string((a.ip>>8)&255)+"."+std::to_string(a.ip&255)+":"+std::to_string(a.port);
}
std::optional<Address> resolveAddress(std::string_view host,uint16_t port){
    if(!port||host.empty()||host.size()>253)return {};
    std::string name(host);
    if(name=="localhost")name="127.0.0.1";
    if(auto numeric=parseAddress(name+":"+std::to_string(port)))return numeric;
    for(unsigned char c:name){
        if(c<=32||c>126||c=='/'||c=='\\')return {};
    }
#ifdef _WIN32
    WSADATA w{};const bool started=WSAStartup(MAKEWORD(2,2),&w)==0;
#endif
    addrinfo hints{};hints.ai_family=AF_INET;hints.ai_socktype=SOCK_DGRAM;
    addrinfo* result=nullptr;
    const auto portText=std::to_string(port);
    const int rc=getaddrinfo(name.c_str(),portText.c_str(),&hints,&result);
    std::optional<Address> out;
    if(rc==0&&result&&result->ai_family==AF_INET&&result->ai_addr&&result->ai_addrlen>=sizeof(sockaddr_in)){
        const auto* in=reinterpret_cast<const sockaddr_in*>(result->ai_addr);
        const uint32_t ip=ntohl(in->sin_addr.s_addr);
        if(ip&&ip!=0xffffffffu)out=Address{ip,port};
    }
    if(result)freeaddrinfo(result);
#ifdef _WIN32
    if(started)WSACleanup();
#endif
    return out;
}
bool UdpSocket::open(Address local,bool broadcast){
    if(active())return false;
#ifdef _WIN32
    WSADATA w{};if(WSAStartup(MAKEWORD(2,2),&w)!=0)return false;
    runtime_=true;
#endif
    Socket s=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
#ifdef _WIN32
    if(s==INVALID_SOCKET){close();return false;}
#else
    if(s<0)return false;
#endif
    handle_=std::uintptr_t(s);
#ifdef _WIN32
    u_long nonblock=1;
    if(ioctlsocket(s,FIONBIO,&nonblock)!=0){close();return false;}
#else
    if(fcntl(s,F_SETFL,O_NONBLOCK)!=0 || fcntl(s,F_SETFD,FD_CLOEXEC)!=0){close();return false;}
#endif
    if(broadcast){
        int one=1;
        if(setsockopt(s,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&one),sizeof(one))!=0){close();return false;}
    }
    auto a=address(local);
    if(::bind(s,reinterpret_cast<const sockaddr*>(&a),sizeof(a))!=0){close();return false;}
    return true;
}
void UdpSocket::close() noexcept{
    if(active())closeSocket(Socket(handle_));
    handle_=~std::uintptr_t(0);
#ifdef _WIN32
    if(runtime_)WSACleanup();
#endif
    runtime_=false;
}
std::optional<Address> UdpSocket::local() const{
    if(!active())return {};
    sockaddr_in a{};SockLen n=sizeof(a);
    if(getsockname(Socket(handle_),reinterpret_cast<sockaddr*>(&a),&n)!=0)return {};
    return from(a);
}
bool UdpSocket::send(Address to,std::span<const uint8_t> b) const{
    if(!active()||!to.port||b.empty()||b.size()>MaxPayload+HeaderBytes)return false;
    auto a=address(to);
    auto n=sendto(Socket(handle_),reinterpret_cast<const char*>(b.data()),int(b.size()),0,reinterpret_cast<const sockaddr*>(&a),sizeof(a));
    return n>=0 && std::size_t(n)==b.size();
}
std::optional<Datagram> UdpSocket::receive() const{
    if(!active())return {};
    std::array<uint8_t,HeaderBytes+MaxPayload+1> b{};
    sockaddr_in a{};SockLen len=sizeof(a);
    auto n=recvfrom(Socket(handle_),reinterpret_cast<char*>(b.data()),int(b.size()),0,reinterpret_cast<sockaddr*>(&a),&len);
    if(n<=0||std::size_t(n)>HeaderBytes+MaxPayload||len!=sizeof(a)||a.sin_family!=AF_INET)return {};
    return Datagram{from(a),Bytes(b.begin(),b.begin()+n)};
}
bool Peer::push(Packet p){
    if(out_.size()>=MaxOutstanding*4)return false;
    out_.push_back(std::move(p));return true;
}
bool Peer::queue(Channel c,std::span<const uint8_t> data,uint64_t now){
    auto i=unsigned(c);
    if(!session_||i>=3||data.size()>MaxPayload||out_.size()>=MaxOutstanding*4)return false;
    if(c==Channel::Control && pending_.size()>=MaxOutstanding)return false;
    const auto seq=nextSend_[i];
    Packet p{c,Kind::Data,session_,seq,Bytes(data.begin(),data.end())};
    if(c==Channel::Control){
        // Do not wrap over a still-pending slot.
        if(pending_.contains(seq))return false;
        pending_.emplace(seq,Pending{p,now,now,false});
    }
    nextSend_[i]=advance(seq);
    lastSent_=now;sent_=true;
    return push(std::move(p));
}
void Peer::ingest(std::span<const uint8_t> data,uint64_t now){
    auto decoded=decode(data);
    if(!decoded||decoded->session!=session_){++metrics_.rejected;return;}
    Packet p=std::move(*decoded);heard_=true;lastHeard_=now;
    if(p.kind==Kind::Keepalive)return;
    if(p.kind==Kind::Ack){
        auto it=pending_.find(p.sequence);
        if(it==pending_.end())return;
        if(!it->second.retried&&now>=it->second.first){
            double r=double(now-it->second.first);
            if(metrics_.rttMs==0)metrics_.rttMs=r;
            else{metrics_.jitterMs+=(std::abs(r-metrics_.rttMs)-metrics_.jitterMs)/4;metrics_.rttMs+=(r-metrics_.rttMs)/8;}
        }
        pending_.erase(it);return;
    }
    unsigned i=unsigned(p.channel);
    auto expected=nextRecv_[i];
    if(p.channel!=Channel::Control){
        if(p.sequence==expected||newer(p.sequence,expected)){
            nextRecv_[i]=advance(p.sequence);
            if(delivered_.size()<MaxOutstanding*4)delivered_.push_back(std::move(p));
        }
        return;
    }
    if(p.sequence==expected||newer(p.sequence,expected)){
        if(uint32_t(p.sequence-expected)>=MaxOutstanding||reordered_.size()>=MaxOutstanding||delivered_.size()>=MaxOutstanding*4)return;
        const auto sequence=p.sequence;
        reordered_.try_emplace(sequence,std::move(p));
        push({Channel::Control,Kind::Ack,session_,sequence,{}});
        while(delivered_.size()<MaxOutstanding*4){
            auto it=reordered_.find(nextRecv_[0]);if(it==reordered_.end())break;
            delivered_.push_back(std::move(it->second));reordered_.erase(it);nextRecv_[0]=advance(nextRecv_[0]);
        }
    }else{
        // Duplicate valid control frames are acknowledged again, never reapplied.
        push({Channel::Control,Kind::Ack,session_,p.sequence,{}});
    }
}
void Peer::tick(uint64_t now){
    if(!session_)return;
    for(auto& kv:pending_){
        auto& p=kv.second;
        if(now>=p.last&&now-p.last>=RetryMs&&push(p.packet)){p.last=now;p.retried=true;++metrics_.resent;}
    }
    if(!sent_||(now>=lastSent_&&now-lastSent_>=1000)){
        if(push({Channel::Control,Kind::Keepalive,session_,0,{}})){sent_=true;lastSent_=now;}
    }
}
std::optional<Bytes> Peer::takeWire(){
    if(out_.empty())return {};
    auto b=encode(out_.front());out_.pop_front();return b;
}
std::optional<Packet> Peer::takeMessage(){
    if(delivered_.empty())return {};
    auto p=std::move(delivered_.front());delivered_.pop_front();
    while(delivered_.size()<MaxOutstanding*4){
        auto it=reordered_.find(nextRecv_[0]);if(it==reordered_.end())break;
        delivered_.push_back(std::move(it->second));reordered_.erase(it);nextRecv_[0]=advance(nextRecv_[0]);
    }
    return p;
}
}
