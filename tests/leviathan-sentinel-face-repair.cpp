// Independent replay of W12's original staggered-sampling defect.
// W07 and W10 production proposals are tested, never duplicated.
#include "../src/leviathan-face-coupling.hpp"
#include "../src/leviathan-face-exchange.hpp"
#include "../src/leviathan-water-interest.hpp"
#include <iostream>
#include <iomanip>
#include <random>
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
        for(int a=0;a<3;++a){auto q=p;q[a]+=H/2;v[a]=physicalFace(q,a);}
    }
}
struct Error {double old{},w7{},w10{},difference{};unsigned samples{};};
Error measure(const LocalWater& w){
    Error out;FaceMask solid{};
    for(int z=1;z<11;++z)for(int y=1;y<11;++y)for(int x=1;x<11;++x){
        const Vec p=w.origin+Vec{(x+.5)*H,(y+.5)*H,(z+.5)*H};
        Vec expected{};
        for(int a=0;a<3;++a){
            auto lo=p,hi=p;lo[a]-=H/2;hi[a]+=H/2;
            expected[a]=.5*(physicalFace(lo,a)+physicalFace(hi,a));
        }
        auto legacy=w.sample(p);auto a=FaceCoupling::sample(w,p);auto b=sampleFaces(w,solid,p);
        need(legacy&&a&&b,"interior sample absent");
        out.old=std::max(out.old,length(legacy->velocity-expected));
        out.w7=std::max(out.w7,length(a->velocity-expected));
        out.w10=std::max(out.w10,length(b->velocity-expected));
        out.difference=std::max(out.difference,length(a->inverseMass-b->inverseMass));
        ++out.samples;
    }
    return out;
}
// Independent physical face centres, not either proposal's angular helper.
Vec angular(const LocalWater& w){
    Vec L{};
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x){
        for(int a=0;a<3;++a){
            Vec r=w.origin+Vec{(x+.5)*H,(y+.5)*H,(z+.5)*H};r[a]+=.5*H;
            Vec p{};p[a]=w.velocity[LocalWater::index(x,y,z)][a]*w.cellMass;
            L+=cross(r,p);
        }
    }
    return L;
}
Vec totalP(const RigidSwimBody& b,const LocalWater& w){return b.body.momentum()+w.momentum();}
Vec totalL(const RigidSwimBody& b,const LocalWater& w){return cross(b.body.position,b.body.momentum())+b.angularMomentum+angular(w);}
double energy(const RigidSwimBody& b,const LocalWater& w){return b.energy()+w.kineticEnergy();}
void impulses(const LocalWater& base){
    std::mt19937 rng(0x53454e54);auto u=[&](){return double(rng())/rng.max();};
    double maxJ=0,maxField=0,maxP=0,maxL=0,maxE=0;
    unsigned passive=0,powered=0;
    for(int trial=0;trial<80;++trial){
        auto w7=base,w10=base;
        RigidSwimBody a;
        a.body.position=base.origin+Vec{(.9+1.2*u()),(.9+1.2*u()),(.9+1.2*u())};
        a.body.velocity={.2+u(),.2+u(),.2+u()};
        auto b=a;
        const Vec offset{.1*(2*u()-1),.1*(2*u()-1),.1*(2*u()-1)};
        auto initial=FaceCoupling::sample(base,a.body.position+offset);need(bool(initial),"initial sample");
        Vec direction=unit(a.pointVelocity(offset)-initial->velocity);
        double budget=trial%2?0.03:0.;
        if(budget==0){direction=direction*(-1.);++passive;}else ++powered;
        const auto P=totalP(a,base),L=totalL(a,base);const double E=energy(a,base);
        FaceMask solid{};
        auto r7=FaceCoupling::point(a,w7,offset,direction,2.,budget);
        auto r10=facePointImpulse(b,w10,solid,offset,direction,2.,budget);
        need(r7.accepted&&r10.accepted&&length(r7.impulse)>0&&length(r10.impulse)>0,"nontrivial impulse rejected");
        maxJ=std::max(maxJ,length(r7.impulse-r10.impulse));
        for(int i=0;i<LocalWater::Count;++i)maxField=std::max(maxField,length(w7.velocity[i]-w10.velocity[i]));
        for(auto pair:{std::pair{&a,&w7},std::pair{&b,&w10}}){
            maxP=std::max(maxP,length(totalP(*pair.first,*pair.second)-P));
            maxL=std::max(maxL,length(totalL(*pair.first,*pair.second)-L));
            const double d=energy(*pair.first,*pair.second)-E;
            need(d<=budget+1e-8,"actual energy exceeds cap");
        }
        maxE=std::max({maxE,std::abs(energy(a,w7)-E-(r7.work-r7.dissipated)),std::abs(energy(b,w10)-E-r10.kineticChange)});
    }
    need(maxJ<1e-10&&maxField<1e-11&&maxP<1e-8&&maxL<1e-8&&maxE<1e-8,"matched exchange ledger discrepancy");
    auto w=base;RigidSwimBody b;b.body.position=w.origin+Vec{1.34,1.42,1.56};
    b.body.velocity={1,0,0};FaceMask solid{};
    auto sample=sampleFaces(w,solid,b.body.position);need(bool(sample),"mask fixture");
    solid[sample->id[0][0]]=true;
    need(sample->weight[0][0]>0,"mask must block a used face");
    auto before=b;
    auto r=facePointImpulse(b,w,solid,{},Vec{-1,0,0},1,0);
    need(!r.accepted&&b.body.velocity==before.body.velocity&&b.angularMomentum==before.angularMomentum&&w.velocity==base.velocity,"blocked stencil mutated state");
    std::cout<<"EXCHANGE passive="<<passive<<" powered="<<powered<<" max_impulse_difference_Ns="<<maxJ
             <<" max_field_difference_mps="<<maxField<<" max_P_Ns="<<maxP<<" max_L_Nms="<<maxL<<" max_energy_residual_J="<<maxE<<" masked_rollback=1\n";
}
}
int main(){try{
    std::cout<<std::setprecision(12);
    LocalWater w(H,{});manufacture(w);WaterFlow flow;
    need(flow.project(w).accepted,"manufactured field");
    auto pre=measure(w);
    const WaterInterestBounds request{{2.50,.75,.75},{2.75,1.25,1.25}};
    auto plan=planWaterInterest(w,std::span<const WaterInterestBounds>(&request,1));
    need(plan.status==WaterInterestStatus::Shift&&plan.cells==std::array<int,3>{1,0,0},"planner");
    auto shift=FaceHandoff::shift(w,flow,plan.cells,[](Vec p,int a)->std::optional<double>{return physicalFace(p,a);});
    need(shift.accepted&&shift.projection.after<1e-10,"handoff");
    auto post=measure(w);
    for(auto [label,e]:{std::pair{"before",pre},std::pair{"after",post}}){
        need(e.old>.1&&e.w7<1e-6&&e.w10<1e-6&&e.difference<1e-12,"original body sample repair gate");
        std::cout<<"REPAIR "<<label<<" samples="<<e.samples<<" legacy_mps="<<e.old<<" W07_mps="<<e.w7<<" W10_mps="<<e.w10<<" inverse_difference="<<e.difference<<"\n";
    }
    impulses(w);
    std::cout<<"PASS original strict body sampling gate with both opt-in adapters and actual field handoff\n";
}catch(const std::exception& ex){std::cerr<<"FAIL: "<<ex.what()<<"\n";return 1;}}
