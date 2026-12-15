#include "../src/leviathan-cut-cell-transport.hpp"
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>

using namespace leviathan;

struct FullMacGeometry {
    static constexpr int N=LocalWater::Count;
    using Component=std::array<double,N>;
    using Side=std::array<Component,2>;
    using Axis=std::array<Side,3>;
    using VecComponent=std::array<Vec,N>;
    using VecSide=std::array<VecComponent,2>;
    using VecAxis=std::array<VecSide,3>;

    std::array<Component,3> dualVolume{},dualMass{},apertureArea{};
    std::array<Axis,3> dualBoundaryArea{};
    std::array<VecAxis,3> dualBoundaryCentroid{};
    std::array<std::array<bool,N>,3> active{};
    Vec fieldOrigin{},waterToWorld{};
    double cellSize=1.,density=1.;
    bool valid=true;

    bool matchesField(const LocalWater& water)const{
        return valid&&water.validMetadata()&&water.origin==fieldOrigin&&
            water.cellSize==cellSize&&water.density==density;
    }
    bool faceOpen(int component,int i)const{
        return valid&&component>=0&&component<3&&i>=0&&i<N&&active[component][i];
    }
    void open(int component,int i){
        active[component][i]=true;
        dualVolume[component][i]=1.;
        dualMass[component][i]=density;
        apertureArea[component][i]=1.;
    }
    void connect(int component,int axis,int from,int to,double area=1.){
        dualBoundaryArea[component][axis][1][from]=area;
        dualBoundaryArea[component][axis][0][to]=area;
    }
    void patch(int component,int axis,int side,int face,Vec localCentroid){
        dualBoundaryCentroid[component][axis][side][face]=waterToWorld+localCentroid;
    }
};

static int id(int x,int y,int z=4){return LocalWater::index(x,y,z);}
static void near(double actual,double expected,double tolerance,const char* message){
    if(std::abs(actual-expected)>tolerance){
        std::cerr<<message<<": actual="<<actual<<" expected="<<expected<<std::endl;
        std::abort();
    }
}

static double primalDivergence(const LocalWater& water,int x,int y,int z){
    const int cell=id(x,y,z);
    const int xMinus=id(x-1,y,z);
    const int yMinus=id(x,y-1,z);
    return water.velocity[cell].x-water.velocity[xMinus].x+
           water.velocity[cell].y-water.velocity[yMinus].y+
           water.velocity[cell].z-water.velocity[id(x,y,z-1)].z;
}

int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LocalWater water(1.,{},1.);
    FullMacGeometry geometry;
    geometry.fieldOrigin=water.origin;
    geometry.cellSize=water.cellSize;
    geometry.density=water.density;
    geometry.waterToWorld={10.,20.,30.};

    const int a=id(3,3,4),b=id(4,3,4),c=id(4,4,4),d=id(3,4,4);
    const int a5=id(3,3,5),b5=id(4,3,5),d5=id(3,4,5);

    // The transported z-velocity lives on a four-DOF dual-grid cycle.
    for(int face:{a,b,c,d,id(3,3,3),id(4,4,3)})geometry.open(2,face);

    // Open only the MAC x/y faces needed by the dual-boundary sampler.
    for(int face:{a,a5,d,d5})geometry.open(0,face);
    for(int face:{a,a5,b,b5})geometry.open(1,face);

    // A discrete streamfunction circulation. Its primal cell divergence is
    // exactly zero in A, B, C and D.
    water.velocity[a].x=1.;
    water.velocity[a5].x=1.;
    water.velocity[d].x=-1.;
    water.velocity[d5].x=-1.;
    water.velocity[a].y=-1.;
    water.velocity[a5].y=-1.;
    water.velocity[b].y=1.;
    water.velocity[b5].y=1.;

    water.velocity[a].z=1.;
    water.velocity[c].z=-1.;
    // The lower z faces match these values, making the z contribution to
    // primal divergence zero as well.
    water.velocity[id(3,3,3)].z=1.;
    water.velocity[id(4,4,3)].z=-1.;

    for(const auto& [x,y]:{std::pair{3,3},std::pair{4,3},std::pair{4,4},std::pair{3,4}})
        near(primalDivergence(water,x,y,4),0.,1e-12,"source MAC field is not primal-divergence-free");

    // Internal dual patches are located at shared world-space centroids.
    geometry.connect(2,0,a,b);
    geometry.connect(2,1,b,c);
    geometry.connect(2,0,d,c);
    geometry.connect(2,1,a,d);
    geometry.patch(2,0,1,a,{4.,3.5,5.});
    geometry.patch(2,0,0,b,{4.,3.5,5.});
    geometry.patch(2,1,1,b,{4.5,4.,5.});
    geometry.patch(2,1,0,c,{4.5,4.,5.});
    geometry.patch(2,0,1,d,{4.,4.5,5.});
    geometry.patch(2,0,0,c,{4.,4.5,5.});
    geometry.patch(2,1,1,a,{3.5,4.,5.});
    geometry.patch(2,1,0,d,{3.5,4.,5.});

    MacDualBoundarySampler<FullMacGeometry> sampler{water,geometry};
    near(*sampler(2,0,1,a),1.,1e-12,"MAC sampler lost positive x circulation");
    near(*sampler(2,0,0,b),1.,1e-12,"reciprocal x patch did not share the same MAC speed");
    near(*sampler(2,1,1,b),1.,1e-12,"MAC sampler lost positive y circulation");
    near(*sampler(2,1,0,c),1.,1e-12,"reciprocal y patch did not share the same MAC speed");
    near(*sampler(2,0,1,d),-1.,1e-12,"MAC sampler lost negative x circulation");
    near(*sampler(2,0,0,c),-1.,1e-12,"reciprocal negative x patch mismatch");
    near(*sampler(2,1,1,a),-1.,1e-12,"MAC sampler lost negative y circulation");
    near(*sampler(2,1,0,d),-1.,1e-12,"reciprocal negative y patch mismatch");

    const auto report=CutCellTransport{}.advance(water,geometry,sampler,.1,.45,1e-12);
    assert(report.accepted&&report.internalEdges==4);
    near(report.maxMassDivergence,0.,1e-12,"primal-divergence-free MAC field did not produce dual-divergence-free flux");
    near(report.maxCourant,.1,1e-12,"wrong dual-grid CFL");
    near(report.momentumBefore.x,report.momentumAfter.x,1e-12,"x momentum changed");
    near(report.momentumBefore.y,report.momentumAfter.y,1e-12,"y momentum changed");
    near(report.momentumBefore.z,report.momentumAfter.z,1e-12,"z momentum changed");
    assert(report.energyAfter<=report.energyBefore+1e-12);
    near(water.velocity[a].z,.9,1e-12,"wrong upwind update at A");
    near(water.velocity[b].z,.1,1e-12,"wrong upwind update at B");
    near(water.velocity[c].z,-.9,1e-12,"wrong upwind update at C");
    near(water.velocity[d].z,-.1,1e-12,"wrong upwind update at D");
    assert(geometry.matchesField(water));

    std::cout<<"LEDGER_MAC_DUAL_FLUX primal_divergence=0 dual_divergence="
        <<report.maxMassDivergence<<" edges="<<report.internalEdges
        <<" cfl="<<report.maxCourant<<" momentum_residual="
        <<length(report.momentumAfter-report.momentumBefore)
        <<" energy_delta="<<(report.energyAfter-report.energyBefore)
        <<" world_offset=10,20,30"<<std::endl;
    std::cout<<"PASS divergence-free MAC field is compatible with staggered dual-volume transport"<<std::endl;
}
