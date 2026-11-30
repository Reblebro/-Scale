#include "../src/gamepad-menu-nav.hpp"
#include <cassert>
#include <cmath>
#include <limits>

using gamepad::MenuDirection;
using gamepad::MenuNavigator;

int main(){
    MenuNavigator nav;
    auto step=[&](double x,double y,double dt=.016,bool active=true){
        return nav.step(x,y,false,false,false,false,dt,active);
    };
    // Menu entry: held gameplay movement cannot scroll a newly opened menu.
    assert(step(0,.93)==MenuDirection::None);
    assert(step(0,.93)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None); // neutral arms navigation
    assert(step(0,.80)==MenuDirection::Down);
    for(int i=0;i<4;++i)assert(step(0,.8,.05)==MenuDirection::None);
    int repeats=0;
    for(int i=0;i<10;++i)
        if(step(0,.8,.05)==MenuDirection::Down)++repeats;
    assert(repeats>=2 && repeats<=4); // deliberate auto-repeat, never per frame
    // Releasing the stick resets repeat timing.
    assert(step(0,0)==MenuDirection::None);
    assert(step(0,.8)==MenuDirection::Down);
    assert(step(.7,0)==MenuDirection::Right); // immediate direction change
    assert(step(-.7,0)==MenuDirection::Left);
    assert(step(0,-.8)==MenuDirection::Up);
    assert(step(.45,-.40)==MenuDirection::None); // stick hysteresis/dead zone
    assert(step(.8,-.9)==MenuDirection::Up); // diagonal resolves to dominant axis
    // The D-pad overrides stick movement and repeats at the same safe cadence.
    nav.reset();
    assert(nav.step(0,0,false,false,false,false,.016,true)==MenuDirection::None);
    assert(nav.step(.95,.95,true,false,false,false,.016,true)==MenuDirection::Up);
    assert(nav.step(0,0,false,false,false,false,.016,true)==MenuDirection::None);
    assert(nav.step(0,0,false,false,false,true,.016,true)==MenuDirection::Right);
    // Conflicting D-pad inputs do not navigate.
    assert(nav.step(0,0,true,true,false,false,.016,true)==MenuDirection::None);
    // Losing focus / leaving menu disarms: no accidental post-resume input.
    assert(step(.8,0,.016,false)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::Right);
    // Invalid sensor values / time steps cannot move the selection.
    const double nan=std::numeric_limits<double>::quiet_NaN();
    assert(step(nan,nan)==MenuDirection::None);
    assert(step(.8,0,nan)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::Right);
}
