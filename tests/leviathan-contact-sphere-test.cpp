#include "../src/leviathan-contact-sphere.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace leviathan;
int main(){
    double maxRelativeTime=0,maxRelativeDistance=0;
    for(double s:{1e-6,1e-3,1.,1e3,1e6}){
        const auto hit=sweptSpheres({-5*s,0,0},{2000*s,0,0},s,{5*s,0,0},{},s,Step);
        assert(hit&&std::abs(hit->time-.004)<1e-12);
        assert(length(hit->contact.normal-Vec{1,0,0})<1e-12);
        assert(std::abs(hit->contact.point.x-4*s)<1e-10*s);
        maxRelativeTime=std::max(maxRelativeTime,std::abs(hit->time-.004)/.004);
        maxRelativeDistance=std::max(maxRelativeDistance,hit->distanceResidual/s);
        assert(!sweptSpheres({-5*s,0,0},{2000*s,0,0},s,{5*s,2.01*s,0},{},s,Step));
        const auto grazing=sweptSpheres({-5*s,0,0},{2000*s,0,0},s,{5*s,1.99*s,0},{},s,Step);
        const double expected=(10-std::sqrt(4-1.99*1.99))/2000;
        assert(grazing&&std::abs(grazing->time-expected)<1e-12);
        maxRelativeTime=std::max(maxRelativeTime,std::abs(grazing->time-expected)/expected);
        maxRelativeDistance=std::max(maxRelativeDistance,grazing->distanceResidual/s);
    }
    auto overlap=sweptSpheres({},{},1,{},{},1,0);
    assert(overlap&&overlap->time==0&&overlap->contact.separation==-2&&overlap->contact.normal==(Vec{1,0,0}));
    auto tangent=sweptSpheres({-4,0,0},{960,0,0},1,{0,2,0},{},1,Step);
    assert(tangent&&std::abs(tangent->time-Step*.5)<1e-12);
    assert(!sweptSpheres({-4,0,0},{-960,0,0},1,{0,0,0},{},1,Step));
    assert(!sweptSpheres({-4,0,0},{960,0,0},0,{0,0,0},{},1,Step));
    assert(!sweptSpheres({-4,0,0},{960,0,0},1,{0,0,0},{},1,Step*2));
    // The existing body kernel and contact response, no position clamp.
    RigidSwimBody a,b;
    a.body.mass=b.body.mass=2;a.body.volume=b.body.volume=Pi/6;
    a.body.position={-4,0,0};b.body.position={4,0,0};
    a.body.velocity={1000,0,0};b.body.velocity={-1000,0,0};
    const double energy=a.energy()+b.energy();
    auto hit=sweptBodySpheres(a,b);assert(hit&&std::abs(hit->time-.0035)<1e-12);
    a.advance(hit->time);b.advance(hit->time);
    hit->contact.restitution=1;
    const auto response=solveContact(a,&b,hit->contact);
    assert(response.accepted&&std::abs(response.normalImpulse-4000)<1e-9);
    a.advance(Step-hit->time);b.advance(Step-hit->time);
    assert(a.body.position.x<b.body.position.x&&a.body.velocity.x==-1000&&b.body.velocity.x==1000);
    assert(length(a.body.momentum()+b.body.momentum())<1e-9&&std::abs(a.energy()+b.energy()-energy)<1e-9);
    // Analytic relative-motion oracle independent of world frame; randomized
    // oblique offsets, radii and common translation across the same sweep.
    std::mt19937 rng(515);std::uniform_real_distribution<double> u(0,1);
    for(int i=0;i<4000;++i){
        const double ar=.01+u(rng)*3,br=.01+u(rng)*3,R=ar+br;
        const double lateral=(2*u(rng)-1)*R*.999;
        const double separation=R*(2+u(rng)*3),speed=separation*240;
        const Vec common{u(rng)*10,u(rng)*10,u(rng)*10};
        auto event=sweptSpheres({},{speed+common.x,common.y,common.z},ar,
            {separation,lateral,0},common,br,Step);
        const double expected=(separation-std::sqrt(R*R-lateral*lateral))/speed;
        assert(event&&std::abs(event->time-expected)<1e-12);
        maxRelativeTime=std::max(maxRelativeTime,std::abs(event->time-expected)/expected);
        maxRelativeDistance=std::max(maxRelativeDistance,event->distanceResidual/R);
    }
    assert(maxRelativeTime<1e-10&&maxRelativeDistance<1e-10);
    std::cout<<"PASS sphere CCD: five scales, grazing/miss/coincident, 4000 seeded TOIs, actual body advance and elastic response\n";
    std::cout<<"maximum relative TOI error "<<maxRelativeTime<<"; normalized distance residual "<<maxRelativeDistance<<"\n";
}
