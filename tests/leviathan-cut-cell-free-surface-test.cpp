#include "../src/leviathan-cut-cell-flow.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>

using namespace leviathan;
using namespace leviathan::cutcell;

CutFaceGeometry tank(){
    CutFaceGeometry g;
    g.valid=true;g.h=.25;g.density=1000.;
    g.cellMass=g.density*g.h*g.h*g.h;
    constexpr int nx=10,ny=6,nz=3;
    const auto fraction=[](int x,int y,int z){return y!=0?1.:(x<=1&&z==1?.61:.84);};
    for(int z=0;z<nz;++z)for(int y=0;y<ny;++y)for(int x=0;x<nx;++x){
        const int i=LocalWater::index(x,y,z);
        const double f=fraction(x,y,z);
        g.cellVolume[i]=f*g.cellMass/g.density;
        for(int a=0;a<3;++a){
            if((a==0&&x+1==nx)||(a==1&&y+1==ny)||(a==2&&z+1==nz)){
                g.boundary[a][i]=a==1?Boundary::NumericalShell:Boundary::LateralWall;
                g.apertureArea[a][i]=g.h*g.h;
                continue;
            }
            const double other=fraction(x+(a==0),y+(a==1),z+(a==2));
            g.boundary[a][i]=Boundary::Open;
            g.apertureArea[a][i]=g.h*g.h*std::min(f,other);
            g.dualVolume[a][i]=.5*(f+other)*g.cellMass/g.density;
            g.dualMass[a][i]=g.density*g.dualVolume[a][i];
        }
    }
    return g;
}

