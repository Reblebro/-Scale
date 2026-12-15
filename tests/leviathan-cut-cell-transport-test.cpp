#include "../src/leviathan-cut-cell-transport.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>
using namespace leviathan;

struct DualGeometry {
    static constexpr int N=LocalWater::Count;
    using Component=std::array<double,N>;
    using Side=std::array<Component,2>;
    using Axis=std::array<Side,3>;
    std::array<Component,3> dualVolume{},dualMass{},apertureArea{};
    std::array<Axis,3> dualBoundaryArea{};
    using VecComponent=std::array<Vec,N>;
    using VecSide=std::array<VecComponent,2>;
    using VecAxis=std::array<VecSide,3>;
    std::array<VecAxis,3> dualBoundaryCentroid{};
    std::array<std::array<bool,N>,3> active{};
    Vec fieldOrigin{},waterToWorld{};
    double cellSize=1.,density=1.;
    bool valid=true,staleAfterFirstMatch=false;
    mutable int matchCalls{};
    bool matchesField(const LocalWater& w)const{
        return valid&&w.validMetadata()&&w.origin==fieldOrigin&&w.cellSize==cellSize&&w.density==density;
    }
    template<class World,class Footprint>
    bool matches(const World&,const Footprint&,const LocalWater& w,Vec offset)const{
        ++matchCalls;return matchesField(w)&&offset==Vec{}&&(!staleAfterFirstMatch||matchCalls==1);
    }
    bool faceOpen(int component,int i)const{
        return valid&&component>=0&&component<3&&i>=0&&i<N&&active[component][i];
    }
    void open(int component,int i,double dual=1.){
        active[component][i]=true;dualVolume[component][i]=dual;
        dualMass[component][i]=density*dual;apertureArea[component][i]=1.;
    }
    void connect(int component,int axis,int from,int to,double area=1.){
        dualBoundaryArea[component][axis][1][from]=area;
        dualBoundaryArea[component][axis][0][to]=area;
    }
};
struct SampleValue {int component{},axis{},side{},face{};double velocity{};};
struct Sampler {
    std::vector<SampleValue> values;
    std::optional<double> operator()(int component,int axis,int side,int face)const{
        for(const auto& v:values)if(v.component==component&&v.axis==axis&&v.side==side&&v.face==face)return v.velocity;
        return 0.;
    }
    void set(int c,int a,int side,int face,double velocity){values.push_back({c,a,side,face,velocity});}
};
static int id(int x,int y,int z=4){return LocalWater::index(x,y,z);}
static void near(double a,double b,double eps,const char* why){
    if(std::abs(a-b)>eps)throw std::runtime_error(why);
}
struct Fixture {
    LocalWater water{1.,{},1.};
    DualGeometry geometry;
    Sampler sampler;
    int a=id(3,3),b=id(4,3),c=id(4,4),d=id(3,4);
};
static Fixture cycleFixture(double speed=1.){
    Fixture f;
    for(int i:{f.a,f.b,f.c,f.d})f.geometry.open(2,i);
    f.geometry.connect(2,0,f.a,f.b);
    f.geometry.connect(2,1,f.b,f.c);
    f.geometry.connect(2,0,f.d,f.c);
    f.geometry.connect(2,1,f.a,f.d);
    f.sampler.set(2,0,1,f.a,speed);f.sampler.set(2,0,0,f.b,speed);
    f.sampler.set(2,1,1,f.b,speed);f.sampler.set(2,1,0,f.c,speed);
    f.sampler.set(2,0,1,f.d,-speed);f.sampler.set(2,0,0,f.c,-speed);
    f.sampler.set(2,1,1,f.a,-speed);f.sampler.set(2,1,0,f.d,-speed);
    f.water.velocity[f.a].z=1.;f.water.velocity[f.c].z=-1.;
    return f;
}
static void macBoundarySampling(){
    LocalWater water(1.,{},1.);DualGeometry geometry;
    const int a=id(3,4,4),b=id(4,4,4),transported=id(5,5,5);
    geometry.open(0,a);geometry.open(0,b);
    water.velocity[a].x=2.;water.velocity[b].x=4.;
    geometry.dualBoundaryCentroid[2][0][1][transported]={4.5,4.5,4.5};
    MacDualBoundarySampler<DualGeometry> sampler{water,geometry};
    auto midpoint=sampler(2,0,1,transported);
    assert(midpoint);near(*midpoint,3.,1e-12,"MAC midpoint interpolation failed");
    geometry.dualBoundaryCentroid[2][0][1][transported]={4.,4.5,4.5};
    auto exact=sampler(2,0,1,transported);
    assert(exact);near(*exact,2.,1e-12,"MAC exact-face interpolation failed");
    geometry.active[0][b]=false;
    geometry.dualBoundaryCentroid[2][0][1][transported]={4.5,4.5,4.5};
    auto wall=sampler(2,0,1,transported);
    assert(wall);near(*wall,1.,1e-12,"inactive MAC face was not treated as closed");
    std::cout<<"PASS MAC dual-boundary velocity sampling\n";
}

