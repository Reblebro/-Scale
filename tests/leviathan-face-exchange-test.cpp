#include "../src/leviathan-face-exchange.hpp"
#include "../src/leviathan-swim3d.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
#include <tuple>
using namespace leviathan;
static Vec facePosition(const LocalWater& w,int i,int a){
    const int s=LocalWater::Side;Vec q{i%s+.5,i/s%s+.5,i/(s*s)+.5};q[a]+=.5;
    return w.origin+q*w.cellSize;
}
static auto ledger(const LocalWater& w,const FaceMask& mask,const RigidSwimBody& b){
    Vec p=b.body.momentum(),l=b.angularMomentum+cross(b.body.position,p);double e=b.energy();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(!mask[i]&&!mask[WaterFlow::neighbor(i,a,1)]){
        Vec j{};j[a]=w.cellMass*w.velocity[i][a];p+=j;l+=cross(facePosition(w,i,a),j);e+=.5*j[a]*w.velocity[i][a];
    }return std::tuple{p,l,e};
}
static double psi(double x,double y){return .25*std::sin(2*Pi*x/3.)*std::sin(2*Pi*y/3.);}
static double physical(Vec p,int a){
    if(a==0)return (psi(p.x,p.y+.125)-psi(p.x,p.y-.125))/.25;
    if(a==1)return -(psi(p.x+.125,p.y)-psi(p.x-.125,p.y))/.25;
    return 0.;
}
int main(){
    FaceMask empty{};double oldError=0.,newError=0.,affineError=0.,maxP=0.,maxL=0.,maxE=0.;
    int count=0,cases=0;
    for(Vec origin:{Vec{},Vec{.25,0,0}}){
        LocalWater w(.25,origin);
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)w.velocity[i][a]=physical(facePosition(w,i,a),a);
        for(int z=1;z<11;++z)for(int y=1;y<11;++y)for(int x=1;x<11;++x){
            const Vec p=origin+Vec{x+.5,y+.5,z+.5}*.25;Vec expected{};
            for(int a=0;a<3;++a){Vec lo=p,hi=p;lo[a]-=.125;hi[a]+=.125;expected[a]=.5*(physical(lo,a)+physical(hi,a));}
            auto old=w.sample(p);auto now=sampleFaces(w,empty,p);assert(old&&now);
            oldError=std::max(oldError,length(old->velocity-expected));newError=std::max(newError,length(now->velocity-expected));++count;
        }
    }
    assert(oldError>.1&&newError<1e-12);
    for(double h:{.25,2.,10.})for(double rho:{998.2,1025.,1030.}){
        LocalWater w(h,{-6*h,-6*h,-6*h},rho);
        auto field=[](Vec p){return Vec{.03*p.x+.01*p.y,-.02*p.y+.01*p.z,.04*p.z-.01*p.x};};
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)w.velocity[i][a]=field(facePosition(w,i,a))[a];
        for(int k=0;k<100;++k){Vec p=w.origin+Vec{2.1+(k%7),2.2+(k%6),2.3+(k%5)}*h;
            auto sample=sampleFaces(w,empty,p);assert(sample);affineError=std::max(affineError,length(sample->velocity-field(p)));
            for(int a=0;a<3;++a){double sum=0.,im=0.;Vec moment{};for(int i=0;i<8;++i){double f=sample->weight[a][i];sum+=f;im+=f*f/w.cellMass;moment+=facePosition(w,sample->id[a][i],a)*f;}
                assert(std::abs(sum-1.)<1e-14&&length(moment-p)<1e-12&&std::abs(im-sample->inverseMass[a])<1e-12);}
        }
        for(int k=0;k<12;++k){
            RigidSwimBody b;b.body.position=w.origin+Vec{5.1,5.2,5.3}*h;b.orientation=scalevr::normalized({.1,.2,.3,.9});b.body.velocity={.6,-.4,.2};b.angularMomentum={.1,.2,-.1};
            const Vec offset=Vec{.2+.01*k,.1-.02*k,-.3}*h,n=unit(Vec{.4,-.2+.05*k,.6});
            const double budget=k%2?2.:0.;const auto before=w;auto trial=w;
            auto s=sampleFaces(trial,empty,b.body.position+offset);assert(s);
            const Vec d=budget==0.?unit(s->velocity-b.pointVelocity(offset)):n;
            const auto [p0,l0,e0]=ledger(trial,empty,b);const auto pos=b.body.position;const auto oldSpin=b.angularMomentum;
            auto r=facePointImpulse(b,trial,empty,offset,d,1e4,budget);assert(r.accepted&&length(r.impulse)>0.&&b.body.position==pos);
            assert(length(b.angularMomentum-oldSpin-cross(offset,r.impulse))<1e-10);
            const auto [p1,l1,e1]=ledger(trial,empty,b);maxP=std::max(maxP,length(p1-p0));maxL=std::max(maxL,length(l1-l0));maxE=std::max(maxE,std::abs((e1-e0)-r.kineticChange));
            assert(length(p1-p0)<1e-6&&length(l1-l0)<1e-4&&std::abs((e1-e0)-r.kineticChange)<1e-5&&r.work<=budget+1e-10);
            if(budget==0.)assert(std::abs(dot(b.pointVelocity(offset)-sampleFaces(trial,empty,pos+offset)->velocity,d))<1e-10);
            assert(w.velocity==before.velocity);++cases;
        }
    }
    assert(affineError<1e-12);
    LocalWater w;RigidSwimBody b;const Vec pos=b.body.position;FaceMask mask{};mask[LocalWater::index(5,5,5)]=true;
    const auto before=w.velocity;const auto bv=b.body.velocity;const auto spin=b.angularMomentum;
    assert(!facePointImpulse(b,w,mask,{}, {1,0,0},1.,1.).accepted);
    assert(!facePointImpulse(b,w,empty,{100,0,0},{1,0,0},1.,1.).accepted);
    assert(w.velocity==before&&b.body.velocity==bv&&b.angularMomentum==spin&&b.body.position==pos);
    w.origin.x=std::numeric_limits<double>::quiet_NaN();assert(!sampleFaces(w,empty,pos));
    std::cout<<std::setprecision(12)<<"samples="<<count<<" old_max_mps="<<oldError<<" face_max_mps="<<newError<<" affine_max_mps="<<affineError<<" impulses="<<cases<<" P_residual_Ns="<<maxP<<" L_residual_Nms="<<maxL<<" E_error_J="<<maxE<<"\n";
}
