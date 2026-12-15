#pragma once
#include "vr-stream.hpp"
#include <span>

namespace scalevr {
// All tests are conservative: uncertain geometry stays visible. Geometry
// residency, rendering and authoritative physics/save data are independent.
struct EyeInterest {Pose pose;Fov fov;};
struct EntityInterest {Vec position;double radius;};
inline std::array<Vec,8> corners(Box b){
    std::array<Vec,8> out{};
    for(int i=0;i<8;++i)out[i]={i&1?b.hi.x:b.lo.x,i&2?b.hi.y:b.lo.y,i&4?b.hi.z:b.lo.z};
    return out;
}
inline bool inEye(Box b,const EyeInterest& eye){
    if(!finite(eye.pose.position))return true;
    Vec forward=rotate(eye.pose.orientation,{0,0,-1}),right=rotate(eye.pose.orientation,{1,0,0}),up=rotate(eye.pose.orientation,{0,1,0});
    const double l=std::tan(eye.fov.left)-.20,r=std::tan(eye.fov.right)+.20;
    const double d=std::tan(eye.fov.down)-.20,u=std::tan(eye.fov.up)+.20;
    if(!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(d)||!std::isfinite(u)||l>=r||d>=u)return true;
    const auto v=corners(b);
    for(Vec plane:{forward,right-forward*l,forward*r-right,up-forward*d,forward*u-up}){
        bool outside=true;
        for(Vec p:v)if(dot(p-eye.pose.position,plane)>=-.01){outside=false;break;}
        if(outside)return false;
    }
    return true;
}
inline bool segmentThrough(Vec eye,Vec target,Box b){
    // Inset the blocker and require a strictly interior hit BEFORE the target.
    // The convex shadow of one box contains the whole target if it contains
    // every target corner. Sampling a few rays against different boxes is not proof.
    constexpr double eps=.004;
    double first=0,last=1;
    bool inside=true;
    for(int i=0;i<3;++i){
        const double lo=b.lo[i]+eps,hi=b.hi[i]-eps;
        if(lo>=hi)return false;
        inside&=eye[i]>=lo&&eye[i]<=hi;
        double dir=target[i]-eye[i];
        if(std::abs(dir)<1e-10){if(eye[i]<=lo||eye[i]>=hi)return false;continue;}
        double a=(lo-eye[i])/dir,c=(hi-eye[i])/dir;
        if(a>c)std::swap(a,c);
        first=std::max(first,a);last=std::min(last,c);
        if(first>=last)return false;
    }
    return !inside&&first>1e-7&&first<1-1e-6&&last>first;
}
inline bool fullyBehind(Vec eye,Box target,Box blocker){
    if(!finite(eye)||!finite(target.lo)||!finite(target.hi)||!finite(blocker.lo)||!finite(blocker.hi))return false;
    for(int i=0;i<3;++i){
        if(target.lo[i]>target.hi[i]||blocker.lo[i]>=blocker.hi[i])return false;
        // Reject overlapping bounds: a chunk cannot hide itself.
    }
    bool separated=false;
    for(int i=0;i<3;++i)separated|=blocker.hi[i]<target.lo[i]||blocker.lo[i]>target.hi[i];
    if(!separated)return false;
    for(Vec p:corners(target))if(!segmentThrough(eye,p,blocker))return false;
    return true;
}
struct Occluder {Box box;int owner;bool terrain;};
struct VisibilityCache {
    std::array<Box,ChunkCount> bounds{};
    std::vector<Occluder> blockers;
    std::uint64_t generation=~std::uint64_t(0),loadGeneration=~std::uint64_t(0);
    void refresh(const LabWorld& world){
        if(generation==world.saveGeneration&&loadGeneration==world.loadGeneration)return;
        generation=world.saveGeneration;loadGeneration=world.loadGeneration;blockers.clear();
        for(int id=0;id<ChunkCount;++id){
            auto b=chunkBounds(id);
            double low=1e30,high=-1e30;
            for(int z=b.z0;z<=b.z1;++z)for(int x=b.x0;x<=b.x1;++x){
                double y=world.elevation(x,z);low=std::min(low,y);high=std::max(high,y);
            }
            // A four-metre patch's minimum height is a solid lower bound
            // for every triangle of the continuous height field.
            constexpr int step=4;
            for(int z=b.z0;z<b.z1;z+=step)for(int x=b.x0;x<b.x1;x+=step){
                double bottom=1e30;
                for(int zz=z;zz<=z+step;++zz)for(int xx=x;xx<=x+step;++xx)
                    bottom=std::min(bottom,world.elevation(xx,zz));
                blockers.push_back({{{double(x-TerrainRadius),-64.,double(z-TerrainRadius)},
                    {double(x+step-TerrainRadius),bottom-.01,double(z+step-TerrainRadius)}},id,true});
            }
            for(int z=b.z0;z<b.z1;++z)for(int x=b.x0;x<b.x1;++x)if(world.blocks[z*GridSide+x]){
                auto box=world.blockBox(x,z);high=std::max(high,box.hi.y);
                blockers.push_back({box,id,false});
            }
            bounds[id]={{double(b.x0-TerrainRadius)-.01,low-.01,double(b.z0-TerrainRadius)-.01},
                        {double(b.x1-TerrainRadius)+.01,high+.01,double(b.z1-TerrainRadius)+.01}};
        }
    }
};
struct VisibilityPlan {
    std::array<bool,ChunkCount> visible{},wanted{},entity{},occluded{},support{};
    std::array<double,ChunkCount> idle{};
    unsigned hiddenCount{},entityCount{},offscreenCount{};
    void classify(const VisibilityCache& cache,const LabWorld& world,const StreamPlan& stream,
                  Vec head,const std::array<EyeInterest,2>& eyes,std::span<const EntityInterest> actors,
                  std::optional<Vec> landing,double dt){
        visible.fill(false);wanted.fill(false);entity.fill(false);occluded.fill(false);support.fill(false);
        hiddenCount=entityCount=offscreenCount=0;
        if(!finite(head))return;
        // Only use current resident occluders and only a bounded set of
        // nearest candidates. A rejected candidate simply keeps more visible.
        struct Candidate {const Occluder* blocker;double distance;};
        std::array<Candidate,48> candidates{};size_t count=0;
        for(const auto& blocker:cache.blockers){
            if(!stream.resident[blocker.owner]||chunkDistance(blocker.owner,head)>stream.radius)continue;
            Vec center=(blocker.box.lo+blocker.box.hi)*.5;
            double distance=std::hypot(center.x-head.x,center.z-head.z);
            if(count==candidates.size()&&distance>=candidates[count-1].distance)continue;
            size_t at=std::min(count,candidates.size()-1);
            while(at>0&&distance<candidates[at-1].distance){candidates[at]=candidates[at-1];--at;}
            candidates[at]={&blocker,distance};count=std::min(count+1,candidates.size());
        }
        std::array<bool,2> above{};
        for(size_t e=0;e<2;++e){
            auto floor=world.height(eyes[e].pose.position);
            above[e]=floor&&eyes[e].pose.position.y>*floor+.015;
        }
        for(int id=0;id<ChunkCount;++id){
            const double distance=chunkDistance(id,head);
            for(const auto& actor:actors)
                if(finite(actor.position)&&std::isfinite(actor.radius)&&actor.radius>=0&&chunkDistance(id,actor.position)<=std::min(actor.radius,32.)){entity[id]=true;break;}
            entityCount+=entity[id];
            const bool near=distance<=2.;
            const bool prefetch=landing&&chunkDistance(id,*landing)<=2.;
            if(distance<=stream.radius){
                bool any=false,seen=false;
                for(size_t e=0;e<2;++e){
                    if(!inEye(cache.bounds[id],eyes[e]))continue;
                    any=true;int owner=-1;
                    for(size_t i=0;i<count;++i){
                        const auto& c=*candidates[i].blocker;
                        if(c.owner==id||(c.terrain&&!above[e]))continue;
                        // A fogged-out wall is not a useful visibility witness.
                        if(chunkDistance(c.owner,head)>stream.radius*.72)continue;
                        if(fullyBehind(eyes[e].pose.position,cache.bounds[id],c.box)){owner=c.owner;break;}
                    }
                    if(owner<0)seen=true;
                    else support[owner]=true;
                }
                visible[id]=seen;occluded[id]=any&&!seen;
                hiddenCount+=occluded[id];offscreenCount+=!any;
            }
            wanted[id]=visible[id]||near||entity[id]||prefetch;
        }
        // Keep witnesses available; the draw pass also retains them.
        for(int id=0;id<ChunkCount;++id){
            wanted[id]=wanted[id]||support[id];visible[id]=visible[id]||support[id];
            if(wanted[id])idle[id]=0;
            else idle[id]=std::min(2.,idle[id]+std::clamp(dt,0.,.1));
        }
    }
    int next(const StreamPlan& stream,Vec head)const{
        int best=-1;double distance=1e30;
        for(int id=0;id<ChunkCount;++id)if(wanted[id]&&!stream.resident[id]){
            // Player-visible work wins over remote simulation interests.
            const double score=chunkDistance(id,head)+(visible[id]?0.:64.);
            if(score<distance){distance=score;best=id;}
        }
        return best;
    }
    bool evict(int id,const StreamPlan& stream,Vec head)const{
        return !wanted[id]&&(occluded[id]||idle[id]>=.65||chunkDistance(id,head)>stream.radius+ChunkSide);
    }
    double radius(const StreamPlan& stream,Vec head)const{
        double result=stream.radius;
        for(int id=0;id<ChunkCount;++id)
            if(visible[id]&&!stream.resident[id])result=std::min(result,chunkDistance(id,head));
        return result;
    }
};
}
