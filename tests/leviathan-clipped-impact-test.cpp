#include "../src/leviathan-clipped-impact.hpp"
#include "../src/leviathan-finite-face.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace leviathan;
static Vec angular(const RigidSwimBody& b){return b.angularMomentum+cross(b.body.position,b.body.momentum());}
int main(){
    RigidSwimBody b;b.body.mass=2;b.inertia={2,3,4};
    b.body.position={-4,0,0};b.body.velocity={400,0,0};
    b.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    const Vec half{1,.5,2};
    const Box wall{{0,-10,-10},{1,10,10}};
    auto event=clippedFiniteImpact(b,half,wall);
    assert(event&&event->movingFeatureVertices==2&&event->staticFeatureVertices==4&&event->points==2);
    assert(std::abs(event->time-(4-3/std::sqrt(2.))/400)<1e-12);
    assert(length(event->contact.point-Vec{0,0,1/std::sqrt(2.)})<1e-12);
    assert(b.advance(event->time));
    const auto p=b.body.momentum(),l=angular(b);
    const auto r=solveContact(b,nullptr,event->contact);
    assert(r.accepted&&r.normalImpulse>0&&b.angularMomentum.y<0&&r.kineticChange<0);
    assert(length(b.body.momentum()-p+r.anchorReaction)<1e-10);
    assert(length(angular(b)-l+cross(event->contact.point,r.anchorReaction))<1e-10);
    // Finite clipping: only a portion of the moving edge is supported.
    b.body.position={-4,0,0};b.body.velocity={400,0,0};b.angularMomentum={};
    const Box partial{{0,.2,.6},{1,.8,.8}};
    event=clippedFiniteImpact(b,half,partial);
    assert(event&&event->points==2&&std::abs(event->contact.point.y-.35)<1e-12);
    // An aligned face must reproduce the established rectangular witness.
    b.body.position={-2,.6,0};b.orientation={};b.body.velocity={400,0,0};
    const Box cube{{0,-.5,-.5},{1,.5,.5}};
    event=clippedFiniteImpact(b,{.25,.25,.25},cube);
    const auto old=finiteFaceImpact(b,{.25,.25,.25},cube);
    assert(event&&old&&length(event->contact.point-old->contact.point)<1e-12);
    b.body.position.y=.751;
    assert(!clippedFiniteImpact(b,{.25,.25,.25},cube));
    b.body.position={-2,0,0};b.angularMomentum={0,1,0};
    assert(!clippedFiniteImpact(b,{.25,.25,.25},cube));
    // Deterministic oblique sweeps. Independent containment checks use
    // inverse rotation, not FeatureBox::contains or its clipping routine.
    std::mt19937 rng(518);std::uniform_real_distribution<double> u(-1,1);
    unsigned checked=0,edges=0,faces=0,misses=0;
    double maxError=0.,maxP=0.,maxL=0.;
    for(int i=0;i<4000;++i){
        b.body.position={-4,1.5*u(rng),1.5*u(rng)};b.body.velocity={700,0,0};
        b.angularMomentum={};
        Vec axis=unit(Vec{u(rng),u(rng),u(rng)});
        const double angle=Pi*u(rng);
        b.orientation={axis.x*std::sin(angle*.5),axis.y*std::sin(angle*.5),axis.z*std::sin(angle*.5),std::cos(angle*.5)};
        const Vec h{.5,.7,.9};
        const auto sat=sweepFiniteBox(b,h,cube);
        const auto c=clippedFiniteImpact(b,h,cube);
        if(sat.kind==FiniteSweepKind::Clear){assert(!c);++misses;continue;}
        assert(sat.kind==FiniteSweepKind::Touch&&c);
        ++checked;
        if(c->movingFeatureVertices==2&&c->staticFeatureVertices==2)++edges;
        if(c->movingFeatureVertices==4||c->staticFeatureVertices==4)++faces;
        const Vec at=b.body.position+b.body.velocity*c->time;
        const Vec local=inverseRotate(b.orientation,c->contact.point-at);
        for(int j=0;j<3;++j){
            maxError=std::max({maxError,std::abs(local[j])-h[j],cube.lo[j]-c->contact.point[j],c->contact.point[j]-cube.hi[j]});
        }
        assert(b.advance(c->time));
        const auto beforeP=b.body.momentum(),beforeL=angular(b);
        auto impulse=solveContact(b,nullptr,c->contact);
        assert(impulse.accepted&&impulse.kineticChange<=1e-8);
        maxP=std::max(maxP,length(b.body.momentum()-beforeP+impulse.anchorReaction));
        maxL=std::max(maxL,length(angular(b)-beforeL+cross(c->contact.point,impulse.anchorReaction)));
    }
    assert(checked>500&&edges>50&&faces>50&&misses>50);
    assert(maxError<1e-9&&maxP<1e-9&&maxL<1e-8);
    std::cout<<"PASS fixed orientation clipped support, finite edge, aligned equivalence, rotating refusal and 4000 deterministic sweeps\n";
    std::cout<<"contacts "<<checked<<"; edge pairs "<<edges<<"; face cases "<<faces<<"; misses "<<misses
        <<"; max containment error "<<maxError<<" m; P residual "<<maxP<<" Ns; L residual "<<maxL<<" Nms\n";
}