int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    const auto geo=tank();
    const auto open=Pressure::build(geo);assert(open);
    constexpr double stillHeight=.875;
    auto rest=FreeSurface::initialize(*open,[](int,int){return stillHeight;});
    const int bottom=LocalWater::index(0,0,1),surface=LocalWater::index(0,3,1);
    assert(rest.alpha[bottom]==1.&&geo.cellVolume[bottom]<geo.cellMass/geo.density);
    assert(rest.alpha[surface]==.5);
    const auto hydro=FreeSurface::advance(*open,rest);
    if(!hydro.accepted)std::cerr<<"hydro failure="<<int(hydro.failure)<<" residual="<<hydro.divergence<<" cfl="<<hydro.maxCfl<<"\n";
    assert(hydro.accepted&&hydro.surfaces==30&&hydro.divergence<=1e-8);
    double maxSpeed=0.,maxHeadError=0.;
    for(int i=0;i<CutFaceGeometry::N;++i){
        maxSpeed=std::max(maxSpeed,length(rest.velocity[i]));
        if(rest.alpha[i]==0.){assert(rest.pressure[i]==0.);continue;}
        const double y=(i/CutFaceGeometry::S%CutFaceGeometry::S+.5*rest.alpha[i])*geo.h;
        const double expected=geo.density*Gravity*(stillHeight-y);
        maxHeadError=std::max(maxHeadError,std::abs(rest.pressure[i]-expected));
    }
    assert(maxSpeed<1e-9&&maxHeadError<1e-5&&hydro.volumeResidual<1e-12);
    std::cout<<"HYDRO_STATIC surfaces="<<hydro.surfaces<<" pressure_error_Pa="<<maxHeadError
             <<" max_m_s="<<maxSpeed<<" residual="<<hydro.divergence<<" volume="<<hydro.volumeAfter<<"\n";

    auto wave=FreeSurface::initialize(*open,[](int x,int){return stillHeight+.064*std::cos(Pi*(x+.5)/10.);});
    const auto initial=wave;
    const double origin=FreeSurface::liquidVolume(*open,wave);
    const auto heightDelta=[&](const FreeSurface::State& state){
        return FreeSurface::waterHeight(*open,state,0,1)-FreeSurface::waterHeight(*open,state,9,1);
    };
    const double crest=heightDelta(wave);
    double smallest=crest,largest=crest,peakSpeed=0.,maxMass=0.,maxMomentum=0.,maxResidual=0.,maxCfl=0.;
    int firstReversal=0;
    for(int step=1;step<=240;++step){
        const auto out=FreeSurface::advance(*open,wave);
        if(!out.accepted)std::cerr<<"wave step="<<step<<" failure="<<int(out.failure)<<" divergence="<<out.divergence
                                    <<" cfl="<<out.maxCfl<<" volumeResidual="<<out.volumeResidual<<"\n";
        assert(out.accepted&&out.advancedSeconds==Step&&wave.ticks==unsigned(step)&&out.divergence<=1e-8);
        for(int i=0;i<CutFaceGeometry::N;++i){
            assert(wave.alpha[i]>=0.&&wave.alpha[i]<=1.);
            for(int a=0;a<3;++a)if(geo.boundary[a][i]!=Boundary::Open)assert(wave.velocity[i][a]==0.);
            peakSpeed=std::max(peakSpeed,length(wave.velocity[i]));
        }
        const double delta=heightDelta(wave);
        smallest=std::min(smallest,delta);largest=std::max(largest,delta);
        if(!firstReversal&&delta<-.02)firstReversal=step;
        maxMass=std::max(maxMass,std::abs(out.volumeAfter-origin));
        maxMomentum=std::max(maxMomentum,out.momentumTransportResidual);
        maxResidual=std::max(maxResidual,out.divergence);maxCfl=std::max(maxCfl,out.maxCfl);
    }
    assert(wave.alpha!=initial.alpha&&firstReversal>0&&smallest<-.25*crest&&largest<2.*crest);
    // Compare the first substantial crest reversal to linear finite-depth
    // standing-wave timing; the discrete box and cut bed need not match
    // the continuum mode exactly, but a quasi-static drift cannot pass.
    const double k=Pi/(10.*geo.h);
    const double expectedReversal=std::acos(-.02/crest)/std::sqrt(Gravity*k*std::tanh(k*stillHeight));
    assert(std::abs(firstReversal*Step-expectedReversal)<.25*expectedReversal);
    assert(maxMass<1e-10&&maxMomentum<1e-9&&peakSpeed>.025&&peakSpeed<1.&&maxCfl<.35);
    std::cout<<"WAVE_SLOSH ticks="<<wave.ticks<<" initial_crest_m="<<crest<<" reversed_crest_m="<<smallest
             <<" reversal_s="<<firstReversal*Step<<" analytic_s="<<expectedReversal<<" max_speed_m_s="<<peakSpeed<<" max_volume_drift_m3="<<maxMass
             <<" max_transport_momentum_kg_m_s="<<maxMomentum<<" max_residual="<<maxResidual<<" max_CFL="<<maxCfl<<"\n";

    auto shortBudget=initial;
    const auto shortSolve=FreeSurface::advance(*open,shortBudget,Step,Gravity,1);
    assert(!shortSolve.accepted&&shortSolve.failure==FreeSurface::Failure::Pressure&&shortBudget==initial);
    auto fast=initial;
    // Divergence-free loop of actual open normal velocities.
    const int i=LocalWater::index(4,1,1);
    fast.velocity[i].x=30.;fast.velocity[i+1].y=30.;
    fast.velocity[i+CutFaceGeometry::S].x=-30.;fast.velocity[i].y=-30.;
    const auto untouched=fast;
    const auto cfl=FreeSurface::advance(*open,fast);
    assert(!cfl.accepted&&cfl.failure==FreeSurface::Failure::Cfl&&cfl.maxCfl>.35&&
           cfl.advancedSeconds==0.&&fast==untouched);
    auto bad=initial;bad.alpha[bottom]=1.01;const auto invalid=bad;
    assert(!FreeSurface::advance(*open,bad).accepted&&bad==invalid);
    auto preclipped=geo;preclipped.freeSurfaceArea[surface]=.06;
    const auto wrong=Pressure::build(preclipped);assert(wrong);
    assert(FreeSurface::advance(*wrong,bad).failure==FreeSurface::Failure::Geometry&&bad==invalid);
    auto shelf=geo;const int shelfCell=LocalWater::index(2,2,1);
    shelf.boundary[1][shelfCell]=Boundary::Closed;
    shelf.apertureArea[1][shelfCell]=shelf.dualVolume[1][shelfCell]=shelf.dualMass[1][shelfCell]=0.;
    const auto divided=Pressure::build(shelf);assert(divided);
    auto shelfState=initial;
    assert(FreeSurface::advance(*divided,shelfState).failure==FreeSurface::Failure::Geometry&&shelfState==initial);

    // Run the evolving operator on actual W02 native h=.30m geometry too.
    // Set the liquid below the lattice's outer top to retain an air cell.
    scalevr::LabWorld nativeWorld(true);WaterArea area(nativeWorld);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(nativeWorld,area));
    const scalevr::WetFootprint zone{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto nativeGeometry=FreeSurface::measureOpenCapacity(nativeWorld,zone,swimmer.water,swimmer.sharedWorldOffset);
    const auto native=Pressure::build(nativeGeometry);assert(native);
    auto nativeState=FreeSurface::initialize(*native,[&](int,int){return area.surface-.33;});
    const auto nativeReport=FreeSurface::advance(*native,nativeState,Step,Gravity,512,1e-8,&nativeWorld);
    if(!nativeReport.accepted)std::cerr<<"native hydro failure="<<int(nativeReport.failure)<<" residual="<<nativeReport.divergence<<"\n";
    assert(nativeReport.accepted&&nativeState.ticks==1&&nativeReport.divergence<=1e-8);
    assert(nativeReport.volumeResidual<=1e-10&&nativeReport.surfaces>0);
    assert(nativeWorld.decode(nativeWorld.encode()));
    const auto nativeSnapshot=nativeState;
    assert(FreeSurface::advance(*native,nativeState,Step,Gravity,512,1e-8,&nativeWorld).failure==FreeSurface::Failure::Geometry&&
           nativeState==nativeSnapshot);
    std::cout<<"NATIVE_DYNAMIC h="<<nativeGeometry.h<<" surfaces="<<nativeReport.surfaces
             <<" volume="<<nativeReport.volumeAfter<<" residual="<<nativeReport.divergence<<"\n";

    Pressure::Field rigid{};
    const auto unchanged=rigid;
    assert(open->project(rigid,Step,SurfaceMode::DynamicAtmospheric).failure==
           Pressure::Failure::UnsupportedMovingSurface&&rigid==unchanged);
    std::cout<<"PASS atmospheric wave and hydrostatic head; CFL="<<cfl.maxCfl<<" atomically rejected\n";
}
