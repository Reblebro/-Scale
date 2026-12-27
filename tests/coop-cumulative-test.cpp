#include "../src/net-session.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <random>
#include <thread>
using namespace scale;
using namespace scale::net;
using namespace scale::voice;
int main(){
    Key key{};for(unsigned i=0;i<key.size();++i)key[i]=uint8_t(i+19);
    Pcm fixture{};for(unsigned i=0;i<fixture.size();++i)fixture[i]=int16_t(int(i%64)*300-9600);
    const auto decoded=voice::decode(voice::encode(fixture));assert(decoded);
    Session offline;
    assert(!offline.socketOpen()&&!offline.ready()&&!offline.enableVoice(key)&&
        !offline.submitVoice(fixture,1)&&!offline.takeVoice());
    SecureVoice encrypt,decrypt;
    assert(encrypt.enable(key,1234)&&decrypt.enable(key,1234));
    auto valid=encrypt.seal(2,fixture,3,true);assert(!valid.empty());
    for(std::size_t i=0;i<valid.size();++i)for(unsigned bit=0;bit<8;++bit){
        auto bad=valid;bad[i]^=uint8_t(1u<<bit);assert(!decrypt.open(bad,2));
    }
    auto good=decrypt.open(valid,2);assert(good&&good->route==3&&good->echoAllowed&&good->pcm==*decoded);
    assert(!decrypt.open(valid,2));wipePcm(good->pcm);
    std::mt19937 rng(20261225);
    for(unsigned i=0;i<25000;++i){
        Bytes junk(rng()%1301);
        for(auto& b:junk)b=uint8_t(rng());
        if(auto packet=net::decode(junk))assert(net::encode(*packet)==junk);
        assert(!decrypt.open(junk));
        if(auto pcm=voice::decode(junk))wipePcm(*pcm);
    }
    Jitter jitter;
    for(unsigned burst=0;burst<200;++burst){
        Frame f{};f.slot=1;f.prefix[0]=uint8_t(burst+1);f.pcm=fixture;
        const uint64_t base=1+uint64_t(burst)*1000;
        for(unsigned n=1;n<=18;++n){
            f.counter=n;jitter.push(f,base+20*n);assert(jitter.queued()<=12);
        }
        assert(jitter.queued()==12);
        for(unsigned n=0;n<12;++n){
            auto pcm=jitter.pull(base+360+20*n);assert(pcm);wipePcm(*pcm);
        }
        assert(jitter.queued()==0);
        jitter.reset();assert(!jitter.pull(base+990)&&jitter.queued()==0);
    }
    // Four actual IPv4 peers. No real microphones, external hosts or disk.
    Session h,a,b,c;Avatar hv{0,{10,32,10},0,0,1.5},av=hv,bv=hv,cv=hv;
    h.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(h.host({0x7f000001,0},1234,false,false)&&h.publishWorld({77,{},{}}));
    Invite invite{*h.local(),1234};
    assert(a.join({0x7f000001,0},invite,11,1)&&b.join({0x7f000001,0},invite,12,1)&&c.join({0x7f000001,0},invite,13,1));
    uint64_t now=1;
    auto pump=[&](unsigned steps,uint64_t step=10,bool withA=true){
        for(unsigned i=0;i<steps;++i){
            now+=step;h.tick(now,hv);if(withA)a.tick(now,av);b.tick(now,bv);c.tick(now,cv);
            if(auto x=a.takeCorrection())av=*x;
            if(auto x=b.takeCorrection())bv=*x;
            if(auto x=c.takeCorrection())cv=*x;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    pump(100);assert(a.ready()&&b.ready()&&c.ready());
    assert(h.voiceEnabled()&&h.automaticVoice()&&a.voiceEnabled()&&a.automaticVoice()&&
        b.voiceEnabled()&&b.automaticVoice()&&c.voiceEnabled()&&c.automaticVoice());
    auto source=a.localSlot();assert(source<4&&source>0);
    for(unsigned n=0;n<80;++n){assert(a.submitVoice(fixture,now));pump(3);}
    auto drain=[&](Session& s){
        unsigned count=0;uint64_t prev=0;
        while(auto f=s.takeVoice()){assert(f->slot==source&&f->counter>prev&&f->pcm==*decoded);
            prev=f->counter;wipePcm(f->pcm);++count;assert(count<=24);}
        assert(count==24&&prev==80);
    };
    drain(h);drain(b);drain(c);
    for(unsigned n=0;n<30;++n){assert(a.submitVoice(fixture,now));pump(3);}
    const auto priorEpoch=h.scene().radios.units[source].epoch;
    a.close();pump(170,100,false);
    assert(!h.roster()[source]&&!b.roster()[source]&&!c.roster()[source]);
    assert(h.scene().radios.units[source].epoch!=priorEpoch);
    assert(!h.takeVoice()&&!b.takeVoice()&&!c.takeVoice());
    // New identity must not inherit PCM or consent in the old slot.
    assert(a.join({0x7f000001,0},invite,14,now));pump(100);
    assert(a.ready()&&a.localSlot()==source&&a.voiceEnabled()&&a.automaticVoice());
    assert(a.submitVoice(fixture,now));pump(8);
    for(auto* s:{&h,&b,&c}){auto f=s->takeVoice();assert(f&&f->slot==source&&f->counter==1&&!f->echoAllowed);wipePcm(f->pcm);assert(!s->takeVoice());}
    // Abrupt host loss is not a voice opt-in. All guest keys and queues are cleared.
    h.close();now+=PeerTimeoutMs+500;
    for(auto* s:{&a,&b,&c}){
        s->tick(now,hv);
        assert(s->state()==LobbyState::Disconnected&&!s->ready()&&!s->socketOpen()&&!s->voiceEnabled()&&!s->takeVoice());
        assert(!s->enableVoice(key)&&!s->submitVoice(fixture,now));
        s->close();
    }
    wipeKey(key);wipePcm(fixture);
    std::cout<<"PASS cumulative co-op stress: 25000 malformed packets, "<<valid.size()*8
             <<" authenticated bit flips, 200 bounded jitter bursts, 24-frame queues, four-peer slot reuse and fail-closed timeout\n";
}
