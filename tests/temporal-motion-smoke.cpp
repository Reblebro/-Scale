#include "../src/temporal-motion.hpp"
#include <cassert>
#include <iostream>
int main(){
    temporal::Frame a{{{0,0,0},{0,0,1},{1,0,0},{0,1,0},1,.0000001},{1280,720},{1920,1080},1,2,3,1,false};
    auto b=a;b.frame++;
    auto p=temporal::motion(a,b,{0,0,10},{0,0,10});assert(p&&p->x==0&&p->y==0);
    p=temporal::motion(a,b,{0,0,10},{1,1,10});assert(p&&std::abs(p->x+36)<1e-8&&std::abs(p->y-36)<1e-8);
    b.camera.eye={1,0,0};p=temporal::motion(a,b,{0,0,10},{0,0,10});assert(p&&std::abs(p->x-36)<1e-8);
    b=a;b.frame++;b.scale=.25;assert(temporal::reset(a,b));
    b=a;b.frame++;b.realm++;assert(temporal::reset(a,b));
    b=a;b.frame++;b.world++;assert(temporal::reset(a,b));
    b=a;b.frame++;b.render.width=960;assert(temporal::reset(a,b));
    b=a;b.frame++;b.output.width=2560;assert(temporal::reset(a,b));
    b=a;b.frame+=2;assert(temporal::reset(a,b));
    b=a;b.frame++;b.cut=true;assert(temporal::reset(a,b));
    b=a;b.frame++;assert(!temporal::motion(a,b,{0,0,-1},{0,0,1}));
    // 1/65536-scale objects near the edge of the 4096m world: float world
    // coordinates would erase this displacement before camera subtraction.
    a.camera.eye={2000,40,-2000};a.scale=1./65536;b=a;b.frame++;
    const auto eye=a.camera.eye;double u=a.scale;
    p=temporal::motion(a,b,eye+Vec{0,0,10*u},eye+Vec{u,0,10*u});
    assert(p&&std::abs(p->x+36)<1e-8);
    std::cout<<"PASS: camera/object velocity, microscopic precision and temporal resets\n";
}
