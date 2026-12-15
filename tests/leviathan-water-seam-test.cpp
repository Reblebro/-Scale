#include "../src/leviathan-water-seam.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <vector>

using namespace leviathan;
constexpr int S=LocalWater::Side;
static bool near(double a,double b){return std::abs(a-b)<=1e-10*std::max({1.,std::abs(a),std::abs(b)});}
static bool near(Vec a,Vec b){return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z);}
static void checkAxis(int axis){
    LocalWater a,b;
    b.origin[axis]+=S*a.cellSize;
    int n[3]={S,S,S};n[axis]*=2;
    auto index=[&](int x,int y,int z){return (z*n[1]+y)*n[0]+x;};
    std::vector<Vec> reference(2*LocalWater::Count);
    auto read=[&](int x,int y,int z){
        int q[3]={x,y,z};
        bool high=q[axis]>=S;
        if(high)q[axis]-=S;
        return (high?b:a).velocity[LocalWater::index(q[0],q[1],q[2])];
    };
    // A localized disturbance next to the interface, plus a nonuniform
    // background. Compare every cell to an independent monolithic stencil.
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
        const int i=LocalWater::index(x,y,z);
        a.velocity[i]={.125*x,-.25*y,.0625*z};
        b.velocity[i]={-.125*z,.25*x,-.0625*y};
    }
    int pulse[3]={5,6,7};pulse[axis]=S-1;
    a.velocity[LocalWater::index(pulse[0],pulse[1],pulse[2])]={13.,-7.,4.};
    for(int z=0;z<n[2];++z)for(int y=0;y<n[1];++y)for(int x=0;x<n[0];++x)
        reference[index(x,y,z)]=read(x,y,z);
    const Vec initial=a.momentum()+b.momentum();
    for(int step=0;step<100;++step){
        const double f=step%2==0?.035:1./6.;
        const Vec oldUpper=b.momentum();
        const double e0=a.kineticEnergy()+b.kineticEnergy();
        const auto r=diffuseAdjacentWater(a,b,axis,f);
        assert(r.accepted&&r.seamPairs==S*S);
        assert(near(r.kineticBefore,e0)&&r.kineticAfter<=e0+1e-8*std::max(1.,e0));
        assert(near(r.kineticAfter,a.kineticEnergy()+b.kineticEnergy()));
        assert(near(b.momentum()-oldUpper,r.momentumToUpper));
        assert(near(a.momentum()+b.momentum(),initial));
        auto next=reference;
        for(int z=0;z<n[2];++z)for(int y=0;y<n[1];++y)for(int x=0;x<n[0];++x){
            const int i=index(x,y,z);
            Vec sum{};int degree=0;
            for(int dim=0;dim<3;++dim)for(int sign:{-1,1}){
                int q[3]={x,y,z};q[dim]+=sign;
                if(q[dim]<0||q[dim]>=n[dim])continue;
                sum+=reference[index(q[0],q[1],q[2])];++degree;
            }
            next[i]=reference[i]*(1.-degree*f)+sum*f;
        }
        reference.swap(next);
        for(int z=0;z<n[2];++z)for(int y=0;y<n[1];++y)for(int x=0;x<n[0];++x)
            assert(near(read(x,y,z),reference[index(x,y,z)]));
    }
    // Uniform moving water must cross the seam without creating a wake.
    const Vec current{1.25,-.5,.75};
    a.velocity.fill(current);b.velocity.fill(current);
    const auto ua=a.velocity,ub=b.velocity;
    auto r=diffuseAdjacentWater(a,b,axis,1./6.);
    assert(r.accepted&&r.momentumToUpper==Vec{}&&a.velocity==ua&&b.velocity==ub);
    // Only a seam cell is initially moving; verify the exact first-step
    // impulse reaches its neighbor, not an unrelated cell or periodic edge.
    a.velocity.fill({});b.velocity.fill({});
    const Vec v{6.,-3.,9.};
    a.velocity[LocalWater::index(pulse[0],pulse[1],pulse[2])]=v;
    int q[3]={pulse[0],pulse[1],pulse[2]};q[axis]=0;
    r=diffuseAdjacentWater(a,b,axis,.1);
    assert(r.accepted&&near(b.velocity[LocalWater::index(q[0],q[1],q[2])],v*.1));
    assert(near(r.momentumToUpper,v*(.1*a.cellMass)));
    int count=0;for(Vec w:b.velocity)if(w!=Vec{})++count;assert(count==1);
}
int main(){
    for(int axis=0;axis<3;++axis)checkAxis(axis);
    LocalWater a,b;b.origin.x+=S*a.cellSize;
    a.velocity[0]={3,4,5};
    const auto va=a.velocity,vb=b.velocity;
    assert(!diffuseAdjacentWater(a,a,0,.1).accepted);
    assert(!diffuseAdjacentWater(a,b,-1,.1).accepted);
    assert(!diffuseAdjacentWater(a,b,0,.2).accepted);
    assert(!diffuseAdjacentWater(a,b,0,std::numeric_limits<double>::quiet_NaN()).accepted);
    b.origin.x-=a.cellSize;assert(!diffuseAdjacentWater(a,b,0,.1).accepted);
    b.origin.x+=2*a.cellSize;assert(!diffuseAdjacentWater(a,b,0,.1).accepted);
    b.origin.x-=a.cellSize;
    b.cellMass*=2.;assert(!diffuseAdjacentWater(a,b,0,.1).accepted);b.cellMass=a.cellMass;
    assert(a.velocity==va&&b.velocity==vb);
    b.velocity[0].x=std::numeric_limits<double>::infinity();
    assert(!diffuseAdjacentWater(a,b,0,.1).accepted&&a.velocity==va&&std::isinf(b.velocity[0].x));
    b.velocity=vb;
    a.origin.x=1e30;b.origin.x=1e30;
    assert(!diffuseAdjacentWater(a,b,0,.1).accepted&&a.velocity==va&&b.velocity==vb);
    std::cout<<"PASS 300 monolithic-stencil comparisons across 3 axes, exact seam impulse, uniform flow, momentum, passive energy, and invalid-input rollback\n";
}
