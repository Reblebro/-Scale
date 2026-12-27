// Ephemeral X25519 voice-key exchange and automatic session key derivation.
#include "../src/net-session.hpp"
#include "../src/voice-engine.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace scale;
using namespace scale::net;
using namespace scale::voice;
using namespace std::chrono_literals;
int main(){
    Key aSec{},aPub{},bSec{},bPub{},sa{},sb{};
    assert(x25519Generate(aSec,aPub)&&x25519Generate(bSec,bPub));
    assert(aSec!=bSec&&aPub!=bPub);
    assert(x25519SharedSecret(aSec,bPub,sa)&&x25519SharedSecret(bSec,aPub,sb));
    assert(sa==sb);
    Key badShared{},zero{};
    assert(!x25519SharedSecret(aSec,zero,badShared));
    assert(!x25519SharedSecret(bSec,zero,badShared));
    Key session{};for(unsigned i=0;i<session.size();++i)session[i]=uint8_t(7+i);
    const Bytes transcript{'S','c','a','l','e','-','K','e','x',1,2,3};
    std::vector<uint8_t> wrapped,other;
    assert(wrapSessionKey(session,sa,transcript,wrapped)&&wrapped.size()==48);
    Key opened{};
    assert(unwrapSessionKey(wrapped,sb,transcript,opened)&&opened==session);
    // Wrong transcript, tampered wrap, wrong shared key, zero inputs all fail.
    auto wrong=transcript;wrong.back()^=1;
    Key unchanged{};unchanged.fill(0xcc);
    assert(!unwrapSessionKey(wrapped,sb,wrong,unchanged));
    assert(std::all_of(unchanged.begin(),unchanged.end(),[](uint8_t b){return b==0;}));
    for(std::size_t i=0;i<wrapped.size();++i){
        auto copy=wrapped;copy[i]^=uint8_t(1u<<(i%8));
        Key rejected{};rejected.fill(0xaa);
        assert(!unwrapSessionKey(copy,sb,transcript,rejected));
        assert(std::all_of(rejected.begin(),rejected.end(),[](uint8_t b){return b==0;}));
    }
    Key wrongShared=sa;wrongShared[0]^=1;
    assert(!unwrapSessionKey(wrapped,wrongShared,transcript,opened));
    assert(!unwrapSessionKey(std::span<const uint8_t>(wrapped).subspan(0,47),sb,transcript,opened));
    assert(!wrapSessionKey(zero,sa,transcript,other));
    assert(!wrapSessionKey(session,zero,transcript,other));
    assert(!wrapSessionKey(session,sa,{},other));
    assert(!unwrapSessionKey(wrapped,zero,transcript,opened));
    // Same shared secret but different transcript yields a different wrap.
    auto alt=transcript;alt[0]^=2;
    assert(wrapSessionKey(session,sa,alt,other)&&other!=wrapped);
    assert(!unwrapSessionKey(other,sb,transcript,opened));

    // Automatic handshake over a real loopback Session pair; host owns key.
    Session host,guest;
    Avatar a{0,{0,30,0},0,0,1.5},g=a;
    host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(!host.voiceKeyReady());
    assert(host.host({0x7f000001,0},1234,true,false)&&host.publishWorld({55,{},{}}));
    assert(host.voiceKeyReady()&&host.automaticVoice()&&!host.manualVoice());
    assert(guest.join({0x7f000001,0},{*host.local(),1234},99,1));
    uint64_t now=1;
    for(unsigned i=0;i<120;++i){
        now+=10;host.tick(now,a);guest.tick(now,g);
        if(auto c=guest.takeCorrection())g=*c;
        std::this_thread::sleep_for(1ms);
    }
    assert(host.ready()&&guest.ready());
    assert(guest.voiceKeyReady()&&guest.voiceEnabled()&&guest.automaticVoice());
    // Guest-derived key matches host's session key: synthetic PCM roundtrips.
    Pcm pcm{};pcm.fill(512);
    assert(guest.submitVoice(pcm,now));
    bool heard=false;
    for(unsigned i=0;i<100&&!heard;++i){
        now+=10;host.tick(now,a);guest.tick(now,g);
        while(auto frame=host.takeVoice()){
            if(frame->pcm==pcm)heard=true;
            wipePcm(frame->pcm);
        }
        std::this_thread::sleep_for(1ms);
    }
    assert(heard);
    wipePcm(pcm);
    // Manual override is explicit, revocable and never persisted.
    Key manual{};manual[0]=4;manual[31]=9;
    assert(guest.enableVoice(manual)&&guest.manualVoice()&&!guest.automaticVoice());
    guest.disableVoice();host.close();guest.close();
    assert(!guest.voiceKeyReady()&&!host.voiceKeyReady()&&!host.socketOpen()&&!guest.socketOpen());
    assert(!guest.voiceEnabled()&&!host.voiceEnabled());
    std::cout<<"PASS ephemeral X25519 exchange: shared secret, transcript-bound wrap, tamper/wrong-key rejection and automatic voice\n";
}
