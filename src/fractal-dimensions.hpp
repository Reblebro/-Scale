#pragma once

#include "world.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <charconv>
#include <istream>
#include <ostream>
#include <set>

namespace fractal {
enum class Kind { Coast, Root, Waystone };
inline constexpr int WarmTier=2, RevealTier=3;
inline constexpr double EnterRadius=.76, LeaveRadius=1.18;
inline constexpr double HalfWidth=.23, Height=.105;
inline constexpr std::size_t MaxParts=192, MaxDiscoveries=4096, TerraceCount=108;
inline constexpr double RevealSize=1./64.;
inline const char* name(Kind kind){
    switch(kind){
        case Kind::Coast:return "TIDELACE COURT";
        case Kind::Root:return "ROOTHEART HOLLOW";
        default:return "WAYMARK CHAMBER";
    }
}
struct Anchor { Kind kind{}; Vec base{}; unsigned key{}; };
struct Part { Box box{}; int material{}; bool relic{}; bool nestedHost{}; };
// A bounded interior envelope, derived from actual admitted architecture.
// Side/portal wall panels use the ordinary physical Part path. The arched
// overhead shell is render-only, above the normal walking clearance.
struct VaultPlan {
    double halfX{},north{},south{},bottom{},spring{},rise{},thickness{};
    double sideGap{},endGap{};
    bool nested{};
    double ceiling(double x) const {
        const double u=std::clamp(x/halfX,-1.,1.);
        return spring+rise*std::sqrt(std::max(0.,1.-u*u));
    }
    bool contains(Vec relative) const {
        return std::abs(relative.x)<halfX-thickness &&
            relative.z>north+thickness && relative.z<south-thickness &&
            relative.y>=bottom && relative.y<ceiling(relative.x);
    }
};
struct Site {
    Anchor anchor{}; std::array<Part,MaxParts> parts{}; std::size_t count{};
    Vec relic{};
    std::optional<VaultPlan> vault;
    void add(Vec a,Vec b,int material,bool discovery=false,bool nestedHost=false){
        if(count<parts.size())parts[count++]={{a,b},material,discovery,nestedHost};
    }
    bool near(Vec feet,double radius)const{return length(feet-anchor.base)<radius;}
};
inline unsigned rootKey(Cell root,unsigned seed){
    return mix(unsigned(root.x)*0x85ebca6bu ^ unsigned(root.y)*0xc2b2ae35u ^
        unsigned(root.z)*0x27d4eb2fu ^ seed ^ 0x833e4f23u);
}
// Build the miniature directly in the host's coordinate system. The entry
// faces south and both east/west have escape gaps. All geometry that blocks
// a walker is emitted from exactly these same boxes.
inline Site layout(Anchor anchor){
    Site s;s.anchor=anchor;
    const bool root=anchor.kind==Kind::Root, coast=anchor.kind==Kind::Coast;
    const int wall=root?Timber:Stone,trim=root?Copper:coast?Quartz:Enamel;
    const auto p=[&](double x,double y,double z){return Vec{x,y,z};};
    auto add=[&](Vec a,Vec b,int m){s.add(a,b,m);};
    add(p(-.225,-.050,-.225),p(.225,0,.225),root?Timber:Stone);
    // Three broad steps approach the court; individual risers are climbable
    // at the reveal tier. The low stair is also an easy way out.
    for(int n=0;n<3;++n)
        add(p(-.07,-.055,.225+n*.024),p(.07,-n*.008,.249+n*.024),wall);
    // Low side walls broken by broad passages; alternating capped pillars.
    for(int side:{-1,1}){
        const double x=side*.199;
        for(double z:{-.18,.12}){
            add(p(x-.023,0,z-.045),p(x+.023,.047,z+.045),wall);
            add(p(x-.027,.047,z-.049),p(x+.027,.057,z+.049),trim);
        }
        for(double z:{-.215,.188}){
            add(p(x-.025,0,z-.025),p(x+.025,.102,z+.025),wall);
            add(p(x-.031,.102,z-.031),p(x+.031,.114,z+.031),trim);
        }
    }
    // Recessed shrine under a lintel; never closes the central route.
    for(int side:{-1,1}){
        const double x=side*.075;
        add(p(x-.020,0,-.18),p(x+.020,.095,-.135),wall);
    }
    add(p(-.11,.095,-.19),p(.11,.116,-.125),wall);
    s.add(p(-.05,0,-.20),p(.05,.022,-.145),trim,false,true);
    // Tiled path, two micro planters and seed-dependent crystal stems;
    // the slab is the authoritative floor, the raised pieces are physical.
    for(int i=0;i<5;++i){
        const double z=.16-i*.055;
        add(p(-.045,0,z-.021),p(.045,.003,z+.021),i%2?trim:wall);
    }
    for(int side:{-1,1}){
        const double x=side*.115;
        add(p(x-.032,0,-.025),p(x+.032,.014,.038),root?Dirt:Clay);
        for(int i=0;i<3;++i){
            const unsigned h=mix(anchor.key ^ unsigned(i+side*7+17));
            const double dx=(double(h&255)/255.-.5)*.035;
            const double z=(double((h>>8)&255)/255.-.5)*.042;
            const double height=.026+double((h>>16)&255)/255.*.033;
            add(p(x+dx-.005,.014,z-.005),p(x+dx+.005,height,z+.005),root?Leaves:trim);
        }
    }
    // Distinct landmarks, not three palette swaps. These all leave the
    // central approach and side exits open at the reveal tier.
    if(coast){
        for(int side:{-1,1}){
            const double x=side*.14;
            // Tide-garden rims and little mineral stacks.
            add(p(x-.042,0,.067),p(x+.042,.009,.124),Clay);
            add(p(x-.047,.009,.064),p(x-.038,.020,.127),Quartz);
            add(p(x+.038,.009,.064),p(x+.047,.020,.127),Quartz);
            add(p(x-.038,.009,.118),p(x+.038,.020,.127),Quartz);
        }
    }else if(root){
        for(int side:{-1,1}){
            const double x=side*.145;
            add(p(x-.021,0,-.10),p(x+.021,.073,-.063),Timber);
            add(p(x-.031,.073,-.11),p(x+.031,.091,-.053),Leaves);
            add(p(x-.018,.091,-.093),p(x+.018,.116,-.070),Timber);
        }
        add(p(-.17,.116,-.092),p(.17,.131,-.066),Timber);
    }else{
        for(int side:{-1,1}){
            const double x=side*.14;
            add(p(x-.029,0,.084),p(x+.029,.043,.142),Stone);
            add(p(x-.023,.043,.09),p(x+.023,.055,.136),Enamel);
            add(p(x-.014,.055,.10),p(x+.014,.079,.126),Quartz);
        }
        add(p(-.099,.116,-.18),p(.099,.122,-.135),Copper);
    }
    s.relic=p(0,.038,-.171);
    s.add(s.relic-Vec{.012,.012,.012},s.relic+Vec{.012,.012,.012},Quartz,true);
    return s;
}
// Portals in all four directions must remain continuous with the older
// court exits. Wall panels are part of the normal collision/deferred path;
// the relic remains last (save, discovery and mask ownership invariant).
inline bool addVaultWalls(Site& s,VaultPlan v){
    if(!s.count||!s.parts[s.count-1].relic||s.count+(v.nested?9:8)>s.parts.size())return false;
    const Part relic=s.parts[--s.count];
    const int mat=s.anchor.kind==Kind::Root?Timber:Stone;
    for(int sign:{-1,1}){
        const double x0=sign<0?-v.halfX:v.halfX-v.thickness;
        const double x1=x0+v.thickness;
        s.add({x0,v.bottom,v.north},{x1,v.spring,-v.sideGap},mat);
        s.add({x0,v.bottom,v.sideGap},{x1,v.spring,v.south},mat);
        const double z0=sign<0?v.north:v.south-v.thickness,z1=z0+v.thickness;
        auto panel=[&](double lo,double hi){
            if(hi>lo)s.add({lo,v.bottom,z0},{hi,v.spring,z1},mat);
        };
        if(v.nested){
            // The original north x=14mm and south bypass x=38mm
            // traversals remain open. Rear portal is offset rather than a
            // giant black window behind the altar. South retains a central
            // entrance as well as its original side bypass.
            if(sign<0){
                const double center=v.halfX*.30;
                panel(-v.halfX,center-v.endGap);panel(center+v.endGap,v.halfX);
            }else{
                const double center=v.halfX*.81,half=v.halfX*.14;
                panel(-v.halfX,-v.endGap);panel(v.endGap,center-half);
                panel(center+half,v.halfX);
            }
        }else{
            panel(-v.halfX,-v.endGap);panel(v.endGap,v.halfX);
        }
    }
    s.parts[s.count++]=relic;
    s.vault=v;return true;
}
inline bool addParentVault(Site& s){
    double bottom=0.,top=0.;
    for(std::size_t i=0;i<s.count;++i){
        bottom=std::min(bottom,s.parts[i].box.lo.y);
        top=std::max(top,s.parts[i].box.hi.y);
    }
    return addVaultWalls(s,{.286,-.294,.323,bottom-.018,top+.012,.100,.016,
                           .065,.075,false});
}
// Adapt a court to an actual sloping roof. Tile tops are bounded by the
// highest terrain sample at each footprint; no invisible ramp or changed
// macro collision. The same transformed boxes drive rendering and movement.
template<class Roof>
std::optional<Site> conform(Anchor anchor,const Roof& roof){
    const auto base=roof(anchor.base.x,anchor.base.z);
    if(!std::isfinite(base))return {};
    anchor.base.y=base+.001;
    const Site plan=layout(anchor);
    Site result;result.anchor=anchor;
    const auto span=[&](double x0,double z0,double x1,double z1){
        double hi=-1e9;
        for(double x:{x0,(x0+x1)*.5,x1})for(double z:{z0,(z0+z1)*.5,z1}){
            const double y=roof(anchor.base.x+x,anchor.base.z+z);
            if(!std::isfinite(y))return y;
            hi=std::max(hi,y);
        }
        return hi-anchor.base.y+.001;
    };
    // 45 mm terraces, plus a 3-tile wide extension at the entrance.
    constexpr double tile=.045;constexpr int n=10;
    for(int z=0;z<n+2;++z)for(int x=0;x<n;++x){
        if(z>=n&&(x<3||x>6))continue;
        const double x0=-.225+x*tile,z0=-.225+z*tile;
        const double y=span(x0,z0,x0+tile,z0+tile);
        if(!std::isfinite(y))return {};
        result.add({x0,y-.035,z0},{x0+tile,y+.0003,z0+tile},
            anchor.kind==Kind::Root?Timber:Stone);
    }
    // The original slab and 3 entrance stairs are replaced by terraces.
    for(std::size_t i=4;i<plan.count;++i){
        auto p=plan.parts[i];const auto& b=p.box;
        double x=(b.lo.x+b.hi.x)*.5,z=(b.lo.z+b.hi.z)*.5;
        // Snap to a terrace cell's exact high point so caps and pillars
        // share a repeatable support elevation. Each solid remains occupied.
        const double x0=-.225+std::clamp(int(std::floor((x+.225)/tile)),0,n-1)*tile;
        const double z0=-.225+std::clamp(int(std::floor((z+.225)/tile)),0,n+1)*tile;
        double y=span(x0,z0,x0+tile,z0+tile);
        const double partTop=span(b.lo.x,b.lo.z,b.hi.x,b.hi.z);
        if(!std::isfinite(y)||!std::isfinite(partTop))return {};
        if(b.lo.y<=.003)y=std::max(y,partTop);
        p.box.lo.y+=y;p.box.hi.y+=y;
        if(p.relic)result.relic=(p.box.lo+p.box.hi)*.5;
        if(result.count==result.parts.size())return {};
        result.parts[result.count++]=p;
    }
    // The recursive host is supported by whole terrace footprints, not
    // just point samples of the roof below the plinth. On a sloping coast
    // a neighboring broad paver can otherwise rise THROUGH the tiny room.
    // Preserve that physical paver, raise the host onto its highest support,
    // and retain the old lower volume as a visible solid foundation.
    for(std::size_t i=TerraceCount;i<result.count;++i){
        auto& host=result.parts[i];if(!host.nestedHost)continue;
        const Box original=host.box;
        double support=original.lo.y;
        for(std::size_t j=0;j<TerraceCount;++j){
            const auto& b=result.parts[j].box;
            if(b.lo.x<original.hi.x&&b.hi.x>original.lo.x&&
               b.lo.z<original.hi.z&&b.hi.z>original.lo.z)
                support=std::max(support,b.hi.y+.0002);
        }
        const double lift=support-original.lo.y;
        if(lift>1e-8){
            if(result.count==result.parts.size()||!result.parts[result.count-1].relic)return {};
            host.box.lo.y+=lift;host.box.hi.y+=lift;
            Part foundation=host;foundation.box={original.lo,{original.hi.x,support,original.hi.z}};
            foundation.nestedHost=false;
            result.parts[result.count]=result.parts[result.count-1];
            result.parts[result.count-1]=foundation;++result.count;
        }
        auto& relic=result.parts[result.count-1];
        const double rise=std::max(0.,host.box.hi.y+.0025-relic.box.lo.y);
        relic.box.lo.y+=rise;relic.box.hi.y+=rise;
        result.relic=(relic.box.lo+relic.box.hi)*.5;
        // A normal 2.34cm avatar cannot jump vertically onto an arbitrary
        // 22mm slab. Give the altar a physical south stair, with millimeter
        // risers and roof-owned support, rather than requiring flight.
        const double centerX=(host.box.lo.x+host.box.hi.x)*.5;
        for(int step=0;step<14;++step){
            const double z0=host.box.hi.z+step*.018,z1=z0+.018;
            const double x0=centerX-.029,x1=centerX+.029;
            double base=-1e9;
            for(std::size_t j=0;j<TerraceCount;++j){
                const auto& b=result.parts[j].box;
                if(b.lo.x<x1&&b.hi.x>x0&&b.lo.z<z1&&b.hi.z>z0)
                    base=std::max(base,b.hi.y+.0001);
            }
            const double top=host.box.hi.y-(step+1)*.0095;
            if(base>=top||base<-1e8)continue;
            if(result.count==result.parts.size())return {};
            const Part stair{{{x0,base,z0},{x1,top,z1}},host.material,false,false};
            result.parts[result.count]=result.parts[result.count-1];
            result.parts[result.count-1]=stair;++result.count;
        }
        break;
    }
    if(!addParentVault(result))return {};
    return result;
}
inline Box global(const Site& s,const Part& p){
    return {p.box.lo+s.anchor.base,p.box.hi+s.anchor.base};
}
using Deferred=std::bitset<MaxParts>;
inline bool visiblePart(const Part& p,bool found){return !p.relic||!found;}
inline Deferred occupiedParts(const Site& s,Box hull,bool found){
    Deferred result;
    for(std::size_t i=0;i<s.count;++i)
        if(visiblePart(s.parts[i],found)&&hull.intersects(global(s,s.parts[i])))result.set(i);
    return result;
}
inline bool overlaps(const Site& s,Box body,bool found,const Deferred* deferred=nullptr){
    for(std::size_t i=0;i<s.count;++i)
        if((!deferred||!deferred->test(i))&&visiblePart(s.parts[i],found)&&body.intersects(global(s,s.parts[i])))return true;
    return false;
}
inline double sweep(const Site& s,Box body,int axis,double distance,double size,bool found,const Deferred* deferred=nullptr){
    if(std::abs(distance)<1e-12)return distance;
    Box path=body;
    if(distance>0)path.hi[axis]+=distance;else path.lo[axis]+=distance;
    const double eps=std::clamp(size*.002,1e-10,1e-7);
    double allowed=distance;
    for(std::size_t i=0;i<s.count;++i){
        const auto& p=s.parts[i];if((deferred&&deferred->test(i))||!visiblePart(p,found))continue;
        const Box block=global(s,p);
        if(!path.intersects(block))continue;
        if(distance>0)allowed=std::min(allowed,std::max(0.,block.lo[axis]-body.hi[axis]-eps));
        else allowed=std::max(allowed,std::min(0.,block.hi[axis]-body.lo[axis]+eps));
    }
    return allowed;
}
inline std::optional<std::pair<double,bool>> ray(const Site& s,Vec eye,Vec direction,double reach,bool found,const Deferred* deferred=nullptr){
    std::optional<std::pair<double,bool>> result;
    for(std::size_t i=0;i<s.count;++i){
        const auto& p=s.parts[i];if((deferred&&deferred->test(i))||!visiblePart(p,found))continue;
        const auto b=global(s,p);
        if(auto hit=intersectRay(eye,direction,b,reach);hit&&(!result||hit->at<result->first))
            result={{hit->at,p.relic}};
    }
    return result;
}
// Include position and kind, not just a 32-bit procedural key, in discovery
// identity. Quantized macro coordinates remain stable between tier changes.
struct Identity {
    int kind{},x{},z{};unsigned key{};
    auto operator<=>(const Identity&)const=default;
};
inline Identity identity(Anchor a){return {int(a.kind),int(std::lround(a.base.x*1024)),int(std::lround(a.base.z*1024)),a.key};}
// A purely visual transition; does not track any collision/query state.
inline constexpr double HostDissolveSeconds=.22, HostOwnerRadius=.63;
// Rigid fractal metadata lives outside grass displacement (0 < tag < .20)
// and below the coastal/canopy receiver range (tag > .25). Exact binary
// fractions survive the vertex attribute float path at every material id.
inline constexpr float StorySurfaceTag=.203125f, StoryHostTag=.21875f, CourtStoneTag=.234375f;
static_assert(StorySurfaceTag>.20f&&CourtStoneTag<.25f);
struct HostFade {
    std::optional<Anchor> owner;
    double phase{};
    void advance(const std::optional<Anchor>& active,Vec feet,double dt){
        if(active && active->kind!=Kind::Root){
            if(!owner||identity(*owner)!=identity(*active)){owner=active;phase=0.;}
        }else if(!owner||length(feet-owner->base)>LeaveRadius){
            *this={};return;
        }
        const bool showCourt=active&&active->kind!=Kind::Root;
        const double step=std::clamp(dt,0.,.05)/HostDissolveSeconds;
        phase=std::clamp(phase+(showCourt?step:-step),0.,1.);
        if(!showCourt&&phase==0.)owner.reset();
    }
    double coverage()const{return phase*phase*(3.-2.*phase);}
};

struct TerraceFace {Box box;int side;};
template<class Emit>
void terraceFaces(const Site& site,std::size_t index,const Deferred& hidden,Emit emit){
    const auto a=site.parts[index].box;
    const auto equal=[](double x,double y){return std::abs(x-y)<1e-10;};
    for(int side=0;side<6;++side){
        const int axis=side/2;
        if(axis==1){emit(TerraceFace{a,side});continue;}
        const int across=2-axis;
        const bool high=side%2;
        const double boundary=high?a.hi[axis]:a.lo[axis];
        double opaqueLo=a.hi.y,opaqueHi=a.hi.y;
        for(std::size_t j=0;j<std::min(site.count,TerraceCount);++j){
            if(j==index||hidden.test(j))continue;
            const auto b=site.parts[j].box;
            if(!equal(boundary,high?b.lo[axis]:b.hi[axis])||
               !equal(a.lo[across],b.lo[across])||!equal(a.hi[across],b.hi[across]))continue;
            opaqueLo=std::max(a.lo.y,b.lo.y);
            opaqueHi=std::min(a.hi.y,b.hi.y);
            break;
        }
        if(opaqueLo>=opaqueHi){emit(TerraceFace{a,side});continue;}
        if(a.lo.y<opaqueLo){Box below=a;below.hi.y=opaqueLo;emit(TerraceFace{below,side});}
        if(opaqueHi<a.hi.y){Box above=a;above.lo.y=opaqueHi;emit(TerraceFace{above,side});}
    }
}
struct Journal {
    std::set<Identity> found;
    bool contains(Anchor a)const{return found.contains(identity(a));}
    bool discover(Anchor a){return found.size()<MaxDiscoveries&&found.insert(identity(a)).second;}
    void write(std::ostream& out,const char* tag="fractal1")const{
        if(found.empty())return;
        out<<tag<<" "<<found.size();
        for(auto i:found)out<<" "<<i.kind<<" "<<i.x<<" "<<i.z<<" "<<i.key;
        out<<"\n";
    }
    bool read(std::istream& in){
        std::size_t n{};Journal next;
        if(!(in>>n)||n>MaxDiscoveries)return false;
        for(std::size_t i=0;i<n;++i){
            Identity id;
            if(!(in>>id.kind>>id.x>>id.z>>id.key)||id.kind<0||id.kind>2||
               std::abs(std::int64_t(id.x))>2097152||std::abs(std::int64_t(id.z))>2097152||
               !next.found.insert(id).second)return false;
        }
        in>>std::ws;if(!in.eof())return false;
        *this=std::move(next);return true;
    }
};
inline bool collisionTier(double size){return size<=RevealSize+1e-12;}
}
