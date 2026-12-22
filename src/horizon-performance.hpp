#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace horizon {
// Three independently retained poses per rig/LOD, allocated lazily by the
// renderer. LRU reuse is bounded and never changes geometry or animation rate.
template<std::size_t N=3> struct PoseSlots {
    struct Slot {int id=-1;double tick=-1;std::uint64_t age=0;};
    std::array<Slot,N> slots{};
    std::uint64_t clock=0;
    struct Choice {std::size_t slot;bool upload;};
    Choice select(int id,double tick){
        std::size_t best=0;
        for(std::size_t i=0;i<N;++i){
            if(slots[i].id==id){
                const bool upload=slots[i].tick!=tick;
                slots[i]={id,tick,++clock};return {i,upload};
            }
            if(slots[i].age<slots[best].age)best=i;
        }
        slots[best]={id,tick,++clock};return {best,true};
    }
    void reset(){slots={};clock=0;}
};
enum Phase {Construction,Npc,CityDraw,Masonry,Pose,PoseUpload,TerrainMesh,DetailMesh,TerrainNormals,TerrainUpload,GpuFenceWait,GpuFenceDrain,PhaseCount};
struct Profile {
    const bool enabled=std::getenv("SCALE_HORIZON_PROFILE")!=nullptr;
    std::array<double,PhaseCount> milliseconds{};
    std::array<unsigned,PhaseCount> calls{};
    std::vector<double> frames;
    double elapsed=0;
    unsigned cutDrawRejected=0,cutShaderElided=0;
    unsigned fenceTimeouts=0,fenceFailures=0,fenceCreationFailures=0;
    void recordFrame(double seconds){
        if(!enabled || !std::isfinite(seconds) || seconds<=0)return;
        frames.push_back(seconds*1000);elapsed+=seconds;
        if(elapsed<2.)return;
        std::sort(frames.begin(),frames.end());
        const auto q=[&](double p){return frames[std::min(frames.size()-1,
            std::size_t(std::ceil(p*frames.size())-1))];};
        const auto tail=std::max<std::size_t>(1,std::size_t(std::ceil(frames.size()*.01)));
        double slow=0;for(std::size_t i=frames.size()-tail;i<frames.size();++i)slow+=frames[i];
        std::cerr<<"HORIZON frame_count="<<frames.size()<<" avg_fps="<<frames.size()/elapsed
            <<" one_percent_low_fps="<<1000.*tail/slow<<" p95_ms="<<q(.95)
            <<" p99_ms="<<q(.99)<<" worst_ms="<<frames.back();
        constexpr const char* names[]={"construction","npc","city_draw_cpu","masonry","pose_cpu","pose_upload_cpu","terrain_mesh","detail_mesh","terrain_normals","terrain_upload","gpu_fence_wait","gpu_fence_drain"};
        for(int i=0;i<PhaseCount;++i)std::cerr<<' '<<names[i]<<"_ms="<<milliseconds[i]
            <<' '<<names[i]<<"_calls="<<calls[i];
        std::cerr<<" cut_draw_rejected="<<cutDrawRejected<<" cut_shader_elided="<<cutShaderElided
            <<" fence_timeouts="<<fenceTimeouts<<" fence_failures="<<fenceFailures
            <<" fence_creation_failures="<<fenceCreationFailures<<'\n';
        frames.clear();milliseconds={};calls={};elapsed=0;cutDrawRejected=cutShaderElided=0;
        fenceTimeouts=fenceFailures=fenceCreationFailures=0;
    }
};
inline thread_local Profile profile;
struct Scope {
    Phase phase;std::chrono::steady_clock::time_point start{};
    explicit Scope(Phase p):phase(p){if(profile.enabled)start=std::chrono::steady_clock::now();}
    ~Scope(){if(profile.enabled){
        profile.milliseconds[phase]+=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now()-start).count();
        ++profile.calls[phase];
    }}
};
}
