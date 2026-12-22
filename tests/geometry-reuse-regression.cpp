// Linux: c++ -std=c++20 -O1 -Isrc tests/geometry-reuse-regression.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/geo-check
// /tmp/geo-check
#include "render.hpp"
#include "world.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
void check(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
void referenceTube(Geometry& g,Vec from,Vec to,double radius,int material,Color shade,int sides){
    const Vec dir=unit(to-from);
    if(length(dir)<0.5)return;
    const Vec x=unit(cross(dir,std::abs(dir.y)<0.85?Vec{0,1,0}:Vec{1,0,0}));
    const Vec y=cross(dir,x);
    for(int i=0;i<sides;i++){
        const double a=2*Pi*i/sides,b=2*Pi*(i+1)/sides;
        const Vec p=(x*std::cos(a)+y*std::sin(a))*radius,q=(x*std::cos(b)+y*std::sin(b))*radius;
        g.quad(from+p,from+q,to+q,to+p,material,shade,float(0.8/radius));
        g.triangle(from,from+q,from+p,material,shade,float(0.8/radius));
        g.triangle(to,to+p,to+q,material,shade,float(0.8/radius));
    }
}
void referenceStone(Geometry& g,Vec pos,double radius,int material,Color shade,int rings,int sides){
    for(int y=0;y<rings;++y)for(int x=0;x<sides;++x){
        auto p=[&](int a,int b){
            double lat=Pi*a/rings,lon=2*Pi*b/sides;
            return pos+Vec{std::sin(lat)*std::cos(lon),std::cos(lat),std::sin(lat)*std::sin(lon)}*radius;
        };
        g.quad(p(y,x),p(y+1,x),p(y+1,x+1),p(y,x+1),material,shade,float(0.7/radius));
    }
}
void parity(const Geometry& baseline,const Geometry& current){
    check(!baseline.points.empty()&&baseline.points.size()==current.points.size(),"triangle count changed");
    static_assert(sizeof(Vertex)==12*sizeof(float));
    check(std::memcmp(baseline.points.data(),current.points.data(),baseline.points.size()*sizeof(Vertex))==0,
          "geometry vertex coordinates, normals, UV or tint changed");
}
int main(){
    const Color shade{.43f,.54f,.89f};
    Geometry reference,current;
    for(int sides:{3,5,16,32,33,45,96})for(int rings:{2,3,5,12}){
        for(Vec pos:{Vec{},Vec{.001,-3,7},Vec{33000,-4,998}}){
            reference.points.clear();current.points.clear();
            referenceStone(reference,pos,.035,Quartz,shade,rings,sides);
            current.stone(pos,.035,Quartz,shade,rings,sides);parity(reference,current);
            reference.points.clear();current.points.clear();
            referenceTube(reference,pos,pos+Vec{.03,.51,-.05},.018,Timber,shade,sides);
            current.tube(pos,pos+Vec{.03,.51,-.05},.018,Timber,shade,sides);parity(reference,current);
        }
    }
    volatile std::size_t total=0;
    auto benchmark=[&](bool old,bool stone){
        const auto t=std::chrono::steady_clock::now();
        for(int j=0;j<7000;++j){
            current.points.clear();
            const Vec pos{double(j%47)*.153,.06,.013};
            if(stone){
                if(old)referenceStone(current,pos,.018,Quartz,shade,3,5);
                else current.stone(pos,.018,Quartz,shade,3,5);
            }else{
                const Vec end=pos+Vec{.03,.51,-.05};
                if(old)referenceTube(current,pos,end,.018,Timber,shade,8);
                else current.tube(pos,end,.018,Timber,shade,8);
            }
            total=total+current.points.size();
        }
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    };
    for(bool stone:{true,false}){
        double bestOld=1e9,bestNew=1e9;
        for(int sample=0;sample<5;++sample){
            bestOld=std::min(bestOld,benchmark(true,stone));
            bestNew=std::min(bestNew,benchmark(false,stone));
        }
        std::cout<<(stone?"stone":"tube")<<" same-point construction, best of five old/new ms: "<<bestOld<<"/"<<bestNew<<"\n";
    }
    check(total>0,"benchmark did not generate vertices");
    std::cout<<"PASS: 168 byte-identical tube and stone meshes across multiple scales and tessellations\n";
}