static void macBoundarySampling(){
    LocalWater water(1.,{},1.);DualGeometry geometry;
    geometry.waterToWorld={10.,20.,30.};
    const int a=id(3,4,4),b=id(4,4,4),transported=id(5,5,5);
    geometry.open(0,a);geometry.open(0,b);
    water.velocity[a].x=2.;water.velocity[b].x=4.;
    geometry.dualBoundaryCentroid[2][0][1][transported]={14.5,24.5,34.5};
    MacDualBoundarySampler<DualGeometry> sampler{water,geometry};
    auto midpoint=sampler(2,0,1,transported);
    assert(midpoint);near(*midpoint,3.,1e-12,"MAC midpoint interpolation failed");
    geometry.dualBoundaryCentroid[2][0][1][transported]={14.,24.5,34.5};
    auto exact=sampler(2,0,1,transported);
    assert(exact);near(*exact,2.,1e-12,"MAC exact-face interpolation failed");
    geometry.active[0][b]=false;
    geometry.dualBoundaryCentroid[2][0][1][transported]={14.5,24.5,34.5};
    auto wall=sampler(2,0,1,transported);
    assert(wall);near(*wall,1.,1e-12,"inactive MAC face was not treated as closed");
    std::cout<<"PASS world-offset-aware MAC dual-boundary velocity sampling\n";
}

static void conservativeCycle(){
    auto f=cycleFixture();
    const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,.1,.45,1e-12);
    assert(r.accepted&&r.activeDofs==4&&r.internalEdges==4);
    near(r.maxMassDivergence,0.,1e-12,"cycle mass flux is not divergence-free");
    near(r.maxCourant,.1,1e-12,"wrong local CFL");
    near(r.momentumBefore.z,0.,1e-12,"wrong initial momentum");
    near(r.momentumAfter.z,0.,1e-12,"transport did not conserve momentum");
    near(f.water.velocity[f.a].z,.9,1e-12,"wrong upwind update at A");
    near(f.water.velocity[f.b].z,.1,1e-12,"wrong upwind update at B");
    near(f.water.velocity[f.c].z,-.9,1e-12,"wrong upwind update at C");
    near(f.water.velocity[f.d].z,-.1,1e-12,"wrong upwind update at D");
    near(r.energyBefore,1.,1e-12,"wrong initial kinetic energy");
    near(r.energyAfter,.82,1e-12,"upwind transport did not dissipate kinetic energy");
    std::cout<<"PASS conservative dual-grid circulation\n";
}

