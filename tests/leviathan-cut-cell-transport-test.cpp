#include "../src/leviathan-cut-cell-flow.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan::cutcell;
int main(){
    constexpr double dt=1./120.,eps=1e-12;
    constexpr int s=CutFaceGeometry::S;
    for(double fraction:{.1,.01,.001}){
        CutFaceGeometry g;g.valid=true;g.h=1.;g.density=2.;
        for(int y=0;y<3;++y)for(int x=0;x<3;++x){
            const int i=y*s+x;
            g.cellVolume[i]=x==1&&y==1?fraction:1.;
            for(int a=0;a<2;++a)if((a==0?x:y)<2){
                g.apertureArea[a][i]=.5;
                g.dualVolume[a][i]=.25;
                g.dualMass[a][i]=.5;
                g.boundary[a][i]=Boundary::Open;
            }
        }
        const int closedFace=2+2*s;
        g.apertureArea[1][closedFace]=.25;g.boundary[1][closedFace]=Boundary::LateralWall;
        const auto op=Pressure::build(g);assert(op&&op->faces().size()==12);
        auto state=Transport::still(*op);
        for(int row=0;row<2;++row)for(int col=0;col<2;++col){
            const int i=row*s+col;const double speed=.32/(1.+row+2*col);
            state.velocity[i].x+=speed;state.velocity[i+1].y+=speed;
            state.velocity[i+s].x-=speed;state.velocity[i].y-=speed;
        }
        state.mass[0]*=1.5; // Advect a nonuniform material marker.
        const auto before=state;
        const auto checked=Transport::advance(*op,state,dt);
        assert(checked.accepted&&checked.advancedSeconds==dt&&checked.maxCfl<=.35+eps);
        assert(state.velocity!=before.velocity&&state.mass!=before.mass);
        for(int i=0;i<CutFaceGeometry::N;++i)if(g.cellVolume[i]>0.)assert(state.mass[i]>0.);
        assert(op->geometry().cellVolume[1+s]==fraction&&state.velocity[closedFace].y==0.);
        const double mass=std::abs(checked.after.mass-checked.before.mass);
        const double linear=length(checked.after.momentum-checked.before.momentum);
        const double angular=length(checked.after.angular-checked.before.angular);
        assert(mass<eps&&linear<eps&&angular<eps);
        auto replay=before;const auto copy=Transport::advance(*op,replay,dt);
        assert(copy.accepted&&copy.substeps==checked.substeps&&replay==state);
        if(fraction==.001){
            auto failed=before;const auto rejection=Transport::advance(*op,failed,dt,1);
            assert(rejection.failure==Transport::Failure::SubstepBudget&&rejection.substeps==1&&
                   rejection.advancedSeconds==0.&&failed==before);
            assert(checked.substeps>1);
        }
        auto invalid=before;invalid.velocity[closedFace].y=.1;const auto saved=invalid;
        assert(!Transport::advance(*op,invalid,dt).accepted&&invalid==saved);
        std::cout<<"fraction="<<fraction<<" substeps="<<checked.substeps
                 <<" cfl="<<checked.maxCfl<<" residual mass="<<mass<<" linear="<<linear
                 <<" angular="<<angular<<"\n";
    }
}
