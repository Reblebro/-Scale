#pragma once
#include "vr-world.hpp"

namespace scalevr {
struct Arena {
    enum class Shot{miss,blocked,wrongSize,hit,cleared};
    struct Beam {Vec start,end;Shot result;double age;};
    double time=0, nextStrike=6, respawnAt=0;
    int seals=4, integrity=3;
    unsigned wave=1;
    std::optional<Vec> danger;
    std::optional<Beam> beam;
    bool lowSeal()const{return seals>2;}
    bool active()const{return integrity>0&&seals>0;}
    Vec walker()const{
        const double x=3.8*std::sin(time*.63);
        return {x,0,-10.+1.1*std::sin(time*.37)};
    }
    Vec core(Vec base)const{
        return base+Vec{0,lowSeal()?.49:5.15,1.15};
    }
    bool room(Vec p,double size)const{
        const auto w=walker();
        if(!active())return true;
        const double dx=std::abs(p.x-w.x),dz=std::abs(p.z-w.z);
        if(size>.5)return dx>1.8+.16*size||dz>1.2+.16*size;
        return dz>.85||std::abs(dx-1.15)>.39;
    }
    void step(double dt,Vec player){
        if(!std::isfinite(dt)||dt<=0||!finite(player))return;
        time+=std::min(.04,dt);
        if(beam&&time-beam->age>.10)beam.reset();
        if(!integrity)return;
        if(!seals){
            if(time>=respawnAt){seals=4;if(wave!=~0u)++wave;nextStrike=time+5.;}
            return;
        }
        if(time>=nextStrike-1.25&&!danger)danger=player;
        if(time>=nextStrike){
            if(danger&&std::hypot(player.x-danger->x,player.z-danger->z)<1.55)--integrity;
            danger.reset();nextStrike=time+4.6;
        }
    }
    Shot shoot(Vec from,Vec direction,double size,Vec base,double cover){
        if(!active()||!finite(from)||!finite(direction)||!finite(base)||!std::isfinite(size)||!std::isfinite(cover))return Shot::miss;
        const Vec d=unit(direction);if(length(d)<.5)return Shot::miss;
        constexpr double reach=35.;
        const Vec target=core(base),delta=target-from;
        const double along=dot(delta,d),radius=lowSeal()?.43:.64;
        const double sq=dot(delta,delta)-along*along;
        const double enter=along-std::sqrt(std::max(0.,radius*radius-sq));
        auto result=Shot::miss;
        double distance=std::clamp(cover,0.,reach);
        if(along>0&&sq<=radius*radius&&enter<=reach){
            if(enter>=distance){result=Shot::blocked;}
            else{
                distance=std::max(0.,enter);
                if(lowSeal()?size>.5:size<2.)result=Shot::wrongSize;
                else if(--seals==0){
                    result=Shot::cleared;danger.reset();respawnAt=time+1.8;
                }else result=Shot::hit;
            }
        }
        beam=Beam{from,from+d*distance,result,time};
        return result;
    }
};

inline void arenaQuad(std::vector<TerrainVertex>& out,Vec a,Vec b,Vec c,Vec d,Vec rgb){
    for(auto p:{a,b,c,a,c,d})out.push_back({float(p.x),float(p.y),float(p.z),float(rgb.x),float(rgb.y),float(rgb.z)});
}
inline void arenaBox(std::vector<TerrainVertex>& out,Vec p,Vec size,Vec color){
    auto l=p-size*.5,h=p+size*.5;
    const Vec a{l.x,l.y,l.z},b{h.x,l.y,l.z},c{h.x,l.y,h.z},d{l.x,l.y,h.z};
    const Vec e{l.x,h.y,l.z},f{h.x,h.y,l.z},g{h.x,h.y,h.z},i{l.x,h.y,h.z};
    arenaQuad(out,a,b,c,d,color*.34);arenaQuad(out,e,i,g,f,color);
    arenaQuad(out,a,e,f,b,color*.58);arenaQuad(out,d,c,g,i,color*.86);
    arenaQuad(out,a,d,i,e,color*.56);arenaQuad(out,b,f,g,c,color*.73);
}
inline void arenaRing(std::vector<TerrainVertex>& out,Vec center,double radius,double thickness,Vec light,const LabWorld* ground=nullptr){
    constexpr int segments=48;
    for(int k=0;k<segments;++k){
        auto pt=[&](int n,double r){
            const double a=n*2*Pi/segments;
            Vec p=center+Vec{r*std::cos(a),0,r*std::sin(a)};
            if(ground)p.y=ground->height(p).value_or(center.y)+.09;
            return p;
        };
        arenaQuad(out,pt(k,radius),pt(k+1,radius),pt(k+1,radius-thickness),pt(k,radius-thickness),light);
    }
}
inline void arenaScenery(std::vector<TerrainVertex>& mesh){
    const Vec dusk{.18,.12,.30},rim{.84,.35,.24};
    // Beyond the playable boundary: a ruined aqueduct and distant crown.
    for(int i=-3;i<=3;++i){
        const double x=i*9.,h=8.+std::abs(i)*2.;
        arenaBox(mesh,{x,h*.5-3,-39},{2.4,h,3.2},dusk);
        arenaBox(mesh,{x,h-3,-39},{3.5,.7,4.4},rim*.7);
        if(i<3)arenaBox(mesh,{x+4.5,4.1,-39},{9.,1.4,2.8},dusk*.87);
    }
    for(int sign:{-1,1})for(int j=0;j<4;++j){
        const double x=sign*(36.+j*4),z=-17.-j*10,h=13.+j*4;
        arenaBox(mesh,{x,h*.5-3,z},{3.+j,h,4.+j},dusk*.8);
        arenaBox(mesh,{x,h-3,z},{1.5,1.1,2},rim*.76);
    }
    const Vec moon{17,21,-70},color{.89,.37,.31};
    for(int j=0;j<48;++j){
        auto v=[&](int n){double a=n*2*Pi/48.;return moon+Vec{8*std::cos(a),8*std::sin(a),0};};
        arenaQuad(mesh,moon,v(j),v(j+1),moon,color);
    }
}
inline void arenaLive(std::vector<TerrainVertex>& mesh,const Arena& a,Vec w,double scale, std::optional<Pose> hand,const LabWorld& world){
    mesh.clear();
    const Vec hull{.32,.24,.36},trim{.71,.46,.29};
    if(a.seals){
        double sway=.18*std::sin(a.time*2.1);
        for(int side:{-1,1}){
            const double lift=.27*std::max(0.,side*std::sin(a.time*3.2));
            arenaBox(mesh,w+Vec{side*1.15,.20+lift,.27+side*sway},{.83,.42,1.5},hull);
            arenaBox(mesh,w+Vec{side*1.15,1.04+lift,side*sway},{.47,1.5,.58},trim*.74);
            arenaBox(mesh,w+Vec{side*1.22,2.35,0},{.78,1.9,.84},hull);
            arenaBox(mesh,w+Vec{side*2.03,3.88,-.10},{.78,1.83,1.31},hull*.83);
            arenaBox(mesh,w+Vec{side*1.28,4.26,.15},{1.1,.55,1.82},trim);
        }
        arenaBox(mesh,w+Vec{0,3.49,0},{3.25,1.34,1.78},hull);
        arenaBox(mesh,w+Vec{0,4.53,-.05},{1.75,1.15,1.37},hull*.82);
        arenaBox(mesh,w+Vec{0,5.52,-.14},{1.24,.84,1.06},hull);
        const bool ready=a.lowSeal()?scale<=.5:scale>=2.;
        const Vec tint=a.lowSeal()?Vec{.14,.94,1.}:Vec{1.,.56,.12};
        double glow=ready?(.85+.15*std::sin(5*a.time)):.33;
        arenaBox(mesh,a.core(w),a.lowSeal()?Vec{.61,.38,.30}:Vec{.97,.54,.45},tint*glow);
        for(int j=0;j<4;++j)arenaBox(mesh,w+Vec{-.53+j*.35,6.0,.23},{.20,.16,.13},j<a.seals?tint:tint*.18);
    }else{
        arenaRing(mesh,w+Vec{0,.12,0},1.2+.7*std::sin(3*a.time),.12,{1.,.52,.2});
    }
    if(a.danger){
        const double heat=std::clamp(1.-(a.nextStrike-a.time)/1.25,0.,1.);
        arenaRing(mesh,*a.danger,1.55,.12,{.78+.22*heat,.26-.12*heat,.08},&world);
        arenaBox(mesh,w+Vec{0,5.97,-.07},{.21,.64,.22},{.93,.22,.10});
    }
    if(hand){
        auto pos=[&](Vec local){return hand->position+rotate(hand->orientation,local)*scale;};
        for(int j=0;j<a.integrity;++j)arenaBox(mesh,pos({-.06+j*.06,.06,-.15}),{.033*scale,.033*scale,.033*scale},{.23,.85,.62});
    }
    if(a.beam){
        const auto& b=*a.beam;
        Vec dir=unit(b.end-b.start);Vec side=unit(cross(dir,{0,1,0}));if(length(side)<.5)side={1,0,0};
        Vec up=unit(cross(dir,side));if(length(up)<.5)up={0,1,0};
        const double fade=std::clamp((.10-(a.time-b.age))*10.,0.,1.);
        side=side*(.045*scale*fade);up=up*(.045*scale*fade);
        Vec color=(b.result==Arena::Shot::hit||b.result==Arena::Shot::cleared)?Vec{.38,1.,.67}:Vec{.45,.64,1.};
        for(Vec v:{side,up})arenaQuad(mesh,b.start-v,b.end-v,b.end+v,b.start+v,color*fade);
    }
}
}
