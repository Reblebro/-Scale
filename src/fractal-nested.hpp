#pragma once
#include "fractal-dimensions.hpp"

namespace fractal {
inline constexpr int NestedWarmTier=4,NestedRevealTier=5;
inline constexpr double NestedSize=1./1024.;
inline constexpr double NestedEnter=.078,NestedLeave=.135;
inline bool nestedCollisionTier(double size){return size<=NestedSize+1e-12;}
inline const char* nestedName(Kind kind){
    switch(kind){
        case Kind::Coast:return "BRINE VAULT";
        case Kind::Root:return "AMBER SEED HOLLOW";
        default:return "WAYMARK SUB-CHAMBER";
    }
}
struct Nested {
    Site chamber;
    Box host;
    std::size_t hostPart{};
    Vec center{};
    bool near(Vec feet,double radius)const{return length(feet-center)<radius;}
};
// A second layer occupies a single explicit parent plinth. All geometry is
// within its original horizontal envelope (the little entrance ramp may
// touch the outside lip). The parent host never changes in world storage.
inline std::optional<Nested> nest(const Site& parent){
    for(std::size_t i=0;i<parent.count;++i){
        if(!parent.parts[i].nestedHost)continue;
        const Box host=global(parent,parent.parts[i]);
        const auto extent=host.hi-host.lo;
        if(extent.x<.07||extent.z<.045||extent.y<.018)return {};
        const Vec center=(host.lo+host.hi)*.5;
        const Vec floor{center.x,host.lo.y,center.z};
        Nested out;
        out.host=host;out.hostPart=i;out.center=center;
        auto& s=out.chamber;
        s.anchor={parent.anchor.kind,floor,mix(parent.anchor.key^0xd4a77e31u)};
        const bool coastal=s.anchor.kind==Kind::Coast,root=s.anchor.kind==Kind::Root;
        const int stone=root?Timber:Stone, trim=root?Copper:coastal?Quartz:Enamel;
        const double w=extent.x*.47,d=extent.z*.45;
        auto put=[&](Vec lo,Vec hi,int mat,bool relic=false){s.add(lo,hi,mat,relic);};
        // Continuous physical floor just inside the old altar envelope.
        put({-w,0,-d},{w,.00055,d},stone);
        // Seven tiles along the approach and open south door. Step height is
        // <1 mm, reachable by a 1.46 mm tall player. No closing gate.
        for(int j=0;j<6;++j){
            const double z=d-.003-j*.007;
            put({-.004,.00055,z-.0026},{.004,.00083,z+.0026},j%2?trim:stone);
        }
        for(int side:{-1,1}){
            const double x=side*(w-.0025);
            // Breathing gaps and an open courtyard, never a solid boundary.
            for(double z:{-.017,.015}){
                put({x-.0018,.00055,z-.005},{x+.0018,.007,z+.005},stone);
                put({x-.0022,.007,z-.0053},{x+.0022,.008,z+.0053},trim);
            }
            // Small towers and inset roofs with stepped block silhouette.
            const double sx=side*.023;
            put({sx-.003,.00055,-.014},{sx+.003,.013,-.008},stone);
            put({sx-.0038,.013,-.0148},{sx+.0038,.0145,-.0072},trim);
            put({sx-.002,.0145,-.0128},{sx+.002,.017,-.0092},trim);
            for(int n=0;n<3;++n){
                const unsigned h=mix(s.anchor.key^unsigned(7+side*3+n));
                const double z=.008+n*.004,xx=side*(.014+double(h&3)*.001);
                const double top=.003+double((h>>2)&7)*.0004;
                put({xx-.001,.00055,z-.001},{xx+.001,top,z+.001},root?Leaves:trim);
            }
        }
        // An arch frames the survey relic. Both piers and lintel are actual
        // collision bodies; central walkway can be traversed on foot.
        for(int side:{-1,1}){
            const double x=side*.0065;
            put({x-.0015,.00055,-.020},{x+.0015,.010,-.017},stone);
        }
        put({-.008,.010,-.020},{.008,.0115,-.017},trim);
        put({-.003,.00055,-.020},{.003,.0025,-.014},trim);
        s.relic={0,.0041,-.017};
        put(s.relic-Vec{.0012,.0012,.0012},s.relic+Vec{.0012,.0012,.0012},Quartz,true);
        // All nine physical low walls stay inside the original plinth;
        // the north corridor includes the verified x=14mm escape route.
        if(!addVaultWalls(s,{w,-d,d,.00055,
               extent.y*.79,extent.y*.17,.0012,.011,.008,true}))return {};
        return out;
    }
    return {};
}
// Parent collision/render ownership must agree: only the hand-picked plinth
// is absent at the second tier. For a prospective grow query the old host is
// restored even if the player once deferred it, preventing expansion into it.
inline Deferred parentMask(Deferred deferred,const std::optional<Nested>& nested,
                           bool active,double prospectiveSize){
    if(nested&&active){
        if(nestedCollisionTier(prospectiveSize))deferred.set(nested->hostPart);
        else deferred.reset(nested->hostPart);
    }
    return deferred;
}
}
