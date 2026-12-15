#include "../src/leviathan-face-handoff.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
using namespace leviathan;
using H=FaceHandoff;
static double profile(Vec p,int a){
    return .1*(a+1)+.03*std::sin(2*Pi*p[(a+1)%3]/3.);
}
// Independent world face locations: a normal face lies at the next grid
// plane, not at a cell center. For each component the test profile varies
// along a different axis, so the initial field has exact zero divergence.
static void fill(LocalWater& w){
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x){
        for(int a=0;a<3;++a){
            Vec pos=w.origin+Vec{(x+.5)*w.cellSize,(y+.5)*w.cellSize,(z+.5)*w.cellSize};
            pos[a]=w.origin[a]+(a==0?x+1:a==1?y+1:z+1)*w.cellSize;
            w.velocity[LocalWater::index(x,y,z)][a]=profile(pos,a);
        }
    }
}
int main(){
    std::cout<<std::setprecision(12);
    LocalWater w(.25,{0,0,0});fill(w);
    WaterFlow flow;assert(flow.project(w).accepted);
    const auto initial=w;
    int calls=0,totalEntered=0;
    double maxError=0,maxP=0,maxE=0,maxDiv=0;
    std::array<double,12> times{};
    for(int i=0;i<12;++i){
        const std::array<int,3> delta=i%2==0?std::array<int,3>{1,-2,1}:std::array<int,3>{-1,2,-1};
        const auto begin=std::chrono::steady_clock::now();
        const auto r=H::shift(w,flow,delta,[&](Vec pos,int a)->std::optional<double>{
            // Verify coordinate locations independently of the transfer implementation.
            for(int j=0;j<3;++j){
                const double q=pos[j]/.25-(j==a?0.:.5);
                assert(std::abs(q-std::round(q))<1e-12);
            }
            ++calls;return profile(pos,a);
        });
        times[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        assert(r.accepted&&r.retained==1210&&r.entered==518&&r.exited==518);
        assert(r.massInPerComponent==r.massOutPerComponent&&r.projection.after<=1e-8);
        LocalWater expected(.25,w.origin);fill(expected);
        for(int j=0;j<H::N;++j)maxError=std::max(maxError,length(w.velocity[j]-expected.velocity[j]));
        maxP=std::max(maxP,length(r.momentumResidual));maxE=std::max(maxE,std::abs(r.energyResidual));
        maxDiv=std::max(maxDiv,r.projection.after);totalEntered+=r.entered;
    }
    assert(w.origin==initial.origin&&calls==3*totalEntered&&maxError<1e-13&&maxP<1e-7&&maxE<1e-7);
    // A powered source leaves a real wake in the original field. Shift the
    // patch and supply zero perturbation at the new face positions, not a
    // periodic copy. Projection must restore continuity and close the ledger.
    LocalWater wake(.25,{-1.5,-1.5,-1.5});Body source;
    source.position={0,0,0};source.mass=8.;
    assert(poweredImpulse(source,wake,source.position,{1,0,0},2,10)>0);
    assert(flow.advance(wake,Step,.000001).accepted);
    const auto before=wake;const auto pressure=flow.pressureImpulse;
    int attempted=0;
    auto invalid=H::shift(wake,flow,{1,0,0},[&](Vec,int)->std::optional<double>{
        if(++attempted==17)return {};
        return 0.;
    });
    assert(!invalid.accepted&&attempted==17&&wake.origin==before.origin&&wake.velocity==before.velocity&&flow.pressureImpulse==pressure);
    auto incoming=[](Vec p,int a)->std::optional<double>{return .1*std::sin(7*p.x+5*p.y+3*p.z+a);};
    const auto capped=H::shift(wake,flow,{1,0,0},incoming,1);
    assert(!capped.accepted&&!capped.projection.accepted&&capped.projection.after>1e-8);
    assert(wake.origin==before.origin&&wake.velocity==before.velocity&&flow.pressureImpulse==pressure);
    const auto moved=H::shift(wake,flow,{1,0,0},incoming);
    assert(moved.accepted&&moved.projection.after<=1e-8&&moved.projectionLoss>0);
    assert(length(moved.momentumResidual)<1e-7&&std::abs(moved.energyResidual)<1e-7);
    // Invalid geometric shift and metadata must also leave the accepted field alone.
    const auto accepted=wake;const auto acceptedPressure=flow.pressureImpulse;
    assert(!H::shift(wake,flow,{12,0,0},incoming).accepted);
    assert(wake.origin==accepted.origin&&wake.velocity==accepted.velocity&&flow.pressureImpulse==acceptedPressure);
    std::sort(times.begin(),times.end());
    std::cout<<"seam_shifts=12 entering_slots="<<totalEntered<<" incoming_face_samples="<<calls
        <<" max_velocity_error_mps="<<maxError<<" P_residual_Ns="<<maxP<<" E_residual_J="<<maxE
        <<" divergence_per_s="<<maxDiv<<" median_host_ms="<<times[5]<<"\n"
        <<"wake_shift_divergence_before="<<moved.projection.before<<" after="<<moved.projection.after
        <<" P_residual_Ns="<<length(moved.momentumResidual)<<" E_residual_J="<<moved.energyResidual
        <<" projection_loss_J="<<moved.projectionLoss<<" rejected_pressure_residual="<<capped.projection.after<<"\n"
        <<"PASS face-position handoff, boundary accounting, pressure reprojection and rollback\n";
}
