#include "../src/leviathan-cut-face-geometry.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace leviathan;
using namespace scalevr;
static void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static Vec cutAngularMomentum(const LocalWater& water,const CutFaceGeometry& geometry,Vec about={}){
    Vec result{};
    for(int z=0;z<LocalWater::Side;++z)
        for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int i=LocalWater::index(x,y,z);
                for(int a=0;a<3;++a){
                    if(!geometry.faceOpen(a,i))continue;
                    Vec momentum{};momentum[a]=geometry.faceMass(a,i)*water.velocity[i][a];
                    result+=cross(FaceHandoff::faceCenter(water.origin,water.cellSize,x,y,z,a)-about,momentum);
                }
            }
    return result;
}
static Vec bodyAngularMomentum(const RigidSwimBody& body,Vec about={}){
    return body.angularMomentum+cross(body.body.position-about,body.body.momentum());
}
int main(){try{
    std::cout<<std::setprecision(12);
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(1.,{-2,-2.5,-2});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    need(geometry.valid&&geometry.matches(world,wet,water,{}),"canonical cut geometry");

    // Exercise a genuinely cut outgoing face. The free-surface-intersected
    // x-face has half the uniform-cell mass, while retaining positive area.
    const int cut=LocalWater::index(1,2,1);
    need(geometry.faceOpen(0,cut),"half-wet cut face is open");
    need(std::abs(geometry.faceMass(0,cut)-.5*water.cellMass)<1e-10,
         "cut face carries exact half-cell dual mass");
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(geometry.faceOpen(a,i))
            water.velocity[i][a]=.01*(a+1)+.0003*(i%19)-.0002*(i%7);
    need(std::isfinite(water.velocity[cut].x),"finite cut-face velocity");

    const FaceMask noCellMask{};
    RigidSwimBody body;body.body.position={0,-.5,-.5};
    body.body.velocity={.03,-.02,.01};body.angularMomentum={.01,.02,-.01};
    const Vec initialExact=bodyAngularMomentum(body)+cutAngularMomentum(water,geometry);
    const Vec initialLegacy=bodyAngularMomentum(body)+
        FaceCoupling::angularMomentum(water,{},noCellMask);
    const double diagnosticGap=length(initialLegacy-initialExact);
    need(diagnosticGap>1e-5,"uniform-mass angular diagnostic differs on cut geometry");

    const auto sample=FaceCoupling::sample(water,body.body.position,noCellMask,geometry);
    need(bool(sample),"complete cut-face impulse stencil");
    const auto exchange=FaceCoupling::point(body,water,{},Vec{1,0,0},.05,.1,noCellMask,geometry);
    need(exchange.accepted&&exchange.work>0.,"variable-mass point impulse");
    const Vec finalExact=bodyAngularMomentum(body)+cutAngularMomentum(water,geometry);
    const Vec finalLegacy=bodyAngularMomentum(body)+
        FaceCoupling::angularMomentum(water,{},noCellMask);
    const double exactResidual=length(finalExact-initialExact);
    const double legacyResidual=length(finalLegacy-initialLegacy);
    need(exactResidual<1e-9,"actual dual-mass face-center angular momentum conserved");
    need(legacyResidual>1e-6,"uniform-mass angular diagnostic fails to close cut-face impulse");

    std::cout<<"CUT_FACE_ANGULAR exact_residual_Nms="<<exactResidual
        <<" legacy_residual_Nms="<<legacyResidual
        <<" legacy_absolute_gap_Nms="<<diagnosticGap
        <<" impulse_Ns="<<length(exchange.impulse)
        <<" work_J="<<exchange.work<<"\n"
        <<"PASS variable-mass impulse conserves face-center angular momentum; legacy uniform-mass diagnostic gap reproduced\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
