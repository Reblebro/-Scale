#include "../src/leviathan-bed-face.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static Vec angular(const RigidSwimBody& b){return b.angularMomentum+cross(b.body.position,b.body.momentum());}
int main(){
    LabWorld world(true);world.base.fill(0.);
    RigidSwimBody b;b.body.mass=2;b.inertia={1,1,1};
    const Vec half{.1,.1,.1};
    b.body.position={.75,.2,.25};b.body.velocity={0,-24,0};
    auto contact=bedFaceImpact(world,b,half,Step,0.,.5);
    assert(contact&&contact->supportVertices==4&&std::abs(contact->time-.1/24.)<1e-12);
    assert(length(contact->contact.point-Vec{.75,0,.25})<1e-12);
    assert(b.advance(contact->time));
    auto p=b.body.momentum();
    auto r=solveContact(b,nullptr,contact->contact);
    assert(r.accepted&&std::abs(b.body.velocity.y-12)<1e-12&&length(b.angularMomentum)<1e-12);
    assert(length(b.body.momentum()-p+r.anchorReaction)<1e-12);
    // A face spanning the triangle seam is intentionally unsupported.
    b.body.position={.5,.2,.5};b.body.velocity={0,-24,0};b.angularMomentum={};
    assert(sweepTerrainBed(world,b,half).kind==FiniteSweepKind::Touch);
    assert(!bedFaceImpact(world,b,half));
    b.body.position={.75,.05,.25};
    assert(!bedFaceImpact(world,b,half));
    // Actual seeded roof: use a tiny proxy centered within one triangle,
    // whose support feature is wholly inside its finite footprint.
    LabWorld seeded(true);
    const auto roof=seeded.roof(TerrainRadius,TerrainRadius);
    const auto n=roof.normal(.75,.25)*(-1.);
    assert(n.y<0);
    const Vec h{.025,.025,.025};
    const double extent=h.x*std::abs(n.x)+h.y*std::abs(n.y)+h.z*std::abs(n.z);
    const double y=roof.height(.75,.25);
    b.body.position={.75,y+extent/(-n.y)+.1,.25};
    b.body.velocity={0,-24,0};b.angularMomentum={};
    const auto saved=seeded.encode();
    auto actual=bedFaceImpact(seeded,b,h,Step,.2,.1);
    assert(actual&&std::abs(actual->time-.1/24.)<1e-11);
    assert(length(actual->contact.normal-n)<1e-10);
    const auto point=actual->contact.point;
    const auto ground=seeded.height(point);
    assert(ground&&std::abs(point.y-*ground)<1e-10);
    assert(b.advance(actual->time));
    p=b.body.momentum();const auto l=angular(b);
    r=solveContact(b,nullptr,actual->contact);
    assert(r.accepted&&r.normalImpulse>0&&r.kineticChange<=0);
    const double pe=length(b.body.momentum()-p+r.anchorReaction);
    const double le=length(angular(b)-l+cross(point,r.anchorReaction));
    assert(pe<1e-10&&le<1e-10&&seeded.encode()==saved&&seeded.terrain.empty());
    std::cout<<"PASS canonical flat roof centered rebound, ambiguous seam refusal, seeded sloped roof impulse\n";
    std::cout<<"seeded roof TOI "<<actual->time<<" s; linear residual "<<pe<<" Ns; angular residual "<<le<<" Nms\n";
}
