#pragma once
#include "voice-device.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <thread>
namespace scale::voice {
// A repeatable acceptance fixture. Never opens hardware audio: check the
// selected dummy driver before constructing any capture or playback device.
inline bool dummyDeviceProof(){
    SDL_SetHint("SDL_AUDIODRIVER","dummy");
    if(SDL_Init(0x10)!=0){std::cerr<<"Dummy SDL audio initialization failed\n";return false;}
    const char* driver=SDL_GetCurrentAudioDriver();
    if(!driver||std::string_view(driver)!="dummy"){
        SDL_Quit();std::cerr<<"No dummy driver; microphone not opened\n";return false;
    }
    bool ok=false;
    {
        Devices devices;
        ok=!devices.recording()&&!devices.playing()&&!devices.capture(false)&&devices.capture(true)&&devices.recording();
        for(unsigned n=0;n<100&&devices.queuedInputFrames()<=10;++n)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ok=ok&&devices.queuedInputFrames()>10&&!devices.read(false)&&devices.queuedInputFrames()<=10&&
            devices.inputLevel==0.&&!devices.talking;
        for(unsigned n=0;n<100&&devices.queuedInputFrames()==0;++n)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ok=ok&&devices.queuedInputFrames()>0&&!devices.read()&&devices.inputLevel==0.;
        devices.stopInput();ok=ok&&!devices.recording()&&devices.output();
        unsigned written=0,rejected=0;
        for(unsigned n=0;n<4096;++n){
            Stereo block{};block[0]=2.f;block[1]=-2.f;block[2]=std::numeric_limits<float>::quiet_NaN();
            if(devices.write(block)){++written;ok=ok&&block[0]==1.f&&block[1]==-1.f&&block[2]==0.f;}
            else ++rejected;
            ok=ok&&devices.queuedOutputBytes()<=3*sizeof(Stereo);
        }
        ok=ok&&written>0&&rejected>0;
        Frame sample{};sample.counter=1;sample.pcm[0]=3000;
        for(auto& j:devices.jitter){j.push(sample,1);ok=ok&&j.queued()==1;}
        devices.stop();ok=ok&&!devices.recording()&&!devices.playing()&&!devices.queuedBlocks()&&!devices.queuedInputFrames();
        for(auto& j:devices.jitter)ok=ok&&j.queued()==0&&!j.pull(1000);
        // Reopening does not revive the discarded capture or output data.
        ok=ok&&devices.output()&&devices.queuedOutputBytes()==0;
        devices.stop();ok=ok&&!devices.playing()&&!devices.recording();
        if(ok)std::cout<<"PASS dummy-only SDL capture/playback lifecycle: default closed, explicit start, gate silence, stop and clear; 4096 queue writes, strict three-block limit, overflow/reopen purge\n";
    }
    SDL_Quit();return ok;
}
}
