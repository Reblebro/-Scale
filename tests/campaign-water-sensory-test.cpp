// c++ -std=c++20 -O2 tests/campaign-water-sensory-test.cpp -o /tmp/water-cues
#include "../src/campaign-water-sensory.hpp"
#include "../src/campaign-swim.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace campaign_sensory;
int main(){
    const auto wet=[](Vec){return true;};
    const auto sweep=[](Vec,double,int,double d){return d;};
    const auto flow=[](Vec){return Vec{.18,0,.11};};
    double lastAlpha=0.;
    for(int tier=0;tier<=8;++tier){
        const double scale=std::ldexp(1.,-2*tier);
        Cues cues,repeat;
        Audio audio;audio.set(true,scale);
        assert(audio.alpha>lastAlpha);lastAlpha=audio.alpha;
        campaign_swim::State baseline,observed;
        Vec a{5000,22,-9000},b=a;
        const Vec right{1,0,0},forward{0,0,1};
        int cueCount=0;
        for(int i=0;i<720;++i){
            const Vec before=b;
            constexpr double dt=1./120.;
            assert(campaign_swim::advance(baseline,a,scale,1.5,dt,forward,0.,false,scale,wet,sweep,flow));
            assert(campaign_swim::advance(observed,b,scale,1.5,dt,forward,0.,false,scale,wet,sweep,flow));
            const double s=cues.advance(dt,true,b,right,forward,b-before,scale,1.,wet,flow);
            const double r=repeat.advance(dt,true,b,right,forward,b-before,scale,1.,wet,flow);
            assert(s==r);
            cueCount+=s>0.;
            assert(a==b&&baseline.velocity==observed.velocity&&baseline.active==observed.active);
            for(std::size_t j=0;j<Cues::Capacity;++j){
                const auto& x=cues.bubbles[j];const auto& y=repeat.bubbles[j];
                assert(x.position==y.position&&x.age==y.age&&x.key==y.key);
                if(x.live())assert(x.radius>.02*scale&&x.radius<.05*scale&&x.body==scale&&x.age>=0.);
            }
        }
        assert(cueCount>=12&&cueCount<=32&&cues.active());
        // Rejected terrain/water query kills active and denies new particles.
        const auto dry=[](Vec){return false;};
        cues.advance(1./60.,true,b,right,forward,forward*scale,scale,1.,dry,flow);
        assert(!cues.active());
        cues.advance(.17,true,b,right,forward,forward*scale,scale,1.,wet,flow);
        assert(!cues.active()&&cues.stride==0.);
        cues.advance(1./60.,false,b,right,forward,forward*scale,scale,1.,wet,flow);
        assert(!cues.active()&&cues.stride==0.);
        for(int i=0;i<300;++i){
            assert(cues.advance(1./60.,true,b,right,forward,{},scale,1.,wet,flow)==0.);
            assert(cues.advance(1./60.,true,b,right,forward,forward*scale,scale,0.,wet,flow)==0.);
        }
        assert(!cues.active());
        Audio stroke;stroke.set(true,scale);
        for(int i=0;i<18000;++i){
            const double high=i%2?.1:-.1;
            const double out=audio.sample(high,0.);
            assert(out==stroke.sample(high,0.));
            if(i>16000)assert(std::abs(out)<.004);
        }
        stroke.stroke(.72,scale);
        double peak=0;
        for(int i=0;i<Audio::Rate/4;++i)
            peak=std::max(peak,std::abs(stroke.sample(0.,0.)-audio.sample(0.,0.)));
        assert(peak>.008&&peak<.02);
        assert(stroke.strokeRemaining<=0.);
        stroke.set(false,scale);
        for(int i=0;i<18000;++i)assert(std::isfinite(stroke.sample(0.,0.)));
        assert(stroke.wet==0.&&stroke.sample(.25,.8)==.25);
        std::cout<<"PASS Tier "<<tier<<" scale "<<scale<<", "<<cueCount
                 <<" deterministic strokes, trajectory unchanged, audio peak "<<peak<<'\n';
    }
    Cues broken;Vec bad{0,std::numeric_limits<double>::infinity(),0};
    assert(broken.advance(.02,true,bad,{1,0,0},{0,0,1},{1,0,0},1.,1.,wet,flow)==0.);
    assert(!broken.active());
}
