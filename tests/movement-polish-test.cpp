#include "../src/movement.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main(){
    constexpr double inf=std::numeric_limits<double>::infinity();
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    assert(mobility::surfaceDetail(-1e300)==0&&mobility::surfaceDetail(nan)==0);
    assert(mobility::realmDetail(-inf)==0&&mobility::realmDetail(nan)==0);
    assert(mobility::realmDetail(inf)==6&&mobility::realmDetail(1e300)==6);
    struct Result{Vec at;double speed;};
    const auto collide=[](Vec p,double,int axis,double by){
        return axis==1&&by<0?std::max(by,-p.y):by;
    };
    const auto run=[&](int fps,double start,bool jump){
        Vec at{0,start,0};
        mobility::Vertical v;
        bool grounded=jump,previous=false;
        for(int i=0;i<fps/2;++i)
            mobility::advance(at,1.,{},1./fps,.3,1.,false,jump&&i==0,previous,grounded,v,collide);
        return Result{at,v.velocity};
    };
    const auto jump60=run(60,0,true);
    const auto fall60=run(60,20,false);
    for(int fps:{24,30,60,120,144}){
        auto jump=run(fps,0,true),fall=run(fps,20,false);
        assert(std::abs(jump.at.y-jump60.at.y)<1e-9&&std::abs(jump.speed-jump60.speed)<1e-9);
        assert(std::abs(fall.at.y-fall60.at.y)<1e-9&&std::abs(fall.speed-fall60.speed)<1e-9);
    }
    Vec falling{0,100,0};
    mobility::Vertical v;
    bool grounded=false,previous=false;
    mobility::advance(falling,1.,{},2.,.3,1.,false,false,previous,grounded,v,collide);
    assert(std::abs(falling.y-(100.-(40.-200./15.)))<1e-9 && v.velocity==-20.);
    // Frame straddles the apex; there must be a positive sweep before descent.
    Vec top{0,1,0};
    v.velocity=.75;
    bool hitCeiling=false;
    mobility::advance(top,1.,{},.1,.3,1.,false,false,previous,grounded,v,
        [&](Vec,double,int axis,double by){
            if(axis==1&&by>0.){hitCeiling=true;return 0.;}
            return by;
        });
    assert(hitCeiling&&top.y<1.&&v.velocity<0.&&!grounded);
    const auto before=top;
    mobility::advance(top,1.,{100,100,100},nan,.3,1.,true,true,previous,grounded,v,collide);
    assert(top==before&&!previous);
    mobility::advance(top,1.,{nan,inf,1},.02,.3,1.,true,false,previous,grounded,v,collide);
    assert(top.x==before.x&&top.y==before.y&&top.z==before.z+1.);
    std::cout<<"PASS scale detail input, jump/fall cadence, apex sweep and terminal velocity\n";
}
