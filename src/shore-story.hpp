#pragma once

#include "ground-detail.hpp"
#include "shore-waterline.hpp"
#include "fractal-dimensions.hpp"

namespace shorestory {
// Render-only, streamed with groundcover. These positions are never written
// into the world or a save and never become player collision surfaces.
enum class Kind { Driftwood, Boulder, Reef, Waystone };
inline constexpr int Grid=8, Tile=32, MaxPerTile=12, MaxVertices=480;
struct Place {
    Kind kind{};
    Vec base{};
    double angle{},radius{},height{};
    std::uint32_t key{};
};
struct Column {double lo{},hi{};};

inline Vec polar(double a){return {std::cos(a),0,std::sin(a)};}
inline double chance(std::uint32_t key,unsigned salt){return grounddetail::random(key,salt);}
inline Box footprint(const Place& p){
    double x=p.radius,z=p.radius;
    if(p.kind==Kind::Driftwood){
        const Vec a=polar(p.angle),b=polar(p.angle+Pi*.5);
        x=.81*std::abs(a.x)+.25*std::abs(b.x);
        z=.81*std::abs(a.z)+.25*std::abs(b.z);
    }
    return {{p.base.x-x,p.base.y-.49,p.base.z-z},{p.base.x+x,p.base.y+p.height,p.base.z+z}};
}
inline bool owns(int tx,int tz,const Place& p){
    const auto r=footprint(p);
    return r.lo.x>tx*Tile&&r.hi.x<(tx+1)*Tile&&r.lo.z>tz*Tile&&r.hi.z<(tz+1)*Tile;
}
inline double roofAt(const World& world,Vec p){
    const auto c=floorCell(p);const auto* roof=world.roof(c);
    return roof?roof->height(p.x-c.x,p.z-c.z):std::numeric_limits<double>::quiet_NaN();
}
// Every extremum of a piecewise-linear TerrainRoof restricted to an axis
// aligned footprint occurs at a corner or at its diagonal intersection.
inline Column roofSpan(const TerrainRoof& roof,Vec lo,Vec hi){
    const double first=std::max(lo.x,lo.z),last=std::min(hi.x,hi.z);
    const std::array<double,4> corners{{roof.height(lo.x,lo.z),roof.height(hi.x,lo.z),
        roof.height(lo.x,hi.z),roof.height(hi.x,hi.z)}};
    Column span{*std::min_element(corners.begin(),corners.end()),*std::max_element(corners.begin(),corners.end())};
    if(first<=last){
        const double a=roof.height(first,first),b=roof.height(last,last);
        span.lo=std::min({a,b,span.lo});span.hi=std::max({a,b,span.hi});
    }
    return span;
}

inline bool clearsTrail(const Place& place,std::uint64_t seed){
    const auto box=footprint(place);
    const int lane=natural::trailLane(place.base.x);
    // trailX derivative is bounded by 22*1.5/64 + 10*1.5/31
    // because smoothstep slope <= 1.5. Test minima in 0.25 m
    // segments plus a conservative derivative margin and max half-width.
    const int n=std::max(1,int(std::ceil((box.hi.z-box.lo.z)*4.)));
    for(int i=0;i<n;++i){
        const double z=std::lerp(box.lo.z,box.hi.z,(i+.5)/n);
        const double x=natural::trailX(lane,z,seed);
        if(x+2.33>box.lo.x&&x-2.33<box.hi.x)return false;
    }
    return true;
}

inline bool supported(const World& world,const Place& prop,std::uint64_t seed){
    const auto box=footprint(prop);
    if(!clearsTrail(prop,seed))return false;
    const bool reef=prop.kind==Kind::Reef;
    const auto min=floorCell(box.lo),max=floorCell(box.hi);
    for(int z=min.z;z<=max.z;++z)for(int x=min.x;x<=max.x;++x){
        const auto* roof=world.roof({x,0,z});
        if(!roof)return false;
        const auto lip=roofSpan(*roof,{std::max(0.,box.lo.x-x),0,std::max(0.,box.lo.z-z)},
            {std::min(1.,box.hi.x-x),0,std::min(1.,box.hi.z-z)});
        const double slope=prop.kind==Kind::Driftwood?.36:.25;
        if(lip.lo<prop.base.y-slope || lip.hi>prop.base.y+slope)return false;
        const int cap=std::max(0,int(std::floor(lip.lo-.12)));
        const int roofTop=int(std::ceil(lip.hi))-1;
        const int top=std::max(roofTop,int(std::floor(box.hi.y)));
        if(!world.sample(0,{x,cap,z}).solid())return false;
        for(int y=cap;y<=top;++y){
            const Cell cell{x,y,z};
            if(world.altered(cell)||world.editedChildren(cell)||world.naturalTree(cell))return false;
            if(y>roofTop){
                const auto s=world.sample(0,cell);
                if(reef?(s.id!=Water || s.amount!=FullVolume):s.amount!=0)return false;
            }
        }
        if(reef){
            // The entire visible reef envelope must remain in the actual
            // water body, not the optical-only fractional shoreline.
            const int water=int(std::ceil(roof->high()));
            if(water>shore_waterline::WaterCell ||
               world.sample(0,{x,water,z}).id!=Water ||
               !world.waterAt({x+.5,box.hi.y,z+.5}))return false;
        }else if(lip.lo<shore_waterline::SeaY+.045)return false;
    }
    return true;
}

inline bool seaNearby(const World& world,int tx,int tz,const Place& p){
    for(int i=0;i<8;++i){
        const auto ray=polar(p.angle+i*(Pi/4.));
        for(double distance:{2.0,4.0,6.0,8.0}){
            const Vec q=p.base+ray*distance;const auto c=floorCell(q);
            if(divFloor(c.x,Tile)!=tx||divFloor(c.z,Tile)!=tz)continue;
            // Geography query only, not a second placement dependency.
            // An edited coastal water patch cannot make or remove a prop.
            const auto* roof=world.roof(c);
            if(roof&&roof->high()<=shore_waterline::WaterCell-.05)return true;
        }
    }
    return false;
}

inline std::vector<Place> places(const World& world,int tx,int tz,std::uint64_t seed){
    std::vector<Place> out;out.reserve(MaxPerTile);
    constexpr double step=double(Tile)/Grid;
    for(int j=0;j<Grid&&out.size()<MaxPerTile;++j)for(int i=0;i<Grid&&out.size()<MaxPerTile;++i){
        const auto key=natural::hash(tx*Grid+i,tz*Grid+j,seed,0x29f71u);
        const double x=tx*Tile+(i+.24+.52*chance(key,1))*step;
        const double z=tz*Tile+(j+.24+.52*chance(key,2))*step;
        if(std::hypot(x-.5,z+7.)<20.)continue;
        const double y=roofAt(world,{x,0,z});
        if(!std::isfinite(y))continue;
        // One deterministic candidate per broad cell; each prop owns its
        // full footprint and neighboring props cannot interpenetrate.
        const double spin=2.*Pi*chance(key,3);
        Place p{Kind::Boulder,{x,y,z},spin,.58,.65,key};
        if(y>=20.2&&y<=22.12){
            if(chance(key,4)>.55)continue;
            p.kind=Kind::Reef;p.radius=.58;p.height=1.15;
        }else if(y>=24.23&&y<=26.14&&chance(key,5)<=.84&&seaNearby(world,tx,tz,p)){
            if(chance(key,6)<.65){
                const auto c=floorCell(p.base);const auto* roof=world.roof(c);
                const Vec n=roof->normal(x-c.x,z-c.z);
                if(std::hypot(n.x,n.z)>.04)p.angle=std::atan2(n.z,n.x)+Pi*.5+(chance(key,8)-.5)*.44;
                p.kind=Kind::Driftwood;p.radius=.99;p.height=.77;
            }
        }else if(y>=25.0&&y<=58.){
            const int lane=natural::trailLane(x);
            const double center=natural::trailX(lane,z,seed);
            const double width=std::abs(x-center);
            if(chance(key,7)>.46||width<2.88||width>4.55||!natural::trailLand(lane,z,seed))continue;
            p.kind=Kind::Waystone;p.radius=.43;p.height=.82;
        }else continue;
        if(owns(tx,tz,p)&&supported(world,p,seed))out.push_back(p);
    }
    return out;
}

inline Vec surfacePoint(const World& world,Vec p,double offset){
    return {p.x,roofAt(world,p)+offset,p.z};
}
inline Color tone(Color c,double factor){return grounddetail::foliageTone(c,factor);}

// Lift each bottom point from the exact roof below it, not the center
// sample. Rock rings are rounded and irregular without a glTF/texture.
inline void roundedStone(Geometry& g,const World& world,const Place& p,Vec offset,
                         double radius,double height,int layer,Color ink,bool ground=true){
    constexpr int Sides=10;
    const auto first=g.points.size();
    const Vec center=p.base+offset;
    std::array<Vec,Sides> foot{},side{},bevel{};
    const auto point=[&](Vec v,double h){if(ground)return surfacePoint(world,v,h);v.y+=h;return v;};
    for(int i=0;i<Sides;++i){
        const double angle=p.angle+i*2.*Pi/Sides;
        const Vec dir=polar(angle);
        const double r=radius*(.81+.20*chance(p.key,unsigned(i)+15u));
        foot[i]=point(center+dir*(r*.81),-.045);
        side[i]=point(center+dir*r,height*.42);
        bevel[i]=point(center+dir*(r*.59),height*(.78+.14*chance(p.key,unsigned(i)+30u)));
    }
    const auto cap=point(center+polar(p.angle+.34)*(radius*.13),height);
    for(int i=0;i<Sides;++i){
        const int j=(i+1)%Sides;
        const double wear=.84+.30*chance(p.key,unsigned(i)+50u);
        g.quad(foot[j],foot[i],side[i],side[j],layer,tone(ink,wear*.83));
        g.quad(side[j],side[i],bevel[i],bevel[j],layer,tone(ink,wear));
        g.triangle(bevel[j],bevel[i],cap,layer,tone(ink,wear*1.08));
    }
    if(p.kind!=Kind::Waystone){
        // Only the surf-worn stone shares a smooth gradient over its
        // shoulder. Cairn pieces retain weathered, individually cut facets.
        for(std::size_t i=first;i<g.points.size();++i){
            auto& vertex=g.points[i];const Vec point{vertex.x,vertex.y,vertex.z};
            const double roof=ground?roofAt(world,point):center.y;
            const double t=std::clamp((point.y-roof)/height,0.,1.);
            const double lateral=std::sqrt(std::max(.015,1.-t*t));
            const auto n=unit(Vec{(point.x-center.x)/radius*lateral,t*1.12+.08,
                                 (point.z-center.z)/radius*lateral});
            vertex.nx=float(n.x);vertex.ny=float(n.y);vertex.nz=float(n.z);
        }
    }
}

inline void driftwood(Geometry& g,const World& world,const Place& p){
    constexpr int Sides=8;
    const Vec axis=polar(p.angle),across=polar(p.angle+Pi*.5);
    std::array<std::array<Vec,Sides>,3> rings{};
    std::array<Vec,3> center{};
    for(int r=0;r<3;++r){
        center[r]=surfacePoint(world,p.base+axis*((r-1)*.73)+across*(r==1?.052:0.),.125);
        for(int i=0;i<Sides;++i){
            const double a=i*2.*Pi/Sides;
            const double radius=(r==0?.173:r==1?.194:.134)*(.82+.19*chance(p.key,unsigned(i+r*8)+61u));
            // Each ring's low points embed against the same roof.
            const Vec at=center[r]+across*(std::cos(a)*radius)+axis*(r==2?.045*std::cos(a):0.);
            rings[r][i]=surfacePoint(world,at,.122+std::sin(a)*radius);
        }
    }
    for(int r=0;r<2;++r)for(int i=0;i<Sides;++i){
        const int j=(i+1)%Sides;
        const Color patina=tone({1.1f,1.06f,.93f},.73+.39*chance(p.key,unsigned(i+r*8)+71u));
        g.quad(rings[r][i],rings[r+1][i],rings[r+1][j],rings[r][j],Timber,patina);
    }
    for(int r:{0,2})for(int i=0;i<Sides;++i){
        const int j=(i+1)%Sides;
        const Vec a=rings[r][i],b=rings[r][j];
        const Vec sa=(center[r]+a)*.5,sb=(center[r]+b)*.5;
        g.quad(a,b,sb,sa,Timber,{1.38f,1.26f,1.02f});
        g.triangle(sa,sb,center[r],Timber,{.80f,.70f,.52f});
    }
    const Vec joint=surfacePoint(world,p.base+axis*.13+across*.037,.252);
    const Vec broke=surfacePoint(world,p.base+axis*.38+across*.095,.359);
    g.tube(joint,broke,.032,Timber,{1.04f,.96f,.77f},4);
}

inline void reef(Geometry& g,const World& world,const Place& p){
    roundedStone(g,world,p,{},.48,.31,Stone,{.75f,.87f,.82f});
    // Closed, little shell collars seated just into the raised stone, with
    // pale lips and a small dark opening. Several ribbons share nearby bases.
    for(int i=0;i<5;++i){
        const auto salt=unsigned(i)*3u+155u;
        const double bearing=chance(p.key,salt)*2.*Pi;
        const Vec site=p.base+polar(bearing)*(.076+.075*chance(p.key,salt+1));
        const Vec at=surfacePoint(world,site,.244);
        constexpr int Rim=4;
        for(int j=0;j<Rim;++j){
            const Vec a=polar(j*2.*Pi/Rim),b=polar((j+1)*2.*Pi/Rim);
            const double r=.022+.023*chance(p.key,salt+2);
            const Vec lip=at+Vec{0,.059,0};
            g.quad(at+b*r,at+a*r,lip+a*r*.62,lip+b*r*.62,Quartz,{.96f,1.f,.87f});
            g.quad(lip+b*r*.62,lip+a*r*.62,lip+a*r*.32+Vec{0,-.006,0},lip+b*r*.32+Vec{0,-.006,0},
                Quartz,{1.06f,1.05f,.92f});
        }
    }
    for(int i=0;i<4;++i){
        const auto salt=unsigned(i)*4u+191u;
        const Vec d=polar(p.angle+i*1.61),side=polar(p.angle+Pi*.5+i*1.61);
        const Vec pos=p.base+d*(.12+.10*chance(p.key,salt));
        const Vec a=surfacePoint(world,pos,.216),b=a+d*.07+Vec{0,.23,0};
        const Vec c=b+side*.06+d*.045+Vec{0,.19,0};
        const Vec tip=a+d*.22+side*.03+Vec{0,.53+.11*chance(p.key,salt+1),0};
        g.triangle(a,b-side*.046,b+side*.046,Leaves,{.55f,.70f,.31f});
        g.quad(b-side*.046,c-side*.042,c+side*.051,b+side*.046,Leaves,{.65f,.83f,.40f});
        g.triangle(c-side*.042,tip,c+side*.051,Leaves,{.78f,.94f,.49f});
    }
}
inline void emitOne(Geometry& g,const World& world,const Place& p){
    switch(p.kind){
    case Kind::Driftwood: driftwood(g,world,p);break;
    case Kind::Boulder: roundedStone(g,world,p,{},.56,.39,Stone,{.89f,.92f,.86f});break;
    case Kind::Reef: reef(g,world,p);break;
    case Kind::Waystone:
        roundedStone(g,world,p,{},.35,.28,Stone,{.80f,.83f,.68f});
        roundedStone(g,world,p,polar(p.angle)*.028+Vec{0,.18,0},.27,.32,Stone,{.90f,.89f,.76f},false);
        roundedStone(g,world,p,polar(p.angle+.75)*.05+Vec{0,.42,0},.178,.23,Stone,{1.00f,.94f,.80f},false);
        break;
    }
}
inline void emit(Geometry& buffer,const World& world,int tx,int tz,std::uint64_t seed){
    const Vec origin{double(tx*Tile),0,double(tz*Tile)};
    for(const Place p:places(world,tx,tz,seed)){
        const auto before=buffer.points.size();
        emitOne(buffer,world,p);
        for(std::size_t i=before;i<buffer.points.size();++i){
            auto& vertex=buffer.points[i];
            const bool host=p.kind==Kind::Boulder||p.kind==Kind::Waystone;
            if(host){
                // Existing owner tag remains unchanged. Stone has no authored
                // UV texture in the terrain pass, so reserve V for local height
                // above its exact support. No extra vertices or meshes.
                const Vec at{vertex.x,vertex.y,vertex.z};
                const double rise=p.kind==Kind::Boulder?.39:.65;
                vertex.v=-96.f-float(std::clamp((at.y-roofAt(world,at))/rise,0.,1.));
            }
            vertex.x-=float(origin.x);vertex.z-=float(origin.z);
            // Fractional draw-only metadata: never a new Material ID.
            vertex.id+=host?fractal::StoryHostTag:fractal::StorySurfaceTag;
        }
    }
}
}
