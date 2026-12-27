// RFC 5389 STUN Binding Request / XOR-MAPPED-ADDRESS over the existing game
// UDP socket, including retry, mismatch rejection and fail-closed timeout.
#include "../src/net-lobby.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace scale::net;
using namespace std::chrono_literals;
namespace {
Bytes bindingResponse(const Bytes& request,Address mapped,bool includeMapped=false){
    Bytes response(includeMapped?44:32,0);
    response[0]=0x01;response[1]=0x01;response[2]=0x00;response[3]=includeMapped?24:12;
    response[4]=0x21;response[5]=0x12;response[6]=0xA4;response[7]=0x42;
    for(unsigned i=0;i<12&&i+8<request.size();++i)response[8+i]=request[8+i];
    response[20]=0x00;response[21]=0x20;response[22]=0x00;response[23]=0x08;
    response[24]=0;response[25]=1;
    const uint16_t xport=uint16_t(mapped.port^0x2112);
    response[26]=uint8_t(xport>>8);response[27]=uint8_t(xport&255);
    const uint32_t xip=mapped.ip^0x2112A442u;
    response[28]=uint8_t(xip>>24);response[29]=uint8_t((xip>>16)&255);
    response[30]=uint8_t((xip>>8)&255);response[31]=uint8_t(xip&255);
    if(includeMapped){
        // MAPPED-ADDRESS fallback attribute (0x0001)
        response[32]=0x00;response[33]=0x01;response[34]=0x00;response[35]=0x08;
        response[36]=0;response[37]=1;
        response[38]=uint8_t(mapped.port>>8);response[39]=uint8_t(mapped.port&255);
        response[40]=uint8_t(mapped.ip>>24);response[41]=uint8_t((mapped.ip>>16)&255);
        response[42]=uint8_t((mapped.ip>>8)&255);response[43]=uint8_t(mapped.ip&255);
    }
    return response;
}
}
int main(){
    Lobby offline;
    assert(!offline.stun({0x7f000001,3478},1)&&offline.stunPending()==false&&!offline.mappedAddress());
    assert(offline.prepare({0x7f000001,0}));
    assert(!offline.stun({0,3478},1)&&!offline.stun({0x7f000001,0},1));
    offline.close();
    UdpSocket server;
    assert(server.open({0x7f000001,0}));
    const Address serverAddress=*server.local();
    std::atomic<int> requests{0},mode{0};
    const Address mapped{0xcb007107,54321}; // 203.0.113.7
    std::atomic<bool> stop{false};
    std::thread responder([&]{
        while(!stop){
            auto packet=server.receive();
            if(!packet){std::this_thread::sleep_for(1ms);continue;}
            assert(packet->bytes.size()==20&&packet->bytes[0]==0&&packet->bytes[1]==1&&
                packet->bytes[2]==0&&packet->bytes[3]==0&&packet->bytes[4]==0x21&&
                packet->bytes[5]==0x12&&packet->bytes[6]==0xA4&&packet->bytes[7]==0x42);
            const int n=++requests;
            if(mode==0){
                // Ignore the first attempt, answer the retry.
                if(n==1)continue;
                server.send(packet->source,bindingResponse(packet->bytes,mapped));
            }else if(mode==1){
                // Reply with a stale transaction id first; client must reject.
                auto bad=packet->bytes;bad[8]^=0x40;
                server.send(packet->source,bindingResponse(bad,mapped));
            }else if(mode==2){
                server.send(packet->source,bindingResponse(packet->bytes,mapped,true));
            }
            // mode 3: silent timeout
        }
    });
    Lobby lobby;
    assert(lobby.prepare({0x7f000001,0}));
    assert(lobby.stun(serverAddress,1000)&&lobby.stunPending());
    uint64_t now=1000;
    for(unsigned i=0;i<200&&!lobby.mappedAddress();++i){
        now+=50;lobby.pump(now);std::this_thread::sleep_for(1ms);
    }
    assert(lobby.mappedAddress()&&*lobby.mappedAddress()==mapped&&!lobby.stunPending());
    assert(requests.load()>=2);
    lobby.close();

    // Stale transaction response is ignored; retries exhaust and fail closed.
    mode=1;requests=0;
    assert(lobby.prepare({0x7f000001,0}));
    assert(lobby.stun(serverAddress,5000));
    for(unsigned i=0;i<5;++i){now+=100;lobby.pump(now);std::this_thread::sleep_for(2ms);}
    assert(!lobby.mappedAddress()&&lobby.stunPending());
    mode=3;requests=0;
    for(unsigned i=0;i<20&&lobby.stunPending();++i){now+=400;lobby.pump(now);std::this_thread::sleep_for(1ms);}
    assert(!lobby.stunPending()&&!lobby.mappedAddress());
    lobby.close();

    // MAPPED-ADDRESS (non-XOR) fallback is still parsed when explicitly sent.
    mode=2;requests=0;
    assert(lobby.prepare({0x7f000001,0}));
    assert(lobby.stun(serverAddress,9000));
    for(unsigned i=0;i<100&&!lobby.mappedAddress();++i){
        now+=20;lobby.pump(now);std::this_thread::sleep_for(1ms);
    }
    assert(lobby.mappedAddress()&&*lobby.mappedAddress()==mapped);
    lobby.close();
    stop=true;responder.join();server.close();
    // resolveAddress supports localhost and rejects invalid ports/names.
    assert(resolveAddress("localhost",34567)&&resolveAddress("localhost",34567)->port==34567);
    assert(!resolveAddress("",34567)&&!resolveAddress("bad host",34567)&&!resolveAddress("127.0.0.1",0));
    std::cout<<"PASS STUN client: RFC 5389 binding, retry, stale transaction rejection, XOR/MAPPED mapping and timeout\n";
}
