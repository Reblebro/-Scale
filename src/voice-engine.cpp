#include "voice-engine.hpp"
#include "vendor/monocypher/monocypher.c"
#include <fstream>
#include <limits>
#include <bit>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#endif
namespace scale::voice {
namespace {
constexpr int steps[]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
constexpr int indices[]={-1,-1,-1,-1,2,4,6,8};
void unpack(unsigned nib,int& pred,int& index){
    const int st=steps[index];int diff=st/8;
    if(nib&1)diff+=st/4;
    if(nib&2)diff+=st/2;
    if(nib&4)diff+=st;
    pred=std::clamp(pred+(nib&8?-diff:diff),-32768,32767);
    index=std::clamp(index+indices[nib&7],0,88);
}
constexpr unsigned Header=28,Tag=16,Wire=Header+Tag+Encoded{}.size();
std::array<uint8_t,Header+8> associated(std::span<const uint8_t> b,uint64_t context){
    std::array<uint8_t,Header+8> ad{};std::copy_n(b.begin(),Header,ad.begin());
    for(unsigned i=0;i<8;++i)ad[Header+i]=uint8_t(context>>(56-8*i));
    return ad;
}
uint64_t counter(std::span<const uint8_t> b){uint64_t n=0;for(unsigned i=20;i<28;++i)n=(n<<8)|b[i];return n;}
}
Encoded encode(const Pcm& input){
    Encoded out{};int pred=input[0],idx=0;
    const auto first=std::bit_cast<uint16_t>(input[0]);out[0]=uint8_t(first>>8);out[1]=uint8_t(first);
    // Estimate initial step from the first sample difference rather than
    // forcing every independent frame to ramp up from a tiny step.
    const int initial=std::abs(int(input[1])-pred);
    while(idx<88&&steps[idx]<initial/2)++idx;
    out[2]=uint8_t(idx);
    for(unsigned i=1;i<Samples;++i){
        int delta=int(input[i])-pred,mag=std::abs(delta);unsigned nib=delta<0?8:0;const int st=steps[idx];
        if(mag>=st){nib|=4;mag-=st;}
        if(mag>=st/2){nib|=2;mag-=st/2;}
        if(mag>=st/4)nib|=1;
        unpack(nib,pred,idx);
        out[4+(i-1)/2]|=uint8_t(nib<<(((i-1)&1)*4));
    }
    return out;
}
std::optional<Pcm> decode(std::span<const uint8_t> wire){
    if(wire.size()!=Encoded{}.size()||wire[2]>88||wire[3]||(wire.back()&0xf0))return {};
    Pcm out{};int pred=std::bit_cast<int16_t>(uint16_t(uint16_t(wire[0])<<8|wire[1])),idx=wire[2];out[0]=int16_t(pred);
    for(unsigned i=1;i<Samples;++i){unpack((wire[4+(i-1)/2]>>(((i-1)&1)*4))&15,pred,idx);out[i]=int16_t(pred);}
    return out;
}
double level(const Pcm& f){double n=0;for(auto x:f){double v=double(x)/32768.;n+=v*v;}return std::sqrt(n/f.size());}
bool secureRandom(std::span<uint8_t> out){
    if(out.empty())return false;
#ifdef _WIN32
    return out.size()<=std::numeric_limits<ULONG>::max()&&BCryptGenRandom(nullptr,out.data(),ULONG(out.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0;
#else
    std::ifstream in("/dev/urandom",std::ios::binary);
    return bool(in.read(reinterpret_cast<char*>(out.data()),std::streamsize(out.size())));
#endif
}
void wipeKey(Key& key) noexcept{crypto_wipe(key.data(),key.size());}
void wipePcm(Pcm& pcm) noexcept{crypto_wipe(pcm.data(),sizeof(pcm));}
namespace {
bool allZero(std::span<const uint8_t> bytes){
    uint8_t n=0;for(auto b:bytes)n|=b;return n==0;
}
void keyedHash(std::span<uint8_t> out,const Key& key,std::span<const uint8_t> message){
    crypto_blake2b_keyed(out.data(),out.size(),key.data(),key.size(),message.data(),message.size());
}
}
bool x25519Generate(Key& secretKey,Key& publicKey){
    if(!secureRandom(secretKey)){wipeKey(secretKey);wipeKey(publicKey);return false;}
    crypto_x25519_public_key(publicKey.data(),secretKey.data());
    if(allZero(publicKey)){wipeKey(secretKey);wipeKey(publicKey);return false;}
    return true;
}
bool x25519SharedSecret(const Key& secretKey,const Key& peerPublicKey,Key& sharedSecret){
    crypto_x25519(sharedSecret.data(),secretKey.data(),peerPublicKey.data());
    if(allZero(sharedSecret)){wipeKey(sharedSecret);return false;}
    return true;
}
bool wrapSessionKey(const Key& sessionKey,const Key& sharedSecret,std::span<const uint8_t> transcript,
                    std::vector<uint8_t>& wrapped){
    wrapped.clear();
    if(allZero(sessionKey)||allZero(sharedSecret)||transcript.empty())return false;
    // Domain-separated wrap key and deterministic nonce derived from the
    // ephemeral ECDH secret and full transcript. The same (key,nonce) pair is
    // only ever used for one transcript because each guest has a fresh
    // ephemeral key.
    static constexpr std::string_view wrapDomain="Scale-VoiceKeyWrap-v1",nonceDomain="Scale-VoiceKeyNonce-v1";
    std::vector<uint8_t> material;material.reserve(wrapDomain.size()+transcript.size());
    material.insert(material.end(),wrapDomain.begin(),wrapDomain.end());
    material.insert(material.end(),transcript.begin(),transcript.end());
    Key wrapKey{};keyedHash(wrapKey,sharedSecret,material);
    std::array<uint8_t,24> nonce{};
    material.assign(nonceDomain.begin(),nonceDomain.end());
    material.insert(material.end(),transcript.begin(),transcript.end());
    keyedHash(nonce,wrapKey,material);
    std::vector<uint8_t> ciphertext(sessionKey.size()),tag(Tag);
    std::array<uint8_t,24> placeNonce{};std::copy(nonce.begin(),nonce.end(),placeNonce.begin());
    std::vector<uint8_t> ad(transcript.begin(),transcript.end());
    crypto_aead_lock(ciphertext.data(),tag.data(),wrapKey.data(),placeNonce.data(),ad.data(),ad.size(),
                     sessionKey.data(),sessionKey.size());
    wrapped.reserve(ciphertext.size()+tag.size());
    wrapped.insert(wrapped.end(),ciphertext.begin(),ciphertext.end());
    wrapped.insert(wrapped.end(),tag.begin(),tag.end());
    crypto_wipe(wrapKey.data(),wrapKey.size());crypto_wipe(nonce.data(),nonce.size());
    crypto_wipe(material.data(),material.size());std::fill(ad.begin(),ad.end(),0);std::fill(ciphertext.begin(),ciphertext.end(),0);
    return wrapped.size()==sessionKey.size()+Tag;
}
bool unwrapSessionKey(std::span<const uint8_t> wrapped,const Key& sharedSecret,std::span<const uint8_t> transcript,
                      Key& sessionKey){
    wipeKey(sessionKey);
    if(wrapped.size()!=sessionKey.size()+Tag||allZero(sharedSecret)||transcript.empty())return false;
    static constexpr std::string_view wrapDomain="Scale-VoiceKeyWrap-v1",nonceDomain="Scale-VoiceKeyNonce-v1";
    std::vector<uint8_t> material;material.reserve(wrapDomain.size()+transcript.size());
    material.insert(material.end(),wrapDomain.begin(),wrapDomain.end());
    material.insert(material.end(),transcript.begin(),transcript.end());
    Key wrapKey{};keyedHash(wrapKey,sharedSecret,material);
    std::array<uint8_t,24> nonce{};
    material.assign(nonceDomain.begin(),nonceDomain.end());
    material.insert(material.end(),transcript.begin(),transcript.end());
    keyedHash(nonce,wrapKey,material);
    std::vector<uint8_t> ad(transcript.begin(),transcript.end());
    std::array<uint8_t,24> placeNonce{};std::copy(nonce.begin(),nonce.end(),placeNonce.begin());
    const bool ok=crypto_aead_unlock(sessionKey.data(),wrapped.data()+sessionKey.size(),wrapKey.data(),
                                     placeNonce.data(),ad.data(),ad.size(),wrapped.data(),sessionKey.size())==0;
    if(!ok||allZero(sessionKey)){wipeKey(sessionKey);crypto_wipe(wrapKey.data(),wrapKey.size());
        crypto_wipe(nonce.data(),nonce.size());crypto_wipe(material.data(),material.size());std::fill(ad.begin(),ad.end(),0);
        return false;}
    crypto_wipe(wrapKey.data(),wrapKey.size());crypto_wipe(nonce.data(),nonce.size());
    crypto_wipe(material.data(),material.size());std::fill(ad.begin(),ad.end(),0);
    return true;
}
std::optional<Key> parseKey(std::string_view text){
    if(text.size()!=64)return {};
    auto h=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;};
    Key key{};for(unsigned i=0;i<32;++i){const int a=h(text[i*2]),b=h(text[i*2+1]);if(a<0||b<0){wipeKey(key);return {};}key[i]=uint8_t(a*16+b);}
    if(std::all_of(key.begin(),key.end(),[](uint8_t b){return b==0;})){wipeKey(key);return {};}
    return key;
}
std::optional<Key> loadKey(const std::filesystem::path& file){
    std::ifstream in(file,std::ios::binary);std::array<char,67> text{};
    in.read(text.data(),text.size());auto n=std::size_t(in.gcount());
    if(n>64&&text[n-1]=='\n')--n;
    if(n>64&&text[n-1]=='\r')--n;
    auto key=n==64?parseKey(std::string_view(text.data(),n)):std::nullopt;
    crypto_wipe(text.data(),text.size());return key;
}
bool SecureVoice::enable(const Key& key,uint64_t context){
    clear();
    if(std::all_of(key.begin(),key.end(),[](uint8_t b){return b==0;})||!secureRandom(prefix_))return false;
    key_=key;context_=context;enabled_=true;return true;
}
void SecureVoice::clear() noexcept{wipeKey(key_);crypto_wipe(prefix_.data(),prefix_.size());send_=0;context_=0;enabled_=false;replay_={};}
net::Bytes SecureVoice::seal(uint8_t slot,const Pcm& pcm,uint8_t route,bool echoAllowed){
    if(!enabled_||slot>=4||route>4||send_==std::numeric_limits<uint64_t>::max())return {};
    net::Bytes out(Wire);out[0]='V';out[1]=1;out[2]=slot;out[3]=uint8_t(route|((echoAllowed&&route)?0x80:0));std::copy(prefix_.begin(),prefix_.end(),out.begin()+4);
    const auto count=++send_;for(unsigned i=0;i<8;++i)out[20+i]=uint8_t(count>>(56-8*i));
    auto data=encode(pcm);const auto ad=associated(out,context_);
    crypto_aead_lock(out.data()+Header+Tag,out.data()+Header,key_.data(),out.data()+4,ad.data(),ad.size(),data.data(),data.size());
    crypto_wipe(data.data(),data.size());return out;
}
std::optional<Frame> SecureVoice::open(std::span<const uint8_t> wire,std::optional<uint8_t> expected){
    if(!enabled_||wire.size()!=Wire||wire[0]!='V'||wire[1]!=1||wire[2]>=4||(wire[3]&0x7f)>4||(wire[3]==0x80)||(expected&&wire[2]!=*expected))return {};
    Frame result{};result.slot=wire[2];result.route=wire[3]&0x7f;result.echoAllowed=bool(wire[3]&0x80);result.counter=counter(wire);
    if(!result.counter)return {};
    std::copy_n(wire.begin()+4,16,result.prefix.begin());
    auto& replay=replay_[result.slot];
    if(replay.started&&result.prefix==replay.active&&result.counter<=replay.counter)return {};
    if(std::find(replay.retired.begin(),replay.retired.end(),result.prefix)!=replay.retired.end())return {};
    if(replay.started&&result.prefix!=replay.active&&replay.retired.size()>=64)return {}; // fail closed; new session/key required
    Encoded data{};const auto ad=associated(wire,context_);
    if(crypto_aead_unlock(data.data(),wire.data()+Header,key_.data(),wire.data()+4,ad.data(),ad.size(),wire.data()+Header+Tag,data.size())!=0){crypto_wipe(data.data(),data.size());return {};}
    auto pcm=decode(data);crypto_wipe(data.data(),data.size());if(!pcm)return {};
    if(replay.started&&result.prefix!=replay.active)replay.retired.push_back(replay.active);
    replay.started=true;replay.active=result.prefix;replay.counter=result.counter;result.pcm=*pcm;crypto_wipe(pcm->data(),sizeof(*pcm));return result;
}
void Jitter::reset(){for(auto& [sequence,pcm]:frames_){(void)sequence;wipePcm(pcm);}wipePcm(last_);*this=Jitter{};}
void Jitter::push(const Frame& f,uint64_t arrival){
    if(!live_||prefix_!=f.prefix||arrival<lastArrival_||arrival-lastArrival_>180){
        reset();live_=true;prefix_=f.prefix;next_=f.counter;firstArrival_=arrival;due_=arrival+60;
    }else if(f.counter>lastCounter_){
        const auto gap=std::min<uint64_t>(f.counter-lastCounter_,20);
        variation_+=.125*(std::abs(double(arrival-lastArrival_)-20.*gap)-variation_);
        if(!started_){appliedDelay_=std::max(appliedDelay_,targetMs());due_=firstArrival_+appliedDelay_;}
        else if(targetMs()>appliedDelay_){unsigned add=std::min(5u,targetMs()-appliedDelay_);due_+=add;appliedDelay_+=add;}
        else if(appliedDelay_>targetMs()+10&&due_>arrival+20){--due_;--appliedDelay_;}
    }
    lastArrival_=arrival;lastCounter_=std::max(lastCounter_,f.counter);
    if(f.counter<next_){++late_;return;}
    if(f.counter-next_>=12||frames_.size()>=12)return;
    frames_.try_emplace(f.counter,f.pcm);
}
std::optional<Pcm> Jitter::pull(uint64_t now){
    if(!live_||now<due_)return {};
    if(now-lastArrival_>220){reset();return {};}
    started_=true;due_+=20;if(now>due_+100)due_=now+20;
    auto at=frames_.find(next_++);
    if(at!=frames_.end()){last_=at->second;wipePcm(at->second);frames_.erase(at);return last_;}
    ++concealed_;for(auto& x:last_)x=int16_t(x*.65f);return last_;
}
}
