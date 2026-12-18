#include "../src/witness-pressure.hpp"
#include "../src/contact-rig.hpp"
#include <cassert>
#include <iostream>
#include <limits>
int main(){
    dread::PressureResponse p;
    p.tick(.1,.12);assert(!p.ready(true,12));
    p.tick(.1,.24);assert(p.ready(true,12));
    assert(!p.ready(false,12) && !p.ready(true,3) && !p.ready(true,25));
    p.attempted(false);assert(!p.ready(true,12));
    p.tick(2.6,.48);assert(p.ready(true,12));
    double previous=p.revealDelay();p.attempted(true);
    assert(!p.ready(true,12) && p.revealDelay()!=previous && p.pressure==0);
    for(int i=0;i<600;i++)p.tick(1./60,.48);
    assert(!p.ready(true,12));
    p.tick(10,.48);assert(!p.ready(true,12));
    dread::PressureResponse a,b;
    a.tick(0,.4);b.tick(0,.4);
    for(int i=0;i<60;i++)a.tick(1./60,.4);
    for(int i=0;i<144;i++)b.tick(1./144,.4);
    assert(std::abs(a.pressure-b.pressure)<1e-12);
    for(int i=0;i<1000000;i++){
        p.tick(.016,(i%100)/100.);
        if(p.ready(true,12))p.attempted(true);
        assert(p.pressure>=0 && p.pressure<=1 && p.rest>=0);
        assert(p.revealDelay()>=2.8 && p.concealLimit()<=8.2);
    }
    auto old=p.pressure;p.tick(-1,1);p.tick(1,std::numeric_limits<double>::quiet_NaN());assert(p.pressure==old);
    contact::HitRecoil left,right,vertical;
    left.receive({1,0,0},85);
    right.receive({-1,0,0},85);
    vertical.receive({0,100,0},2147483647);
    assert(length(left.advance(0.))==0.);
    assert(left.advance(.065).x==.28 && right.advance(.065).x==-.28);
    assert(vertical.advance(.065).y<.12);
    assert(length(left.advance(.275))==0.);
    right.receive({0,0,0},24);
    assert(right.advance(0.).x==-.28);
    for(int i=0;i<10000;++i){
        right.receive({i%2?-1.:1.,.3,0.},2147483647);
        assert(length(right.advance(.065))<=.28000001);
    }
    std::cout<<"PASS bounded pressure, perception gates, recovery, variable reveals, frame-rate invariance, 1000000 synthetic samples\n";
}
