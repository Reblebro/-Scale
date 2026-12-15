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
    // The hull is an oriented box, not a sphere of its diagonal radius.
    // Its exact world AABB is used for water footprint/surface/construction
    // admission. In canonical-contact mode, bed clearance is instead
    // certified against the actual OBB with the finite terrain sweep.
    bool checkHullPose(const PilotedSub& h,bool canonicalContact){
        if(!h.valid()){rejectedActor=3;return false;}
        const Vec center=area.world(h.rigid.body.position);
        const auto q=h.rigid.orientation;
        const Vec x=scalevr::rotate(q,{h.halfExtent.x,0,0});
        const Vec y=scalevr::rotate(q,{0,h.halfExtent.y,0});
        const Vec z=scalevr::rotate(q,{0,0,h.halfExtent.z});
        const Vec extent{std::abs(x.x)+std::abs(y.x)+std::abs(z.x),
                         std::abs(x.y)+std::abs(y.y)+std::abs(z.y),
                         std::abs(x.z)+std::abs(y.z)+std::abs(z.z)};
        const Vec pad{margin,margin,margin};
        if(!finite(center)||!finite(extent)){rejectedActor=3;return false;}
        const Box bounds{center-extent-pad,center+extent+pad};
        const scalevr::WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,
            WaterArea::MinZ,WaterArea::MaxZ,area.surface};
        last=scalevr::wetClearance(world,wet,bounds);
        if(!last.valid||!last.insideFootprint||!last.belowSurface||!last.clearConstruction){
            rejectedActor=3;return false;
        }
        if(!canonicalContact){
            if(!last.aboveBed){rejectedActor=3;return false;}
            return true;
        }
        auto body=h.rigid;body.body.position=center;
        const auto bed=sweepTerrainBed(world,body,h.halfExtent,0.);
        const auto solid=sweepConstruction(world,body,h.halfExtent,0.);
        if(!bed.valid||(bed.kind!=FiniteSweepKind::Clear&&bed.kind!=FiniteSweepKind::Touch)||
           !solid.valid||solid.kind!=FiniteSweepKind::Clear){
            rejectedActor=3;return false;
        }
        return true;
    }
    bool operator()(const Swim3D& h0,const PointTail& f0,const PilotedSub& s0,
                    const Swim3D& h1,const PointTail& f1,const PilotedSub& s1){
        return (*this)(h0,f0,s0,h1,f1,s1,false);
    }
    bool operator()(const Swim3D& h0,const PointTail& f0,const PilotedSub& s0,
                    const Swim3D& h1,const PointTail& f1,const PilotedSub& s1,
                    bool canonicalContact){
        rejectedActor=0;
        // 1.4 m accepted palm offset plus .05 m palm immersion radius.
        const double humanRadius=std::max({1.45,length(SwimLower),length(SwimUpper),
            h0.rigid.body.radius(),h1.rigid.body.radius()});
        return check(h0.rigid.body.position,h1.rigid.body.position,humanRadius,1)&&
               check(f0.rigid.body.position,f1.rigid.body.position,std::max(fishRadius(f0),fishRadius(f1)),2)&&
               checkHullPose(s0,canonicalContact)&&checkHullPose(s1,canonicalContact);
    }
};
}
