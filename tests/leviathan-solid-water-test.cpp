#include "../src/leviathan-solid-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
constexpr int Side=LocalWater::Side;
static bool inside(int id){
    const int x=id%Side,y=id/Side%Side,z=id/(Side*Side);
    return x>=4&&x<8&&y>=4&&y<8&&z>=4&&z<8;
}
static double confirm(const LocalWater& w,Vec body,bool lateral){
    double peak=0.;
    for(int i=0;i<LocalWater::Count;++i)for(int axis=0;axis<3;++axis){
        const int j=WaterFlow::neighbor(i,axis,1);
        if(inside(i)!=inside(j))assert(w.velocity[i][axis]==body[axis]);
        if(!inside(i)&&!inside(j)&&(!lateral||axis!=0))peak=std::max(peak,std::abs(w.velocity[i][axis]));
    }
    return peak;
}
int main(){
    SolidWater wall;
    assert(!wall.setBox({0,0,0},{Side,Side,Side},{}));
    assert(!wall.setBox({-1,4,4},{8,8,8},{}));
    assert(wall.setBox({4,4,4},{8,8,8},{}));
    LocalWater water;
    water.velocity.fill({1.,0.,0.});
    const auto original=water.velocity;
    assert(!wall.project(water,1).accepted&&water.velocity==original);
    const auto locked=wall.project(water);
    assert(locked.accepted&&locked.wallError==0&&locked.before>1e-3&&locked.after<3e-8);
    const double sideways=confirm(water,{},true);
    assert(sideways>.001); // cross-current diverts around the obstacle.
    assert(water.velocity[LocalWater::index(5,5,5)]==Vec{});

    const Vec moving{.75,0.,0.};
    assert(wall.setBox({4,4,4},{8,8,8},moving));
    LocalWater still;
    const auto movingWall=wall.project(still);
    assert(movingWall.accepted&&movingWall.wallError==0&&movingWall.after<3e-8);
    const double displaced=confirm(still,moving,false);
    assert(displaced>.001); // wall starts water moving without center drag.
    LocalWater matched;
    matched.velocity.fill(moving);
    const auto coMotion=wall.project(matched);
    assert(coMotion.accepted&&coMotion.before==0.&&coMotion.after==0.);
    std::cout<<"PASS stationary wall, moving wall, lateral diversion, zero boundary leak, and rejected-step rollback\n";
    std::cout<<"passive current lateral peak "<<sideways<<" m/s; moving wall ambient peak "<<displaced<<" m/s (prescribed fixture)\n";
}
