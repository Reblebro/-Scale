#include "../src/homestead.hpp"
#include <cassert>
#include <iostream>
int main(){
    std::size_t snaps=0,rotations=0,pairs=0,balances=0;
    for(int source=0;source<=FineDepth;++source)
        for(int dest=0;dest<=FineDepth;++dest)
            for(auto face:Sides)for(int x=-17;x<=17;++x)for(int z=-17;z<=17;++z){
                Cell cell{x,20,z};
                Hit hit{cell,cell+face,face,source,Stone,1,{}};
                const double w=1.0/subdivisions(source);
                const Vec p=(cell.v()+Vec{.5,.5,.5}+face.v()*.5)*w;
                const auto result=homestead::snap(hit,p,dest);
                assert(result);
                const auto a=homestead::cellBox(*result,dest);
                for(int i=0;i<3;++i){
                    const double expected=p[i]+face[i]*w*1e-5;
                    assert(expected>=a.lo[i]-1e-10 && expected<=a.hi[i]+1e-10);
                }
                ++snaps;
            }
    for(int x=-16;x<=16;++x)for(int z=-16;z<=16;++z)for(int t=0;t<4;++t){
        const Vec origin{double(x),10,double(z)};
        const Box bounds{origin+Vec{.04,0,.44},origin+Vec{.96,1,.56}};
        const auto rotated=homestead::rotateBounds(bounds,origin,t);
        const auto inverse=homestead::rotateBounds(rotated,origin,-t);
        for(int i=0;i<3;++i){
            assert(std::abs(inverse.lo[i]-bounds.lo[i])<1e-12);
            assert(std::abs(inverse.hi[i]-bounds.hi[i])<1e-12);
        }
        ++rotations;
    }
    for(int p=0;p<=3;++p)for(int q=0;q<=3;++q){
        assert(homestead::validDoorPair(p,q)==((p==1&&q==2)||(p==2&&q==1)));
        ++pairs;
    }
    for(int b=0;b<100;++b)for(int n=-1;n<100;++n){
        assert(homestead::canSpend(b*FullBlock,n)==(n>0&&b>=n));
        ++balances;
    }
    for(int left=0;left<=16;++left)for(int count=-1;count<=17;++count){
        const auto stock=homestead::MaxStock-std::int64_t(left)*FullBlock;
        assert(homestead::canReceive(stock,count)==(count>=0 && count<=left));
        ++balances;
    }
    assert(!homestead::canReceive(-1) && !homestead::canReceive(homestead::MaxStock+1));
    assert(!homestead::canReceive(INT64_MAX) && !homestead::canReceive(INT64_MIN));
    assert(!homestead::canReceive(homestead::MaxStock-FullBlock+1));
    assert(homestead::canReceive(homestead::MaxStock,0));
    std::cout<<"PASS save-compatible resource capacity boundaries\n";
    std::cout<<"PASS "<<snaps<<" snaps, "<<rotations<<" rotated AABBs, "<<pairs
             <<" door role combinations, "<<balances<<" inventory boundaries\n";
}
