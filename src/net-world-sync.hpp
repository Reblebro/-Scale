#pragma once
#include "net-transport.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace scale::net {
inline constexpr std::size_t MaxWorldBytes=8*1024*1024, WorldHeader=24, WorldChunk=MaxPayload-WorldHeader;
inline void write32(Bytes& b,uint32_t n){for(int i=3;i>=0;--i)b.push_back(uint8_t(n>>(i*8)));}
inline uint32_t read32(std::span<const uint8_t> b,std::size_t p){return (uint32_t(b[p])<<24)|(uint32_t(b[p+1])<<16)|(uint32_t(b[p+2])<<8)|b[p+3];}
inline uint32_t worldChecksum(std::span<const uint8_t> data){
    uint32_t h=2166136261u;for(auto x:data){h^=x;h*=16777619u;}return h;
}
// Reliable channel snapshot envelope. Does not install game saves; consumers must
// validate world schema and publish into a separate session replica atomically.
class WorldSend {
    Bytes data_;std::size_t offset_=0;uint32_t generation_=0,checksum_=0;
public:
    bool begin(uint32_t generation,std::span<const uint8_t> data){
        if(!generation||data.empty()||data.size()>MaxWorldBytes)return false;
        data_.assign(data.begin(),data.end());offset_=0;generation_=generation;checksum_=worldChecksum(data);return true;
    }
    bool done() const{return offset_==data_.size();}
    std::optional<Bytes> next() const{
        if(done())return {};
        auto count=std::min(WorldChunk,data_.size()-offset_);
        Bytes b{'W','S',1,0};write32(b,generation_);write32(b,uint32_t(data_.size()));
        write32(b,uint32_t(offset_));write32(b,uint32_t(count));write32(b,checksum_);
        b.insert(b.end(),data_.begin()+offset_,data_.begin()+offset_+count);return b;
    }
    // Advance only when the reliable channel accepts this chunk.
    void accepted(){offset_+=std::min(WorldChunk,data_.size()-offset_);}
};
class WorldReceive {
    Bytes staging_,complete_;
    uint32_t generation_=0,total_=0,checksum_=0,committed_=0;
public:
    bool accept(std::span<const uint8_t> b){
        if(b.size()<WorldHeader||b.size()>MaxPayload||b[0]!='W'||b[1]!='S'||b[2]!=1||b[3])return false;
        auto g=read32(b,4),total=read32(b,8),offset=read32(b,12),count=read32(b,16),hash=read32(b,20);
        if(!g||g<=committed_||!total||total>MaxWorldBytes||!count||count>WorldChunk||count!=b.size()-WorldHeader||
          offset>total||count>total-offset)return false;
        if(offset==0){
            if(g<=generation_)return false;
            generation_=g;total_=total;checksum_=hash;staging_.clear();staging_.reserve(total);
        }
        if(g!=generation_||total!=total_||hash!=checksum_||offset!=staging_.size())return false;
        staging_.insert(staging_.end(),b.begin()+WorldHeader,b.end());
        if(staging_.size()==total_){
            if(worldChecksum(staging_)!=checksum_){staging_.clear();return false;}
            complete_=std::move(staging_);committed_=g;
        }
        return true;
    }
    std::optional<Bytes> take(){if(complete_.empty())return {};Bytes result;result.swap(complete_);return result;}
    uint32_t committed() const{return committed_;}
};
// Host clock interpolation. Coordinates are world meters, encoded in integer
// micrometers elsewhere; visual scale is height in meters, interpolated in log
// space to avoid a discontinuous jump across scale tiers.
struct TransformSample {uint64_t hostMs=0; double x=0,y=0,z=0,height=1.5;};
class SnapshotTrack {
    std::optional<TransformSample> older_,newer_;
public:
    bool accept(TransformSample s){
        if(!std::isfinite(s.x)||!std::isfinite(s.y)||!std::isfinite(s.z)||
           !std::isfinite(s.height)||s.height<0.0014||s.height>1.5||
           std::abs(s.x)>1e6||std::abs(s.y)>1e6||std::abs(s.z)>1e6||
           (newer_&&s.hostMs<=newer_->hostMs))return false;
        older_=newer_;newer_=s;return true;
    }
    std::optional<TransformSample> sample(uint64_t clock) const{
        if(!newer_)return {};
        if(!older_||clock>=newer_->hostMs)return newer_;
        if(clock<=older_->hostMs)return older_;
        const double t=double(clock-older_->hostMs)/double(newer_->hostMs-older_->hostMs);
        auto mix=[&](double a,double b){return a+(b-a)*t;};
        return TransformSample{clock,mix(older_->x,newer_->x),mix(older_->y,newer_->y),mix(older_->z,newer_->z),
            std::exp(mix(std::log(older_->height),std::log(newer_->height)))};
    }
};
}
