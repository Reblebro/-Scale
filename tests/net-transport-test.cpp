#include "../src/net-lobby.hpp"
#include "../src/net-world-sync.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <random>
#include <thread>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
#endif
using namespace scale::net;
using namespace std::chrono_literals;
static Bytes payload(unsigned n){return {uint8_t(n>>8),uint8_t(n)};}
static unsigned number(const Bytes& b){assert(b.size()==2);return unsigned(b[0])*256+b[1];}
int main(){
    UdpSocket offline;
    assert(!offline.active()&&!offline.local()&&!offline.receive()&&!offline.send({0x7f000001,5555},payload(1)));
    assert(!parseAddress("127.0.0.1:0")&&!parseAddress("256.1.1.1:5")&&!parseAddress("127.0.0.1:5x"));
    auto address=parseAddress("127.0.0.1:1234");
    assert(address&&formatAddress(*address)=="127.0.0.1:1234");
    UdpSocket a,b;
    assert(a.open({0x7f000001,0})&&b.open({0x7f000001,0}));
    assert(a.local()&&b.local()&&*a.local()!=*b.local());
    const auto wire=encode({Channel::Control,Kind::Data,77,1,payload(1)});
    assert(a.send(*b.local(),wire));
    std::optional<Datagram> got;
    for(unsigned i=0;i<100&&!got;++i){got=b.receive();std::this_thread::sleep_for(1ms);}
    assert(got&&got->source==*a.local()&&got->bytes==wire);
    a.close();b.close();assert(!a.active()&&!b.active());
    // Actual 4-player admission, invite token, discovery, and endpoint routing.
    Lobby lobby,first,second,third,extra,wrong,discovery;
    assert(lobby.state()==LobbyState::Offline&&!lobby.local());
    LobbyInfo info{};
    info.lobby_name="Axl's World";info.host_name="Axl";info.listed=true;
    lobby.setInfo(info);
    assert(lobby.info().lobby_name=="Axl's World"&&lobby.info().host_name=="Axl"&&lobby.info().listed);
    // Oversized/control input is sanitized before it can enter discovery frames.
    LobbyInfo bad{};bad.lobby_name=std::string(90,'A')+"\x01";bad.host_name=std::string(40,'B');bad.max_players=9;
    Lobby checkInfo;checkInfo.setInfo(bad);
    assert(checkInfo.info().lobby_name.size()<=40&&checkInfo.info().host_name.size()<=24&&checkInfo.info().max_players<=4);
    assert(lobby.host({0x7f000001,0},123456,true,false));
    assert(lobby.info().lobby_id.size()==32&&lobby.info().player_count==1);
    auto endpoint=*lobby.local();
    Invite invite{endpoint,123456};
    assert(parseJoinSecret(makeJoinSecret(invite))==invite);
    const auto event=std::string("{\"cmd\":\"DISPATCH\",\"evt\":\"ACTIVITY_JOIN\",\"data\":{\"secret\":\"")+makeJoinSecret(invite)+"\"},\"nonce\":null}";
    assert(parseDiscordJoin(event)==invite);
    // Unknown JSON numbers must be accepted lexically on Android as well as
    // desktop, without platform-dependent floating conversion.
    auto numericEvent=[&](std::string_view token){
        return event.substr(0,event.size()-1)+",\"number\":"+std::string(token)+"}";
    };
    for(auto n:{"0","-0","12","-12.34","1e+3","0.5E-2",R"([0,-1.2e3,{"x":0.0}])"})
        assert(parseDiscordJoin(numericEvent(n))==invite);
    for(auto n:{"","-","01","-01","+1",".5","1.","1e","1e+","1e-","nan","inf","Infinity","--1","1..0","1f","[1,01]"})
        assert(!parseDiscordJoin(numericEvent(n)));
    assert(!parseDiscordJoin(numericEvent(std::string(129,'9'))));
    assert(!parseDiscordJoin(event+"{}")&&!parseDiscordJoin("{\"evt\":\"ACTIVITY_JOIN\",\"data\":{\"secret\":\"bad\"}}"));
    auto discord=discordFrame(0,discordHandshake());assert(discord.size()==8+discordHandshake().size()&&discord[0]==0);
    auto activity=discordActivity(invite,3,100,1);
    assert(activity.find(makeJoinSecret(invite))!=std::string::npos&&activity.find("[3,4]")!=std::string::npos);
    assert(discordActivity(invite,5,100,1).empty()&&!discordSubscribe(2).empty());
    DiscordRpc rpc;
    assert(!rpc.active()&&!rpc.publish(invite,2,100,1)&&!rpc.takeJoin());
#if !defined(_WIN32) && !defined(SCALE_SANDBOX_NO_AF_UNIX)
    // Private synthetic local Discord socket; never connect to the user's app.
    char dir[]="/tmp/scale-discord-test-XXXXXX";assert(mkdtemp(dir));
    const std::string socketPath=std::string(dir)+"/discord-ipc-0";
    int server=socket(AF_UNIX,SOCK_STREAM,0);assert(server>=0);
    sockaddr_un fixture{};fixture.sun_family=AF_UNIX;
    std::memcpy(fixture.sun_path,socketPath.c_str(),socketPath.size()+1);
    assert(bind(server,reinterpret_cast<const sockaddr*>(&fixture),sizeof(fixture))==0);
    assert(listen(server,1)==0&&rpc.connectEndpoint(socketPath));
    int connection=accept(server,nullptr,nullptr);assert(connection>=0);
    assert(rpc.subscribe(2)&&rpc.publish(invite,3,100,3));rpc.pump();
    std::array<char,4096> rpcWire{};
    auto n=recv(connection,rpcWire.data(),rpcWire.size(),MSG_DONTWAIT);
    assert(n>0);
    std::string_view wireText(rpcWire.data(),std::size_t(n));
    assert(wireText.find(DiscordApplicationId)!=std::string_view::npos);
    assert(wireText.find("ACTIVITY_JOIN")!=std::string_view::npos&&wireText.find(makeJoinSecret(invite))!=std::string_view::npos);
    auto eventFrame=discordFrame(1,event);
    // Fragmented IPC response must be reassembled and validate the join event.
    assert(send(connection,eventFrame.data(),5,0)==5);rpc.pump();assert(!rpc.takeJoin());
    assert(send(connection,eventFrame.data()+5,eventFrame.size()-5,0)==static_cast<long>(eventFrame.size()-5));
    rpc.pump();assert(rpc.takeJoin()==invite);
    auto ping=discordFrame(3,"ping");assert(send(connection,ping.data(),ping.size(),0)==static_cast<long>(ping.size()));
    rpc.pump();rpc.pump();n=recv(connection,rpcWire.data(),rpcWire.size(),MSG_DONTWAIT);
    assert(n==12&&rpcWire[0]==4&&std::string_view(rpcWire.data()+8,4)=="ping");
    rpc.close();close(connection);close(server);unlink(socketPath.c_str());rmdir(dir);
#endif
    assert(!parseJoinSecret("sc1/127.0.0.1:0/abc")&&!parseJoinSecret("sc1/127.0.0.1:1234/0"));
    assert(discovery.discover({0x7f000001,0},endpoint,33));
    for(unsigned i=1;i<30;++i){lobby.pump(i);discovery.pump(i);std::this_thread::sleep_for(1ms);}
    assert(discovery.discovered().size()==1&&discovery.discovered()[0].address==endpoint);
    assert(discovery.discovered()[0].lobby_name=="Axl's World"&&discovery.discovered()[0].host_name=="Axl");
    assert(discovery.discovered()[0].maxPlayers==4&&discovery.discovered()[0].listed);
    assert(first.join({0x7f000001,0},invite,1,30));
    assert(second.join({0x7f000001,0},invite,2,30));
    assert(discovery.joinDiscovered(endpoint,30));
    assert(wrong.join({0x7f000001,0},{endpoint,12345},5,30));
    for(unsigned i=30;i<1000;i+=10){first.pump(i);second.pump(i);discovery.pump(i);wrong.pump(i);lobby.pump(i);std::this_thread::sleep_for(1ms);}
    assert(lobby.slots().size()==3&&first.ownSlot()&&second.ownSlot()&&discovery.ownSlot());
    assert(lobby.info().player_count==4);
    assert(first.ownSlot()!=second.ownSlot()&&second.ownSlot()!=discovery.ownSlot()&&first.ownSlot()!=discovery.ownSlot());
    assert(wrong.state()==LobbyState::Joining);
    assert(extra.join({0x7f000001,0},invite,4,1000));
    assert(lobby.queue(second.ownSlot(),Channel::Control,payload(42),1000));
    assert(first.queue(0,Channel::Voice,payload(43),1000));
    for(unsigned i=1000;i<1500;i+=10){extra.pump(i);lobby.pump(i);first.pump(i);second.pump(i);discovery.pump(i);std::this_thread::sleep_for(1ms);}
    assert(extra.state()==LobbyState::Joining);
    auto joined=second.take(0);assert(joined&&number(joined->payload)==42);
    assert(!first.take(0)&&!discovery.take(0));
    auto voice=lobby.take(first.ownSlot());assert(voice&&voice->channel==Channel::Voice&&number(voice->payload)==43);
    assert(!lobby.take(second.ownSlot()));
    first.close(); extra.close(); wrong.close();
    for(unsigned i=1500;i<18000;i+=100){lobby.pump(i);second.pump(i);discovery.pump(i);}
    assert(lobby.slots().size()==2);
    assert(first.join({0x7f000001,0},invite,1,18000));
    for(unsigned i=18000;i<19000;i+=10){first.pump(i);lobby.pump(i);second.pump(i);discovery.pump(i);}
    assert(first.state()==LobbyState::Connected&&lobby.slots().size()==3);
    // Hot-join transfers an exact large world snapshot with reliable backpressure
    // while existing peers remain connected. It is never written to disk.
    Bytes world(180000);for(std::size_t i=0;i<world.size();++i)world[i]=uint8_t(i*17+5);
    WorldSend sendWorld;WorldReceive receiveWorld;
    assert(sendWorld.begin(1,world));
    std::optional<Bytes> synchronized;
    for(uint64_t now=19000;now<25000&&!synchronized;now+=10){
        while(auto b=sendWorld.next()){
            if(!lobby.queue(first.ownSlot(),Channel::Control,*b,now))break;
            sendWorld.accepted();
        }
        lobby.pump(now);first.pump(now);second.pump(now);discovery.pump(now);
        while(auto p=first.take(0))assert(receiveWorld.accept(p->payload));
        synchronized=receiveWorld.take();
    }
    assert(synchronized&&*synchronized==world&&sendWorld.done()&&receiveWorld.committed()==1);
    assert(lobby.slots().size()==3);
    SnapshotTrack track;
    assert(track.accept({100,0,0,0,1.5}));
    assert(track.accept({200,10,20,30,0.0234375}));
    auto mid=track.sample(150);assert(mid&&mid->x==5&&mid->y==10&&mid->z==15&&std::abs(mid->height-0.1875)<1e-9);
    assert(!track.accept({150,0,0,0,1.5})&&!track.accept({250,0,0,0,-1}));
    assert(track.accept({300,20,40,60,0.00146484375}));
    assert(track.sample(350)->height==0.00146484375);
    lobby.close(); first.close();second.close();third.close();discovery.close();
    assert(!lobby.local()&&!first.local());
    // Deterministic loss, duplication, jitter and reordering across reliable control
    // and independent sequenced snapshots/voice.
    Peer host(77),client(77);
    struct Flight {uint64_t arrival;bool toHost;Bytes bytes;};
    std::vector<Flight> inFlight;
    std::mt19937 random(123456);
    unsigned queued=0, received=0, latestSnapshot=0, latestVoice=0;
    auto drain=[&](Peer& p,bool toHost,uint64_t now){
        while(auto bytes=p.takeWire()){
            if(random()%5==0)continue;
            inFlight.push_back({now+random()%80,toHost,*bytes});
            if(random()%7==0)inFlight.push_back({now+random()%120,toHost,*bytes});
        }
    };
    for(uint64_t now=1;now<18000;now+=10){
        if(queued<512&&host.queue(Channel::Control,payload(queued+1),now))++queued;
        if(now<5000){host.queue(Channel::Snapshot,payload(unsigned(now)),now);host.queue(Channel::Voice,payload(unsigned(now)),now);}
        host.tick(now);client.tick(now);drain(host,false,now);drain(client,true,now);
        std::shuffle(inFlight.begin(),inFlight.end(),random);
        for(std::size_t i=0;i<inFlight.size();){
            auto& f=inFlight[i];
            if(f.arrival<=now){
                (f.toHost?host:client).ingest(f.bytes,now);
                f=std::move(inFlight.back());inFlight.pop_back();
            }else ++i;
        }
        while(auto p=client.takeMessage()){
            auto n=number(p->payload);
            if(p->channel==Channel::Control)assert(n==++received);
            if(p->channel==Channel::Snapshot){assert(n>latestSnapshot);latestSnapshot=n;}
            if(p->channel==Channel::Voice){assert(n>latestVoice);latestVoice=n;}
        }
    }
    assert(queued==512&&received==512&&host.outstanding()==0);
    assert(latestSnapshot>4500&&latestVoice>4500&&host.metrics().resent>0&&host.metrics().rttMs>0);
    assert(!client.expired(18000)&&client.expired(34000));
    // Foreign session and malformed/truncated datagrams cannot mutate delivery.
    client.ingest(encode({Channel::Control,Kind::Data,78,513,payload(513)}),18001);
    assert(!client.takeMessage()&&client.metrics().rejected==1);
    for(unsigned i=0;i<25000;++i){
        Bytes junk(random()%1300);
        for(auto& x:junk)x=uint8_t(random());
        if(auto p=decode(junk))assert(encode(*p)==junk);
    }
    for(std::size_t n=0;n<wire.size();++n)assert(!decode(std::span(wire).first(n)));
    auto modified=wire;modified[5]=255;assert(!decode(modified));
    modified=wire;modified[22]=1;assert(!decode(modified));
    std::cout<<"UDP loopback, 512 ordered controls with 20% loss, isolated snapshots/voice, 25000 fuzz datagrams, timeout and idle socket: PASS\n";
}
