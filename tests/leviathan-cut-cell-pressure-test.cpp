#include "../src/leviathan-cut-cell-pressure.hpp"
#include <cassert>
#include <cstdint>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace leviathan;

struct Geometry {
    static constexpr int N=LocalWater::Count;
    using Component=std::array<double,N>;
    std::array<Component,3> dualVolume{},dualMass{},apertureArea{};
    std::array<std::array<bool,N>,3> lateralBoundary{};
    std::array<double,N> cellVolume{};
    Vec fieldOrigin{};
    double cellSize=1.,density=1.;
    bool valid=true,staleAfterFirstMatch=false;
    mutable int matchCalls{};
    bool matchesField(const LocalWater& w)const{
        return valid&&w.validMetadata()&&w.origin==fieldOrigin&&
            w.cellSize==cellSize&&w.density==density;
    }
    template<class World,class Footprint>
    bool matches(const World&,const Footprint&,const LocalWater& w,Vec offset)const{
        ++matchCalls;
        return matchesField(w)&&offset==Vec{}&&(!staleAfterFirstMatch||matchCalls==1);
    }
    bool faceOpen(int axis,int i)const{
        return valid&&axis>=0&&axis<3&&i>=0&&i<N&&
            dualMass[axis][i]>0.&&apertureArea[axis][i]>0.&&
            !lateralBoundary[axis][i];
    }
    void open(int axis,int i,double area,double dual){
        apertureArea[axis][i]=area;dualVolume[axis][i]=dual;dualMass[axis][i]=density*dual;
    }
};
static int cell(int x,int y=4,int z=4){return LocalWater::index(x,y,z);}
static void near(double a,double b,double eps,const char* why){
    if(std::abs(a-b)>eps)throw std::runtime_error(why);
}
static void analyticUnequalPair(){
    LocalWater water(1.,{},1.);Geometry g;
    const int a=cell(4),b=cell(5);
    g.cellVolume[a]=.5;g.cellVolume[b]=1.;g.open(0,a,.25,.3);
    water.velocity[a].x=2.;
    const auto r=CutCellPressure{}.project(water,g,128,1e-12);
    assert(r.accepted&&r.activeFaces==1&&r.components==1&&r.iterations>0);
    near(water.velocity[a].x,0.,1e-12,"unequal-volume pair did not project");
    near(r.energyBefore,.6,1e-12,"wrong variable-mass energy");
    near(r.energyAfter,0.,1e-12,"projection retained pair energy");
    near(r.divergenceAfter,0.,1e-12,"pair divergence remains");
    near(r.boundaryReaction.x,.6,1e-12,"boundary reaction was not measured");
    std::cout<<"PASS unequal-volume analytic pair\n";
}
static void manufacturedChain(){
    LocalWater water(1.,{},1.);Geometry g;
    const int a=cell(3),b=cell(4),c=cell(5);
    g.cellVolume[a]=.2;g.cellVolume[b]=.5;g.cellVolume[c]=1.;
    g.open(0,a,.1,.15);g.open(0,b,.25,.75);
    const double p0=0.,p1=.4,p2=-.2;
    water.velocity[a].x=.1/.15*(p0-p1);
    water.velocity[b].x=.25/.75*(p1-p2);
    const auto r=CutCellPressure{}.project(water,g,128,1e-11);
    assert(r.accepted&&r.activeFaces==2&&r.components==1);
    near(water.velocity[a].x,0.,1e-10,"first manufactured gradient remained");
    near(water.velocity[b].x,0.,1e-10,"second manufactured gradient remained");
    assert(r.divergenceAfter<1e-10&&r.energyAfter<=r.energyBefore+1e-12);
    std::cout<<"PASS variable-area, variable-dual-mass manufactured chain\n";
}
static void disconnectedComponents(){
    LocalWater water(1.,{},1.);Geometry g;
    const int a=cell(2),b=cell(3),c=cell(7,7),d=LocalWater::index(7,8,4);
    g.cellVolume[a]=.4;g.cellVolume[b]=.8;g.cellVolume[c]=.3;g.cellVolume[d]=.9;
    g.open(0,a,.2,.6);g.open(1,c,.15,.4);
    water.velocity[a].x=1.25;water.velocity[c].y=-.75;
    const auto r=CutCellPressure{}.project(water,g,128,1e-11);
    assert(r.accepted&&r.activeFaces==2&&r.components==2);
    near(water.velocity[a].x,0.,1e-10,"first component not projected");
    near(water.velocity[c].y,0.,1e-10,"second component not projected");
    std::cout<<"PASS disconnected pressure gauges\n";
}
static void smallCellSweep(){
    for(double fraction:{1.,.1,.01,.001}){
        LocalWater water(1.,{},1000.);Geometry g;g.density=1000.;
        const int a=cell(4),b=cell(5);
        g.cellVolume[a]=fraction;g.cellVolume[b]=1.;
        const double area=.5,dual=.5*(fraction+1.);
        g.open(0,a,area,dual);water.velocity[a].x=.3;
        const auto r=CutCellPressure{}.project(water,g,128,1e-10);
        assert(r.accepted&&r.divergenceAfter<1e-10);
        near(water.velocity[a].x,0.,1e-9,"small cut-cell pressure projection failed");
        assert(r.energyAfter<=r.energyBefore+1e-10);
    }
    std::cout<<"PASS 100%, 10%, 1%, 0.1% cell-volume sweep\n";
}

