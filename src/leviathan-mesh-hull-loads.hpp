#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-normal-panels.hpp"
#include "leviathan-hydrostatic-mesh.hpp"

namespace leviathan {
// Experimental fully submerged hull load stage. Uses the existing actuator,
// exact mesh hydrostatics and separate normal/shear closures. It REPLACES
// PilotedSub::applyForces, not an additional load on top of it. A caller
// supplies validated closed geometry, wetted coefficients and layer closure;
// these are not measured vessel profiles. No surface crossing, pressure
// solver, collision or clock ownership here.
struct MeshHullProfile {
    std::span<const Vec> vertices;
    std::span<const HydroTriangle> faces;
    double temperature{},salinity{},normalCoefficient{},shearLayer{};
    double surfaceY{};
};
struct MeshHullLoadReport {
    // Diagnostic stage only on rejection; committed load fields stay zero.
    unsigned rejectedStage{};
    PilotReport pilot{};
    HydroMeshReport hydro{};
    NormalPanelReport normal{};
    ShearReport shear{};
    Vec externalImpulse{},externalAngularImpulse{};
};
inline bool applyMeshHullLoads(PilotedSub& hull,LocalWater& water,
    PilotCommand command,const MeshHullProfile& profile,MeshHullLoadReport& report,double dt=Step){
    report={};report.rejectedStage=1;
    const auto props=nearSurfaceWater(profile.temperature,profile.salinity);
    if(!props||!hull.valid()||!PilotedSub::validInput(command)||!PilotedSub::validWater(water)||
       !std::isfinite(dt)||dt<=0||dt>Step||profile.faces.size()>128||
       !std::isfinite(profile.normalCoefficient)||profile.normalCoefficient<0||
       !std::isfinite(profile.shearLayer)||profile.shearLayer<=0||
       water.density!=props->density||
       water.cellMass!=props->density*water.cellSize*water.cellSize*water.cellSize||
       profile.surfaceY!=0.)return false; // inherited actuator uses y=0
    report.rejectedStage=2;
    const auto hydro=hydrostaticMesh(profile.vertices,profile.faces,hull.rigid.body.position,
                                    hull.rigid.orientation,profile.surfaceY,props->density);
    if(!hydro||std::abs(hydro->displacedVolume-hull.rigid.body.volume)>
       1e-8*hull.rigid.body.volume)return false;
    report.rejectedStage=3;
    // Ensure all vertices and legacy actuator stations are below water.
    for(Vec v:profile.vertices){
        const Vec p=hull.rigid.body.position+scalevr::rotate(hull.rigid.orientation,v);
        if(!finite(p)||p.y>=profile.surfaceY||!water.sample(p))return false;
    }
    // The inherited actuator applies a spherical wet fraction. Require
    // that its proxy is fully wet too; no partial-submersion workaround.
    if(hull.rigid.body.submerged()<1.-1e-12)return false;
    for(int side:{-1,1})for(int end:{-1,1}){
        Vec p=hull.rigid.body.position+scalevr::rotate(hull.rigid.orientation,
                                                       {side*hull.halfExtent.x,0,end*hull.halfExtent.z});
        if(!finite(p)||p.y>=profile.surfaceY||!water.sample(p))return false;
    }
    for(int axis:{0,2})for(int sign:{-1,1}){
        Vec local{};local[axis]=sign*hull.halfExtent[axis];
        const Vec p=hull.rigid.body.position+scalevr::rotate(hull.rigid.orientation,local);
        if(!finite(p)||p.y>=profile.surfaceY||!water.sample(p))return false;
    }
    report.rejectedStage=4;
    std::array<NormalPanel,128> panels{};
    std::array<ShearSurface,128> shear{};
    for(std::size_t i=0;i<profile.faces.size();++i){
        const auto& f=profile.faces[i];
        const Vec a=profile.vertices[f[0]],b=profile.vertices[f[1]],c=profile.vertices[f[2]];
        const Vec n=cross(b-a,c-a);
        const double area=.5*length(n);
        if(!std::isfinite(area)||area<=0)return false;
        const Vec local=(a+b+c)/3.,normal=unit(n);
        panels[i]={local,normal,area,profile.normalCoefficient};
        shear[i]={scalevr::rotate(hull.rigid.orientation,local),
                  scalevr::rotate(hull.rigid.orientation,normal),
                  area,1.,props->dynamicViscosity,profile.shearLayer};
    }
    report.rejectedStage=5;
    auto trial=hull;auto w=water;MeshHullLoadReport out;
    out.hydro=*hydro;
    out.pilot=trial.actuate(w,command,dt);
    if(!trial.valid()||!PilotedSub::validWater(w)||!finite(out.pilot.impulse)||
       !finite(out.pilot.torqueImpulse)||!std::isfinite(out.pilot.positiveWork))return false;
    report.rejectedStage=6;
    out.normal=applyNormalPanels(trial.rigid,w,profile.temperature,profile.salinity,
                                 std::span<const NormalPanel>(panels.data(),profile.faces.size()),dt);
    if(!out.normal.accepted)return false;
    report.rejectedStage=7;
    out.shear=applyProfiledSurfaceShear(trial.rigid,w,profile.temperature,profile.salinity,
                                 std::span<const ShearSurface>(shear.data(),profile.faces.size()),dt);
    if(!out.shear.accepted)return false;
    report.rejectedStage=8;
    out.externalImpulse=(hydro->force+Vec{0,-trial.rigid.body.mass*Gravity,0})*dt;
    out.externalAngularImpulse=hydro->torque*dt;
    trial.rigid.body.velocity+=out.externalImpulse/trial.rigid.body.mass;
    trial.rigid.angularMomentum+=out.externalAngularImpulse;
    if(!trial.valid()||!PilotedSub::validWater(w)||!finite(out.externalImpulse)||
       !finite(out.externalAngularImpulse))return false;
    hull=trial;water=w;report=out;return true;
}
}