static void variableMassAreaCycle(){
    Fixture f;
    f.geometry.open(2,f.a,.5);f.geometry.open(2,f.b,.75);
    f.geometry.open(2,f.c,.6);f.geometry.open(2,f.d,.9);
    f.geometry.connect(2,0,f.a,f.b,.5);
    f.geometry.connect(2,1,f.b,f.c,.75);
    f.geometry.connect(2,0,f.d,f.c,1.);
    f.geometry.connect(2,1,f.a,f.d,.25);
    const double flux=.2;
    f.sampler.set(2,0,1,f.a,flux/.5);f.sampler.set(2,0,0,f.b,flux/.5);
    f.sampler.set(2,1,1,f.b,flux/.75);f.sampler.set(2,1,0,f.c,flux/.75);
    f.sampler.set(2,0,1,f.d,-flux);f.sampler.set(2,0,0,f.c,-flux);
    f.sampler.set(2,1,1,f.a,-flux/.25);f.sampler.set(2,1,0,f.d,-flux/.25);
    f.water.velocity[f.a].z=1.2;f.water.velocity[f.b].z=-.4;
    f.water.velocity[f.c].z=.6;f.water.velocity[f.d].z=-1.;
    const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,.1,.45,1e-12);
    assert(r.accepted&&r.internalEdges==4&&r.activeDofs==4);
    near(r.maxMassDivergence,0.,1e-12,"variable-mass circulation is not divergence-free");
    near(r.maxCourant,.04,1e-12,"wrong variable-mass CFL");
    near(r.momentumBefore.z,-.24,1e-12,"wrong variable-mass initial momentum");
    near(r.momentumAfter.z,-.24,1e-12,"variable-mass transport did not conserve momentum");
    near(f.water.velocity[f.a].z,1.112,1e-12,"wrong variable-mass upwind update at A");
    near(f.water.velocity[f.b].z,-.35733333333333334,1e-12,"wrong variable-mass upwind update at B");
    near(f.water.velocity[f.c].z,.5666666666666667,1e-12,"wrong variable-mass upwind update at C");
    near(f.water.velocity[f.d].z,-.9644444444444444,1e-12,"wrong variable-mass upwind update at D");
    near(r.energyBefore,.978,1e-12,"wrong variable-mass initial energy");
    near(r.energyAfter,.8719208888888887,1e-12,"wrong variable-mass final energy");
    assert(r.energyAfter<r.energyBefore);
    std::cout<<"PASS variable dual masses and apertures\n";
}

static void failClosedAndAtomic(){
    {
        auto f=cycleFixture(100.);const auto before=f.water.velocity;
        const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,Step,.45,1e-12);
        assert(!r.accepted&&r.failure==CutCellTransport::Failure::CflExceeded);
        assert(f.water.velocity==before);
    }
    {
        auto f=cycleFixture();f.geometry.dualBoundaryArea[2][2][1][f.a]=.25;
        f.sampler.set(2,2,1,f.a,.2);
        const auto before=f.water.velocity;
        const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,.1,.45,1e-12);
        assert(!r.accepted&&r.failure==CutCellTransport::Failure::BoundaryFlux);
        assert(f.water.velocity==before);
    }
    {
        auto f=cycleFixture();f.geometry.dualBoundaryArea[2][0][0][f.b]=.8;
        const auto before=f.water.velocity;
        const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,.1,.45,1e-12);
        assert(!r.accepted&&r.failure==CutCellTransport::Failure::SharedPatchMismatch);
        assert(f.water.velocity==before);
    }
    {
        auto f=cycleFixture();f.sampler.values.erase(f.sampler.values.begin());
        f.sampler.values.erase(f.sampler.values.begin());
        f.sampler.set(2,0,1,f.a,.5);f.sampler.set(2,0,0,f.b,.5);
        const auto before=f.water.velocity;
        const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,.1,.45,1e-12);
        assert(!r.accepted&&r.failure==CutCellTransport::Failure::AdvectingFieldDivergence);
        assert(f.water.velocity==before);
    }
    {
        auto f=cycleFixture();f.geometry.staleAfterFirstMatch=true;
        const auto before=f.water.velocity;
        struct World{};struct Footprint{};
        const auto r=CutCellTransport{}.advance(f.water,f.geometry,f.sampler,World{},Footprint{},Vec{},.1,.45,1e-12);
        assert(!r.accepted&&r.failure==CutCellTransport::Failure::GeometryChanged);
        assert(f.geometry.matchCalls==2&&f.water.velocity==before);
    }
    std::cout<<"PASS CFL, boundary, shared-patch, divergence and stale-geometry rollback\n";
}
int main(){
    macBoundarySampling();conservativeCycle();variableMassAreaCycle();failClosedAndAtomic();
    std::cout<<"PASS Leviathan cut-cell transport reference suite\n";
}
