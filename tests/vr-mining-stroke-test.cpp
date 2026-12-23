#include "vr-mining-stroke.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
int main(){
    const Vec head{0,3,0},at{6.,0.,6.};
    for(int hz:{30,60,72,90,120}){
        LabWorld w(true);LabMiningStroke s;
        auto hit=w.terrainRay({at.x,20,at.z},{0,-1,0},40);
        assert(hit&&s.begin(w,hit)&&s.stage()==0);
        const std::size_t early=s.cracks(w).size();assert(early>0);
        bool committed=false;int ticks=0;
        while(!committed&&ticks<hz){
            ++ticks;
            committed=s.advance(w,hit,head,1./hz,true);
            if(!committed)assert(w.saveGeneration==0&&w.resources==0);
            if(s.stage()==2)assert(s.cracks(w).size()>early);
        }
        assert(committed&&ticks==int(std::ceil(hz*LabMiningStroke::Seconds))&&w.saveGeneration==1&&w.resources==1);
        assert(!s.advance(w,hit,head,1./hz,true)&&w.resources==1);
    }
    LabWorld w(true);LabMiningStroke s;
    const auto hit=w.terrainRay({6,20,6},{0,-1,0},40);
    const auto other=w.terrainRay({8,20,8},{0,-1,0},40);
    assert(s.begin(w,hit));
    assert(!s.advance(w,other,head,.10,true)&&!s.vertex);
    assert(s.begin(w,hit));
    assert(!s.advance(w,hit,head,.1,false)&&!s.vertex);
    assert(s.begin(w,hit));
    assert(!s.advance(w,hit,head,1.,true)&&!s.vertex);
    assert(s.begin(w,hit));++w.loadGeneration;
    assert(!s.advance(w,hit,head,.1,true)&&!s.vertex);
    assert(s.begin(w,hit));assert(w.edit(other->point,-1,head));
    assert(!s.advance(w,hit,head,.1,true)&&!s.vertex&&w.resources==1);
    std::cout<<"PASS Quest lab mining: exact once at five cadences; retarget, tracking, gap, load/edit cancellation; bounded exact roof cracks\n";
}
