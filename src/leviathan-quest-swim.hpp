#pragma once
#include "leviathan-swim3d.hpp"
#include "leviathan-human-mesh.hpp"
#include "vr-rig.hpp"
#include "vr-world.hpp"
#include "leviathan-swim-contact.hpp"

namespace leviathan {
// One bounded sandbox water volume, independent of saves and arena mode.
// Coordinates are metres; water's local Y=0 is the visible surface.
struct WaterArea {
    static constexpr double MinX=-4,MaxX=4,MinZ=-10,MaxZ=-2,EyeOffset=.65;
    double surface{};
    explicit WaterArea(const scalevr::LabWorld& world){
        surface=-1e30;
        for(int z=int(MinZ);z<=int(MaxZ);++z)for(int x=int(MinX);x<=int(MaxX);++x)
            surface=std::max(surface,world.base[(z+scalevr::TerrainRadius)*scalevr::GridStride+x+scalevr::TerrainRadius]);
        surface+=1.35;
    }
    bool inside(Vec p)const{return finite(p)&&p.x>=MinX&&p.x<=MaxX&&p.z>=MinZ&&p.z<=MaxZ;}
    bool immersed(Vec center,bool already)const{return inside(center)&&center.y<surface+(already?.15:-.04);}
    Vec local(Vec p)const{p.y-=surface;return p;}
    Vec world(Vec p)const{p.y+=surface;return p;}
};
struct TrackedPalm {Vec offset,normal,trackingPosition;};
using TrackedPalms=std::array<std::optional<TrackedPalm>,2>;
inline bool validPalm(const TrackedPalm& h){return finite(h.offset)&&finite(h.normal)&&finite(h.trackingPosition)&&length(h.normal)>.5&&length(h.offset)<=1.4;}
inline Vec capped(Vec v,double limit){double n=length(v);return n>limit?v*(limit/n):v;}
inline TrackedPalm boundedPalm(TrackedPalm h,Orientation yaw,size_t i){
    Vec root=scalevr::rotate(yaw,{i?.21:-.21,.42,0});
    h.offset=root+capped(h.offset-root,.57);h.normal=unit(h.normal);return h;
}
// Fit the existing Lab 4 kinematic arm to the measured hand. Only the
// measured displacement drives active propulsion; pose fitting itself never does.
inline Joint3 fitArm(const HumanDimensions& h,size_t i,Vec target,Vec normal){
    const double side=i?1.:-1.;
    Vec root{side*h.shoulderWidth*.5,.42,0};Vec delta=target-root;
    double reach=std::clamp(length(delta),.04,h.upperArm+h.forearm);
    double bend=std::acos(std::clamp((reach*reach-h.upperArm*h.upperArm-h.forearm*h.forearm)/(2*h.upperArm*h.forearm),-1.,1.));
    double spread=std::asin(std::clamp(side*delta.x/reach,0.,1.));
    double swing=std::atan2(-delta.z,-delta.y)-std::atan2(h.forearm*std::sin(bend),h.upperArm+h.forearm*std::cos(bend));
    Joint3 j=anatomical({swing,spread,bend,0},true);
    auto p=paddle(h,i,j);Vec axis=unit(p.limb.end-p.limb.joint);
    Vec alternate=unit(cross(axis,p.normal));
    j.feather=std::clamp(std::atan2(dot(normal,alternate),dot(normal,p.normal)),-Pi/2,Pi/2);
    return j;
}
struct TrackedSwimmer {
    Swim3D swimmer;
    LocalWater water{1.5,{-9,-15,-15}};
    bool wet=false;
    std::optional<std::int64_t> lastTime;
    TrackedPalms previous{};
    double accumulator{};
    // Capped measured displacement not yet consumed by a fixed tick.
    std::array<Vec,2> pendingSweep{};
    unsigned ticks{},dropped{},contacts{};
    double work{},wetFraction{};
    void clearSamples(){lastTime.reset();previous={};accumulator=0;pendingSweep={};work=0;}
    // Tracking interruptions freeze inertial movement deliberately. Never
    // interpret a reappearing hand or a skipped frame as a stroke.
    void suspend(){clearSamples();swimmer.rigid.body.velocity={};swimmer.rigid.angularMomentum={};}
    void leave(){suspend();wet=false;}
    bool syncRegion(const WaterArea& area,Vec center,Orientation yaw,bool enabled){
        bool next=enabled&&area.immersed(center,wet);
        if(next&&!wet){
            suspend();swimmer=Swim3D{};swimmer.rigid.body.position=area.local(center);
            swimmer.rigid.orientation=yaw;wet=true;
        }else if(!next&&wet)leave();
        return wet;
    }
    void fit(const TrackedPalms& hands){
        for(size_t i=0;i<2;++i)if(hands[i]){
            auto& h=*hands[i];auto q=swimmer.rigid.orientation;
            swimmer.joints[i]=fitArm(swimmer.dimensions,i,inverseRotate(q,h.offset),inverseRotate(q,h.normal));
        }
    }
    // Use Lab 4's directional paddle and rotational point-impulse kernel,
    // with measured palm sweep in world axes rather than scripted joint deltas.
    void tick(const WaterArea& area,const TrackedPalms& hands,const std::array<Vec,2>& sweep){
        auto& b=swimmer.rigid;
        work=0;
        for(size_t i=0;i<2;++i)if(hands[i]){
            const auto& h=*hands[i];Vec offset=h.offset;
            double fraction=palmImmersion(b.body.position+offset,area.MinX,area.MaxX,area.MinZ,area.MaxZ);
            if(fraction<=0)continue;
            double budget=length(sweep[i])>1e-7?Swim3D::Power*Step/2.:0.;
            auto component=[&](Vec axis,double area){
                auto s=water.sample(b.body.position+offset);if(!s)return;
                double speed=dot(b.pointVelocity(offset)+sweep[i]-s->velocity,axis);
                double requested=.5*water.density*1.1*area*speed*speed*fraction*Step;
                auto r=pointImpulse(b,water,offset,axis*(speed>0?-1.:1.),requested,budget);
                budget=std::max(0.,budget-r.work);work+=r.work;
            };
            Vec n=unit(h.normal),t=unit(cross(n,{0,1,0}));if(length(t)<.5)t=unit(cross(n,{1,0,0}));
            component(n,.018);component(t,.018*.15);component(unit(cross(n,t)),.018*.15);
        }
        const auto wet=immersion(b,water.density,[&](Vec p){return area.inside(p);});
        wetFraction=wet.fraction;
        // Use distributed displacement for gravity/buoyancy, and scale
        // the existing quadratic drag kernel by the immersed fraction.
        double originalArea=b.body.area;
        const double spherical=b.body.submerged();
        if(spherical>1e-6){
            b.body.area=originalArea*wet.fraction/spherical;
            dragImpulse(b.body,water,Step);
            b.body.area=originalArea;
        }
        b.body.velocity.y+=Gravity*(water.density*b.body.volume*wet.fraction/b.body.mass-1.)*Step;
        b.angularMomentum+=wet.torque*Step;
        b.advance(Step);
        ++ticks;
        if(ticks%4==0)water.diffuse(.035);
        fit(hands);
    }
    // Pose samples are time-stamped once per stereo frame. Integrate only
    // complete 120 Hz ticks, linearly interpolating hand locations within
    // each measured interval. No backlog after >50 ms or invalid samples.
    template<class Floor,class Obstacle=NoSwimObstacle>
    Vec frame(const WaterArea& area,Vec center,Orientation yaw,TrackedPalms hands,std::int64_t time,bool enabled,Floor&& floor,Obstacle&& blocked={}){
        if(!syncRegion(area,center,yaw,enabled))return {};
        auto& b=swimmer.rigid;
        b.body.position=area.local(center); // include real room-scale translation
        for(size_t i=0;i<2;++i){
            if(!hands[i]||!validPalm(*hands[i])){suspend();return {};}
            hands[i]=boundedPalm(*hands[i],yaw,i);
        }
        if(!lastTime){previous=hands;lastTime=time;fit(hands);return {};}
        double dt=double(static_cast<long double>(time)-static_cast<long double>(*lastTime))*1e-9;
        if(dt<=0||dt>.05){++dropped;suspend();previous=hands;lastTime=time;fit(hands);return {};}
        std::array<Vec,2> speed{};
        for(size_t i=0;i<2;++i){
            // Real controller translation in tracking space; head motion and
            // virtual origin changes must not manufacture a stroke.
            speed[i]=(hands[i]->trackingPosition-previous[i]->trackingPosition)/dt;
            if(!finite(speed[i])||length(speed[i])>6.){++dropped;suspend();previous=hands;lastTime=time;fit(hands);return {};}
            speed[i]=capped(speed[i],3.5);
        }
        double next=Step-accumulator,elapsed=0;unsigned count=0;
        while(next<=dt+1e-10&&count<6){
            const double f=std::clamp(next/dt,0.,1.);
            TrackedPalms sample;
            for(size_t i=0;i<2;++i){
                auto a=*previous[i],c=*hands[i];Vec normal=unit(a.normal*(1-f)+c.normal*f);
                if(length(normal)<.5)normal=c.normal;
                sample[i]=TrackedPalm{a.offset*(1-f)+c.offset*f,normal,a.trackingPosition*(1-f)+c.trackingPosition*f};
            }
            // A tick may span several presentation samples. Consume the
            // measured displacement over its whole interval, not just the
            // velocity of the frame in which its endpoint occurs. This is a
            // tick-mean kinematic approximation, not sub-tick fluid solving.
            const double part=std::clamp(next-elapsed,0.,dt-elapsed);
            std::array<Vec,2> sweep{};
            for(size_t i=0;i<2;++i){
                pendingSweep[i]+=speed[i]*part;
                sweep[i]=pendingSweep[i]/Step;
            }
            elapsed+=part;pendingSweep={};
            const Vec before=b.body.position;
            tick(area,sample,sweep);
            const Vec desired=b.body.position;
            b.body.position=area.local(clipSwimMotion(area.world(before),area.world(desired),b.body.velocity,blocked));
            if(length(b.body.position-desired)>1e-7)++contacts;
            // Physical crouching is not an artificial downward movement. If
            // already below our coarse clearance proxy, stop further simulated
            // descent instead of popping the camera upward. Reject a rising bed
            // that would require an abrupt artificial step.
            if(auto y=floor(area.world(b.body.position));y){
                const double minimum=*y-area.surface+.92;
                if(b.body.position.y<minimum){
                    if(minimum>before.y+.04){
                        b.body.position.x=before.x;b.body.position.z=before.z;
                        b.body.velocity.x=b.body.velocity.z=0;
                    }
                    b.body.position.y=std::max(b.body.position.y,std::min(before.y,minimum));
                    if(b.body.position.y<=before.y)b.body.velocity.y=std::max(0.,b.body.velocity.y);
                }
            }
            next+=Step;++count;
            if(!area.immersed(area.world(b.body.position),true))break;
        }
        // Retain the unconsumed fraction across display frames. leave(),
        // suspend() and every invalid-sample path clear it with the clock.
        for(size_t i=0;i<2;++i)pendingSweep[i]+=speed[i]*(dt-elapsed);
        accumulator=std::clamp(accumulator+dt-count*Step,0.,Step);
        previous=hands;lastTime=time;
        Vec delta=area.world(b.body.position)-center;
        if(!finite(delta)){suspend();return {};}
        if(!area.immersed(center+delta,true))leave();
        return delta;
    }
};
inline Orientation between(Vec a,Vec b){
    a=unit(a);b=unit(b);double c=std::clamp(dot(a,b),-1.,1.);
    if(c>1-1e-10)return {};
    if(c< -1+1e-10){Vec axis=unit(cross(a,{1,0,0}));if(length(axis)<.5)axis=unit(cross(a,{0,0,1}));return {axis.x,axis.y,axis.z,0};}
    Vec v=cross(a,b);return scalevr::normalized({v.x,v.y,v.z,1+c});
}
// Rigid weights from John's existing mesh. Per-part matrices transform
// rest geometry without rebuilding/uploading the 11,520 triangles per frame.
inline scalevr::Pose proxyPart(const Swim3D& s,Vec center,int bone){
    Orientation local{};Vec rest{},now{};
    if(bone>=4&&bone<16){
        size_t i=size_t((bone-4)/3);int part=(bone-4)%3;
        auto a=limb(s.dimensions,i,{}),b=paddle(s.dimensions,i,s.joints[i]).limb;
        if(part==0){rest=a.root;now=b.root;local=between(a.joint-a.root,b.joint-b.root);}
        else if(part==1){rest=a.joint;now=b.joint;local=between(a.end-a.joint,b.end-b.joint);}
        else{rest=a.end;now=b.end;local=between(a.end-a.joint,b.end-b.joint);}
    }
    auto orientation=multiplyQ(s.rigid.orientation,local);
    return {center+scalevr::rotate(s.rigid.orientation,now)-scalevr::rotate(orientation,rest),orientation};
}
}
