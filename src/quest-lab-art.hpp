#pragma once
#include "atmosphere.hpp"
#include "fractal-fauna-art.hpp"
#include "fractal-fauna.hpp"
#include "vr-world.hpp"
#include "vr-fractal-bridge.hpp"
namespace scalevr {
inline std::vector<TerrainVertex> questMesh(const Geometry& g,Vec offset={}){
    std::vector<TerrainVertex> out;out.reserve(g.points.size());
    for(const auto& p:g.points)out.push_back({float(p.x+offset.x),float(p.y+offset.y),float(p.z+offset.z),p.r,p.g,p.b});
    return out;
}
inline Quaternion questYaw(double yaw){return {0,std::sin(yaw*.5),0,std::cos(yaw*.5)};}
inline Quaternion questLook(Vec direction){
    const Vec n=unit(direction);
    if(length(n)<.5)return {};
    if(n.z<-.99999)return {0,1,0,0};
    const Vec crossAxis=cross({0,0,1},n);
    return normalized({crossAxis.x,crossAxis.y,crossAxis.z,1.+n.z});
}
// The observation specimen uses the actual common Witness pose and art in
// a lab-sized bounded scenic area. It is not the full desktop combat/AI actor.
struct QuestWitnessArt {
    std::vector<TerrainVertex> body,mantle,head;
    std::array<std::vector<TerrainVertex>,2> eyes;
    Vec anchor{},skull{};
    std::array<Vec,2> sockets{};
    double heading{};
    bool ready{},anchorChosen{};
    bool build(const LabWorld& world){
        // Find a real, unoccupied three-by-three support patch beyond the
        // spawn and away from the miniature entrance. No invented terrain.
        ready=false;double best=1e9;
        if(anchorChosen){
            const auto y=world.height(anchor);
            if(!world.landing(anchor)||!y)return false;
            anchor.y=*y;ready=true;
        }else for(int z=-16;z<=-7;++z)for(int x=-12;x<=12;++x){
            Vec at{x+.5,0,z+.5};if(!world.landing(at))continue;
            const auto y=world.height(at);if(!y||std::abs(*y+1.65)>10.)continue;
            at.y=*y;const double score=std::abs(x)+.45*std::abs(z+11);
            if(score<best){anchor=at;best=score;ready=true;}
        }
        if(!ready)return false;
        anchorChosen=true;
        heading=std::atan2(-anchor.x,SpawnZ-anchor.z);
        contact::Rig rig;
        contact::Queries query;
        query.cast=[&](Vec from,Vec direction,double reach)->std::optional<contact::Surface>{
            const auto h=world.terrainRay(from,direction,reach);
            if(!h)return {};
            const int cell=int(h->triangle/2),t=int(h->triangle%2);
            const auto tri=world.cellMesh(cell%GridSide,cell/GridSide);
            const auto vec=[](TerrainVertex v){return Vec{v.x,v.y,v.z};};
            auto n=unit(cross(vec(tri[t*3+1])-vec(tri[t*3]),vec(tri[t*3+2])-vec(tri[t*3])));
            if(n.y<0)n=n*-1.;
            return contact::Surface{h->point,n,{}};
        };
        query.follow=[](contact::Surface&){return true;};
        for(int i=0;i<30;++i)rig.update({anchor,1.,heading},false,false,false,{},6.,1./60.,query);
        WitnessSkin skin;skin.build(true);Geometry posed;skin.pose(posed,rig.pose);
        Geometry opaque,cloth;
        for(const auto& v:posed.points)(int(v.id)==WitnessMantleTexture?cloth:opaque).points.push_back(v);
        body=questMesh(opaque);mantle=questMesh(cloth);
        Geometry face;witnessHead(face);head=questMesh(face);
        skull=rig.pose.neck;
        for(int i=0;i<2;++i){Geometry eye;witnessEye(eye,i==0);eyes[i]=questMesh(eye);sockets[i]=witnessSocket(i?1:-1);}
        return !body.empty()&&!head.empty()&&!mantle.empty();
    }
    Vec worldPoint(Vec local)const{return anchor+rotate(questYaw(heading),local);}
    // Shared cyclopean target, not two contradictory per-eye gazes.
    Quaternion eyeOrientation(unsigned i,Vec viewer)const{
        const Vec at=worldPoint(skull+sockets.at(i));
        const Vec local=rotate(questYaw(-heading),viewer-at);
        const double yaw=std::clamp(std::atan2(local.x,local.z),-.70,.70);
        const double pitch=std::clamp(std::atan2(local.y,std::hypot(local.x,local.z)),-.55,.55);
        return questLook(rotate(questYaw(heading),{std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)}));
    }
};
inline std::vector<TerrainVertex> questFaunaMesh(fractal_fauna::Species species,unsigned frame){
    Geometry art;const double phase=2.*Pi*(frame%fractal_fauna_art::GaitFrames)/fractal_fauna_art::GaitFrames;
    switch(species){
        case fractal_fauna::Species::Springtail:fractal_fauna_art::springtail(art,phase);break;
        case fractal_fauna::Species::TideMite:fractal_fauna_art::tideMite(art,phase);break;
        case fractal_fauna::Species::Mote:fractal_fauna_art::mote(art,phase);break;
    }
    return questMesh(art);
}
inline std::vector<TerrainVertex> questFaunaShadow(fractal_fauna::Species species,unsigned frame){
    Geometry art;fractal_fauna_art::contactShadow(art,species,2.*Pi*(frame%fractal_fauna_art::GaitFrames)/fractal_fauna_art::GaitFrames);
    std::vector<TerrainVertex> out;out.reserve(art.points.size()*6);
    // A compact radial mesh carries the desktop patch's real position and
    // opacity in vertex color for the lab GLES path (no desktop atlas UV).
    for(std::size_t i=0;i<art.points.size();i+=6){
        const auto& a=art.points[i];const auto& c=art.points[i+2];
        const float cx=(a.x+c.x)*.5f,cz=(a.z+c.z)*.5f,rx=(c.x-a.x)*.5f,rz=(c.z-a.z)*.5f;
        const auto sample=[&](double t,double radius,float alpha){return TerrainVertex{
            cx+rx*float(std::cos(t)*radius),0,cz+rz*float(std::sin(t)*radius),alpha,0,0};};
        for(int j=0;j<12;++j){
            const double b=2.*Pi*j/12.,n=2.*Pi*(j+1)/12.;
            const auto center=sample(0,0,a.r),p=sample(b,.5,a.r*.35f),q=sample(n,.5,a.r*.35f),
                r=sample(b,1,0),s=sample(n,1,0);
            out.insert(out.end(),{center,q,p,p,q,s,p,s,r});
        }
    }
    return out;
}
inline int updateQuestFauna(fractal_fauna::Colony& colony,const LabWorld& world,const FractalResidence& residence,Vec player,double dt){
    if(!residence.parentActive||residence.childActive||!residence.parent){colony.reset();return 0;}
    const auto clear=[&](Box b){
        for(double x:{b.lo.x,b.hi.x}) {
            for(double z:{b.lo.z,b.hi.z}) {
                auto h=world.height({x,0,z});
                if(h&&*h>b.lo.y+.0002)return false;
            }
        }
        return true;
    };
    return colony.update(&*residence.parent,residence.parentDeferred,residence.parentFound,dt,player,false,clear,[](Vec){return false;});
}
}
