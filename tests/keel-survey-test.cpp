#include "../src/campaign-swim.hpp"
#include <cassert>
#include <sstream>
int main(){
    using keel_survey::Log;
    using enum keel_survey::Stage;
    Log log;
    assert(!log.open(false)&&!log.take()&&!log.file());
    std::ostringstream old;
    log.write(old);
    assert(old.str().empty());
    assert(log.open(true)&&log.active()&&!log.open(true)&&!log.file());
    assert(log.take()&&!log.take());
    assert(log.tracked());
    log.track(false);
    assert(log.active()&&!log.tracked());
    std::ostringstream hidden;log.write(hidden);
    assert(hidden.str()=="keel_survey 2 2 1\n");
    Log hiddenCopy;
    std::istringstream persistedHidden(hidden.str().substr(12));
    assert(hiddenCopy.read(persistedHidden)&&hiddenCopy.stage()==Return&&!hiddenCopy.tracked());
    hiddenCopy.track(true);
    assert(hiddenCopy.tracked());
    log.track(true);
    using D=keel_survey::Direction;
    assert(keel_survey::plateDirection(1.,1.,false,true)==D::Dive);
    assert(keel_survey::plateDirection(1.,1.,true,true)==D::Descend);
    assert(keel_survey::plateDirection(1.,-1.,true,true)==D::Rise);
    assert(keel_survey::plateDirection(1.,0.,true,true)==D::Look);
    assert(keel_survey::plateDirection(1.,-1.,true,false)==D::None);
    assert(keel_survey::plateDirection(6.,-1.,true,true)==D::None);

    std::ostringstream carried;log.write(carried);
    assert(carried.str()=="keel_survey 1 2\n");
    Log restored;
    std::istringstream carry("1 2");
    assert(restored.read(carry)&&restored.stage()==Return&&restored.swimPower(1.25,1.)==1.25);
    for(const char* malformed:{"1 9","2 2","1","1 2 junk","1 -1","2 2","2 2 2","2 3 1"}){
        std::istringstream bad(malformed);
        assert(!restored.read(bad)&&restored.stage()==Return);
    }
    assert(restored.file()&&!restored.file()&&!restored.active());
    assert(restored.swimPower(1.25,.25)==1.);
    const auto swim=[](double power){
        Vec feet{};
        campaign_swim::State state;
        auto wet=[](Vec){return true;};
        auto sweep=[](Vec,double,int,double dist){return dist;};
        for(int i=0;i<120;++i)
            assert(campaign_swim::advance(state,feet,1.,1.5,1./120.,{1,0,0},0.,false,1.,wet,sweep,{},power));
        return feet.x;
    };
    assert(std::abs(swim(restored.swimPower(1.25,1.))/swim(1.25)-1.10)<1.e-10);
    assert(std::abs(swim(restored.swimPower(1.,1.))/swim(1.)-1.10)<1.e-10);
}
