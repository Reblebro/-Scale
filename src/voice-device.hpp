#pragma once
#include "voice-engine.hpp"
#include "platform.hpp"
namespace scale::voice {
// Created only after an explicit voice opt-in on a co-op session. Audio
// devices are closed on focus loss, PTT release, mute and disconnect.
class Devices {
    Uint32 input_=0,output_=0;
    bool inputFailed_=false,outputFailed_=false,initialized_=false;
    bool initialize(){if(initialized_)return true;initialized_=SDL_InitSubSystem(0x10)==0;return initialized_;}
public:
    Settings settings;
    std::array<Jitter,4> jitter;
    std::array<SpatialMixer,4> mixers;
    double inputLevel=0.;
    uint64_t mixedBlocks=0;
    bool talking=false;
    ~Devices(){stop();if(initialized_)SDL_QuitSubSystem(0x10);}
    Devices()=default;Devices(const Devices&)=delete;Devices& operator=(const Devices&)=delete;
    void stopInput(){
        if(input_){SDL_PauseAudioDevice(input_,1);SDL_ClearQueuedAudio(input_);SDL_CloseAudioDevice(input_);input_=0;}
        inputLevel=0.;talking=false;inputFailed_=false;
    }
    void stop(){
        stopInput();
        if(output_){SDL_PauseAudioDevice(output_,1);SDL_ClearQueuedAudio(output_);SDL_CloseAudioDevice(output_);output_=0;}
        for(auto& j:jitter)j.reset();
        mixers={};outputFailed_=false;
    }
    std::vector<std::string> devices(){
        std::vector<std::string> result{""};
        if(!initialize())return result;
        const int n=std::clamp(SDL_GetNumAudioDevices(1),0,32);
        for(int i=0;i<n;++i)if(const char* name=SDL_GetAudioDeviceName(i,1);name&&*name)result.emplace_back(name);
        return result;
    }
    bool capture(bool requested){
        if(!requested){stopInput();return false;}
        if(input_)return true;
        if(inputFailed_)return false;
        if(!initialize()){inputFailed_=true;return false;}
        SDL_AudioSpec want{},got{};want.freq=Rate;want.format=0x8010;want.channels=1;want.samples=512;
        input_=SDL_OpenAudioDevice(settings.device.empty()?nullptr:settings.device.c_str(),1,&want,&got,0);
        if(!input_||got.freq!=int(Rate)||got.format!=want.format||got.channels!=1){
            if(input_)SDL_CloseAudioDevice(input_);
            input_=0;inputFailed_=true;return false;
        }
        SDL_ClearQueuedAudio(input_);SDL_PauseAudioDevice(input_,0);return true;
    }
    std::optional<Pcm> read(bool gate=true){
        if(!input_)return {};
        constexpr unsigned bytes=sizeof(Pcm);
        const auto queued=SDL_GetQueuedAudioSize(input_);
        if(queued>bytes*10){SDL_ClearQueuedAudio(input_);inputLevel=0.;talking=false;return {};}
        if(queued<bytes)return {};
        Pcm pcm{};if(SDL_DequeueAudio(input_,pcm.data(),bytes)!=bytes){wipePcm(pcm);return {};}
        inputLevel=level(pcm);talking=inputLevel>=.009;
        if(gate&&!talking){wipePcm(pcm);return {};} // noise gate; no silence recording sent
        return pcm;
    }
    bool output(){
        if(output_)return true;
        if(outputFailed_)return false;
        if(!initialize()){outputFailed_=true;return false;}
        SDL_AudioSpec want{},got{};want.freq=Rate;want.format=0x8120;want.channels=2;want.samples=512;
        output_=SDL_OpenAudioDevice(nullptr,0,&want,&got,0);
        if(!output_||got.freq!=int(Rate)||got.format!=want.format||got.channels!=2){
            if(output_)SDL_CloseAudioDevice(output_);
            output_=0;outputFailed_=true;return false;
        }
        SDL_PauseAudioDevice(output_,0);return true;
    }
    unsigned queuedOutputBytes() const{return output_?SDL_GetQueuedAudioSize(output_):0;}
    unsigned queuedBlocks() const{return queuedOutputBytes()/sizeof(Stereo);}
    bool write(Stereo& stereo){
        if(!output_||queuedOutputBytes()>sizeof(Stereo)*2)return false;
        for(float& s:stereo)s=std::isfinite(s)?std::clamp(s,-1.f,1.f):0.f;
        return SDL_QueueAudio(output_,stereo.data(),sizeof(Stereo))==0;
    }
    bool recording() const{return input_!=0;}
    unsigned queuedInputFrames() const{return input_?SDL_GetQueuedAudioSize(input_)/sizeof(Pcm):0;}
    bool playing() const{return output_!=0;}
    bool micAvailable() const{return !inputFailed_;}
    bool playbackAvailable() const{return !outputFailed_;}
};
}
