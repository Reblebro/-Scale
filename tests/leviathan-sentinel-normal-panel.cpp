// Independent fixed-pose analytical reference, not calibrated hydrodynamics.
#include "../src/leviathan-normal-panels.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
namespace {
void need(bool b,const char* why){if(!b)throw std::runtime_error(why);}
struct Result{RigidSwimBody b;LocalWater w;Vec j{},l{};double loss{};};
Vec p(const Result& a){return a.b.body.momentum()+a.w.momentum();}
Vec l(const Result& a){return cross(a.b.body.position,a.b.body.momentum())+a.b.angularMomentum+angularMomentumWater(a.w);}
double e(const Result& a){return a.b.energy()+a.w.kineticEnergy();}
Result setup(double t,double salt,Vec v){
    Result a{RigidSwimBody{},*makeNearSurfaceWater(2.,{-12,-24,-12},t,salt)};
    a.b.body.velocity=v;return a;
}
Result run(Result a,double t,double salt,NormalPanel panel,unsigned steps){
    auto p0=p(a),l0=l(a);double e0=e(a);
    for(unsigned i=0;i<steps;++i){
        auto r=applyNormalPanels(a.b,a.w,t,salt,std::span<const NormalPanel>(&panel,1),Step/steps);
        need(r.accepted,"valid fixed panel rejected");
        a.j+=r.bodyImpulse;a.l+=r.bodyAngularImpulse;a.loss+=r.dissipated;
    }
    need(length(p(a)-p0)<1e-6,"linear momentum closure");
    need(length(l(a)-l0)<1e-5,"angular momentum closure");
    need(std::abs(e0-e(a)-a.loss)<1e-5&&a.loss>=0,"energy closure");
    return a;
}
}
int main(){try{
    std::cout<<std::setprecision(12);
    double angleErr=0,splitErr=0,boostErr=0,rotationErr=0,torqueErr=0,lossErr=0;
    unsigned cases=0;
    for(double t:{5.,20.,35.})for(double salt:{0.,35.})for(int degrees=-180;degrees<=180;degrees+=15){
        double theta=degrees*Pi/180.;
        Vec n{std::cos(theta),std::sin(theta),0};
        NormalPanel panel{{0,.4,0},n,.16,.8};
        auto a=setup(t,salt,{2,0,0});
        auto sample=a.w.sample(a.b.body.position+panel.localOffset);need(bool(sample),"fixture support");
        Vec lever=cross(panel.localOffset,n);
        double inv=1./a.b.body.mass+sample->inverseMass+dot(lever,a.b.inverseInertia(lever));
        double u=std::max(0.,2*n.x),k=.5*a.w.density*panel.wettedArea*panel.normalCoefficient;
        double expected=u<=1e-12?0:k*u*u*Step/(1+k*inv*u*Step);
        auto one=run(a,t,salt,panel,1),eight=run(a,t,salt,panel,8);
        angleErr=std::max(angleErr,length(one.j+n*expected));
        torqueErr=std::max(torqueErr,length(one.l-cross(panel.localOffset,n*(-expected))));
        splitErr=std::max(splitErr,length(one.j-eight.j));
        lossErr=std::max(lossErr,std::abs(one.loss-eight.loss));
        Vec boost{.13,-.07,.11};auto g=a;g.b.body.velocity+=boost;g.w.velocity.fill(boost);
        auto shifted=run(g,t,salt,panel,1);
        boostErr=std::max(boostErr,length(one.j-shifted.j));
        // Rotation through 90 degrees around Z, with matching rotated motion,
        // body-local geometry unchanged. Effective mass depends on the lattice
        // interpolation stencil, so compare to independently rotated reference
        // at its actual sample point rather than assuming lattice symmetry.
        auto turned=a;double q=std::sqrt(.5);turned.b.orientation={0,0,q,q};turned.b.body.velocity={0,2,0};
        auto rn=scalevr::rotate(turned.b.orientation,n);
        auto ro=scalevr::rotate(turned.b.orientation,panel.localOffset);
        auto rs=turned.w.sample(turned.b.body.position+ro);need(bool(rs),"rotated support");
        auto rl=cross(ro,rn);
        double ri=1./turned.b.body.mass+rs->inverseMass+dot(rl,turned.b.inverseInertia(rl));
        double ru=std::max(0.,dot(turned.b.body.velocity,rn));
        double rj=ru<=1e-12?0:k*ru*ru*Step/(1+k*ri*ru*Step);
        auto rotated=run(turned,t,salt,panel,1);
        rotationErr=std::max(rotationErr,length(rotated.j+rn*rj));
        ++cases;
    }
    need(angleErr<1e-11&&torqueErr<1e-11&&splitErr<1e-11&&boostErr<1e-11&&rotationErr<1e-11&&lossErr<1e-10,"analytic angle or timestep gate");
    auto a=setup(20,35,{2,0,0});auto old=a;
    std::array<NormalPanel,2> panels{{{{0,.4,0},{1,0,0},.16,.8},{{1e6,0,0},{1,0,0},.16,.8}}};
    auto bad=applyNormalPanels(a.b,a.w,20,35,panels);
    need(!bad.accepted&&a.b.body.velocity==old.b.body.velocity&&a.b.angularMomentum==old.b.angularMomentum&&a.w.velocity==old.w.velocity,"late-panel rejection leaked force");
    std::cout<<"PANEL cases="<<cases<<" angle_error_Ns="<<angleErr<<" torque_error_Nms="<<torqueErr<<" split_error_Ns="<<splitErr<<" boost_error_Ns="<<boostErr<<" rotated_error_Ns="<<rotationErr<<" split_loss_error_J="<<lossErr<<" rollback=1\n";
    std::cout<<"PASS independent directional closure, coordinate rotation and fixed-pose subdivision\n";
}catch(const std::exception& ex){std::cerr<<"FAIL: "<<ex.what()<<"\n";return 1;}}
