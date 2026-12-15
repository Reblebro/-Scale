#pragma once
#include "leviathan-living-water.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan {
// Admission guard only, not collision response or fluid boundary conditions.
// A sphere covering each declared proxy is orientation-independent; its
// swept center AABB is conservative for the straight trial translation.
// Human covers the existing contact/volume proxy and palm load offsets;
// not a full animated mesh collider. A rejection freezes the whole trial.
struct TerrainSceneGuard {
    const scalevr::LabWorld& world;
    const WaterArea& area;
    double margin=.02;
    unsigned rejectedActor{};
    scalevr::WetClearance last{};
    bool check(Vec a,Vec b,double radius,unsigned actor){
        if(!finite(a)||!finite(b)||!std::isfinite(radius)||radius<=0||
           !std::isfinite(margin)||margin<0){rejectedActor=actor;return false;}
        a=area.world(a);b=area.world(b);
        const double r=radius+margin;
        Box box{};
        for(int i=0;i<3;++i){
            box.lo[i]=std::min(a[i],b[i])-r;box.hi[i]=std::max(a[i],b[i])+r;
        }
        const scalevr::WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,
            WaterArea::MinZ,WaterArea::MaxZ,area.surface};
        last=scalevr::wetClearance(world,wet,box);
        if(!last.clear()){rejectedActor=actor;return false;}
        return true;
    }
    static double fishRadius(const PointTail& f){
        return std::max({.5*f.species.length,f.species.tailLever,f.rigid.body.radius()});
    }
    static double hullRadius(const PilotedSub& h){
        return std::max({length(h.halfExtent),h.rigid.body.radius(),length(h.buoyancyOffset)});
    }
    bool operator()(const Swim3D& h0,const PointTail& f0,const PilotedSub& s0,
                    const Swim3D& h1,const PointTail& f1,const PilotedSub& s1){
        rejectedActor=0;
        // 1.4 m accepted palm offset plus .05 m palm immersion radius.
        const double humanRadius=std::max({1.45,length(SwimLower),length(SwimUpper),
            h0.rigid.body.radius(),h1.rigid.body.radius()});
        return check(h0.rigid.body.position,h1.rigid.body.position,humanRadius,1)&&
               check(f0.rigid.body.position,f1.rigid.body.position,std::max(fishRadius(f0),fishRadius(f1)),2)&&
               check(s0.rigid.body.position,s1.rigid.body.position,std::max(hullRadius(s0),hullRadius(s1)),3);
    }
    // Dynamic actor: check both orientation-independent segment envelopes.
    // The inactive single-body placeholder cannot authorize terrain admission.
    bool operator()(const Swim3D& h0,const DynamicTail& f0,const PilotedSub& s0,
                    const Swim3D& h1,const DynamicTail& f1,const PilotedSub& s1){
        rejectedActor=0;
        const double humanRadius=std::max({1.45,length(SwimLower),length(SwimUpper),
            h0.rigid.body.radius(),h1.rigid.body.radius()});
        auto radius=[](const RigidSwimBody& b,double len){
            const double a=len*.5;
            if(!std::isfinite(a)||a<=0||!std::isfinite(b.body.volume)||b.body.volume<=0)
                return std::numeric_limits<double>::quiet_NaN();
            return std::max(a,std::sqrt(3*b.body.volume/(4*Pi*a)));
        };
        const double t0=radius(f0.torso,f0.species.length-f0.tailLength),
                     t1=radius(f1.torso,f1.species.length-f1.tailLength),
                     fR0=radius(f0.tail,f0.tailLength),fR1=radius(f1.tail,f1.tailLength);
        if(!std::isfinite(t0)||!std::isfinite(t1)||!std::isfinite(fR0)||!std::isfinite(fR1)){
            rejectedActor=2;return false;
        }
        return check(h0.rigid.body.position,h1.rigid.body.position,humanRadius,1)&&
               check(f0.torso.body.position,f1.torso.body.position,std::max(t0,t1),2)&&
               check(f0.tail.body.position,f1.tail.body.position,std::max(fR0,fR1),2)&&
               check(s0.rigid.body.position,s1.rigid.body.position,std::max(hullRadius(s0),hullRadius(s1)),3);
    }
};
}
