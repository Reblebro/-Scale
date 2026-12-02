// Real SDL2 dummy audio backend. Include production TU to observe its private
// mixer device/clip state without exporting a debugging API into the game.
#include "../src/atmosphere.cpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

int main(){
    assert(SDL_Init(0x10)==0);
    constexpr unsigned limit=3*ForestMixer::Block*2*sizeof(float);
    forestAudio(true,1,false);
    assert(forestMixer.device && !forestMixer.unavailable);
    const auto device=forestMixer.device;
    unsigned cycles=0;
    for(int realm=0;realm<16;++realm){
        // Simulated successive realm audio sessions, not scripted gameplay.
        // Use the genuine SDL queue, consumed asynchronously by its dummy driver.
        forestAudio(true,1,realm%2!=0);
        northSound(-.6,.8,true);
        witnessSound(.6,.9);
        creatureVoice(5,true,.5,.72);
        footstepSound(Water,.85,realm,1);
        for(int frame=0;frame<12;++frame){
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            forestAudio(true,frame<6?1.:0.,realm%2!=0);
            assert(SDL_GetQueuedAudioSize(device)<=limit);
        }
        resetWorldAudio();
        assert(SDL_GetQueuedAudioSize(device)==0);
        assert(forestMixer.gain==0 && forestMixer.target==0 && forestMixer.voiceStrength==0);
        for(const auto& clip:forestMixer.clips)assert(clip.position==clip.data.size());
        assert(forestMixer.device==device);
        forestAudio(false,0,false);
        tuxedoKittenMeow();
        assert(forestMixer.clips[3].position<forestMixer.clips[3].data.size());
        resetWorldAudio();
        assert(SDL_GetQueuedAudioSize(device)==0);
        ++cycles;
    }
    resetWorldAudio();
    SDL_Quit();
    std::cout<<"PASS: "<<cycles<<" real SDL dummy-device realm/session resets; queue bound, clip cleanup, menu reuse and day/night transitions\n";
}
