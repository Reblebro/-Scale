// Compare optimized detail-version queries against actual root edit revisions.
// Both sparse-edit and heavily-modified worlds must invalidate exactly the
// affected detail tiers without poisoning adjacent regions.
#include "world.hpp"
#include <cassert>
#include <algorithm>
#include <iostream>
#include <vector>
#include <tuple>
#include <cstdint>

struct Change {Cell root;int level;std::uint64_t revision;};
int main(){
    World world([](Cell c){return c.y>=1 && c.y<=12?int(Stone):int(Air);});
    const auto ref=[&](Bounds box,int tier,const std::vector<Change>& edits){
        const int n=subdivisions(tier);
        const Cell lo=parent(box.lo-Cell{1,1,1},n)-Cell{1,1,1};
        const Cell hi=parent(box.hi,n)+Cell{1,1,1};
        std::uint64_t latest=0;
        for(const Change& change:edits)
            if(change.level<=tier && change.root.x>=lo.x && change.root.x<=hi.x &&
               change.root.y>=lo.y && change.root.y<=hi.y &&
               change.root.z>=lo.z && change.root.z<=hi.z)
                latest=std::max(latest,change.revision);
        return latest;
    };
    std::vector<Change> edits;
    const auto check=[&](){
        for(int tier=1;tier<=FineDepth;++tier)
            for(Vec eye: {Vec{3.25,9.4,2.5},Vec{-9.7,10.3,5.6},
                          Vec{42.0,9.0,32.0},Vec{5.1,12.1,-9.5}}){
                const Bounds region=detailBounds(eye,tier).back();
                const auto actual=world.detailVersion(region,tier);
                const auto expected=ref(region,tier,edits);
                if(actual!=expected){
                    std::cerr<<"mismatch tier "<<tier<<": "<<actual<<" vs "<<expected<<"\n";
                    return false;
                }
            }
        return true;
    };
    assert(check());
    // Test sparse roots before deliberately crossing the dense-mode threshold.
    for(int i=0;i<128;++i){
        const int x=(i*37)%97-36;
        const int y=2+(i*7)%10;
        const int z=(i*23)%89-31;
        const int tier=i%9;
        const int n=subdivisions(tier);
        const Cell location=Cell{x,y,z}*n+Cell{n/3,n/2,n/4};
        const auto before=world.revision();
        const Cell root{x,y,z};
        const auto original=world.pattern(root);
        world.apply({tier,location,Air});
        if(world.revision()>before){
            const auto after=world.pattern(root);
            const Cell local=location-root*n;
            const bool ownerChanged=original.material!=after.material ||
                original.mask!=after.mask || original.refined!=after.refined;
            const bool edge=local.x==0 || local.x==n-1 || local.y==0 ||
                local.y==n-1 || local.z==0 || local.z==n-1;
            const int firstDirty=tier>3 && (ownerChanged || edge)?0:tier;
            edits.push_back({root,firstDirty,world.revision()});
        }
        if((i%8)==0 && !check())return 1;
    }
    assert(check());
    std::cout<<"PASS 128 sparse/dense edit revisions across all shrink tiers\n";
}
