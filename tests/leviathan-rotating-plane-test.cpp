#include "../src/leviathan-rotating-plane.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
        a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static Vec angular(const RigidSwimBody& b){return b.angularMomentum+cross(b.body.position,b.body.momentum());}
static RigidSwimBody make(Vec p,Vec v,Vec l){
    RigidSwimBody b;b.body.position=p;b.body.velocity=v;b.body.mass=2;
    b.inertia={3,3,3};b.angularMomentum=l;return b;
}
int main(){
    const Vec half{1,.5,2};
    const StaticPlane plane{{1,0,0},1.04};
    // Rotation alone, without COM translation, makes an actual collision.
    // Spherical inertia provides a closed-form constant-angular-rate
    // reference for the free path; the unimpeded endpoint penetrates.
    auto spin=make({},{},{0,18,0}),free=spin;
    assert(free.advance(Step));
    assert(boxPlaneSupport(free,half,plane)->separation<-.05);
    const auto p=spin.body.momentum(),l=angular(spin);
    const double e=spin.energy();
    const auto impact=advanceRotatingBoxPlane(spin,half,plane,Step,{0,.5});
    assert(impact.status==RotatingPlaneStatus::Accepted&&impact.impulses>0&&impact.advanced==Step);
    assert(impact.maxSimultaneous>=2&&impact.maxPenetration<=impact.skin*.25);
    assert(impact.maxImpulseGap<=impact.skin*.5&&impact.contactEnergyChange<0);
    assert(length(spin.body.momentum()-p+impact.anchorReaction)<1e-10);
    assert(length(angular(spin)-l+impact.anchorAngularReaction)<1e-10);
    assert(std::abs(spin.energy()-e-impact.contactEnergyChange-impact.rotationEnergyChange)<1e-10);
    assert(boxPlaneSupport(spin,half,plane)->separation>=-impact.skin*.25);
    // All four vertices of a face are simultaneous. A bounded passive
    // sweep must stop closure without injecting artificial torque/energy.
    auto face=make({},{2,0,0},{});
    const auto fr=advanceRotatingBoxPlane(face,half,{{1,0,0},1},Step,{0,0,256,64});
    assert(fr.status==RotatingPlaneStatus::Accepted&&fr.maxSimultaneous==4&&fr.impulses==1);
    assert(fr.maxPenetration<=fr.skin*.25&&fr.contactEnergyChange<=0);
    assert(length(face.body.velocity)<1e-12&&length(face.angularMomentum)<1e-12);
    // Simultaneous but asymmetric face contact: all vertices touch,
    // however angular motion gives different normal closing velocities.
    // The centroid shortcut must not bypass individual constraints.
    auto skew=make({},{2,0,0},{0,0,3});
    const auto skewP=skew.body.momentum(),skewL=angular(skew);
    const double skewE=skew.energy();
    const auto sr=advanceRotatingBoxPlane(skew,half,{{1,0,0},1},Step,{0,0,512,64});
    std::cout<<"asymmetric status "<<int(sr.status)<<" impulses "<<sr.impulses
        <<" sweeps "<<sr.contactSweeps<<" substeps "<<sr.substeps<<"\n"<<std::flush;
    assert(sr.status==RotatingPlaneStatus::Accepted&&sr.maxSimultaneous==4&&sr.impulses>=2);
    assert(sr.maxPenetration<=sr.skin*.25&&sr.contactEnergyChange<=0);
    assert(length(skew.body.momentum()-skewP+sr.anchorReaction)<1e-10);
    assert(length(angular(skew)-skewL+sr.anchorAngularReaction)<1e-10);
    assert(std::abs(skew.energy()-skewE-sr.contactEnergyChange-sr.rotationEnergyChange)<1e-10);
    // Conservative vertex bound sampled against the actual midpoint
    // implementation for asymmetric inertia, varying orientations and dt.
    double maxBoundViolation=0.;
    for(int i=0;i<2400;++i){
        auto b=make({.01*i,0,0},{.4,-.1,.2},{.1*i,20,-15});
        b.inertia={1,3,7};
        b.orientation={0,std::sin(.013*i),0,std::cos(.013*i)};
        const StaticPlane p2{{1,0,0},100};
        auto start=planeVertices(b,half,p2);
        const double h=Step*(1+i%32)/32.;
        const double w=length(b.angularMomentum)/std::min({b.inertia.x,b.inertia.y,b.inertia.z});
        const double curvature=2.*length(half)*w*w;
        assert(b.advance(h));
        auto end=planeVertices(b,half,p2);
        assert(start&&end);
        for(unsigned k=0;k<8;++k)
            maxBoundViolation=std::max(maxBoundViolation,(*start)[k].gap-(*end)[k].gap-
                (*start)[k].closing*h-curvature*h*h);
    }
    assert(maxBoundViolation<1e-10);
    // Force-only W11 actual hull transaction with default drag. Near a wall
    // the former translation-only adapter rejected this yawing hull.
    PilotedSub hull;LocalWater water;
    hull.rigid.body.position={0,-12,0};
    hull.rigid.angularMomentum={0,3400*2.,0};
    const StaticPlane wall{{0,0,-1},1.801};
    const auto before=hull.rigid.body.momentum()+water.momentum();
    auto next=hull;auto field=water;PilotReport pilot;
    assert(next.applyForces(field,{1},pilot));
    auto legacy=next.rigid;
    assert(advanceBoxPlane(legacy,next.halfExtent,wall).status==PlaneAdvanceStatus::RotationRequired);
    const auto actual=advanceRotatingBoxPlane(next.rigid,next.halfExtent,wall,Step,{0,.3,512,64});
    assert(actual.status==RotatingPlaneStatus::Accepted&&actual.impulses>0);
    const double residual=length(next.rigid.body.momentum()+field.momentum()+actual.anchorReaction-before);
    assert(residual<1e-7&&actual.maxPenetration<=actual.skin*.25);
    hull=next;water=field;
    // Budget exhaustion rejects a trial even after force changes in staged
    // water. It must not leave a half-advanced pose or publish impulses.
    auto rejected=make({},{},{0,18,0}),snapshot=rejected;
    const auto cap=advanceRotatingBoxPlane(rejected,half,plane,Step,{0,.5,1,32});
    assert(cap.status==RotatingPlaneStatus::WorkLimit&&same(rejected,snapshot));
    assert(cap.advanced==0&&cap.anchorReaction==Vec{});
    auto trial=hull;auto wet=water;
    trial.rigid.body.position.z=-1.;
    assert(trial.applyForces(wet,{1},pilot));
    const auto staged=trial.rigid;
    const auto overlap=advanceRotatingBoxPlane(trial.rigid,trial.halfExtent,wall);
    assert(overlap.status==RotatingPlaneStatus::InitialOverlap&&same(trial.rigid,staged));
    assert(wet.velocity!=water.velocity);
    std::cout<<"PASS rotating edge impact, four-point face, 19200 midpoint vertex bounds, default-drag W11 hull and fail-closed work cap\n";
    std::cout<<"spin substeps "<<impact.substeps<<" impulses "<<impact.impulses<<" max gap "<<impact.maxImpulseGap
        <<" m; face sweeps "<<fr.contactSweeps<<"; hull substeps "<<actual.substeps<<" hull impulses "<<actual.impulses
        <<"; hull penetration "<<actual.maxPenetration<<" m; hull momentum residual "<<residual
        <<" N s; bound violation "<<maxBoundViolation<<" m\n";
}
