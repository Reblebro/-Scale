#pragma once
#include "lifebloom-progression.hpp"
#include <array>
#include <string>
#include <string_view>

namespace fieldkit {
enum class Kit { Trail, Fin, Scout };
struct Plan {
    std::string_view name,description;
    double multiplier;
};
inline constexpr std::array Plans{
    Plan{"Trail Cleats","Grounded sprint: +18% speed at full scale.",1.18},
    Plan{"Current Fins","Swim: +25% thrust at full scale. Drift is unchanged.",1.25},
    Plan{"Scout Impeller","Piloted scout: +20% horizontal thrust.",1.20}
};
inline constexpr int Count=static_cast<int>(Plans.size()),Cost=18;
enum class Purchase{ Installed, Unknown, AlreadyInstalled, CampOnly, NeedsStory, NeedsCredits };
class Locker{
    unsigned installed_{};
public:
    bool installed(Kit k) const noexcept {
        const int n=int(k);
        return n>=0 && n<Count && (installed_&(1u<<unsigned(n)));
    }
    double boost(Kit k) const noexcept {
        return installed(k)?Plans[std::size_t(k)].multiplier:1.;
    }
    Purchase available(Kit k,bool service,bool story,const lifebloom::Progression& wallet) const noexcept {
        const int id=int(k);
        if(id<0||id>=Count)return Purchase::Unknown;
        if(installed(k))return Purchase::AlreadyInstalled;
        if(!service)return Purchase::CampOnly;
        if(!story)return Purchase::NeedsStory;
        if(wallet.balance()<Cost)return Purchase::NeedsCredits;
        return Purchase::Installed;
    }
    Purchase buy(Kit k,bool service,bool story,lifebloom::Progression& wallet) noexcept {
        const auto status=available(k,service,story,wallet);
        if(status!=Purchase::Installed)return status;
        if(!wallet.spend(Cost))return Purchase::NeedsCredits;
        installed_|=1u<<unsigned(k);
        return Purchase::Installed;
    }
    void write(std::ostream& out) const { if(installed_)out<<"field_kits 1 "<<installed_<<'\n'; }
    bool read(std::istream& in){
        int version=0,mask=0;
        std::string extra;
        if(!(in>>version>>mask)||version!=1||mask<0||mask>=(1<<Count)||in>>extra)return false;
        installed_=static_cast<unsigned>(mask);
        return true;
    }
};
inline double trailMultiplier(const Locker& kit,double scale,bool grounded,bool flying,bool crouch,bool brisk){
    return scale==1.&&grounded&&!flying&&!crouch&&brisk?kit.boost(Kit::Trail):1.;
}
}
