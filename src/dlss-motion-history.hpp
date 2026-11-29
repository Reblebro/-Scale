#pragma once
#include "math.hpp"
#include <unordered_map>
#include <vector>
namespace dlssmotion {
struct Pose {Vec origin;double scale=1,yaw{},pitch{},gait{};};
struct History {
    std::unordered_map<std::uint64_t,std::vector<Pose>> previous,current;
    bool uncertain{};
    void begin(){current.clear();uncertain=false;}
    const Pose* observe(std::uint64_t id,Pose pose){
        auto& seen=current[id];
        seen.push_back(pose);
        auto found=previous.find(id);
        if(found==previous.end())return nullptr;
        const auto& candidates=found->second;
        // Repeated vegetation/prop meshes are matched by exact origin.
        const Pose* match=nullptr;
        for(const auto& p:candidates)if(p.origin==pose.origin){
            if(match){uncertain=true;return nullptr;}
            match=&p;
        }
        if(match)return match;
        // A unique mesh may move. If it turns out to be instanced this
        // frame, finish() will request a full history reset.
        if(candidates.size()==1&&seen.size()==1&&length(candidates.front().origin-pose.origin)<8*std::max(pose.scale,.001))
            return &candidates.front();
        uncertain=true;return nullptr;
    }
    bool finish(){
        for(const auto& [id,items]:current){
            auto it=previous.find(id);
            if(it!=previous.end()&&it->second.size()!=items.size()&&(items.size()>1||it->second.size()>1))
                uncertain=true;
        }
        previous.swap(current);current.clear();return uncertain;
    }
    void clear(){previous.clear();current.clear();uncertain=true;}
};
}
