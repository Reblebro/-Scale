#include "../src/render.hpp"
#include "../src/terrain-normals.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
static void check(bool b){if(!b)throw std::runtime_error("Horizon render invariant");}
static void reference(std::vector<Vertex>& points){
    struct NormalSum {Vec sum;};
    std::unordered_map<Cell,NormalSum,CellHash> normals;
    const auto key=[](const Vertex& v){
        return Cell{int(std::lround(v.x*1048576.0)),int(std::lround(v.y*1048576.0)),
                    int(std::lround(v.z*1048576.0))};
    };
    for(std::size_t i=0;i<points.size();i+=3){
        const auto& a=points[i];const auto& b=points[i+1];const auto& c=points[i+2];
        const Vec face=cross(Vec{b.x-a.x,b.y-a.y,b.z-a.z},Vec{c.x-a.x,c.y-a.y,c.z-a.z});
        for(int j=0;j<3;j++)normals[key(points[i+j])].sum+=face;
    }
    for(auto& v:points){
        const Vec face{v.nx,v.ny,v.nz};
        const Vec average=unit(normals[key(v)].sum);
        if(dot(average,face)<=0)continue;
        const auto normal=unit(average*0.86+face*0.14);
        v.nx=normal.x;v.ny=normal.y;v.nz=normal.z;
    }
}
int main(){
    using namespace viewvisibility;
    check(cutRelation({{2,2,2},.25,true},{0,0,0},{1,1,1},.01)==CutRelation::Outside);
    check(cutRelation({{.5,.5,.5},.25,true},{0,0,0},{1,1,1},.01)==CutRelation::Inside);
    check(cutRelation({{1.1,.5,.5},.09,true},{0,0,0},{1,1,1},.02)==CutRelation::Intersecting);
    check(cutRelation({{.5,.5,.5},.49,true},{0,0,0},{1,1,1},.02)==CutRelation::Intersecting);
    check(cutRelation({{},0,false},{0,0,0},{1,1,1},0)==CutRelation::Intersecting);
    std::vector<Vertex> original;
    const auto point=[](int x,int z){return Vertex{float(x)/16,float((x*z)%23)/128,float(z)/16,0,1,0,0,0,3,1,1,1};};
    for(int z=0;z<256;++z)for(int x=0;x<256;++x){
        auto a=point(x,z),b=point(x+1,z),c=point(x+1,z+1),d=point(x,z+1);
        original.insert(original.end(),{a,d,c,a,c,b});
    }
    using clock=std::chrono::steady_clock;
    auto a=original,b=original;
    const auto start=clock::now();reference(a);const auto mid=clock::now();
    horizon::smoothTerrainNormals(b);const auto end=clock::now();
    check(a.size()==b.size() && std::memcmp(a.data(),b.data(),a.size()*sizeof(Vertex))==0);
    const auto ms=[](auto d){return std::chrono::duration<double,std::milli>(d).count();};
    std::cout<<"PASS byte-identical terrain normals and conservative cut classification vertices="<<a.size()
             <<" reference_ms="<<ms(mid-start)<<" optimized_ms="<<ms(end-mid)<<"\n";
}
