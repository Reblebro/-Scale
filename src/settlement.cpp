#include "settlement.hpp"
#include "render.hpp"
#include "goblin-rig.hpp"
#include "goblin-foot-ik.hpp"
#include <cstring>
#include <unordered_map>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include "witness-horror.hpp"

namespace settlement {
namespace {
// Fine-scale terrain can dip below a level terrace by several leaves. A
// vertical stone footing gives the wall/road real support without altering
// the much larger metre-scale mountain mesh.
void footing(World& world,Cell bottom,int limit=96){
    for(int n=0;n<limit;++n){
        const Cell cell=bottom-Cell{0,n,0};
        if(world.sample(FineDepth,cell).solid())break;
        world.apply({FineDepth,cell,Stone,{},true},false);
    }
}
// Three immutable templates, shared by every faction and region. No World,
// collision state, OpenGL object or player edits cross the worker boundary.
using Blueprints=std::array<std::vector<std::uint8_t>,3>;
std::shared_future<Blueprints>& blueprintFuture(){
    static auto future=std::async(std::launch::async,[]{
        Blueprints result;
        for(int district=0;district<3;++district){
            const int w=district==0?Fortress::width:Territories::outpostWidth;
            const int d=district==0?Fortress::depth:Territories::outpostDepth;
            const int h=district==0?Fortress::height:Territories::outpostHeight;
            auto& cells=result[district];cells.reserve(std::size_t(w)*d*h);
            for(int z=0;z<d;++z)for(int x=0;x<w;++x)for(int y=0;y<h;++y)
                cells.push_back(std::uint8_t(district==0?Fortress::material(x,y,z):
                    Territories::villageMaterial(district,x,y,z)));
        }
        return result;
    }).share();
    return future;
}
const Blueprints* readyBlueprints(){
    auto& f=blueprintFuture();
    if(f.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return nullptr;
    try{return &f.get();}catch(...){return nullptr;} // exact synchronous fallback
}
int blueprintMaterial(const Blueprints* plans,int district,int x,int y,int z){
    if(y<0)return Stone;
    if(!plans)return district==0?Fortress::material(x,y,z):Territories::villageMaterial(district,x,y,z);
    const int w=district==0?Fortress::width:Territories::outpostWidth;
    const int h=district==0?Fortress::height:Territories::outpostHeight;
    return (*plans)[district][(std::size_t(z)*w+x)*h+y];
}
int roadPaving(int step,int lane){
    // Packed-earth center with irregular cobbled shoulders, rather than a
    // uniform five-block stripe. The central route remains Dirt for tests.
    if(std::abs(lane)==2 && step%5!=0)return step%7==0?Clay:Stone;
    if(std::abs(lane)==1 && step%13==0)return Clay;
    return Dirt;
}
}
void Fortress::install(World& world,std::uint64_t seed){
    // Terrain leaf edits at tier 8. This fortress uses the SAME World::visit,
    // collision, mining and save overlay as player-made blocks. It does not
    // generate a new dimension or alter any metre-sized surface column.
    const Vec anchor=origin(seed);
    const int n=subdivisions(FineDepth);
    const Cell start=floorCell(anchor*n);
    int built=0;
    for(int z=0;z<depth;z++)for(int x=0;x<width;x++)for(int y=-4;y<height;y++){
        const int id=y<0?Stone:material(x,y,z);
        const Cell pos=start+Cell{x,y,z};
        if(y==-4)footing(world,pos-Cell{0,1,0});
        // Clear trunks and sloping earth from the gate openings and rooms.
        // This site is authored in fine matter; every doorway must be real
        // navigable air even when a tree overlaps the seed-specific location.
        if(world.sample(FineDepth,pos).id==id &&
           (id==Air || world.architectural({pos,FineDepth,id})))continue;
        if(world.apply({FineDepth,pos,id,{},id!=Air},false))++built;
    }
    (void)built;
}
void Territories::prepareBlueprints(){
    (void)blueprintFuture();
}
void Territories::installVillage(World& world,std::uint64_t seed,int village,Vec focus){
    if(village<0 || village>=VillageCount)return;
    const int n=subdivisions(FineDepth);
    const Vec anchor=origin(village,seed,focus);
    const Cell start=floorCell(anchor*n);
    const bool major=district(village)==0;
    const int w=major?Fortress::width:outpostWidth;
    const int d=major?Fortress::depth:outpostDepth;
    const int h=major?Fortress::height:outpostHeight;
    const auto* plans=readyBlueprints();
    for(int z=0;z<d;z++)for(int x=0;x<w;x++)for(int y=-4;y<h;y++){
        const int material=blueprintMaterial(plans,district(village),x,y,z);
        const Cell pos=start+Cell{x,y,z};
        if(y==-4)footing(world,pos-Cell{0,1,0});
        if(world.sample(FineDepth,pos).id!=material ||
           (material!=Air && !world.architectural({pos,FineDepth,material})))
            world.apply({FineDepth,pos,material,{},material!=Air},false);
    }
}
void Territories::installRoad(World& world,std::uint64_t seed,int village,Vec focus){
    if(village<0 || village>=VillageCount || district(village)==0)return;
    // Immediate and frame-budgeted generation must produce the same paving,
    // shoulders, supports and waymarkers in precisely the same order.
    std::size_t cursor=0;
    while(!installRoadSlice(world,seed,village,focus,cursor,256)){}
}
bool Territories::installVillageSlice(World& world,std::uint64_t seed,int village,Vec focus,
                                      std::size_t& cursor,std::size_t maxCells){
    if(village<0 || village>=VillageCount)return true;
    const int n=subdivisions(FineDepth);
    // The anchor depends on terrain noise; compute once per village stage,
    // not for every tiny eight-voxel slice in a frame.
    struct AnchorCache {std::uint64_t seed=0;int village=-1;Vec focus{};Cell start{};};
    static thread_local AnchorCache cache;
    if(cache.village!=village || cache.seed!=seed ||
       cache.focus.x!=focus.x || cache.focus.y!=focus.y || cache.focus.z!=focus.z){
        cache={seed,village,focus,floorCell(origin(village,seed,focus)*n)};
    }
    const Cell start=cache.start;
    const bool major=district(village)==0;
    const int w=major?Fortress::width:outpostWidth;
    const int d=major?Fortress::depth:outpostDepth;
    const int h=major?Fortress::height:outpostHeight;
    const std::size_t rows=std::size_t(h+4);
    // Each column starts at y=-4 and can require up to 96 support edits.
    // Keep the support depth in the *per-village* cursor instead of doing
    // those edits synchronously in one supposedly eight-cell batch.
    // Phases 0..95: support; 96: physical blueprint cell; 97: next cell.
    constexpr std::size_t phases=98;
    const std::size_t total=std::size_t(d)*w*rows*phases;
    ConstructionBudget budget(maxCells);
    const auto* plans=readyBlueprints();
    while(cursor<total && budget.hasCapacity()){
        const std::size_t sample=cursor/phases,phase=cursor%phases;
        const int y=int(sample%rows)-4;
        const std::size_t column=sample/rows;
        const int x=int(column%w),z=int(column/w);
        const Cell pos=start+Cell{x,y,z};
        if(phase<96){
            if(y!=-4){cursor=sample*phases+96;continue;}
            const Cell below=pos-Cell{0,int(phase)+1,0};
            if(world.sample(FineDepth,below).solid()){
                budget.visit(false);
                cursor=sample*phases+96;
            }else{
                world.apply({FineDepth,below,Stone,{},true},false);
                budget.visit(true);
                ++cursor;
            }
        }else if(phase==96){
            const int material=blueprintMaterial(plans,district(village),x,y,z);
            const bool needed=world.sample(FineDepth,pos).id!=material ||
                (material!=Air && !world.architectural({pos,FineDepth,material}));
            if(needed)world.apply({FineDepth,pos,material,{},material!=Air},false);
            budget.visit(needed);
            ++cursor;
        }else{
            cursor=(sample+1)*phases;
        }
    }
    return cursor>=total;
}
bool Territories::installRoadSlice(World& world,std::uint64_t seed,int village,Vec focus,
                                   std::size_t& cursor,std::size_t maxCells){
    if(village<0 || village>=VillageCount || district(village)==0)return true;
    const int n=subdivisions(FineDepth);
    const int steps=localRegion(focus)?180:260;
    // A road sample contains a potentially 96-cell foundation and a second
    // 96-cell marker foundation. Encoding the substep in the durable road
    // cursor prevents a 4-cell update from unexpectedly making 200+ edits.
    // Phases: 0..95 support; 96 paving; 97..99 clearance;
    // 100..195 marker support; 196..198 marker; 199 next sample.
    constexpr std::size_t phases=200;
    const std::size_t total=std::size_t(steps+1)*5*phases;
    ConstructionBudget budget(maxCells);
    struct StepCache {std::uint64_t seed=0;int village=-1,step=-1;Vec focus{},point{},side{};bool valid=false;};
    static thread_local std::array<StepCache,VillageCount> caches{};
    auto& cache=caches[village];
    while(cursor<total && budget.hasCapacity()){
        const std::size_t sample=cursor/phases,phase=cursor%phases;
        const int step=int(sample/5),width=int(sample%5)-2;
        const double t=double(step)/steps;
        if(cache.village!=village || cache.seed!=seed || cache.step!=step ||
           cache.focus.x!=focus.x || cache.focus.y!=focus.y || cache.focus.z!=focus.z){
            const Vec p=roadPoint(village,t,seed,focus);
            const Vec before=roadPoint(village,std::max(0.,t-.001),seed,focus);
            const Vec ahead=roadPoint(village,std::min(1.,t+.001),seed,focus);
            const Vec dir=ahead-before;
            const double len=std::hypot(dir.x,dir.z);
            cache={seed,village,step,focus,p,len<1e-12?Vec{}:Vec{dir.z/len,0,-dir.x/len},
                   len>=1e-12};
        }
        if(!cache.valid){cursor=(sample+1)*phases;continue;}
        const Cell road=floorCell((cache.point+cache.side*(width*Fortress::cell)+
                                   Vec{0,.1*Fortress::cell,0})*n);
        const bool marked=width==0 && step>12 && step<steps-12 && step%32==0;
        // Count even no-op reads against maxScanned. An update can never run
        // an unbounded series of fine-voxel lookups without yielding.
        if(phase<96){
            const Cell below=road-Cell{0,int(phase)+1,0};
            if(world.sample(FineDepth,below).solid()){
                budget.visit(false);
                cursor=sample*phases+96;
            }else{
                world.apply({FineDepth,below,Stone,{},true},false);
                budget.visit(true);
                ++cursor;
            }
        }else if(phase==96){
            const int paving=roadPaving(step,width);
            const bool needed=world.sample(FineDepth,road).id!=paving ||
                !world.architectural({road,FineDepth,paving});
            if(needed)world.apply({FineDepth,road,paving,{},true},false);
            budget.visit(needed);
            ++cursor;
        }else if(phase<100){
            const Cell air=road+Cell{0,int(phase)-96,0};
            const bool needed=world.sample(FineDepth,air).id!=Air;
            if(needed)world.apply({FineDepth,air,Air},false);
            budget.visit(needed);
            ++cursor;
        }else if(phase<196){
            if(!marked){cursor=sample*phases+199;continue;}
            const int side=(step/32)%2?1:-1;
            const Vec marker=cache.point+cache.side*(side*4*Fortress::cell);
            const Cell base=floorCell((marker+Vec{0,.1*Fortress::cell,0})*n);
            const Cell below=base-Cell{0,int(phase)-99,0};
            if(world.sample(FineDepth,below).solid()){
                budget.visit(false);
                cursor=sample*phases+196;
            }else{
                world.apply({FineDepth,below,Stone,{},true},false);
                budget.visit(true);
                ++cursor;
            }
        }else if(phase<199){
            if(!marked){cursor=sample*phases+199;continue;}
            const int side=(step/32)%2?1:-1;
            const Vec marker=cache.point+cache.side*(side*4*Fortress::cell);
            const Cell base=floorCell((marker+Vec{0,.1*Fortress::cell,0})*n);
            const int rise=int(phase)-196;
            const int id=rise==2?Quartz:rise==1?Timber:Stone;
            const Cell pos=base+Cell{0,rise,0};
            const bool needed=world.sample(FineDepth,pos).id!=id ||
                !world.architectural({pos,FineDepth,id});
            if(needed)world.apply({FineDepth,pos,id,{},true},false);
            budget.visit(needed);
            ++cursor;
        }else{
            cursor=(sample+1)*phases;
        }
    }
    return cursor>=total;
}

void Territories::install(World& world,std::uint64_t seed,Vec focus){
    // Deterministic generation, independent of the frame budget/order.
    for(int i=0;i<VillageCount;i++)installVillage(world,seed,i,focus);
    for(int i=0;i<VillageCount;i++)installRoad(world,seed,i,focus);
}

namespace {
constexpr Color olive{.35f,.40f,.19f},warmSkin{.42f,.40f,.22f},innerEar{.43f,.24f,.15f},
    silver{.67f,.63f,.57f},hairDark{.29f,.25f,.22f},leather{.19f,.10f,.064f},
    edgeLeather{.36f,.20f,.10f},bronze{.39f,.25f,.14f},gold{.67f,.42f,.22f},
    red{.24f,.042f,.032f},pants{.19f,.14f,.10f},linen{.52f,.43f,.32f},
    amber{1.8f,.66f,.075f},dark{.045f,.030f,.018f};
// Shared cloth weave with baked role dyes: no additional meshes, texture,
// shader branch or draw call. Keep the palette readable without glowing.
constexpr std::array<Color,3> roleCloth{red,Color{.34f,.205f,.066f},Color{.057f,.128f,.244f}};
constexpr int S=GoblinSkinTexture,H=GoblinHairTexture,L=GoblinLeatherTexture,B=GoblinBronzeTexture,
    C=GoblinClothTexture,A=GoblinAmberTexture,E=GoblinEyeTexture;
struct Pt {Vec p,n;Color c;double u,v;};
thread_local double meshQuality=1.;
void tri(Geometry& g,Pt a,Pt b,Pt c,int m){
    Vec n=cross(b.p-a.p,c.p-a.p);if(length(n)<1e-11)return;
    if(dot(n,a.n+b.n+c.n)<0)std::swap(b,c);
    for(auto q:{a,b,c})g.points.push_back({float(q.p.x),float(q.p.y),float(q.p.z),float(q.n.x),float(q.n.y),float(q.n.z),float(q.u),float(q.v),float(m),q.c.r,q.c.g,q.c.b});
}
Color tint(Color c,double s){return {float(c.r*s),float(c.g*s),float(c.b*s)};}
// Smooth parametric meshes, with normals derived from the actual surface.
template<class F> void surface(Geometry& g,int nu,int nv,int m,Color c,F f,bool wrap=true){
    nu=std::max(5,int(nu*meshQuality));nv=std::max(3,int(nv*meshQuality));
    auto point=[&](double u,double v){const Vec p=f(u,v);Vec n=unit(cross(f(u+.0001,v)-f(u-.0001,v),f(u,v+.0001)-f(u,v-.0001)));
        if(length(n)<.5)n={0,1,0};
        return Pt{p,n,c,u,v};};
    std::vector<Pt> grid((nu+1)*(nv+1));
    for(int j=0;j<=nv;++j)for(int i=0;i<=nu;++i)grid[j*(nu+1)+i]=point(double(i)/nu,double(j)/nv);
    (void)wrap;
    for(int j=0;j<nv;++j)for(int i=0;i<nu;++i){auto a=grid[j*(nu+1)+i],b=grid[j*(nu+1)+i+1],d=grid[(j+1)*(nu+1)+i],e=grid[(j+1)*(nu+1)+i+1];tri(g,a,b,e,m);tri(g,a,e,d,m);}
}
void oval(Geometry& g,Vec p,Vec r,int m,Color c,int n=24,int k=14){
    surface(g,n,k,m,c,[=](double u,double v){double a=2*Pi*u,b=Pi*(v-.5);return p+Vec{r.x*std::sin(a)*std::cos(b),r.y*std::sin(b),r.z*std::cos(a)*std::cos(b)};});
}
struct Section {double y,x,z,cx,cz;};
void loft(Geometry& g,std::initializer_list<Section> seq,int m,Color c,int sides=24,int steps=3,double folds=0){
    const std::vector<Section> q(seq);const int count=int(q.size())-1;
    surface(g,sides,count*steps,m,c,[=](double u,double v){double t=std::clamp(v,0.,1.)*count;int j=std::min(int(t),count-1);t-=j;double a=u*2*Pi;
        const auto p=q[j],r=q[j+1];double rx=std::lerp(p.x,r.x,t),rz=std::lerp(p.z,r.z,t);
        double ripple=1+folds*(.60*std::sin(5*a+v*12)+.40*std::sin(9*a-v*15));
        return Vec{std::lerp(p.cx,r.cx,t)+rx*ripple*std::sin(a),std::lerp(p.y,r.y,t),std::lerp(p.cz,r.cz,t)+rz*ripple*std::cos(a)};});
}
Vec curve(Vec a,Vec b,Vec c,Vec d,double t){return a*std::pow(1-t,3)+b*(3*t*(1-t)*(1-t))+c*(3*t*t*(1-t))+d*(t*t*t);}
// Swept elliptical locks, fingers, trim, and narrow folds. No sphere chains.
void sweep(Geometry& g,Vec a,Vec b,Vec c,Vec d,double r0,double r1,double flat,int m,Color color,int sides=12,int steps=12){
    surface(g,sides,steps,m,color,[=](double u,double v){Vec p=curve(a,b,c,d,v),t=unit(curve(a,b,c,d,v+.0001)-curve(a,b,c,d,v-.0001));
        Vec x=unit(cross(t,std::abs(t.z)<.92?Vec{0,0,1}:Vec{0,1,0})),z=cross(t,x);
        double r=std::max(.0001,std::lerp(r0,r1,v));double ang=u*2*Pi;return p+x*(r*std::cos(ang))+z*(r*flat*std::sin(ang));});
}
void rod(Geometry& g,Vec a,Vec b,double r,int m,Color c,int n=12){g.tube(a,b,r,m,c,std::max(4,int(n*meshQuality)));}
void buckle(Geometry& g,Vec p,double w,double h,int n=12){
    const Vec a=p+Vec{-w,-h,0},b=p+Vec{w,-h,0},c=p+Vec{w,h,0},d=p+Vec{-w,h,0};
    for(auto e:std::array<std::pair<Vec,Vec>,5>{{{a,b},{b,c},{c,d},{d,a},{p-Vec{0,h,0},p+Vec{0,h,0}}}})rod(g,e.first,e.second,.0035,B,gold,n);
}
void gear(Geometry& g,Vec p,double r,int n=16){
    for(int i=0;i<n;i++){double a=2*Pi*i/n,b=2*Pi*(i+1)/n;auto pt=[&](double f,double t){return p+Vec{r*f*std::cos(t),r*f*std::sin(t),0};};
        g.quad(pt(.58,a),pt(1,a),pt(1,b),pt(.58,b),B,gold);if(i%2==0)g.quad(pt(.91,a),pt(1.22,a),pt(1.22,b),pt(.91,b),B,gold);}
    oval(g,p+Vec{0,0,.003},{r*.30,r*.30,.007},B,bronze,12,8);
}
void strap(Geometry& g,Vec a,Vec b,double w){Vec side=unit(cross(b-a,{0,0,1}))*w;g.quad(a-side,b-side,b+side,a+side,L,edgeLeather);
    for(double s:{-1.,1.})rod(g,a+side*s+Vec{0,0,.001},b+side*s+Vec{0,0,.001},.0015,B,bronze,6);
    for(int i=1;i<9;i++)oval(g,a+(b-a)*(i/10.)+Vec{0,0,.003},{.0025,.0025,.0015},B,gold,8,5);
}
double bump(double x,double y,double cx,double cy,double rx,double ry){return std::exp(-2*(std::pow((x-cx)/rx,2)+std::pow((y-cy)/ry,2)));}
// Face profile is hand-authored in anatomical cross sections. Eyes, brow,
// nose, chin, cheek fat and lips are geometry, not a decal on a sphere.
Vec facePoint(double u,double v){
    constexpr std::array<Section,12> q={{{1.130,.008,.012,0,.021},{1.141,.039,.038,0,.030},{1.159,.067,.060,0,.017},{1.183,.078,.071,0,.005},{1.209,.085,.076,0,.001},{1.231,.093,.077,0,0},{1.254,.092,.075,0,-.002},{1.279,.088,.074,0,-.004},{1.306,.085,.069,0,-.008},{1.331,.067,.055,0,-.012},{1.346,.038,.033,0,-.013},{1.353,.001,.001,0,-.013}}};
    const double t=std::clamp(v,0.,1.)*(q.size()-1);int i=std::min(int(t),int(q.size())-2);double h=t-i;
    auto cat=[&](auto field){double a=q[std::max(0,i-1)].*field,b=q[i].*field,c=q[i+1].*field,d=q[std::min(int(q.size())-1,i+2)].*field;return .5*(2*b+(c-a)*h+(2*a-5*b+4*c-d)*h*h+(3*b-a-3*c+d)*h*h*h);};
    double a=2*Pi*u,y=std::lerp(q[i].y,q[i+1].y,h),x=cat(&Section::x)*std::sin(a),f=std::cos(a),z=cat(&Section::cz)+cat(&Section::z)*f;
    if(f>0){double k=std::clamp(f*1.6,0.,1.);for(double s:{-1.,1.})z+=k*(.020*bump(x,y,s*.055,1.227,.036,.020)-.015*bump(x,y,s*.040,1.256,.027,.016)+.018*bump(x,y,s*.039,1.273,.038,.012)-.010*bump(x,y,s*.066,1.196,.021,.027));
        z+=k*(.034*bump(x,y,0,1.240,.016,.034)+.035*bump(x,y,0,1.226,.021,.012)+.009*bump(x,y,0,1.189,.043,.009)+.012*bump(x,y,0,1.155,.036,.015)-.004*bump(x,y,0,1.181,.035,.004));}
    return {x,y,z};
}
Vec faceAt(double x,double y){double v0=0,v1=1;for(int j=0;j<22;j++){double m=(v0+v1)*.5;if(facePoint(0,m).y<y)v0=m;else v1=m;}double v=(v0+v1)*.5,u0=-.25,u1=.25;for(int i=0;i<24;i++){double m=(u0+u1)*.5;if(facePoint(m,v).x<x)u0=m;else u1=m;}return facePoint((u0+u1)*.5,v);}
void face(Geometry& g,bool low){
    const auto first=g.points.size();surface(g,low?40:112,low?26:84,S,olive,facePoint);
    for(std::size_t i=first;i<g.points.size();++i){auto& p=g.points[i];double x=p.x,y=p.y;
        double shade=1.-.27*(bump(x,y,-.04,1.256,.028,.018)+bump(x,y,.04,1.256,.028,.018))
            -.12*(bump(x,y,-.065,1.191,.030,.030)+bump(x,y,.065,1.191,.030,.030));
        double warmth=.11*(bump(x,y,-.05,1.229,.041,.025)+bump(x,y,.05,1.229,.041,.025))+.09*bump(x,y,0,1.225,.030,.019);
        if(p.z<0){shade=1;warmth=0;}
        // Weathered, asymmetrical healed creases, not a painted grid.
        const double scarCenter=1.215+.48*(x+.051)+.002*std::sin(x*91.);
        const double scar=p.z>0&&x<-.027?
            std::exp(-std::pow((y-scarCenter)/.0026,2))*bump(x,y,-.052,1.218,.028,.038):0.;
        const double blotch=.5+.5*std::sin(x*116.+y*43.)*std::sin(y*139.-p.z*51.);
        shade*=.83+.17*blotch;
        p.r=float(std::lerp(olive.r*(shade+warmth),.50,scar*.62));
        p.g=float(std::lerp(olive.g*(shade-.3*warmth),.31,scar*.62));
        p.b=float(std::lerp(olive.b*(shade+.4*warmth),.21,scar*.62));
    }
    // Almond-shaped visible eye surface, seated between upper and lower lids.
    for(double s:{-1.,1.}){
        Vec c=faceAt(s*.040,1.255);c.z+=.002;
        auto eye=[&](double u,double v){double x=(u-.5)*.047,shape=std::pow(std::max(0.,1-std::abs(2*u-1)),.72),y=(v-.5)*.020*shape;
            Vec p=faceAt(c.x+x,c.y+y+s*x*.16);p.z+=.002+.005*shape*std::sin(Pi*v);return p;};
        surface(g,low?12:32,low?6:16,E,{.24f,.20f,.11f},eye,false);
        Vec iris=eye(.51,.52);iris.z+=.001;
        oval(g,iris,{.0082,.0082,.0023},E,{.23f,.105f,.022f},24,12);
        oval(g,iris+Vec{0,0,.0011},{.0067,.0067,.0021},E,{.68f,.32f,.038f},24,12);
        if(!low)for(int i=0;i<24;i++){double a=2*Pi*i/24;Vec d{std::cos(a),std::sin(a),0};rod(g,iris+d*.004+Vec{0,0,.0030},iris+d*.0065+Vec{0,0,.0024},.00035,E,i%3==0?Color{.83f,.49f,.10f}:Color{.34f,.14f,.025f},5);}
        oval(g,iris+Vec{0,0,.0024},{.0037,.0040,.0013},E,{.019f,.012f,.008f},16,8);
        oval(g,iris+Vec{-.002,.002,.0033},{.0015,.0014,.0005},E,{.93f,.79f,.47f},8,6);
        for(int side:{0,1})for(int i=0;i<18;i++){Vec a=eye(i/18.,side),b=eye((i+1)/18.,side);rod(g,a,b,side?.0021:.0014,S,side?Color{.27f,.23f,.12f}:warmSkin,8);}
        Vec a=faceAt(s*.017,1.274),b=faceAt(s*.035,1.282),d=faceAt(s*.067,1.274);a.z+=.005;b.z+=.006;d.z+=.004;
        sweep(g,a,b,b,d,.0063,.0012,.74,H,{.12f,.085f,.047f},12,16);
        if(!low)for(int k=0;k<14;k++){double t=k/14.;Vec p=curve(a,b,b,d,t);sweep(g,p-Vec{0,.0015,0},p+Vec{s*.001,.003,.001},p+Vec{s*.003,.003,.001},p+Vec{s*.004,.001,0},.00065,.00008,1,H,{.18f,.12f,.06f},5,5);}
        for(int i=0;i<18;i++){double t=i/18.,q=(i+1)/18.;auto crease=[&](double t){double x=s*(.016+.048*t);Vec p=faceAt(x,1.240-.002*std::sin(Pi*t));p.z+=.001;return p;};rod(g,crease(t),crease(q),.0007,S,{.25f,.27f,.115f},6);}
        Vec nostril=faceAt(s*.013,1.220);nostril.z+=.0008;oval(g,nostril,{.0049,.0022,.0015},E,dark,14,9);
        Vec ala=faceAt(s*.019,1.225);ala.z+=.0007;oval(g,ala,{.008,.006,.004},S,warmSkin,18,12);
        // Small freckles and pores concentrated over the cheekbones.
        if(!low)for(int i=0;i<24;i++){auto k=mix(unsigned(i*519+(s>0?713:13)));double x=s*(.036+.033*(k&255)/255.),y=1.218+.022*((k>>8)&255)/255.;Vec p=faceAt(x,y);p.z+=.0005;oval(g,p,{.0008,.0007,.00045},S,{.26f,.22f,.09f},6,4);}
        // The pointed ear has a raised cartilaginous rim and recessed bowl.
        Vec base{s*.076,1.240,-.005},tip{s*.150,1.281,-.030};
        auto ear=[&](double u,double v){double a=-s*u*2*Pi;double t=v;Vec p=base+(tip-base)*t;
            double r=std::sin(Pi*t)*.026+.016*(1-t);return p+Vec{0,r*std::sin(a),r*.40*std::cos(a)-.007*std::sin(Pi*t)*std::max(0.,std::cos(a))};};
        surface(g,24,15,S,warmSkin,ear);
        sweep(g,base+Vec{0,.020,.006},base+Vec{s*.028,.031,.010},tip+Vec{-s*.022,.002,.010},tip,.006,.0005,.8,S,olive,10,16);
        sweep(g,base+Vec{0,-.015,.009},base+Vec{s*.027,-.018,.014},tip+Vec{-s*.022,-.012,.008},tip,.008,.0005,.65,S,innerEar,12,16);
        if(s<0){oval(g,base+Vec{s*.017,-.015,.013},{.003,.003,.003},B,gold,10,6);}
    }
    // Modeled upper and lower vermilion, shaped around the closed seam.
    for(int side:{-1,1})surface(g,36,9,S,side>0?Color{.37f,.32f,.16f}:Color{.43f,.37f,.20f},[=](double u,double v){
        double x=(u-.5)*.066,w=std::pow(std::max(0.,1.-std::abs(2*u-1)),.65),y=1.185+.002*std::cos(x*85)+side*.007*w*v;
        Vec p=faceAt(x,y);p.z+=.0012+.0032*w*std::sin(Pi*v);return p;},false);
    // Closed stern lips: cupid's bow and dark seam rather than a cartoon grin.
    for(int i=0;i<20;i++){double x=-.031+.062*i/20.,xx=-.031+.062*(i+1)/20.;auto mouth=[&](double a){Vec p=faceAt(a,1.185+.002*std::cos(a*85));p.z+=.001;return p;};
        Vec a=mouth(x),b=mouth(xx);rod(g,a,b,.0012,E,{.17f,.095f,.053f},8);}
    // Silver swept hair: scalp and individual sculpted, overlapping locks.
    surface(g,low?24:64,low?10:28,H,tint(silver,.75),[](double u,double v){double a=-u*2*Pi,t=v*(1.10+.42*(1-std::cos(a))+.06*std::sin(a*7));return Vec{.094*std::sin(a)*std::sin(t),1.296+.080*std::cos(t),-.015+.081*std::cos(a)*std::sin(t)};});
    const int locks=low?18:40;
    for(int i=0;i<locks;i++){double a=2*Pi*i/locks;auto k=mix(i*173u+0x834u);double f=(k&255)/255.;
        Vec p{.065*std::sin(a),1.327+.018*f,-.013+.052*std::cos(a)};
        Vec b=p+Vec{.014,.044+.012*f,.018},c{-.027+.082*std::sin(a),1.34+.021*f,.012+.076*std::cos(a)},d{-.030+.10*std::sin(a),1.276+.047*f,-.015+.09*std::cos(a)};
        if(std::cos(a)>.25){c={-.055+.048*std::sin(a),1.363+.016*f,.077};d={-.079+.043*std::sin(a),1.286+.028*f,.076};}
        Color col=tint(silver,.73+.34*f);sweep(g,p,b,c,d,.013+.008*f,.0008,.52,H,col,low?7:13,low?9:21);
        if(!low)for(int k=0;k<2;k++){Vec off{(k-1)*.006,.002,.003};sweep(g,p+off,b+off,c+off,d,.0015,.00018,.75,H,tint(col,1.13),5,17);}
    }
    // Tapered flyaways break up the groom's contour and do not follow a grid.
    if(!low)for(int i=0;i<24;i++){double t=i/24.,a=t*2*Pi;Vec p{.065*std::sin(a),1.347,-.012+.060*std::cos(a)};
        Vec q=p+Vec{-.019,.054,.019},r=p+Vec{-.051,.040,.023},d=p+Vec{-.069,.004,.015};sweep(g,p,q,r,d,.0014,.00014,.7,H,tint(silver,.82+.30*t),6,16);}
    // Broad locks flow across the frontal hairline and down over the temple.
    for(int j=0;j<(low?8:19);j++){
        double t=double(j)/(low?7:18),f=.5+.5*std::sin(j*2.17);
        Vec a{.052+.022*t,1.335+.020*t,-.011+.026*t},b{.031,1.391+.012*f,.059},c{-.035-.045*t,1.349+.009*f,.093},d{-.084+.024*t,1.281+.030*t+.009*f,.066+.014*t};
        sweep(g,a,b,c,d,.014+.009*f,.0007,.62,H,tint(silver,.82+.24*f),12,20);
        if(!low)sweep(g,a+Vec{0,.004,.006},b+Vec{0,.004,.006},c+Vec{0,.004,.006},d,.002,.00015,.7,H,tint(silver,1.2),6,18);
    }
}
void pauldron(Geometry& g,Vec p,int s,bool low){
    for(int layer=0;layer<3;layer++){
        const Vec center=p+Vec{s*(.005+layer*.008),-layer*.029,0};
        auto plate=[=](double u,double v){double a=s*(u-.5)*Pi*1.36,b=.18+v*1.45;
            double rx=.079-layer*.007,rz=.088-layer*.006;
            return center+Vec{s*(rx*std::cos(a)*std::sin(b)-.013),.083*std::cos(b),rz*std::sin(a)*std::sin(b)};};
        const Color iron{.23f,.25f,.27f},honed{.40f,.41f,.39f};
        surface(g,low?13:32,low?6:17,B,tint(iron,.84+layer*.08),plate,false);
        for(int i=0;i<20;i++){Vec a=plate(i/20.,1),b=plate((i+1)/20.,1);rod(g,a,b,.0034,B,honed,8);}
        for(int i=1;i<8;i++){Vec a=plate(i/8.,.90);oval(g,a,{.0034,.0034,.0034},B,{.34f,.30f,.25f},8,6);}
        // Raised etched border running through the curved plate itself.
        for(int i=0;i<18;i++){Vec a=plate(i/18.,.74),b=plate((i+1)/18.,.74);rod(g,a,b,.0013,B,edgeLeather,6);}
        if(!low)for(int i=0;i<7;i++){double u=.15+i*.115;Vec a=plate(u,.40),b=plate(u+.027,.54),c=plate(u,.67),d=plate(u-.027,.54);
            for(auto line:std::array<std::pair<Vec,Vec>,4>{{{a,b},{b,c},{c,d},{d,a}}})rod(g,line.first,line.second,.0009,B,tint(gold,.73),5);}
    }
}
void ring(Geometry& g,Vec p,double rx,double rz,double thick,int mat,Color c){loft(g,{{p.y-thick*.5,rx,rz,p.x,p.z},{p.y+thick*.5,rx,rz,p.x,p.z}},mat,c,24,1);}
void spear(Geometry& g,Vec grip,bool low){
    Vec b{grip.x,.046,grip.z},t{grip.x,1.405,grip.z};rod(g,b,t,.014,L,edgeLeather,18);
    for(double y:{.09,.37,.66,.91,1.22,1.35}){ring(g,{grip.x,y,grip.z},.019,.019,.017,B,gold);
        for(double d:{-.008,.008})ring(g,{grip.x,y+d,grip.z},.020,.020,.003,B,bronze);}
    if(!low)for(int i=0;i<280;i++){auto wrap=[&](double n){double a=n*Pi/4;return Vec{grip.x+.0145*std::cos(a),.12+n*.0043,grip.z+.0145*std::sin(a)};};rod(g,wrap(i),wrap(i+1),.0011,L,dark,5);}
    const Vec c{grip.x,1.40,grip.z};
    // Angular bronze spear head with open channels around its glowing crystal.
    auto p=[&](double x,double y,double z){return c+Vec{x,y,z};};
    for(double s:{-1.,1.}){Vec tip=p(0,.205,0),a=p(s*.026,.09,0),b=p(s*.021,.062,0),d=p(s*.060,.022,0),e=p(s*.034,-.012,0),f=p(s*.013,.028,0),h=p(s*.010,.092,0);
        for(auto q:std::array<std::pair<Vec,Vec>,6>{{{tip,a},{a,b},{b,d},{d,e},{e,f},{f,h}}}){rod(g,q.first,q.second,.005,B,gold,10);rod(g,q.first-Vec{0,0,.004},q.second-Vec{0,0,.004},.004,B,bronze,8);}
        g.triangle(tip,a,h+Vec{0,0,.005},B,bronze);g.quad(b,d,e,f+Vec{0,0,.005},B,bronze);}
    Vec top=p(0,.124,0),bottom=p(0,-.012,0);std::array<Vec,4> mid={p(.014,.038,0),p(0,.038,.015),p(-.014,.038,0),p(0,.038,-.015)};
    for(int i=0;i<4;i++){g.triangle(top,mid[i],mid[(i+1)%4],A,amber);g.triangle(bottom,mid[(i+1)%4],mid[i],A,tint(amber,.8));}
    gear(g,c-Vec{0,.017,-.020},.023);oval(g,b,{.016,.045,.016},B,bronze,12,8);
    for(double s:{-1.,1.}){
        rod(g,p(s*.019,.015,.007),p(s*.011,.112,.007),.0024,A,amber,8);
        for(int i=0;i<4;i++){double y=.027+i*.021;rod(g,p(s*.028,y,.009),p(s*.018,y+.007,.009),.0019,A,amber,6);}
    }
    for(double y:{.91,1.22,1.35})for(int i=0;i<4;i++){
        double a=i*Pi/2;Vec c2{grip.x+.020*std::cos(a),y,grip.z+.020*std::sin(a)};
        rod(g,c2-Vec{0,.005,0},c2+Vec{0,.005,0},.003,A,amber,8);
    }
}
void sword(Geometry& g,Vec grip){
    auto p=[&](double x,double y,double z){return grip+Vec{x,y,z};};
    rod(g,p(0,-.09,0),p(0,.045,0),.020,L,edgeLeather,16);
    for(int i=0;i<8;i++)ring(g,p(0,-.080+i*.016,0),.021,.021,.003,B,bronze);
    oval(g,p(0,-.103,0),{.027,.027,.027},B,gold,16,12);
    rod(g,p(-.092,.055,0),p(.092,.055,0),.013,B,bronze,12);
    gear(g,p(0,.055,.017),.044,20);oval(g,p(0,.055,.023),{.019,.019,.009},A,amber,16,10);
    for(double s:{-1.,1.})for(double f:{-1.,1.}){
        Vec a=p(s*.041,.08,0),b=p(s*.034,.49,0),tip=p(0,.61,0),ridge=p(0,.49,f*.011),root=p(0,.08,f*.019);
        g.quad(a,b,ridge,root,B,tint(gold,1.12));g.triangle(b,tip,ridge,B,tint(gold,1.22));
        for(int i=0;i<7;i++){double y=.13+i*.049;rod(g,p(0,y,f*.016),p(s*.014,y+.019,f*.016),.002,A,amber,6);}
    }
}
void crossbow(Geometry& g,Vec grip){
    auto p=[&](double x,double y,double z){return grip+Vec{x,y,z};};
    g.box(p(-.038,-.018,-.19),p(.038,.034,.28),L,edgeLeather);
    g.box(p(-.049,.024,-.15),p(.049,.065,.23),B,bronze);
    for(double s:{-1.,1.}){
        Vec old=p(0,.035,.25);
        for(int i=1;i<=12;i++){double t=i/12.;Vec next=p(s*.29*std::sin(t*Pi*.5),.04,.25-.19*t*t);
            rod(g,old,next,.018,B,bronze,12);rod(g,old+Vec{0,.016,0},next+Vec{0,.016,0},.004,B,gold,8);old=next;}
        rod(g,old,p(0,.072,-.07),.0027,C,linen,8);
        gear(g,p(s*.050,.043,.13),.025,16);
        rod(g,p(s*.052,.04,-.095),p(s*.052,.04,.08),.008,A,amber,10);
    }
    rod(g,p(0,.079,-.12),p(0,.079,.35),.005,B,gold,8);
    g.triangle(p(-.024,.079,.32),p(.024,.079,.32),p(0,.079,.395),B,gold);
    g.triangle(p(0,.059,.32),p(0,.099,.32),p(0,.079,.395),B,gold);
    rod(g,p(0,-.02,-.07),p(0,-.083,-.085),.017,L,leather,12);
}
struct Frame {Vec x{1,0,0},y{0,1,0},z{0,0,1},p{};Vec dir(Vec v)const{return x*v.x+y*v.y+z*v.z;}Vec at(Vec v)const{return p+dir(v);}};
Frame rotation(Vec e){double a=std::cos(e.x),b=std::sin(e.x),c=std::cos(e.y),d=std::sin(e.y),f=std::cos(e.z),g=std::sin(e.z);auto r=[&](Vec q){q={q.x,a*q.y-b*q.z,b*q.y+a*q.z};q={c*q.x+d*q.z,q.y,-d*q.x+c*q.z};return Vec{f*q.x-g*q.y,g*q.x+f*q.y,q.z};};return {r({1,0,0}),r({0,1,0}),r({0,0,1}),{}};}
}
int GoblinRig::add(int parent,Vec pivot){
    if(bones.size()>=JointBudget)throw std::logic_error("Goblin rig joint budget exceeded");
    bones.push_back({parent,pivot,{}});
    return int(bones.size())-1;
}
void GoblinRig::build(bool low,int weaponClass){
    role=std::clamp(weaponClass,0,2);armament.points.clear();
    meshQuality=low?.48:.76;
    bones.clear();bones.reserve(JointBudget);pelvis=add(-1,{0,.66,0});spine=add(pelvis,{0,.76,0});chest=add(spine,{0,.91,0});neck=add(chest,{0,1.105,0});head=add(neck,{0,1.15,0});scarf=add(chest,{0,1.04,.08});tabard=add(pelvis,{0,.71,.10});
    for(int i=0;i<2;i++){double s=i?1:-1;auto& q=sides[i];q.shoulder=add(chest,{s*.14,1.02,0});q.upper=add(q.shoulder,{s*.17,.99,0});q.elbow=add(q.upper,{s*.212,.81,.015});q.wrist=add(q.elbow,{s*(i?.28:.237),i?.88:.65,i?.15:.035});q.hip=add(pelvis,{s*.081,.65,0});q.knee=add(q.hip,{s*.092,.36,.012});q.ankle=add(q.knee,{s*.098,.095,0});q.toe=add(q.ankle,{s*.098,.043,.071});
        for(int d=0;d<5;d++){Vec base=bones[q.wrist].pivot+Vec{(d-2)*.013,-.040,i?.020:.013};if(d==4)base=bones[q.wrist].pivot+Vec{-s*.031,-.014,.023};
            if(i==1 && d!=4)base=bones[q.wrist].pivot+Vec{-.017,-.039+d*.014,.022};
            q.digit[d][0]=add(q.wrist,base);q.digit[d][1]=add(q.digit[d][0],base+(i==1?Vec{.011,0,.021}:Vec{0,-.019,.004}));q.digit[d][2]=add(q.digit[d][1],base+(i==1?Vec{.029,0,.020}:Vec{0,-.031,.011}));}
    }
    auto& torso=bones[chest].mesh;loft(torso,{{.76,.115,.075,0,0},{.85,.127,.088,0,0},{.96,.165,.088,0,0},{1.035,.15,.077,0,0},{1.075,.065,.048,0,0}},L,leather,low?18:40,4,.05);
    loft(bones[spine].mesh,{{.65,.126,.079,0,0},{.75,.121,.084,0,0},{.85,.126,.088,0,0}},L,leather,32,4,.06);
    loft(bones[pelvis].mesh,{{.58,.119,.081,0,0},{.65,.135,.090,0,0},{.73,.122,.083,0,0}},C,pants,32,4,.06);
    loft(bones[neck].mesh,{{1.044,.049,.042,0,0},{1.105,.042,.038,0,0},{1.166,.055,.044,0,.007}},S,olive,24,5);
    face(bones[head].mesh,low);
    // Faded role colors share the same fabric, folds, and embroidery.
    const Color cloth=roleCloth[role];
    loft(bones[scarf].mesh,{{.958,.171,.123,0,.008},{1.006,.162,.113,0,.003},{1.055,.124,.083,0,0},{1.09,.062,.051,0,0}},C,cloth,36,6,.16);
    surface(bones[scarf].mesh,24,22,C,cloth,[&](double u,double v){double x=(.5-u)*(.27-.11*v);return Vec{x,1.045-v*.164-.012*std::sin(u*14)*v,.136+.022*std::sin(u*Pi)+.007*std::sin(v*21+u*7)};},false);
    // Two additional overlapping scarf folds, with weathered stitched edges.
    for(int j=0;j<3;j++){Vec a{-.135,1.015-j*.015,.125},b{-.064,1.00-j*.022,.155},c{.045,.94-j*.015,.169},d{.120,1.003-j*.024,.128};
        sweep(bones[scarf].mesh,a,b,c,d,.009,.004,.58,C,tint(cloth,1.18+j*.12),12,24);}
    auto& tab=bones[tabard].mesh;auto fabric=[](double u,double v){return Vec{(.5-u)*(.18-.035*v),.705-v*.30+.013*std::cos(u*23)*v*v+.007*std::sin(u*61.)*v*v*v,.102+.013*std::sin(u*16+v*4)+.01*v};};
    surface(tab,24,30,C,cloth,fabric,false);for(double u:{.04,.96})for(int i=0;i<24;i++)rod(tab,fabric(u,i/24.)+Vec{0,0,.002},fabric(u,(i+1)/24.)+Vec{0,0,.002},.0016,B,gold,6);gear(tab,{0,.505,.121},.028,16);
    auto& waist=bones[pelvis].mesh;for(double y:{.65,.70}){ring(waist,{0,y,0},.143,.099,.033,L,edgeLeather);ring(waist,{0,y-.015,0},.146,.101,.003,B,bronze);buckle(waist,{.034,y,.106},.023,.016);}
    strap(torso,{-.132,1.015,.080},{.115,.79,.093},.022);buckle(torso,{-.018,.91,.115},.019,.014);
    for(double y:{.83,.88,.94}){buckle(torso,{.026,y,.097},.013,.010,8);}
    // Three overlapping dark iron lamellae sit on the existing leather
    // cuirass. Each is attached to the existing chest bone, not a new rig.
    for(int band=0;band<3;++band){
        const double y=.835+band*.040;
        const auto lamella=[=](double u,double v){
            const double x=(u-.5)*(.185+band*.012);
            return Vec{x,y+.035*v+.006*std::cos(u*Pi),.092+.016*std::sin(u*Pi)+.003*v};
        };
        surface(torso,low?12:24,low?4:8,B,{.19f,.207f,.219f},lamella,false);
        for(int j=0;j<16;++j)rod(torso,lamella(j/16.,.05),lamella((j+1)/16.,.05),.0012,B,{.33f,.34f,.35f},6);
        for(double u:{.12,.88})oval(torso,lamella(u,.75)+Vec{0,0,.0015},{.0026,.0026,.0022},B,{.40f,.33f,.25f},8,6);
    }
    // Saddle stitching and seams down each side of the fitted leather coat.
    for(double s:{-1.,1.})for(int i=0;i<25;i++){
        double y=.785+i*.0075,x=s*(.074+.026*(y-.785)/.188),z=.077-.01*std::abs(y-.88);
        Vec a{x,y,z},b{x+s*.004,y+.003,z+.002};rod(torso,a,b,.00085,L,edgeLeather,5);
    }
    for(double s:{-1.,1.}){Vec a{s*.11,1.006,.075},b{s*.08,.94,.091};strap(torso,a,b,.009);}
    for(double s:{-1.,1.}){Vec p{s*.131,.61,.075};oval(waist,p,{.047,.064,.032},L,leather,24,14);
        surface(waist,16,12,L,edgeLeather,[=](double u,double v){double x=(u-.5)*.088,y=.045-v*.052;return p+Vec{x,y,.031+.006*std::sin(Pi*u)*std::sin(Pi*v)-.006*std::abs(2*u-1)};},false);
        strap(waist,p+Vec{0,.052,.035},p+Vec{0,-.040,.035},.011);buckle(waist,p+Vec{0,-.015,.042},.010,.012);
        if(!low)for(double sign:{-1.,1.})for(int j=0;j<10;j++){Vec a=p+Vec{sign*.037,-.04+j*.008,.022};rod(waist,a,a+Vec{-sign*.004,.002,.001},.0009,L,edgeLeather,5);}}

    if(role==1){
        Vec a{-.10,.73,-.105},b{-.15,1.18,-.115};rod(torso,a,b,.043,L,leather,20);
        for(double t:{.08,.88}){Vec c=a+(b-a)*t;rod(torso,c-Vec{0,.012,0},c+Vec{0,.012,0},.046,B,bronze,16);}
        for(int i=0;i<5;i++){Vec p=b+Vec{.024*std::cos(i*2.4),-.04,.022*std::sin(i*2.4)};Vec q=p+Vec{-.025,.16+.014*i,0};rod(torso,p,q,.004,L,edgeLeather,8);torso.triangle(q-Vec{.012,.045,0},q+Vec{.012,-.045,0},q+Vec{0,.02,0},C,linen);}
    }else if(role==2){Vec a{-.16,.70,-.035},b{-.20,.19,-.065};rod(waist,a,b,.032,L,leather,14);rod(waist,b,b+Vec{0,.06,0},.034,B,bronze,12);}
    Vec vial{-.089,.585,.113};rod(waist,vial-Vec{0,.047,0},vial+Vec{0,.038,0},.018,A,tint(amber,.7),16);for(double y:{-.047,.038})ring(waist,vial+Vec{0,y,0},.024,.024,.013,B,gold);for(double x:{-.017,.017})rod(waist,vial+Vec{x,-.045,.010},vial+Vec{x,.038,.010},.003,B,bronze,8);
    for(int i=0;i<2;i++){
        double s=i?1:-1;auto& q=sides[i];Vec sh=bones[q.upper].pivot,el=bones[q.elbow].pivot,wr=bones[q.wrist].pivot,hp=bones[q.hip].pivot,kn=bones[q.knee].pivot,an=bones[q.ankle].pivot;
        auto& shoulder=bones[q.shoulder].mesh;pauldron(shoulder,sh+Vec{0,.012,0},int(s),low);gear(shoulder,sh+Vec{-s*.035,.017,.098},.027,16);
        auto& upper=bones[q.upper].mesh;sweep(upper,sh,sh+(el-sh)*.28,sh+(el-sh)*.72,el,.060,.039,.84,L,leather,24,14);oval(upper,sh,{.051,.052,.052},L,leather,20,12);
        Vec cuff=sh+(el-sh)*.75;sweep(upper,cuff,cuff+(el-cuff)*.3,cuff+(el-cuff)*.7,el,.053,.046,.92,C,linen,28,12);
        auto& fore=bones[q.elbow].mesh;oval(fore,el,{.039,.039,.039},S,olive,24,12);sweep(fore,el,el+(wr-el)*.33,el+(wr-el)*.66,wr,.037,.027,.83,S,olive,24,15);
        Vec a=el+(wr-el)*.34,b=el+(wr-el)*.90;sweep(fore,a,a+(b-a)*.25,a+(b-a)*.72,b,.044,.040,.88,L,leather,26,10);
        for(double f:{.34,.57,.91}){Vec c=el+(wr-el)*f;rod(fore,c-(wr-el)*.035,c+(wr-el)*.035,.045,B,bronze,24);for(double z:{-.019,.019})oval(fore,c+Vec{s*.037,0,z},{.003,.003,.003},B,gold,8,5);}
        auto& hand=bones[q.wrist].mesh;oval(hand,wr+Vec{0,-.017,.006},{.034,.034,.024},L,leather,24,15);oval(hand,wr+Vec{0,-.017,.024},{.028,.026,.009},L,edgeLeather,20,10);
        for(int d=0;d<5;d++)for(int j=0;j<3;j++){int id=q.digit[d][j];Vec p=bones[id].pivot,end=j<2?bones[q.digit[d][j+1]].pivot:p+(i==1?Vec{.005,0,-.013}:Vec{0,-.010,.008});double r=d==4?.008:.0065;
            auto& digit=bones[id].mesh;oval(digit,p,{r,r,r},j==0?L:S,j==0?leather:olive,12,8);sweep(digit,p,p+(end-p)*.33,p+(end-p)*.66,end,r,r*.78,.86,j==0?L:S,j==0?leather:olive,12,6);if(j==2)oval(digit,end,{r*.75,r*.66,r*.76},S,olive,10,6);}
        if(i==1){ // grip and staff share the wrist's full transform
            const Vec grip=wr+Vec{.008,-.020,.030};
            if(role==0)spear(armament,grip,low);
            else if(role==1)crossbow(armament,grip);
            else sword(armament,grip);
        }
        auto& thigh=bones[q.hip].mesh;loft(thigh,{{kn.y,.057,.052,kn.x,kn.z},{kn.y+.045,.073,.059,kn.x,kn.z},{kn.y+.10,.075,.061,std::lerp(kn.x,hp.x,.3),.006},{hp.y-.045,.072,.063,hp.x,0},{hp.y,.063,.061,hp.x,0}},C,pants,32,6,.10);oval(thigh,kn,{.061,.055,.061},C,pants,24,12);
        // Leather thigh strap, small buckle and rivets.
        Vec strapC=hp+(kn-hp)*.31;rod(thigh,strapC-Vec{0,.012,0},strapC+Vec{0,.012,0},.078,L,edgeLeather,24);buckle(thigh,strapC+Vec{.017,0,.078},.015,.012);
        auto& shin=bones[q.knee].mesh;sweep(shin,kn,kn+(an-kn)*.26,kn+(an-kn)*.73,an,.056,.044,.88,L,leather,28,16);
        for(double f:{.13,.79}){Vec p=kn+(an-kn)*f;ring(shin,p,.060,.054,.027,L,edgeLeather);ring(shin,p-Vec{0,.012,0},.061,.055,.004,B,bronze);buckle(shin,p+Vec{.018,0,.058},.013,.011);}
        for(int lace=0;lace<6;lace++){double y=.135+lace*.028;for(double sign:{-1.,1.}){Vec p{s*.098+sign*.026,y,.046},r{s*.098-sign*.026,y+.025,.049};rod(shin,p,r,.0024,L,edgeLeather,8);oval(shin,p,{.0038,.0038,.002},B,gold,9,6);}}
        auto& boot=bones[q.ankle].mesh;loft(boot,{{.009,.050,.071,an.x,.026},{.025,.055,.074,an.x,.026},{.058,.049,.071,an.x,.019},{.094,.044,.043,an.x,0},{.115,.043,.042,an.x,0}},L,leather,30,4);auto& toe=bones[q.toe].mesh;loft(toe,{{.012,.051,.064,an.x,.091},{.026,.054,.063,an.x,.090},{.046,.052,.059,an.x,.087},{.060,.040,.046,an.x,.077},{.069,.022,.027,an.x,.071}},L,edgeLeather,30,4);
        loft(toe,{{.006,.052,.065,s*.098,.084},{.018,.056,.069,s*.098,.084},{.027,.053,.065,s*.098,.084}},L,dark,26,2);for(int t=0;t<6;t++){double z=.032+t*.021;toe.box({s*.098-.049,.003,z},{s*.098+.049,.009,z+.010},L,dark);}
    }
    compactSkin();
}
void GoblinRig::compactSkin(){
    static_assert(sizeof(Vertex)==sizeof(std::uint32_t)*12);
    struct KeyHash {std::size_t operator()(const std::array<std::uint32_t,12>& k) const {
        std::size_t h=1469598103934665603ull;
        for(std::uint32_t word:k){h^=word;h*=1099511628211ull;}
        return h;
    }};
    compactBones.clear();compactBones.resize(bones.size());
    compactWeapon.points.clear();skinElements.clear();
    std::size_t total=armament.points.size();
    for(const auto& b:bones)total+=b.mesh.points.size();
    skinElements.reserve(total);
    unsigned base=0;
    const auto append=[&](const Geometry& source,Geometry& dest){
        std::unordered_map<std::array<std::uint32_t,12>,unsigned,KeyHash> unique;
        unique.reserve(source.points.size()/2);
        dest.points.reserve(source.points.size()/2);
        for(const Vertex& v:source.points){
            std::array<std::uint32_t,12> key{};
            std::memcpy(key.data(),&v,sizeof(Vertex));
            auto [it,inserted]=unique.emplace(key,unsigned(dest.points.size()));
            if(inserted)dest.points.push_back(v);
            skinElements.push_back(base+it->second);
        }
        base+=unsigned(dest.points.size());
    };
    for(std::size_t i=0;i<bones.size();++i)append(bones[i].mesh,compactBones[i]);
    append(armament,compactWeapon);
}
void GoblinRig::pose(Geometry& out,double phase,double motion,double idle,double collapse,double look,double attack,int piece,bool indexed,double turn,double duty,const std::array<Vec,2>* footTargets, Vec impact, double brace, goblin_social::Pose social) const{
    if(bones.empty()){out.points.clear();return;}motion=std::clamp(motion,0.,1.);std::array<Vec,JointBudget> angles{};
    const double step=std::sin(phase),breath=std::sin(idle*2.1);
    const double rest=1.-motion,weight=std::sin(idle*.49+role*.8),
        scan=std::sin(idle*.61+role*1.31),fidget=std::sin(idle*1.37+role*.9);
    // Motion layers: stance, left/right foot contacts, body counterrotation,
    // head stabilization, tunable turn lean and off-duty gestures. All are
    // continuous curves; no 2-frame hand-authored poses or sudden state snaps.
    const double lean=std::clamp(turn,-1.,1.),step2=std::sin(phase*2.0);
    const double bob=motion*.028*step2,sideSway=motion*.055*step;
    const int activity=int(std::abs(duty))%5;
    const double gesture=rest*std::pow(std::max(0.,std::sin(idle*.84+role*1.19)),5);
    angles[pelvis]={-.025*rest*weight+.04*motion+.035*step2*motion,0,
        .055*rest*weight+.08*lean+sideSway};
    angles[spine]={.025*breath+.11*motion+.018*rest*weight-bob,
        -.035*rest+.022*rest*scan-.12*lean,.045*step*motion-.027*rest*weight-.09*lean};
    angles[chest]={-.015*breath-.045*step2*motion,.075*step*motion+.025*rest*scan-.10*lean,
        -.026*step*motion+.035*lean};
    angles[neck]={-.03*breath+.035*step2*motion,.065*rest*scan+.035*std::sin(idle*.8)+.13*lean,0};
    angles[head]={.028*std::sin(idle*.9)+.015*rest*fidget-.065*step2*motion,
        .09*rest*scan+.035*std::sin(idle*.7)+.10*lean,.022*std::sin(idle*1.1)-.035*lean};
    angles[scarf]={.07*step*motion+.05*step2*motion,.015*weight,.025*breath+.06*sideSway};
    angles[tabard]={-.15*motion+.10*step*motion+.07*step2*motion,0,.05*breath+.12*lean};
    if(activity==1)angles[head].x-=.14*gesture;       // inspect the ground
    if(activity==2)angles[chest].y+=.16*gesture;      // inspect a nearby structure
    if(activity==3)angles[head].y-=.19*gesture;       // listen toward the wall
    if(activity==4)angles[spine].x+=.08*gesture;      // adjust equipment

    for(int i=0;i<2;i++){double s=i?1:-1,cycle=phase+(i?Pi:0),a=std::sin(cycle);const auto& q=sides[i];
        const double lift=std::max(0.,-a);
        const double stance=std::max(0.,a),clearance=std::pow(lift,1.3);
        angles[q.hip]={.63*a*motion+.035*rest*weight+.038*step2*motion,0,
            s*(.025+.028*rest*weight)+.025*lean};
        angles[q.knee]={-.93*clearance*motion-.025*rest*(.5+.5*weight),0,0};
        angles[q.ankle]={-.50*a*motion+.58*clearance*motion,0,0};
        angles[q.toe]={.34*stance*motion-.10*clearance*motion+.013*rest*fidget,0,0};
        if(i==0){
            angles[q.shoulder]={.08*a*motion+.022*rest*fidget,0,-.035};
            angles[q.upper]={-.48*a*motion+.06*rest*scan+.11*gesture*(activity==4),0,.025};
            angles[q.elbow]={-.20*motion-.09*breath-.07*rest*fidget-.16*gesture*(activity==4),0,0};
            angles[q.wrist]={.08*breath+.04*rest*fidget+.09*gesture*(activity==4),0,.03*rest*scan};
        }else{
            angles[q.shoulder]={-.03*breath,0,.02};
            angles[q.upper]={.10*motion+.04*rest*weight,0,0};
            angles[q.elbow]={-.08*motion-.03*rest*fidget,0,0};
            angles[q.wrist]={-.015*motion,0,.025*rest*scan};
        }
        for(int d=0;d<5;d++)for(int j=0;j<3;j++)angles[q.digit[d][j]]={i==1?(.015+.025*j):(.07+.035*std::sin(idle*1.7+d)+.10*motion),0,d==4?s*.10:0};
    }
    angles[head].y+=std::clamp(look,-.95,.95)*.77;angles[neck].y+=std::clamp(look,-.95,.95)*.23;
    if(role==1){const auto& l=sides[0];const auto& r=sides[1];
        angles[r.upper].x=-.15;angles[r.upper].z=-.26;angles[r.elbow].y=-.97;angles[r.wrist].y=.39;
        angles[l.upper]={-1.12,-.28,.20};angles[l.elbow]={-.46,-.76,.20};angles[l.wrist]={.10,.2,0};
        for(int d=0;d<5;d++)for(int j=0;j<3;j++)angles[l.digit[d][j]].x=.32+.12*j;
    }else if(role==2){const auto& r=sides[1];angles[r.upper].x=.14;angles[r.upper].z=.05;angles[r.elbow].x=.87;angles[r.wrist].x=.55;angles[r.wrist].z=1.10;}
    if(attack<0. && collapse<=0. && brace>0.){
        const double b=std::clamp(brace,0.,1.);
        const auto& left=sides[0];const auto& right=sides[1];
        if(role==0){ // lead with the free forearm; blade stays in reserve
            angles[left.upper].x-=.51*b;angles[left.elbow].x-=.43*b;
            angles[right.upper].x-=.20*b;angles[right.elbow].x-=.24*b;
        }else if(role==1){ // keep the crossbow shouldered with its existing support IK
            angles[right.upper].x-=.29*b;angles[right.elbow].x-=.22*b;
        }else{ // tuck the free forearm and raise the heavier weapon hand
            angles[left.upper].x-=.39*b;angles[left.elbow].x-=.34*b;
            angles[right.upper].x-=.46*b;angles[right.elbow].x-=.31*b;
        }
    }
    if(attack<0. && collapse<=0. && brace<=.001 && dot(impact,impact)==0.){
        // Keep the hips, planted feet and primary weapon hand untouched.
        // The free hand opens outward; the crossbow's support IK stays put.
        angles[head].x+=social.nod;
        angles[head].y+=social.turn;
        angles[head].z+=social.turn*.28;
        if(role!=1 && social.hand>0.){
            const auto& free=sides[0];
            const double hand=social.hand;
            angles[free.upper].x-=.43*hand;
            angles[free.upper].z-=.40*hand;
            angles[free.elbow].x-=.63*hand;
            angles[free.wrist].x+=.44*hand;
            angles[free.wrist].y-=.60*hand;
            for(int d=0;d<5;++d)for(int j=0;j<3;++j)
                angles[free.digit[d][j]].x*=1.-.75*hand;
        }
    }
    if(attack>=0){
        const double t=std::clamp(attack,0.,1.);
        const double ready=std::sin(Pi*std::clamp(t/.44,0.,1.));
        const double hit=std::sin(Pi*std::clamp((t-.28)/.50,0.,1.));
        const double recover=std::sin(Pi*std::clamp((t-.55)/.45,0.,1.));
        const double wind=ready;
        const auto& r=sides[1];angles[chest].y+=.18*wind-.30*hit+.09*recover;
        angles[pelvis].x-=.07*ready+.06*hit;
        angles[head].x-=.06*hit;
        if(role==0){angles[r.upper].x-=.85*hit;angles[r.elbow].x+=.28*wind-.80*hit;angles[r.wrist].x+=.85*hit;}
        else if(role==2){angles[r.upper].x+=.7*wind-1.10*hit;angles[r.upper].z-=.40*wind+.70*hit;angles[r.elbow].x-=.75*wind;angles[r.wrist].x+=.55*hit;}
        else{angles[r.wrist].x-=.11*hit;angles[chest].x-=.05*hit;}
    }
    if(dot(impact,impact)>0.){
        const double magnitude=length(impact);
        // Recoil is distributed across spine, head and arms, while the
        // existing terrain contact targets keep the planted feet owned by IK.
        angles[spine].x+=.15*impact.z;
        angles[chest].z-=.21*impact.x;
        angles[chest].y+=.13*impact.x;
        angles[neck].x+=.15*impact.z-.19*impact.y;
        angles[head].z-=.17*impact.x;
        angles[head].x+=.12*impact.z;
        for(int i=0;i<2;++i){
            const auto& side=sides[i];
            const double struck=std::max(0.,impact.x*(i==0?1.:-1.));
            angles[side.upper].x-=.18*magnitude+.22*struck;
            angles[side.elbow].x-=.26*magnitude+.19*struck;
        }
    }
    if(collapse>0){
        const double t=std::clamp(collapse,0.,1.);
        // Independent reaction curves: recoil, delayed loss of support,
        // asymmetric reach, landing and diminishing secondary motion.
        const double shock=dread::curve(std::array<dread::Key,8>{{{0,0},{.045,.85},{.09,1},{.17,.48},{.26,.13},{.39,.22},{.56,0},{1,0}}},t);
        const double buckle=dread::curve(std::array<dread::Key,9>{{{0,0},{.10,0},{.20,.10},{.34,.42},{.48,.78},{.65,1},{.76,.90},{.89,1},{1,1}}},t);
        const double brace=dread::curve(std::array<dread::Key,9>{{{0,0},{.09,.10},{.20,.58},{.33,1},{.46,.84},{.58,.50},{.71,.14},{.86,0},{1,0}}},t);
        const double settle=dread::curve(std::array<dread::Key,9>{{{0,0},{.48,0},{.64,.36},{.70,-.68},{.76,.39},{.82,-.19},{.89,.09},{.96,0},{1,0}}},t);
        const double twist=dread::curve(std::array<dread::Key,7>{{{0,0},{.12,-.22},{.27,.52},{.44,1},{.64,.64},{.81,.15},{1,0}}},t);
        // Blend out the starting pose instead of replacing every joint on
        // the very first frame. Each finger and small secondary joint lags.
        const auto living=angles;
        // The pelvis also needs a canonical landing pose. Otherwise the cached
        // fallen rig snaps when the last moving frame retained its walk/turn.
        angles[pelvis]={.10*buckle-.06*shock,.08*twist,.06*settle};
        angles[spine]={-.15*buckle-.16*shock,.11*brace+.13*twist,.20*buckle+.08*settle};
        angles[chest]={.22*shock+.15*brace,.20*buckle-.15*twist,-.16*buckle-.14*shock};
        angles[neck]={-.36*shock-.12*brace,.22*brace,.16*buckle+.08*settle};
        angles[head]={.30*buckle+.21*shock,-.24*buckle-.16*brace,.19*buckle+.11*settle};
        angles[scarf]={.30*brace+.18*settle,.06*twist,.16*shock};angles[tabard]={-.24*brace+.16*settle,0,.09*settle};
        for(int i=0;i<2;i++){
            const double s=i?1.:-1.;const auto& q=sides[i];
            const double lag=dread::soft((t-(i?.15:.09))/.29)*(1-dread::soft((t-.53)/.38));
            angles[q.hip]={.43*buckle+s*.34*brace,0,s*.10*buckle};
            angles[q.knee]={-.88*buckle-.26*(i?shock:brace)-.15*lag,0,0};
            angles[q.ankle]={.24*buckle+.12*settle-.10*lag,0,0};angles[q.toe]={.19*shock+.11*lag,0,0};
            angles[q.shoulder]={.09*brace,0,s*.20*shock};
            angles[q.upper]={-.95*brace+.16*buckle-.22*lag,s*.18*brace,s*(.25*buckle+.35*shock)};
            angles[q.elbow]={-.75*brace-.20*buckle-.22*lag,0,s*.09*settle};
            angles[q.wrist]={.23*buckle+.24*shock+.13*settle,0,s*.15*buckle};
            for(int d=0;d<5;d++)for(int j=0;j<3;j++){
                const double curl=dread::soft((t-.04-.014*d-.013*j)/.12)*(1-dread::soft((t-.19-.011*d)/.27));
                angles[q.digit[d][j]]={.12*buckle+.38*curl-.08*brace,0,s*.065*lag*(d-2)};
            }
        }
        const double blend=dread::soft(t/.075);
        for(std::size_t i=0;i<bones.size();i++)angles[i]=living[i]+(angles[i]-living[i])*blend;
    }
    std::array<Frame,JointBudget> frames{};double floor=1e9;
    for(std::size_t i=0;i<bones.size();i++){const auto& bone=bones[i];Frame r=rotation(angles[i]);if(bone.parent<0){r.p=bone.pivot;}else{const auto& p=frames[bone.parent];r.p=p.at(bone.pivot-bones[bone.parent].pivot);r.x=p.dir(r.x);r.y=p.dir(r.y);r.z=p.dir(r.z);}frames[i]=r;}
    if(footTargets && collapse<.001){
        // Floor-pinned ankle targets are expressed in rig-local coordinates by
        // Game::drawGoblin. Unlike a phase-only swing, stance targets remain
        // motionless in world space while the pelvis advances above them.
        const double crouch=.055*motion;
        for(std::size_t i=0;i<bones.size();++i)frames[i].p.y-=crouch;
        const auto align=[&](Frame frame,Vec local,Vec desired){
            const Vec from=unit(frame.dir(local)),to=unit(desired);
            const double cosine=std::clamp(dot(from,to),-1.,1.);
            Vec axis=cross(from,to);
            if(cosine<-.9999){
                axis=unit(cross(from,std::abs(from.y)<.9?Vec{0,1,0}:Vec{1,0,0}));
                const auto rotate=[&](Vec v){return axis*(2*dot(axis,v))-v;};
                frame.x=rotate(frame.x);frame.y=rotate(frame.y);frame.z=rotate(frame.z);
            }else{
                const auto rotate=[&](Vec v){return v+cross(axis,v)+cross(axis,cross(axis,v))/(1+cosine);};
                frame.x=rotate(frame.x);frame.y=rotate(frame.y);frame.z=rotate(frame.z);
            }
            return frame;
        };
        for(int i=0;i<2;i++){
            const auto& leg=sides[i];
            const Vec hip=frames[leg.hip].p;
            const Vec kneeVec=bones[leg.knee].pivot-bones[leg.hip].pivot;
            const Vec ankleVec=bones[leg.ankle].pivot-bones[leg.knee].pivot;
            const double upper=length(kneeVec),lower=length(ankleVec);
            const auto planted=goblin_foot::solve(hip,(*footTargets)[i],upper,lower,i==1);
            const Vec joint=planted.knee,ankle=planted.ankle;
            frames[leg.hip]=align(frames[leg.hip],kneeVec,joint-hip);
            frames[leg.knee]=align(frames[leg.knee],ankleVec,ankle-joint);
            frames[leg.knee].p=joint;
            // A planted boot points forward independently of the knee.
            // This also prevents the old rotating ankle from skating a toe.
            Frame sole=rotation({-.05*std::max(0.,-std::sin(phase+(i?Pi:0))),0,0});
            sole.p=ankle;
            frames[leg.ankle]=sole;
            const Frame& parent=frames[leg.ankle];
            Frame toe=rotation(angles[leg.toe]);
            toe.p=parent.at(bones[leg.toe].pivot-bones[leg.ankle].pivot);
            toe.x=parent.dir(toe.x);toe.y=parent.dir(toe.y);toe.z=parent.dir(toe.z);
            frames[leg.toe]=toe;
        }
    }
    if(role==1 && collapse<.075){
        // Two-bone support-hand IK. The crossbow is owned by the right wrist;
        // solve the left arm against a fixed point under its fore-end.
        const auto& l=sides[0];const auto& r=sides[1];
        const Vec support=frames[r.wrist].at({.008,-.064,.18});
        const Vec shoulder=frames[l.upper].p;
        const double a=length(bones[l.elbow].pivot-bones[l.upper].pivot),b=length(bones[l.wrist].pivot-bones[l.elbow].pivot);
        const double held=1-dread::soft(collapse/.075);
        const Vec oldTip=frames[l.wrist].p,oldJoint=frames[l.elbow].p;
        const Vec wish=oldTip+(support+Vec{-.022,-.036,0}-oldTip)*held-shoulder,axis=unit(wish);
        const double d=std::clamp(length(wish),std::abs(a-b)+.002,a+b-.002);
        const double along=(a*a+d*d-b*b)/(2*d),height=std::sqrt(std::max(0.,a*a-along*along));
        const Vec oldBend=unit(oldJoint-shoulder-axis*dot(oldJoint-shoulder,axis));
        const Vec hint=oldBend*(1-held)+unit(Vec{-.65,-1,.05})*held;Vec bend=unit(hint-axis*dot(hint,axis));if(length(bend)<.01)bend=unit(cross(axis,{0,0,1}));
        const Vec joint=shoulder+axis*along+bend*height,tip=shoulder+axis*d;
        const auto align=[&](Frame frame,Vec local,Vec desired){
            const Vec from=unit(frame.dir(local)),to=unit(desired);const double c=std::clamp(dot(from,to),-1.,1.);Vec k=cross(from,to);
            if(c<-.9999){k=unit(cross(from,std::abs(from.y)<.9?Vec{0,1,0}:Vec{1,0,0}));auto turn=[&](Vec v){return k*(2*dot(k,v))-v;};frame.x=turn(frame.x);frame.y=turn(frame.y);frame.z=turn(frame.z);}
            else {auto turn=[&](Vec v){return v+cross(k,v)+cross(k,cross(k,v))/(1+c);};frame.x=turn(frame.x);frame.y=turn(frame.y);frame.z=turn(frame.z);}
            return frame;
        };
        frames[l.upper]=align(frames[l.upper],bones[l.elbow].pivot-bones[l.upper].pivot,joint-shoulder);
        frames[l.elbow]=align(frames[l.elbow],bones[l.wrist].pivot-bones[l.elbow].pivot,tip-joint);frames[l.elbow].p=joint;
        auto& hand=frames[l.wrist];hand.p=tip;
        Vec desiredY=unit(tip-support);if(length(desiredY)<.1)desiredY={0,-1,0};
        hand.y=unit(hand.y*(1-held)+desiredY*held);
        Vec desiredX=unit(cross(hand.y,frames[r.wrist].z));if(length(desiredX)<.1)desiredX=unit(cross(hand.y,{1,0,0}));
        const Vec hintX=hand.x*(1-held)+desiredX*held;
        hand.x=unit(hintX-hand.y*dot(hintX,hand.y));if(length(hand.x)<.1)hand.x=desiredX;hand.z=unit(cross(hand.x,hand.y));
        for(const auto& digits:l.digit)for(int id:digits){const int parent=bones[id].parent;const auto& f=frames[parent];Frame q=rotation(angles[id]);q.p=f.at(bones[id].pivot-bones[parent].pivot);q.x=f.dir(q.x);q.y=f.dir(q.y);q.z=f.dir(q.z);frames[id]=q;}
    }
    for(auto& q:sides)for(int id:{q.ankle,q.toe})for(auto& v:bones[id].mesh.points)floor=std::min(floor,frames[id].at(Vec{v.x,v.y,v.z}-bones[id].pivot).y);
    // Real foot contacts are relative to the sampled world floor; do not
    // normalize them back to an imaginary shared plane.
    if(footTargets && collapse<.001)floor=0;
    const bool skin=indexed && piece<0 && compactBones.size()==bones.size();
    out.points.clear();std::size_t count=skin?compactWeapon.points.size():armament.points.size();
    for(std::size_t i=0;i<bones.size();++i)count+=skin?compactBones[i].points.size():bones[i].mesh.points.size();
    out.points.reserve(count);
    const auto partOf=[&](int id){
        for(int j=id;j>=0;j=bones[j].parent){if(j==head||j==neck)return 0;
            for(int i=0;i<2;i++){if(j==sides[i].shoulder)return 2+i;if(j==sides[i].hip)return 4+i;}}
        return 1;
    };
    const auto append=[&](int i,const Geometry& mesh){for(auto v:mesh.points){Vec p=frames[i].at(Vec{v.x,v.y,v.z}-bones[i].pivot);Vec n=frames[i].dir({v.nx,v.ny,v.nz});v.x=p.x;v.y=p.y-floor+.002;v.z=p.z;v.nx=n.x;v.ny=n.y;v.nz=n.z;out.points.push_back(v);}};
    for(std::size_t i=0;i<bones.size();i++)if(piece<0 || partOf(int(i))==piece)
        append(int(i),skin?compactBones[i]:bones[i].mesh);
    if(piece<0)append(sides[1].wrist,skin?compactWeapon:armament);
}
void goblinAnimationTests(){
    using Clock=std::chrono::steady_clock;
    for(int role=0;role<3;role++)for(int distant=0;distant<2;distant++){
        GoblinRig rig;rig.build(distant!=0,role);
        // Verify emitted cowl vertices, not just the palette constants.
        Geometry resting;
        rig.pose(resting,0.,0.,0.);
        unsigned accents=0;
        for(const auto& v:resting.points){
            if(v.id!=float(GoblinClothTexture) || v.z<.108f || v.y<.92f || v.y>1.11f)continue;
            const bool match=role==0?v.r>3.f*v.g && v.g>v.b:
                role==1?v.r>1.4f*v.g && v.r<2.f*v.g && v.g>2.f*v.b:
                v.b>1.6f*v.g && v.g>1.6f*v.r;
            accents+=match;
        }
        if(accents<50)throw std::runtime_error("Goblin role dye is missing from cowl geometry");
        Geometry original,animated;
        rig.pose(original,.47,.78,1.3,0,.35,-1,-1,false,.2,2);
        rig.poseIndexed(animated,.47,.78,1.3,.35,-1,.2,2);
        const auto& indices=rig.skinIndices();
        if(indices.size()!=original.points.size() || animated.points.size()!=rig.compactVertexCount())
            throw std::runtime_error("Goblin animation index count mismatch");
        if(animated.points.size()>=original.points.size()*.60)
            throw std::runtime_error("Goblin animation does not reduce the vertex upload sufficiently");
        for(std::size_t i=0;i<indices.size();i++){
            if(indices[i]>=animated.points.size() ||
                std::memcmp(&original.points[i],&animated.points[indices[i]],sizeof(Vertex))!=0)
                throw std::runtime_error("Goblin animated geometry differs after indexing");
        }
        // Ankle IK must respond to unequal real-world ground heights without
        // breaking the indexed geometry or producing nonfinite vertices.
        const std::array<Vec,2> planted{{Vec{-.098,.095,.02},Vec{.098,.19,-.04}}};
        Geometry grounded;
        rig.poseIndexed(grounded,.47,.90,1.3,.35,-1,.2,2,&planted);
        if(grounded.points.size()!=animated.points.size())
            throw std::runtime_error("Goblin ground IK changed the skin topology");
        double change=0;
        for(std::size_t k=0;k<grounded.points.size();k++){
            const auto& v=grounded.points[k];
            if(!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
                throw std::runtime_error("Nonfinite terrain-aware goblin pose");
            change+=std::abs(v.y-animated.points[k].y);
        }
        if(change<.01)throw std::runtime_error("Goblin ankle IK did not change the animated pose");
        Geometry impactL,impactR;
        rig.poseIndexed(impactL,.47,.9,1.3,.35,-1,.2,2,&planted,{-1,0,0});
        rig.poseIndexed(impactR,.47,.9,1.3,.35,-1,.2,2,&planted,{1,0,0});
        if(impactL.points.size()!=grounded.points.size() || impactR.points.size()!=grounded.points.size())
            throw std::runtime_error("Goblin impact changed the skin topology");
        double recoil=0.,asymmetry=0.;
        for(std::size_t i=0;i<grounded.points.size();++i){
            const auto& l=impactL.points[i];const auto& r=impactR.points[i];const auto& g=grounded.points[i];
            recoil+=std::abs(l.x-g.x)+std::abs(l.y-g.y)+std::abs(l.z-g.z);
            asymmetry+=std::abs(l.x-r.x)+std::abs(l.y-r.y)+std::abs(l.z-r.z);
        }
        if(!(recoil>.01 && asymmetry>.01))
            throw std::runtime_error("Goblin impact did not produce directional motion");
        for(int piece=0;piece<6;++piece){
            Geometry unchanged,moved;
            rig.pose(unchanged,.47,.9,1.3,0,.35,-1,piece,false,.2,2,&planted);
            rig.pose(moved,.47,.9,1.3,0,.35,-1,piece,false,.2,2,&planted,{1,0,0});
            if(unchanged.points.empty() || unchanged.points.size()!=moved.points.size())
                throw std::runtime_error("Goblin hit limb proof missing matching geometry");
            const bool same=std::memcmp(unchanged.points.data(),moved.points.data(),
                unchanged.points.size()*sizeof(Vertex))==0;
            if(same!=(piece>=4))
                throw std::runtime_error("Goblin hit must move head, torso and arms, but not planted leg geometry");
        }
        // A defensive animation changes only the arms; do not drag eyes,
        // torso, or either planted leg around. A swing owns its pose instead.
        for(int piece=0;piece<6;++piece){
            Geometry neutral,braced;
            rig.pose(neutral,.47,.9,1.3,0,.35,-1,piece,false,.2,2,&planted);
            rig.pose(braced,.47,.9,1.3,0,.35,-1,piece,false,.2,2,&planted,{},1.);
            if(neutral.points.empty() || braced.points.size()!=neutral.points.size())
                throw std::runtime_error("Defensive arms changed geometry topology");
            const bool same=std::memcmp(neutral.points.data(),braced.points.data(),
                neutral.points.size()*sizeof(Vertex))==0;
            if(same!=(piece!=2 && piece!=3))
                throw std::runtime_error("Defensive brace must move the arms alone");
        }
        Geometry swing,interrupted;
        rig.poseIndexed(swing,.47,.9,1.3,.35,.45,.2,2,&planted);
        rig.poseIndexed(interrupted,.47,.9,1.3,.35,.45,.2,2,&planted,{},1.);
        if(swing.points.size()!=interrupted.points.size() ||
           std::memcmp(swing.points.data(),interrupted.points.data(),swing.points.size()*sizeof(Vertex))!=0)
            throw std::runtime_error("Defensive brace changed a committed attack pose");
        using goblin_social::Kind;
        goblin_social::Gesture greeting;
        greeting.begin(Kind::Welcome,4.);
        const auto handshake=greeting.sample(4.29,role);
        if(greeting.sample(4.,role).nod!=0.||greeting.sample(6.,role).hand!=0.||
           greeting.sample(4.29,role,false).nod!=0.||handshake.nod<=0.)
            throw std::runtime_error("Goblin greeting has an invalid envelope");
        for(int piece=0;piece<6;++piece){
            Geometry neutral,welcoming;
            rig.pose(neutral,.47,.1,1.3,0,.35,-1,piece,false,.2,2,&planted);
            rig.pose(welcoming,.47,.1,1.3,0,.35,-1,piece,false,.2,2,&planted,{},0.,handshake);
            const bool same=neutral.points.size()==welcoming.points.size()&&
                std::memcmp(neutral.points.data(),welcoming.points.data(),neutral.points.size()*sizeof(Vertex))==0;
            if(same!=(piece!=0&&(piece!=2||role==1)))
                throw std::runtime_error("Greeting must only animate head and an unoccupied free arm");
        }
        rig.poseIndexed(interrupted,.47,.9,1.3,.35,.45,.2,2,&planted,{},0.,handshake);
        if(swing.points.size()!=interrupted.points.size() ||
           std::memcmp(swing.points.data(),interrupted.points.data(),swing.points.size()*sizeof(Vertex))!=0)
            throw std::runtime_error("Greeting took precedence over a committed attack");
        greeting.begin(Kind::Decline,4.);
        if(greeting.sample(4.22,role).turn==0.||greeting.sample(4.22,role).hand!=0.)
            throw std::runtime_error("Declined trade must shake head without releasing equipment");
        greeting.cancel();
        if(greeting.sample(4.29,role).turn!=0.)
            throw std::runtime_error("Cancelled trade gesture did not clear");
        // Test the actual 30 Hz nearby / 20 Hz distance sampling at different
        // gait phases, not a static pose that would hide a frozen-animation bug.
        const int hz=distant?20:30;
        const auto start=Clock::now();
        Vec previous{},last{};int moving=0;
        for(int frame=0;frame<2*hz;frame++){
            const double t=double(frame)/hz;
            rig.poseIndexed(animated,t*8.4,.85,t+role*.7,.25,-1,.4,role);
            if(animated.points.empty())throw std::runtime_error("Goblin pose empty");
            const Vertex& v=animated.points[animated.points.size()/3];
            Vec at{v.x,v.y,v.z};
            if(frame && length(at-last)>1e-5)moving++;
            last=at;
            for(const auto& vertex:animated.points){
                if(!std::isfinite(vertex.x) || !std::isfinite(vertex.y) || !std::isfinite(vertex.z))
                    throw std::runtime_error("Nonfinite animated goblin vertex");
            }
            previous=at;
        }
        if(moving<hz/2)throw std::runtime_error("Goblin animation does not update every sampled frame");
        const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count()/(2*hz);
        std::cout<<"Goblin role "<<role<<" LOD "<<distant<<": "<<original.points.size()
            <<" -> "<<animated.points.size()<<" vertices ("<<100.*(1.-double(animated.points.size())/original.points.size())
            <<"% less), "<<hz<<" pose samples/second, "<<ms<<" ms/pose.\n";
    }
    std::cout<<"PASS: indexed goblin geometry identical, 20/30 Hz pose progression, finite vertices, role dyes, directional impacts, independent defensive arms, and role-specific social gestures\n";
}
void goblin(Geometry& mesh,bool proxy){GoblinRig rig;rig.build(proxy);rig.pose(mesh,0,0,0);}

void chest(Geometry& mesh,bool open){
    constexpr Color wood{0.63f,0.39f,0.20f},metal{0.78f,0.66f,0.40f},gem{0.39f,1.11f,0.77f};
    const double height=0.34;
    for(double x:{-0.39,0.35}){
        mesh.box({x,0,-0.25},{x+0.045,height,0.28},FortressWoodTexture,wood);
        mesh.tube({x+0.019,0.13,0.29},{x+0.019,0.32,0.29},0.028,BrassTexture,metal,7);
    }
    mesh.box({-0.35,0.01,-0.24},{0.35,0.09,0.27},FortressWoodTexture,wood);
    mesh.box({-0.35,0.09,-0.24},{0.35,height,-0.19},FortressWoodTexture,wood);
    mesh.box({-0.35,0.09,0.21},{0.35,height,0.27},FortressWoodTexture,wood);
    for(int i=-2;i<=2;i++){
        const double x=i*0.144;
        mesh.tube({x,0.13,0.278},{x+0.041,0.27,0.278},0.018,BrassTexture,metal,6);
    }
    if(open)mesh.box({-0.41,height,-0.25},{0.41,0.85,-0.18},FortressWoodTexture,wood);
    else{
        for(int i=0;i<8;i++){
            const double a=Pi*i/8,b=Pi*(i+1)/8;
            const auto pos=[&](double x,double t){return Vec{x,height+0.25*std::sin(t),0.257*std::cos(t)};};
            mesh.quad(pos(-0.40,a),pos(0.40,a),pos(0.40,b),pos(-0.40,b),FortressWoodTexture,wood);
            for(double x:{-0.27,0.27})
                mesh.tube(pos(x,a)+Vec{0,0.016,0},pos(x,b)+Vec{0,0.016,0},0.023,BrassTexture,metal,6);
        }
        mesh.stone({0,0.36,0.28},0.075,FluxTexture,gem,5,9);
    }
}
}
