#include "dx-colored-bounce.hpp"
#include <cassert>
#include <iostream>
#include <random>
int main(){
    dxreplay::Archive a; a.detail=3;a.field.emplace();
    auto& f=*a.field;f.flags[2]=2;
    f.lamps[0]={0,0,30,-1};f.tints[0]={1,.6f,.2f,0};
    f.lamps[1]={-100,0,12,1};f.tints[1]={.1f,.4f,1,0};
    a.localLights[0]={0,0,.0251f,.001f};
    const auto g=dxlight::build(a,1920,1080);
    assert(g.limits[3]==1.f&&g.sources[0][3]>6.4f&&g.sources[10][3]<.01f);
    unsigned first=0,behind=0,nearEye=0;
    for(unsigned y=0;y<dxlight::Rows;y++)for(unsigned x=0;x<dxlight::Columns;x++){
        auto m=dxlight::mask(g,x,y);first+=(m&1)!=0;behind+=(m&2)!=0;nearEye+=(m&(1u<<10))!=0;
    }
    assert(first>0&&first<144&&behind==0&&nearEye==144);
    // Random points inside conservative bounding spheres at three scales,
    // including camera near-plane intersections and arbitrary camera basis.
    std::mt19937 rng(1123);std::uniform_real_distribution<double> u(-1,1);
    unsigned checked=0;
    for(double scale:{1.,.015625,.0009765625}){
        View v;v.near=.025*scale;v.far=160*scale;
        for(int t=0;t<300;++t){
            Vec c{u(rng)*25*scale,u(rng)*15*scale,(u(rng)*10+12)*scale};
            const double r=(.1+std::abs(u(rng))*3)*scale;
            dxlight::Grid single;dxlight::admit(single,v,1920,1080,0,c,r,{1,.5f,0},1);
            for(int j=0;j<80;++j){
                Vec q{u(rng),u(rng),u(rng)};if(length(q)>1)continue;
                const Vec p=c+q*r;if(p.z<=v.near)continue;
                const double x=.5+.5*p.x*v.fov/(p.z*(1920./1080.)),y=.5-.5*p.y*v.fov/p.z;
                if(x<0||x>1||y<0||y>1)continue;
                assert(dxlight::mask(single,unsigned(x*16),unsigned(y*9))&1u);++checked;
            }
        }
    }
    assert(checked>1000);
    dxreplay::Archive emissive;a.field.reset();emissive.detail=3;
    emissive.draws.resize(1);emissive.draws[0].emissive=.8f;
    dxscene::Packet p;p.firstIndex=0;p.indexCount=3;emissive.scene.packets.push_back(p);
    for(auto pos:{Vec{0,0,4},Vec{.4,0,4},Vec{0,.4,4}})
        emissive.scene.mesh.vertices.push_back({{float(pos.x),float(pos.y),float(pos.z)},{0,1,0},{0,0},float(Lamp),{.28f,.92f,.83f}});
    emissive.scene.mesh.indices={0,1,2};
    const auto reef=dxlight::build(emissive,1280,720);
    assert(reef.sources[15][3]>0&&reef.colors[15][1]>.9f&&reef.colors[15][3]>.3f);
    emissive.detail=1;const auto low=dxlight::build(emissive,1280,720);
    assert(low.limits[3]==0&&low.sources[15][3]==0&&dxlight::mask(low,8,4)==0);
    std::cout<<"PASS DX12 colored bounce: 144 conservative tile lists, "<<checked
             <<" visible sphere samples incl both micro scales, actual emissive Lamp probe and Low exclusion\n";
}
