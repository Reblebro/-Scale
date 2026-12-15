#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static void conserved(Vec a,Vec b){assert(length(a-b)<1e-6*std::max(1.,length(a)));}
int main(){
    LocalWater water;
    WaterFlow flow;
    water.velocity.fill({1,.2,-.4});
    auto uniform=water.velocity;
    auto zero=flow.project(water);
    assert(zero.accepted&&zero.before==0&&zero.after==0);
    assert(flow.step(water)&&water.velocity==uniform);
    water.velocity.fill({});
    auto sample=water.sample({0,-12,0});assert(sample);
    water.impulse(*sample,{16000,0,0});
    auto momentum=water.momentum();auto energy=water.kineticEnergy();
    auto report=flow.project(water);
    assert(report.accepted&&report.before>0&&report.after<report.before*1e-5);
    conserved(momentum,water.momentum());
    assert(water.kineticEnergy()<=energy);
    auto before=water.velocity;
    assert(flow.transport(water,Step));
    conserved(momentum,water.momentum());
    assert(water.velocity!=before);
    for(int i=0;i<30;++i)assert(flow.step(water));
    conserved(momentum,water.momentum());
    assert(WaterFlow::rms(WaterFlow::divergence(water.velocity))/water.cellSize<1e-7);
    LocalWater coupled;Body source;Body receiver;
    source.position={0,-12,0};receiver.position={2,-12,0};
    assert(poweredImpulse(source,coupled,source.position,{1,0,0},1000,1000)>0);
    assert(flow.step(coupled));
    auto receiverBefore=receiver.velocity;
    assert(length(dragImpulse(receiver,coupled,Step))>0);
    assert(receiver.velocity!=receiverBefore);
    conserved({},source.momentum()+receiver.momentum()+coupled.momentum());
    LocalWater fast(.01);fast.velocity.fill({100,0,0});
    auto saved=fast.velocity;
    assert(!flow.transport(fast,Step)&&fast.velocity==saved);
    assert(!flow.step(fast,Step)&&fast.velocity==saved);
    assert(!flow.step(water,-1));
    std::cout<<"PASS periodic pressure projection, conservative momentum transport, uniform current, CFL rejection and body-water-body wake coupling\n";
    std::cout<<"divergence before="<<report.before<<" after="<<report.after<<" iterations="<<report.iterations<<"\n";
}
