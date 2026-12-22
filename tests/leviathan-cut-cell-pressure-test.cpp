#include "../src/leviathan-cut-cell-flow.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace leviathan::cutcell;
int main(){
    CutFaceGeometry g;
    g.valid=true;g.h=1.;g.density=2.;
    g.cellVolume[0]=.3;g.cellVolume[1]=.8;
    g.apertureArea[0][0]=.25;g.dualVolume[0][0]=.125;g.dualMass[0][0]=.25;g.boundary[0][0]=Boundary::Open;
    g.apertureArea[1][0]=.25;g.boundary[1][0]=Boundary::Surface;
    const auto p=Pressure::build(g);assert(p&&p->faces().size()==1);
    Pressure::Scalar a{},b{};a[0]=.7;a[1]=-.2;b[0]=-.35;b[1]=.82;
    const double dt=1./120.;
    const auto la=p->apply(a,dt),lb=p->apply(b,dt);
    const double ab=.3*a[0]*lb[0]+.8*a[1]*lb[1],ba=.3*b[0]*la[0]+.8*b[1]*la[1];
    assert(std::abs(ab-ba)<=1e-12&&.3*a[0]*la[0]+.8*a[1]*la[1]>0.);
    Pressure::Field u{};u[0].x=2.;
    const auto initial=u;
    const auto dynamic=p->project(u,dt,SurfaceMode::DynamicAtmospheric);
    assert(!dynamic.accepted&&dynamic.failure==Pressure::Failure::UnsupportedMovingSurface&&u==initial);
    u[0].y=.1;assert(!p->project(u,dt).accepted&&u[0].y==.1);u=initial;
    const auto r=p->project(u,dt);
    const double impulse=-g.dualMass[0][0]*initial[0].x;
    assert(r.accepted&&r.iterations==1&&std::abs(r.fluidPressureImpulse.x-impulse)<=1e-12);
    assert(length(r.wallReaction+r.fluidPressureImpulse)<=1e-12);
    assert(r.after<=1e-12&&r.energyAfter<r.energyBefore&&std::abs(u[0].x)<=1e-12);
    assert(std::abs(g.cellVolume[0]*r.before-g.apertureArea[0][0]*initial[0].x)<=1e-12);

    auto lighter=g;lighter.dualVolume[0][0]=.0625;lighter.dualMass[0][0]=.125;
    const auto alt=Pressure::build(lighter);assert(alt);u=initial;
    const auto r2=alt->project(u,dt);
    assert(r2.accepted&&std::abs(r2.fluidPressureImpulse.x-impulse*.5)<=1e-12);
    assert(std::abs(alt->apply(a,dt)[0]-2.*la[0])<=1e-12);

    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const scalevr::WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto native=measure(world,wet,swimmer.water,swimmer.sharedWorldOffset);
    const auto op=Pressure::build(native);assert(op);
    double volume=0;int partial=0,surface=0,shell=0;
    for(int i=0;i<CutFaceGeometry::N;++i){
        const auto v=native.cellVolume[i];
        volume+=v;partial+=v>1e-12&&v<.027-1e-10;surface+=native.freeSurfaceArea[i]>0.;
        for(int axis=0;axis<3;++axis){
            assert(std::isfinite(native.dualMass[axis][i])&&native.dualMass[axis][i]>=0);
            shell+=native.boundary[axis][i]==Boundary::NumericalShell;
        }
    }
    assert(std::abs(volume-18.1488190644)<1e-9&&partial==288&&surface>0&&shell>0);
    Pressure::Scalar np{},nq{};
    for(int i=0;i<CutFaceGeometry::N;++i){np[i]=std::sin(i*.13);nq[i]=std::cos(i*.31);}
    const auto lp=op->apply(np,dt),lq=op->apply(nq,dt);
    double pq=0.,qp=0.,pp=0.;
    for(int i=0;i<CutFaceGeometry::N;++i){
        const double v=native.cellVolume[i];
        pq+=v*np[i]*lq[i];qp+=v*nq[i]*lp[i];pp+=v*np[i]*lp[i];
        for(int a=0;a<3;++a){
            const int j=CutFaceGeometry::next(i,a);
            if(j>=0)assert(std::abs(native.traceArea[i][2*a+1]-native.traceArea[j][2*a])<=1e-12);
        }
    }
    assert(std::abs(pq-qp)<=1e-12&&pp>0.);
    Pressure::Field nw{};
    for(const auto& f:op->faces())nw[f.i][f.a]=.04*std::sin(.235*(f.i+41*f.a));
    const auto saved=nw;
    assert(!op->project(nw,dt,SurfaceMode::RigidLid,1).accepted&&nw==saved);
    const auto result=op->project(nw,dt);
    assert(result.accepted&&result.after<=1e-9&&result.energyAfter<=result.energyBefore);
    std::cout<<"Native geometry: volume="<<volume<<" partial="<<partial<<" open_faces="<<op->faces().size()
             <<" surface="<<surface<<" shell="<<shell<<" residual="<<result.after<<" iterations="<<result.iterations<<"\n";
}
