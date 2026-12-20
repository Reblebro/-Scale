#include "../src/field-kits.hpp"
#include <cassert>
#include <iostream>
#include <sstream>

int main(){
    using namespace fieldkit;
    Locker kits;
    lifebloom::Progression wallet;
    assert(wallet.earn(Cost));
    assert(kits.buy(Kit::Trail,false,true,wallet)==Purchase::CampOnly);
    assert(kits.buy(Kit::Trail,true,false,wallet)==Purchase::NeedsStory);
    assert(kits.buy(Kit(-1),true,true,wallet)==Purchase::Unknown);
    assert(wallet.balance()==Cost);
    assert(kits.buy(Kit::Trail,true,true,wallet)==Purchase::Installed);
    assert(kits.buy(Kit::Trail,true,true,wallet)==Purchase::AlreadyInstalled);
    assert(kits.buy(Kit::Fin,true,true,wallet)==Purchase::NeedsCredits);
    assert(wallet.balance()==0);
    assert(trailMultiplier(kits,1.,true,false,false,true)==1.18);
    assert(trailMultiplier(kits,.25,true,false,false,true)==1.);
    assert(trailMultiplier(kits,1.,false,false,false,true)==1.);
    assert(trailMultiplier(kits,1.,true,true,false,true)==1.);
    assert(trailMultiplier(kits,1.,true,false,true,true)==1.);
    assert(trailMultiplier(kits,1.,true,false,false,false)==1.);
    assert(wallet.earn(2*Cost));
    assert(kits.buy(Kit::Scout,true,true,wallet)==Purchase::Installed);
    assert(kits.buy(Kit::Fin,true,true,wallet)==Purchase::Installed);
    assert(wallet.balance()==0);
    assert(kits.boost(Kit::Scout)==1.20 && kits.boost(Kit::Fin)==1.25);
    std::ostringstream out;kits.write(out);
    assert(out.str()=="field_kits 1 7\n");
    std::istringstream in(out.str().substr(11));
    Locker recovered;assert(recovered.read(in)&&recovered.installed(Kit::Scout));
    for(const char* bad:{"1 -1","1 8","1 18446744073709551616","2 0","1 0 injected","1","1 2.5"}){
        std::istringstream error(bad);
        assert(!recovered.read(error) && recovered.installed(Kit::Scout));
    }
    std::ostringstream old;Locker{}.write(old);assert(old.str().empty());
    std::cout<<"PASS field kit installation, eligibility, duplicate guard and save validation\n";
}
