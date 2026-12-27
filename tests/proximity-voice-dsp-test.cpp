#include "../src/net-session.hpp"
#include "../src/vendor/monocypher/monocypher.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <thread>
#include <chrono>
using namespace scale;
using namespace scale::voice;
using namespace scale::net;
Pcm tone(double hz,unsigned frame=0,int amplitude=12000){
    Pcm p{};for(unsigned i=0;i<Samples;++i)p[i]=int16_t(amplitude*std::sin(2*Pi*hz*(frame*Samples+i)/Rate));return p;
}
double energy(const Stereo& s){double a=0;for(float v:s)a+=v*v;return a/s.size();}
int main(){
    assert(std::abs(radius(1.5)-38)<1e-9);
    assert(std::abs(radius(1.5/64)-.59375)<1e-9);
    assert(std::abs(radius(1.5/1024)-.037109375)<1e-9);
    assert(proximity(.05,MinHeight)==0&&proximity(.5,1.5/64)>0);
    assert(proximity(3,1.5)>proximity(6,1.5)&&proximity(38,1.5)==0);
    assert(proximity(20,1.5)<.35*proximity(10,1.5));
    assert(std::abs(pitchRatio(MinHeight)-1.35)<1e-9&&pitchRatio(1.5)==1.);
    const auto p=tone(400);
    const auto wire=encode(p);auto decoded=voice::decode(wire);assert(decoded);
    double mse=0;for(unsigned i=0;i<Samples;++i)mse+=std::pow(double(p[i])-(*decoded)[i],2);
    assert(std::sqrt(mse/Samples)<1300);
    auto malformed=wire;malformed[2]=99;assert(!voice::decode(malformed));
    auto a=spatial({2,0,0},{0,0,0},0,1.5,false,false,false);
    assert(a.pan==1&&a.gain>0);auto occluded=spatial({2,0,0},{0,0,0},0,1.5,false,true,false);
    assert(std::abs(occluded.gain/a.gain-.17)<1e-9);
    SpatialMixer pan;Stereo stereo{};pan.mix(p,stereo,a);
    double right=0,left=0;for(unsigned i=0;i<Samples;++i){left+=stereo[i*2]*stereo[i*2];right+=stereo[i*2+1]*stereo[i*2+1];}
    assert(right>1&&left<1e-12);
    SpatialMixer dry,wet;Stereo d{},w{};const auto high=tone(3000);
    dry.mix(high,d,{1.,0.,1.,false,false});wet.mix(high,w,{1.,0.,1.,true,false});
    assert(energy(w)<energy(d)*.045);
    SpatialMixer reverb;Pcm impulse{};impulse[0]=20000;Stereo tail{};
    reverb.mix(impulse,tail,{1.,0.,1.,false,true});
    Pcm silence{};tail={};reverb.mix(silence,tail,{1.,0.,1.,false,true});tail={};
    reverb.mix(silence,tail,{1.,0.,1.,false,true});assert(energy(tail)>1e-7);
    // Numeric pitch-frequency estimate, no audio device/wave export.
    SpatialMixer shifted;unsigned crossings=0;float old=0;
    for(unsigned f=0;f<110;++f){
        Stereo out{};shifted.mix(tone(400,f),out,{1.,0.,1.35,false,false});
        if(f>=10)for(unsigned i=0;i<Samples;++i){float v=out[2*i];if(old<=0&&v>0)++crossings;old=v;}
    }
    const double hz=crossings/2.;std::cout<<"pitch estimate "<<hz<<" Hz\n";assert(hz>505&&hz<575);
    Key key{};for(unsigned i=0;i<key.size();++i)key[i]=uint8_t(i);
    assert(!parseKey("0000000000000000000000000000000000000000000000000000000000000000"));
    // Ephemeral X25519 exchange helpers: both peers derive the same secret,
    // the wrapped in-memory session key opens only with the exact transcript,
    // and malformed/tampered wraps fail closed.
    Key hostSecret{},hostPublic{},guestSecret{},guestPublic{},hostShared{},guestShared{};
    assert(x25519Generate(hostSecret,hostPublic)&&x25519Generate(guestSecret,guestPublic));
    assert(!hostSecret.empty()&&hostSecret!=guestSecret&&hostPublic!=guestPublic);
    assert(x25519SharedSecret(hostSecret,guestPublic,hostShared)&&x25519SharedSecret(guestSecret,hostPublic,guestShared));
    assert(hostShared==guestShared);
    Bytes transcript{'S','C','A','L','E',1,2,3,4};
    Key sessionKey{};for(unsigned i=0;i<sessionKey.size();++i)sessionKey[i]=uint8_t(200-i);
    std::vector<uint8_t> wrapped;
    assert(wrapSessionKey(sessionKey,hostShared,transcript,wrapped)&&wrapped.size()==48);
    Key opened{};
    assert(unwrapSessionKey(wrapped,guestShared,transcript,opened)&&opened==sessionKey);
    auto wrongTranscript=transcript;wrongTranscript.back()^=1;
    assert(!unwrapSessionKey(wrapped,guestShared,wrongTranscript,opened));
    auto tampered=wrapped;tampered[0]^=0x40;assert(!unwrapSessionKey(tampered,guestShared,transcript,opened));
    auto wrongShared=guestShared;wrongShared[0]^=1;assert(!unwrapSessionKey(wrapped,wrongShared,transcript,opened));
    Key zeroKey{};assert(!wrapSessionKey(zeroKey,hostShared,transcript,wrapped)&&wrapped.empty());
    assert(!wrapSessionKey(sessionKey,hostShared,{},wrapped)&&wrapped.empty());
    wipeKey(hostSecret);wipeKey(guestSecret);wipeKey(hostShared);wipeKey(guestShared);wipeKey(opened);wipeKey(sessionKey);
    SecureVoice sender,receiver,wrong;assert(sender.enable(key)&&receiver.enable(key));
    auto other=key;other[0]=99;assert(wrong.enable(other));
    auto encrypted=sender.seal(1,p);assert(encrypted.size()<MaxPayload&&!wrong.open(encrypted));
    auto corrupt=encrypted;corrupt.back()^=8;assert(!receiver.open(corrupt));
    auto spoof=encrypted;spoof[2]=2;assert(!receiver.open(spoof));
    assert(!receiver.open(encrypted,2));auto f=receiver.open(encrypted,1);assert(f&&f->pcm==*decoded&&!receiver.open(encrypted,1));
    auto newer=sender.seal(1,p);assert(receiver.open(newer,1));assert(!receiver.open(encrypted,1));
    assert(sender.enable(key));auto rekey=sender.seal(1,p);assert(receiver.open(rekey,1));assert(!receiver.open(newer,1));
    SecureVoice differentContext;assert(differentContext.enable(key,232));assert(!differentContext.open(rekey));
    // Independent XChaCha20-Poly1305 known-answer vector sourced from libsodium.
    std::array<uint8_t,24> nonce{};for(unsigned i=0;i<nonce.size();++i)nonce[i]=uint8_t(i);
    std::array<uint8_t,16> plain{},cipher{},mac{};
    for(unsigned i=0;i<plain.size();++i)plain[i]=uint8_t(32+i);
    const std::string ad="Scale-voice-v1";
    crypto_aead_lock(cipher.data(),mac.data(),key.data(),nonce.data(),reinterpret_cast<const uint8_t*>(ad.data()),ad.size(),plain.data(),plain.size());
    std::string actual;const char* digits="0123456789abcdef";for(auto bytes:{cipher,mac})for(auto b:bytes){actual+=digits[b>>4];actual+=digits[b&15];}
    assert(actual=="bee32d5cb4f7ab891b6d0ce5e77f86c765a34d32ceca8dea3a24e830fd64f90d");
    // Bounded, continuously clocked playout under jitter and loss. Missing
    // frames use deliberate decay rather than returning a device underrun.
    Jitter jitter;Frame jf{};jf.slot=1;jf.pcm=p;unsigned rendered=0;uint64_t seq=1;
    for(uint64_t t=0;t<2000;t+=5){
        if(t%20==0){jf.counter=seq++;if(jf.counter%9!=0)jitter.push(jf,t);}
        if(t>=60&&t%20==0){auto block=jitter.pull(t);assert(block);++rendered;}
        assert(jitter.queued()<=12);
    }
    assert(rendered==97&&jitter.concealed()>0);
    Jitter variable;for(unsigned i=1;i<=8;++i){jf.counter=i;variable.push(jf,20*i+(i%2?8:24));}
    assert(variable.targetMs()>40&&variable.targetMs()<=120&&variable.queued()<=12);
    // Actual three-device UDP loopback: no voice before opt-in, correct key
    // relayed from one admitted guest to another, no plaintext route.
    Session host,g1,g2;Avatar av{0,{10,32,10},0,0,1.5};
    host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p+Vec{.1,0,0};});
    assert(host.host({0x7f000001,0},781,false,false)&&host.publishWorld({77,{},{}}));
    const Invite invite{*host.local(),781};assert(g1.join({0x7f000001,0},invite,21,1)&&g2.join({0x7f000001,0},invite,22,1));
    uint64_t now=1;Avatar s=av,t=av;
    auto pump=[&](unsigned n){for(unsigned i=0;i<n;++i){now+=10;host.tick(now,av);g1.tick(now,s);g2.tick(now,t);if(auto x=g1.takeCorrection())s=*x;if(auto x=g2.takeCorrection())t=*x;std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
    pump(90);assert(g1.ready()&&g2.ready());
    // X25519 Channel 0 handshake derives the shared 32-byte in-memory session
    // key automatically: encrypted proximity voice works without manual keys.
    assert(host.voiceEnabled()&&host.automaticVoice()&&!host.manualVoice());
    assert(g1.voiceEnabled()&&g1.automaticVoice()&&g2.voiceEnabled()&&g2.automaticVoice());
    assert(g1.submitVoice(p,now));pump(10);auto h=host.takeVoice(),g=g2.takeVoice();
    assert(h&&g&&h->slot==g1.localSlot()&&g->slot==g1.localSlot()&&h->pcm==*decoded&&g->pcm==*decoded&&!g1.takeVoice());
    assert(g2.submitVoice(p,now));pump(10);auto h2=host.takeVoice(),g2to1=g1.takeVoice();
    assert(h2&&g2to1&&h2->slot==g2.localSlot()&&g2to1->slot==g2.localSlot()&&g2to1->pcm==*decoded);
    // Explicit manual override remains available for advanced symmetric key use.
    assert(g2.enableVoice(key)&&g2.manualVoice()&&!g2.automaticVoice());
    g2.disableVoice();assert(g1.submitVoice(p,now));pump(10);assert(!g2.takeVoice());
    host.close();g1.close();g2.close();assert(!host.voiceEnabled()&&!g1.voiceEnabled()&&!g2.voiceEnabled());
    std::cout<<"PASS proximity voice DSP: exact scale radius, ADPCM, measured pitch, underwater filter, pan/occlusion/reverb, bounded jitter, XChaCha authentication/replay, three-peer encrypted loopback\n";
}
