// Native production mixer with a deterministic SDL queue sink, not physical audio hardware.
#include "atmosphere.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <cassert>
#include <cmath>
#include <vector>
#include <iostream>
static std::vector<float> captured;
static Uint32 pending=0;
static unsigned opened=0;
extern "C" {
int SDL_InitSubSystem(Uint32){return 0;}
Uint32 SDL_OpenAudioDevice(const char*,int,const SDL_AudioSpec* s,SDL_AudioSpec*,int){
    assert(s->freq==24000 && s->channels==2 && s->format==0x8120);++opened;return 1;
}
void SDL_PauseAudioDevice(Uint32,int){}
Uint32 SDL_GetQueuedAudioSize(Uint32){return pending;}
int SDL_QueueAudio(Uint32,const void* ptr,Uint32 size){
    const auto* p=static_cast<const float*>(ptr);
    captured.insert(captured.end(),p,p+size/sizeof(float));
    pending+=size;assert(pending<=3*512*2*sizeof(float));return 0;
}
}
static void drain(bool enabled,double gain,int blocks){
    for(int i=0;i<blocks;++i){pending=0;forestAudio(enabled,gain,false);}
}
static double energy(int channel){
    double sum=0;for(std::size_t i=channel;i<captured.size();i+=2){
        assert(std::isfinite(captured[i]) && std::abs(captured[i])<=.851);
        sum+=double(captured[i])*captured[i];
    }return sum;
}
int main(){
    drain(true,0,12);
    captured.clear();pending=0;
    creatureVoice(4,false,1.,.8,false,false);
    drain(true,0,8);
    const double warning=energy(0)+energy(1);
    assert(warning>.01 && energy(1)>energy(0)*2);
    drain(true,0,40);captured.clear();pending=0;
    creatureVoice(4,false,0,.8,false,true);
    drain(true,0,8);
    assert(energy(0)+energy(1)<warning*.001);
    drain(true,0,40);captured.clear();pending=0;
    northSound(-1,1,false);drain(true,0,8);
    assert(energy(0)>energy(1)*3);
    drain(true,0,60);captured.clear();pending=0;
    footstepSound(Water,.9,0,1);
    drain(true,0,1); // 64 ms, still within first splash
    footstepSound(Water,.9,1,1);
    drain(true,0,5);
    const auto overlap=captured.size();
    assert(energy(0)+energy(1)>.001 && overlap>0);
    drain(true,0,10);
    std::vector<double> energies;
    for(int material:{Grass,Dirt,Stone,Timber,Leaves,Water,Steel,Sand}){
        captured.clear();pending=0;footstepSound(material,.9,0,1);drain(true,0,5);
        const double n=energy(0)+energy(1);assert(n>.0001);energies.push_back(n);
    }
    assert(energies[0]!=energies[4] && energies[1]!=energies[2]);
    assert(opened==1);
    std::cout<<"PASS: production stereo mixer, warning/silence separation, North spatial gain, material waveform energy, bounded queue and single audio device\n";
}
