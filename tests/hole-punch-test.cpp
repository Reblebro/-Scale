// Coordinated UDP hole-punching wire behavior and bounded retransmission.
#include "../src/net-lobby.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace scale::net;
using namespace std::chrono_literals;
namespace {
Bytes punchWire(uint64_t nonce,bool reply=false){
    Bytes b{'S','C','J',1,5,0,uint8_t(reply?1:0),0};
    for(int i=7;i>=0;--i)b.push_back(uint8_t(nonce>>(i*8)));
    for(int i=0;i<16;++i)b.push_back(0);
    return b;
}
uint64_t wireNonce(const Bytes& b){
    uint64_t n=0;assert(b.size()==32);
    for(unsigned i=0;i<8;++i)n=(n<<8)|b[8+i];
    return n;
}
}
int main(){
    Lobby host;
    assert(!host.punch({0x7f000001,1},1)&&!host.armPunch({0x7f000001,1},1,1));
    assert(host.host({0x7f000001,0},77,true,false));
    const auto hostAddress=*host.local();
    UdpSocket sender;
    assert(sender.open({0x7f000001,0}));
    const auto senderAddress=*sender.local();
    // Host replies to a Punch request with a Punch reply carrying same nonce.
    const uint64_t nonce=0x1122334455667788ULL;
    assert(sender.send(hostAddress,punchWire(nonce)));
    bool gotReply=false;
    for(unsigned i=0;i<100&&!gotReply;++i){
        host.pump(100+i*10);
        if(auto d=sender.receive()){
            gotReply=true;
            assert(d->source==hostAddress&&d->bytes==punchWire(nonce,true));
            assert(wireNonce(d->bytes)==nonce);
        }
        std::this_thread::sleep_for(1ms);
    }
    assert(gotReply);
    // Replies (flag 1) must never create reply loops.
    assert(sender.send(hostAddress,punchWire(nonce,true)));
    std::this_thread::sleep_for(5ms);
    host.pump(5000);
    assert(!sender.receive());
    // Per-pump reply amplification is bounded to 64.
    for(unsigned i=0;i<100;++i)assert(sender.send(hostAddress,punchWire(nonce+i)));
    std::this_thread::sleep_for(20ms);
    host.pump(6000);
    unsigned replies=0;
    while(auto d=sender.receive()){
        assert(d->bytes.size()==32&&d->bytes[6]==1);
        ++replies;
    }
    assert(replies==64);
    // Joining Lobby retransmits bounded Punch requests while waiting.
    Lobby guest;
    assert(!guest.armPunch(senderAddress,1,10));
    assert(guest.prepare({0x7f000001,0}));
    assert(!guest.armPunch({0,1},1,10));
    assert(guest.join({0,0},{hostAddress,77},nonce,10));
    // Use senderAddress as a sink for retransmitted punches.
    assert(guest.armPunch(senderAddress,0x99,100,700));
    assert(guest.punchActive());
    unsigned punches=0;
    uint64_t now=100;
    for(unsigned i=0;i<80;++i){
        now+=20;guest.pump(now);
        while(auto d=sender.receive()){
            if(d->bytes.size()==32&&d->bytes[4]==5&&d->bytes[6]==0){
                assert(wireNonce(d->bytes)==0x99);
                ++punches;
            }
        }
        std::this_thread::sleep_for(1ms);
    }
    assert(punches>=3&&punches<=8&&!guest.punchActive());
    assert(guest.punch(senderAddress,0xaa));
    guest.cancelPunch();
    host.close();guest.close();sender.close();
    std::cout<<"PASS hole-punching: punch/reply wire, loop suppression, 64 reply cap, bounded retransmit and expiry\n";
}
