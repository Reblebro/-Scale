// Physical mining regression: one exact chip and an atomic 64-child stroke.
// Eligibility budgets catch unnecessary rescans in the mining hot path.
#include "world.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

static World makeWorld(){
    return World([](Cell c){return c.y>=1 && c.y<=11 ? int(Stone):int(Air);});
}

int main(){
    // At the deepest tier, the nearest solid chip is found immediately.
    {
        auto world=makeWorld();
        const Vec hit{4.250004,12.0,5.250004};
        int eligibilityCalls=0;
        const auto allowed=[&](Leaf){++eligibilityCalls;return true;};
        const auto before=world.revision();
        const auto units=world.wholeStroke(hit,FineDepth,Stone,false,FullBlock,allowed,{0,1,0});
        assert(units==FullBlock);
        assert(world.revision()==before+1);
        assert(eligibilityCalls<=16);
        const auto sampled=world.ray(hit+Vec{0,.25,0},{0,-1,0},FineDepth,1.5);
        assert(sampled && sampled->distance>.25);
        std::cout<<"single-chip eligibility checks: "<<eligibilityCalls<<"\n";
    }
    // If the nearest chip cannot be mined, fallback search must find the
    // next valid chip without accidentally mining the rejected material.
    {
        auto world=makeWorld();
        const Vec hit{4.250004,12.0,5.250004};
        int checks=0;
        Cell denied{};
        const auto allowed=[&](Leaf leaf){
            if(++checks==1){denied=leaf.position;return false;}
            return true;
        };
        assert(world.wholeStroke(hit,FineDepth,Stone,false,FullBlock,allowed,{0,1,0})==FullBlock);
        assert(checks>=2);
        assert(world.sample(FineDepth,denied).id==Stone);
        assert(world.edits().size()==1);
        assert(world.edits().front().position!=denied);
    }
    // Fine-scale deposit must stay supported and consume exactly one unit.
    {
        auto world=makeWorld();
        const auto allowed=[](Leaf){return true;};
        const auto previous=world.revision();
        const auto units=world.wholeStroke({4.250004,12.0,5.250004},
                   FineDepth,Stone,true,FullBlock,allowed,{0,1,0});
        assert(units==FullBlock);
        assert(world.revision()==previous+1);
        assert(world.edits().size()==1);
        assert(world.edits().front().id==Stone);
    }
    // A full connected stroke remains transactional and charges one block.
    {
        auto world=makeWorld();
        const Vec hit{4.50,12.0,5.50};
        int eligibilityCalls=0;
        const auto allowed=[&](Leaf){++eligibilityCalls;return true;};
        const auto startRevision=world.revision();
        const auto units=world.wholeStroke(hit,0,Stone,false,FullBlock,allowed,{0,1,0});
        assert(units==FullBlock);
        assert(world.revision()==startRevision+64);
        assert(eligibilityCalls<=360);
        assert(world.sample(0,{4,11,5}).amount<volume(0));
        const auto restored=world.wholeStroke(hit,0,Stone,true,FullBlock,allowed,{0,1,0});
        assert(restored==FullBlock || restored==0);
        assert(world.revision()==startRevision+(restored?128:64));
        std::cout<<"connected-stroke eligibility checks: "<<eligibilityCalls<<"\n";
    }
    // Denied strokes never make partial edits or grant inventory.
    {
        auto world=makeWorld();
        const auto previous=world.revision();
        const auto allowed=[](Leaf){return false;};
        assert(world.wholeStroke({4.5,12.0,5.5},0,Stone,false,FullBlock,allowed,{0,1,0})==0);
        assert(world.revision()==previous);
    }
    std::cout<<"PASS atomic, responsive microscopic mining\n";
}
