#pragma once
#include "quest-coop.hpp"
#include <aaudio/AAudio.h>

namespace scalevr::coop {
// No callbacks or background recorder; reads/writes happen only from a valid,
// focused frame. AAudio permission/device errors fail closed. No resampling
// claim: the stream must negotiate the exact protocol sample rate/format.
class Audio {
    AAudioStream* input_=nullptr;AAudioStream* output_=nullptr;
    voice::Pcm inputFrame_{};unsigned read_=0;
    std::array<int16_t,voice::Samples*2> outputFrame_{};unsigned written_=voice::Samples;
    bool inputFailed_=false,outputFailed_=false;
    static void stop(AAudioStream*& s){if(s){AAudioStream_requestStop(s);AAudioStream_close(s);s=nullptr;}}
    static AAudioStream* open(bool input){
        AAudioStreamBuilder* b=nullptr;
        if(AAudio_createStreamBuilder(&b)!=AAUDIO_OK||!b)return nullptr;
        AAudioStreamBuilder_setDirection(b,input?AAUDIO_DIRECTION_INPUT:AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setSharingMode(b,AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setSampleRate(b,voice::Rate);AAudioStreamBuilder_setChannelCount(b,input?1:2);
        if(input)AAudioStreamBuilder_setInputPreset(b,AAUDIO_INPUT_PRESET_VOICE_COMMUNICATION);
        else AAudioStreamBuilder_setUsage(b,AAUDIO_USAGE_VOICE_COMMUNICATION);
        AAudioStream* s=nullptr;const auto result=AAudioStreamBuilder_openStream(b,&s);
        AAudioStreamBuilder_delete(b);
        if(result!=AAUDIO_OK||!s){stop(s);return nullptr;}
        if(AAudioStream_getFormat(s)!=AAUDIO_FORMAT_PCM_I16||AAudioStream_getSampleRate(s)!=int(voice::Rate)||
           AAudioStream_getChannelCount(s)!=(input?1:2)||AAudioStream_requestStart(s)!=AAUDIO_OK){stop(s);return nullptr;}
        return s;
    }
    void stopCapture(){stop(input_);voice::wipePcm(inputFrame_);read_=0;}
    void stopPlayback(){stop(output_);outputFrame_.fill(0);written_=voice::Samples;}
public:
    ~Audio(){close();}
    void close(){stopCapture();stopPlayback();inputFailed_=outputFailed_=false;}
    void frame(Client& client,uint64_t now,bool capture){
        if(!client.voiceReady()){close();return;}
        if(!output_&&!outputFailed_){output_=open(false);outputFailed_=!output_;}
        if(!capture||!client.wantsCapture(capture)){stopCapture();inputFailed_=false;}
        else if(!input_&&!inputFailed_){input_=open(true);inputFailed_=!input_;}
        if(input_){
            auto n=AAudioStream_read(input_,inputFrame_.data()+read_,voice::Samples-read_,0);
            if(n<0){stopCapture();inputFailed_=true;}
            else if(n>0){
                read_+=unsigned(n);
                if(read_==voice::Samples){client.submit(inputFrame_,now,capture);voice::wipePcm(inputFrame_);read_=0;}
            }
        }
        if(output_){
            if(written_<voice::Samples){
                auto n=AAudioStream_write(output_,outputFrame_.data()+written_*2,voice::Samples-written_,0);
                if(n<0){stopPlayback();outputFailed_=true;}
                else if(n>0)written_+=unsigned(n);
            }
            if(auto frame=client.pull(now)){
                if(written_==voice::Samples&&output_){
                    for(unsigned i=0;i<outputFrame_.size();++i)outputFrame_[i]=int16_t(std::clamp((*frame)[i],-1.f,1.f)*32767);
                    written_=0;
                }
                frame->fill(0.f);
            }
        }else if(auto frame=client.pull(now))frame->fill(0.f);
    }
};
}
