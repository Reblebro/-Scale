#include "../src/leviathan-face-coupling.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
#include <tuple>
using namespace leviathan;
using FC=FaceCoupling;
static Vec position(const LocalWater& w,int i,int a){return FaceHandoff::faceCenter(w.origin,w.cellSize,i%12,i/12%12,i/144,a);}
static auto ledger(const LocalWater& w,const FC::Mask& mask,const RigidSwimBody& b){
    Vec p=b.body.momentum(),l=b.angularMomentum+cross(b.body.position,p);double e=b.energy();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(!mask[i]&&!mask[WaterFlow::neighbor(i,a,1)]){
        Vec j{};j[a]=w.cellMass*w.velocity[i][a];p+=j;l+=cross(position(w,i,a),j);e+=.5*j[a]*w.velocity[i][a];
    }return std::tuple{p,l,e};
}
int main(){
    double maxP=0.,maxL=0.,maxE=0.,maxError=0.;int cases=0,blocked=0;
    for(double h:{.25,2.,10.})for(double rho:{998.2,1025.,1030.}){
        LocalWater w(h,{-6*h,-6*h,-6*h},rho);FC::Mask mask{};
        // Nonzero solid wall velocities must be excluded from the fluid ledger.
        for(int i=0;i<LocalWater::Count;++i)if(i%12==1)mask[i]=true;
        auto field=[](Vec p){return Vec{.03*p.x+.01*p.y,-.02*p.y+.01*p.z,.04*p.z-.01*p.x};};
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)w.velocity[i][a]=FC::freeFace(&mask,i,a)?field(position(w,i,a))[a]:17.;
        for(int k=0;k<12;++k){
            RigidSwimBody b;b.body.position=w.origin+Vec{5.1,5.2,5.3}*h;b.orientation=scalevr::normalized({.1,.2,.3,.9});b.body.velocity={.6,-.4,.2};b.angularMomentum={.1,.2,-.1};
            const Vec offset=Vec{.2+.01*k,.1-.02*k,-.3}*h,at=b.body.position+offset;
            const auto sample=FC::sample(w,at,&mask);assert(sample);maxError=std::max(maxError,length(sample->velocity-field(at)));
            const double budget=k%2?2.:0.;const Vec d=budget==0.?unit(sample->velocity-b.pointVelocity(offset)):unit(Vec{.4,-.2+.05*k,.6});
            auto trial=w;const auto [p0,l0,e0]=ledger(trial,mask,b);
            const auto r=FC::point(b,trial,offset,d,1e4,budget,&mask);assert(r.accepted&&length(r.impulse)>0.);
            const auto [p1,l1,e1]=ledger(trial,mask,b);maxP=std::max(maxP,length(p1-p0));maxL=std::max(maxL,length(l1-l0));maxE=std::max(maxE,std::abs(e1-e0-r.work+r.dissipated));
            assert(length(p1-p0)<1e-6&&length(l1-l0)<1e-4&&std::abs(e1-e0-r.work+r.dissipated)<1e-5&&r.work<=budget+1e-10);
            assert(length(FC::angularMomentum(trial,{},&mask)+cross(b.body.position,b.body.momentum())+b.angularMomentum-l1)<1e-4);
            for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(!FC::freeFace(&mask,i,a))assert(trial.velocity[i][a]==w.velocity[i][a]);
            // Every positive support face must reject either endpoint being solid.
            for(int a=0;a<3;++a)for(int j=0;j<8;++j)if(sample->component[a].weight[j]>0.){
                int i=sample->component[a].id[j];for(int endpoint:{i,WaterFlow::neighbor(i,a,1)}){
                    auto bad=mask;bad[endpoint]=true;auto old=trial.velocity;auto body=b;
                    assert(!FC::sample(trial,at,&bad));assert(!FC::point(body,trial,offset,d,1.,1.,&bad).accepted);
                    assert(trial.velocity==old&&body.body.velocity==b.body.velocity&&body.angularMomentum==b.angularMomentum);++blocked;
                }
            }
            if(budget==0.)assert(std::abs(dot(b.pointVelocity(offset)-FC::sample(trial,at,&mask)->velocity,d))<1e-10);
            ++cases;
        }
    }
    // Exact centre with zero weights: solid corner is outside positive support.
    LocalWater w(1.,{});RigidSwimBody b;b.body.position={5.5,5.5,5.5};FC::Mask mask{};
    const int corner=LocalWater::index(5,6,6);mask[corner]=true;
    w.velocity[corner].x=17.;assert(FC::sample(w,b.body.position,&mask));
    assert(FC::point(b,w,{}, {1,0,0},1.,1.,&mask).accepted);assert(w.velocity[corner].x==17.);
    // No force still has explicit accepted status, but only with valid support.
    const auto before=w.velocity;const auto old=b;
    const auto zero=FC::point(b,w,{}, {1,0,0},0.,1.,&mask);assert(zero.accepted&&zero.impulse==Vec{}&&w.velocity==before&&b.body.velocity==old.body.velocity);
    mask[LocalWater::index(5,5,5)]=true;assert(!FC::point(b,w,{}, {1,0,0},0.,1.,&mask).accepted);
    assert(w.velocity==before&&b.body.velocity==old.body.velocity);
    assert(maxError<1e-12);
    std::cout<<std::setprecision(12)<<"masked_impulses="<<cases<<" blocked_endpoint_rejections="<<blocked<<" max_P="<<maxP<<" max_L="<<maxL<<" max_E="<<maxE<<" affine_error="<<maxError<<"\nPASS zero-weight isolation and accepted zero-impulse semantics\n";
}