static std::uint32_t nextRandom(std::uint32_t& state){
    state^=state<<13;state^=state>>17;state^=state<<5;return state;
}
static double unitRandom(std::uint32_t& state){return double(nextRandom(state))/double(UINT32_MAX);}
static void irregularThreeDimensionalDomain(){
    LocalWater water(.3,{},1025.);Geometry g;g.cellSize=.3;g.density=1025.;
    constexpr double h2=.09,h3=.027;
    std::uint32_t state=0x51a7c0deu;
    for(int z=3;z<=7;++z)for(int y=3;y<=7;++y)for(int x=3;x<=7;++x){
        const int i=LocalWater::index(x,y,z);
        g.cellVolume[i]=(.08+.92*unitRandom(state))*h3;
    }
    int expectedFaces=0;
    for(int z=3;z<=7;++z)for(int y=3;y<=7;++y)for(int x=3;x<=7;++x){
        const int i=LocalWater::index(x,y,z);
        for(int axis=0;axis<3;++axis){
            int q[3]={x,y,z};if(q[axis]>=7)continue;++q[axis];
            const int j=LocalWater::index(q[0],q[1],q[2]);
            if(g.cellVolume[i]<=0.||g.cellVolume[j]<=0.)continue;
            const double area=(.05+.95*unitRandom(state))*h2;
            const double dual=(.05+.95*unitRandom(state))*h3;
            g.open(axis,i,area,dual);water.velocity[i][axis]=unitRandom(state)-.5;
            ++expectedFaces;
        }
    }
    const auto r=CutCellPressure{}.project(water,g,2048,2e-9);
    assert(r.accepted&&r.activeFaces==expectedFaces&&r.components==1);
    assert(r.divergenceAfter<8e-9&&r.energyAfter<=r.energyBefore+1e-9);
    std::cout<<"PASS irregular 3D variable-volume/aperture/mass domain faces="<<r.activeFaces
             <<" iterations="<<r.iterations<<" max_div="<<r.divergenceAfter<<"\n";
}

static void failClosedAndAtomic(){
    LocalWater water(1.,{},1.);Geometry g;
    const int a=cell(4),b=cell(5);
    g.cellVolume[a]=.5;g.cellVolume[b]=1.;
    water.velocity[a].x=.75;const auto before=water.velocity;
    const auto r=CutCellPressure{}.project(water,g);
    assert(!r.accepted&&r.failure==CutCellPressure::Failure::ConstrainedFlux);
    assert(water.velocity==before);
    g.open(0,a,.25,.3);g.valid=false;
    const auto stale=CutCellPressure{}.project(water,g);
    assert(!stale.accepted&&stale.failure==CutCellPressure::Failure::InvalidGeometry);
    assert(water.velocity==before);
    g.valid=true;g.staleAfterFirstMatch=true;g.matchCalls=0;
    struct World{};struct Footprint{};
    const auto changed=CutCellPressure{}.project(water,g,World{},Footprint{},Vec{},128,1e-12);
    assert(!changed.accepted&&changed.failure==CutCellPressure::Failure::GeometryChanged);
    assert(g.matchCalls==2&&water.velocity==before);
    std::cout<<"PASS fail-closed boundary and stale-geometry rollback\n";
}
int main(){
    analyticUnequalPair();manufacturedChain();disconnectedComponents();
    smallCellSweep();irregularThreeDimensionalDomain();failClosedAndAtomic();
    std::cout<<"PASS Leviathan cut-cell pressure projection reference suite\n";
}
