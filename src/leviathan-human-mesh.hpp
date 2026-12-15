#pragma once
#include "leviathan-swimmer.hpp"
#include <cstdint>

namespace leviathan {
// Rigged geometry reference, deliberately NOT a facial likeness. The render
// mesh and physics skeleton have different resolutions. Rigid part weights
// are a prototype; production skin weights and a seamless surface come later.
struct HumanVertex {Vec position,normal;std::uint16_t bone;};
struct HumanMesh {
    std::vector<HumanVertex> vertices;
    std::vector<std::uint32_t> indices;
};
inline void ellipsoid(HumanMesh& mesh,Vec center,Vec axis,Vec radius,std::uint16_t bone){
    constexpr int Rings=16,Sectors=24;
    Vec y=unit(axis),x=unit(cross({0,0,1},y));if(length(x)<.5)x={1,0,0};
    Vec z=unit(cross(x,y));
    auto vertex=[&](double a,double b){
        Vec u{std::sin(a)*std::cos(b),std::cos(a),std::sin(a)*std::sin(b)};
        Vec p=center+x*(radius.x*u.x)+y*(radius.y*u.y)+z*(radius.z*u.z);
        Vec n=unit(x*(u.x/radius.x)+y*(u.y/radius.y)+z*(u.z/radius.z));
        mesh.vertices.push_back({p,n,bone});
    };
    auto start=std::uint32_t(mesh.vertices.size());vertex(0,0);
    for(int r=1;r<Rings;++r)for(int s=0;s<Sectors;++s)vertex(Pi*r/Rings,2*Pi*s/Sectors);
    auto bottom=std::uint32_t(mesh.vertices.size());vertex(Pi,0);
    auto tri=[&](std::uint32_t a,std::uint32_t b,std::uint32_t c){
        auto& v=mesh.vertices;
        if(dot(cross(v[b].position-v[a].position,v[c].position-v[a].position),v[a].normal+v[b].normal+v[c].normal)<0)std::swap(b,c);
        mesh.indices.insert(mesh.indices.end(),{a,b,c});
    };
    for(int s=0;s<Sectors;++s){
        int next=(s+1)%Sectors;tri(start,start+1+s,start+1+next);
        for(int r=0;r<Rings-2;++r){
            auto a=start+1+r*Sectors+s,b=start+1+r*Sectors+next;
            tri(a,a+Sectors,b);tri(b,a+Sectors,b+Sectors);
        }
        tri(bottom,start+1+(Rings-2)*Sectors+next,start+1+(Rings-2)*Sectors+s);
    }
}
inline HumanMesh johnProxy(const HumanDimensions& h={}){
    HumanMesh mesh;
    ellipsoid(mesh,{0,.19,0},{0,1,0},{.225,.29,.13},0);
    ellipsoid(mesh,{0,-.05,0},{0,1,0},{.17,.15,.12},1);
    ellipsoid(mesh,{0,.51,0},{0,1,0},{.065,.09,.065},2);
    ellipsoid(mesh,{0,.65,0},{0,1,0},{.10,.13,.105},3);
    for(size_t i=0;i<4;++i){
        auto l=limb(h,i,{});bool arm=i<2;auto bone=std::uint16_t(4+i*3);
        auto a=l.joint-l.root,b=l.end-l.joint;
        ellipsoid(mesh,(l.root+l.joint)*.5,a,{arm?.057:.087,length(a)*.55,arm?.055:.083},bone);
        ellipsoid(mesh,(l.joint+l.end)*.5,b,{arm?.043:.059,length(b)*.55,arm?.040:.057},bone+1);
        ellipsoid(mesh,l.end+Vec{0,arm?-.07:0,arm?0:-.065},{0,1,0},{arm?.045:.061,arm?.09:.055,arm?.026:.125},bone+2);
    }
    return mesh;
}
}
