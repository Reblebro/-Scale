#include "../src/leviathan-water-residency.hpp"
#ifndef DIPPER_STANDALONE_FIXTURE
#include "../src/leviathan-physics.hpp"
using Water=leviathan::LocalWater;
#else
// Host-only fixture for environments without a repository checkout.
struct Vec {
    double x{},y{},z{};
    double& operator[](int a){return a==0?x:a==1?y:z;}
    Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec operator*(double s)const{return {x*s,y*s,z*s};}
    Vec& operator+=(Vec b){return *this=*this+b;}
    bool operator==(const Vec&)const=default;
};
struct Water {
    static constexpr int Side=12,Count=Side*Side*Side;
    double cellSize=2.,cellMass=8200.;
    Vec origin{-12,-24,-12};
    std::array<Vec,Count> velocity{};
    static int index(int x,int y,int z){return (z*Side+y)*Side+x;}
};
#endif
#include <cassert>
#include <iostream>
#include <limits>
#include <stdexcept>
using V=decltype(Water{}.origin);
constexpr int S=Water::Side;
using leviathan::shiftWaterPatch;
static V field(V p){return {p.x*.125,p.y*.25,p.z*.5};}
static void seed(Water& w){
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x)
        w.velocity[Water::index(x,y,z)]=field(w.origin+V{(x+.5)*w.cellSize,(y+.5)*w.cellSize,(z+.5)*w.cellSize});
}
static V momentum(const Water& w){V p{};for(V v:w.velocity)p+=v*w.cellMass;return p;}
static double energy(const Water& w){double e=0;for(V v:w.velocity)e+=.5*w.cellMass*(v.x*v.x+v.y*v.y+v.z*v.z);return e;}
static bool near(double a,double b){return std::abs(a-b)<1e-7;}
static void verify(std::array<int,3> shift){
    Water w;seed(w);const auto old=w;const V p0=momentum(w);const double e0=energy(w);
    int calls=0;
    const auto r=shiftWaterPatch(w,shift,[&](V p){++calls;return field(p);});
    assert(r.accepted);
    std::size_t keep=1;for(int d:shift)keep*=S-std::abs(d);
    assert(r.retained==keep&&r.entered==Water::Count-keep&&r.exited==r.entered);
    assert(std::size_t(calls)==r.entered&&r.massIn==r.massOut);
    Water expected=w;seed(expected);assert(w.velocity==expected.velocity);
    const V p1=momentum(w),balance=p0+r.momentumIn+r.momentumOut*(-1.);
    assert(near(p1.x,balance.x)&&near(p1.y,balance.y)&&near(p1.z,balance.z));
    assert(near(energy(w),e0+r.energyIn-r.energyOut));
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
        int ox=x+shift[0],oy=y+shift[1],oz=z+shift[2];
        if(ox>=0&&ox<S&&oy>=0&&oy<S&&oz>=0&&oz<S)
            assert(w.velocity[Water::index(x,y,z)]==old.velocity[Water::index(ox,oy,oz)]);
    }
    auto back=shiftWaterPatch(w,{-shift[0],-shift[1],-shift[2]},field);
    assert(back.accepted&&w.origin==old.origin&&w.velocity==old.velocity);
}
int main(){
    for(auto shift:std::array<std::array<int,3>,7>{{{0,0,0},{1,0,0},{-1,0,0},{0,2,-3},{-2,3,1},{11,-11,11},{0,0,-1}}})verify(shift);
    Water w;seed(w);auto old=w;
    assert(!shiftWaterPatch(w,{S,0,0},field).accepted);
    assert(!shiftWaterPatch(w,{std::numeric_limits<int>::min(),0,0},field).accepted);
    int calls=0;
    assert(!shiftWaterPatch(w,{1,0,0},[&](V p){if(++calls==3)p.x=std::numeric_limits<double>::infinity();return p;}).accepted);
    assert(calls==3&&w.origin==old.origin&&w.velocity==old.velocity);
    try{shiftWaterPatch(w,{1,0,0},[](V)->V{throw std::runtime_error("boundary unavailable");});assert(false);}catch(const std::runtime_error&){}
    assert(w.origin==old.origin&&w.velocity==old.velocity);
    w.origin.x=1e30;assert(!shiftWaterPatch(w,{1,0,0},field).accepted);
    w=old;w.velocity[0].x=std::numeric_limits<double>::quiet_NaN();
    assert(!shiftWaterPatch(w,{1,0,0},field).accepted);
    // A genuine local disturbance must follow its world location, not the patch index.
    w=old;const V disturbance{37,-8,19};w.velocity[Water::index(5,6,7)]=disturbance;
    assert(shiftWaterPatch(w,{2,-1,3},field).accepted);
    assert(w.velocity[Water::index(3,7,4)]==disturbance);
    const auto shiftedOrigin=w.origin;
    for(int i=0;i<100;++i){assert(shiftWaterPatch(w,{1,0,0},field).accepted);assert(shiftWaterPatch(w,{-1,0,0},field).accepted);}
    assert(w.origin==shiftedOrigin&&w.velocity[Water::index(3,7,4)]==disturbance);
    std::cout<<"PASS seven shifts and reversals, exact overlap, boundary mass/momentum/energy, invalid/exception rollback, disturbance retention and 200 repeated shifts\n";
}
