#include "../src/lifebloom-progression.hpp"
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
using lifebloom::Progression;
static void require(bool value,const char* msg){if(!value)throw std::runtime_error(msg);}
int main(){
    Progression p;
    require(p.balance()==0&&p.completedWave(0,0)==0,"legacy starts with no invented rewards");
    require(!p.earn(-1)&&!p.spend(1)&&!p.earn(std::numeric_limits<std::int64_t>::max()),"invalid arithmetic");
    require(p.earn(10)&&p.spend(3)&&p.balance()==7,"trade credit/debit");
    require(!p.claimWave(-1,0,1,3)&&!p.claimWave(0,7,1,3)&&!p.claimWave(0,0,2,3),"invalid or skipped wave");
    require(p.claimWave(0,0,1,15)&&p.balance()==22,"first reward");
    require(!p.claimWave(0,0,1,15)&&p.balance()==22,"duplicate reward");
    require(p.claimWave(1,6,1,9)&&p.balance()==31,"independent realm");
    std::ostringstream encoded;p.write(encoded);
    Progression restored;std::istringstream in(encoded.str());std::string key;in>>key;
    require(key=="lifebloom_progress"&&restored.read(in),"save round trip");
    require(restored.balance()==31&&restored.completedWave(0,0)==1&&restored.completedWave(1,6)==1,"persistent receipts");
    require(!restored.claimWave(0,0,1,15)&&restored.claimWave(0,0,2,15),"reload cannot duplicate reward");
    for(const char* malformed:{"2 1","1 -1","1 1000000001","1 50 0","1 50 0 0 0 0 0 0 0 0 0 0 0 0 0 0 extra","1 50 0 0 0 0 0 0 0 0 0 0 0 0 0 -1"}){
        std::istringstream bad(malformed);
        require(!restored.read(bad)&&restored.balance()==46&&restored.completedWave(0,0)==2,"malformed record cannot partially mutate");
    }
    require(restored.earn(Progression::MaxCredits-restored.balance()),"maximum wallet");
    require(!restored.claimWave(0,0,3,1)&&restored.completedWave(0,0)==2,"overflow leaves receipt unclaimed");
    require(restored.spend(1)&&restored.claimWave(0,0,3,1),"retry after spending");
    for(int i=0;i<1000000;i++){
        require(!restored.claimWave(0,0,3,1),"repeat claim");
    }
    std::cout<<"PASS Lifebloom progression: trade, reload, bounds, isolated realms, one million duplicate claims\n";
}
