// Independent face-grid handoff and body-sampling compatibility witness.
// No production sampler or physics solver is implemented here.
#include "../src/leviathan-face-handoff.hpp"
#include "../src/leviathan-water-interest.hpp"
#include <iostream>
#include <iomanip>
#include <string_view>
using namespace leviathan;
namespace {
constexpr double H=.25,Period=3.,Amplitude=.25;
void need(bool b,const char* why){if(!b)throw std::runtime_error(why);}
double psi(double x,double y){return Amplitude*std::sin(2*Pi*x/Period)*std::sin(2*Pi*y/Period);}
double physicalFace(Vec p,int a){
    if(a==0)return (psi(p.x,p.y+H/2)-psi(p.x,p.y-H/2))/H;
    if(a==1)return -(psi(p.x+H/2,p.y)-psi(p.x-H/2,p.y))/H;
    return 0;
}
void manufacture(LocalWater& w){
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x){
        Vec p=w.origin+Vec{(x+.5)*H,(y+.5)*H,(z+.5)*H};
        auto& v=w.velocity[LocalWater::index(x,y,z)];
        for(int a=0;a<3;++a){
            auto q=p;q[a]+=H/2;
            v[a]=physicalFace(q,a);
        }
    }
}
struct Error {double max{},rms{},faceError{};unsigned samples{};};
Error measure(const LocalWater& w){
    Error out;
    for(int z=1;z<11;++z)for(int y=1;y<11;++y)for(int x=1;x<11;++x){
        const Vec p=w.origin+Vec{(x+.5)*H,(y+.5)*H,(z+.5)*H};
        Vec expected{},faceInterpolated{};
        for(int a=0;a<3;++a){
            auto lo=p,hi=p;lo[a]-=H/2;hi[a]+=H/2;
            expected[a]=.5*(physicalFace(lo,a)+physicalFace(hi,a));
            int i[3]={x,y,z};--i[a];
            faceInterpolated[a]=.5*(w.velocity[LocalWater::index(i[0],i[1],i[2])][a]+w.velocity[LocalWater::index(x,y,z)][a]);
        }
        out.faceError=std::max(out.faceError,length(expected-faceInterpolated));
        auto sample=w.sample(p);need(bool(sample),"interior body sample missing");
        const double err=length(sample->velocity-expected);
        out.max=std::max(out.max,err);out.rms+=err*err;++out.samples;
    }
    out.rms=std::sqrt(out.rms/out.samples);
    return out;
}
}
int main(int argc,char** argv){try{
    std::cout<<std::setprecision(12);
    LocalWater w(H,{});manufacture(w);WaterFlow flow;
    auto projection=flow.project(w);
    need(projection.accepted&&projection.after<1e-10,"manufactured discrete divergence");
    const auto pre=measure(w);
    const WaterInterestBounds request{{2.50,.75,.75},{2.75,1.25,1.25}};
    auto plan=planWaterInterest(w,std::span<const WaterInterestBounds>(&request,1));
    need(plan.status==WaterInterestStatus::Shift&&plan.cells[0]==1&&plan.cells[1]==0&&plan.cells[2]==0,"unexpected interest shift");
    auto shift=FaceHandoff::shift(w,flow,plan.cells,[](Vec p,int a)->std::optional<double>{return physicalFace(p,a);});
    need(shift.accepted&&shift.projection.after<1e-10,"planned face handoff rejected");
    need(planWaterInterest(w,std::span<const WaterInterestBounds>(&request,1)).status==WaterInterestStatus::Ready,"request not resident after handoff");
    const auto post=measure(w);
    need(pre.faceError<1e-12&&post.faceError<1e-12,"face handoff changed discrete reference");
    need(length(shift.momentumResidual)<1e-7&&std::abs(shift.energyResidual)<1e-7,"handoff ledger");
    std::cout<<"FACE_HANDOFF shift="<<plan.cells[0]<<" retained="<<shift.retained<<" divergence_s_inv="<<shift.projection.after
             <<" P_residual_Ns="<<length(shift.momentumResidual)<<" E_residual_J="<<shift.energyResidual<<"\n";
    for(auto [label,e]:{std::pair{"before",pre},std::pair{"after",post}})
        std::cout<<"BODY_SAMPLE "<<label<<" count="<<e.samples<<" max_error_mps="<<e.max
                 <<" rms_error_mps="<<e.rms<<" adjacent_face_reference_error_mps="<<e.faceError<<"\n";
    if(argc==2&&std::string_view(argv[1])=="--require-staggered"&&(pre.max>1e-6||post.max>1e-6)){
        std::cerr<<"INCOMPLETE: existing body sampler is not staggered-grid compatible\n";return 2;
    }
    std::cout<<"PASS planner and face transfer; body-sampling compatibility separately gated\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
