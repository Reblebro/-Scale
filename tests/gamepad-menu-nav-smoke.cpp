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
    // A D-pad tap does not arm the stick's lower release threshold.
    // The stick has never crossed its .55 activation threshold here.
    nav.reset();
    assert(step(0,0)==MenuDirection::None);
    assert(nav.step(.51,0,false,false,false,true,.016,true)==MenuDirection::Right);
    for(int i=0;i<16;++i)assert(step(.51,0,.05)==MenuDirection::None);
    assert(step(.65,0)==MenuDirection::Right);
    // An already-deliberate stick and D-pad in the same direction should
    // hand off without a fresh selection edge.
    nav.reset();
    assert(step(0,0)==MenuDirection::None);
    assert(nav.step(.8,0,false,false,false,true,.016,true)==MenuDirection::Right);
    assert(step(.8,0)==MenuDirection::None);
    // Conflicting D-pad inputs do not navigate.
    assert(nav.step(0,0,true,true,false,false,.016,true)==MenuDirection::None);
    // Opposing D-pad keys must neither fall through to the analog stick nor
    // look like a neutral sample during the menu's entry lock.
    nav.reset();
    assert(nav.step(.9,0,false,false,true,true,.016,true)==MenuDirection::None);
    assert(nav.step(.9,0,false,false,false,true,.016,true)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(nav.step(.9,0,true,true,false,false,.016,true)==MenuDirection::None);
    assert(step(.9,0)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.57,0)==MenuDirection::Right);
    // Moderate analog noise around the activation threshold and around a
    // near-diagonal must not create new direction edges.
    assert(step(.53,0)==MenuDirection::None);
    assert(step(.57,0)==MenuDirection::None);
    assert(step(.70,.72)==MenuDirection::None);
    assert(step(.61,.82)==MenuDirection::Down);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.57,0)==MenuDirection::Right);
    // At steady rates repeat count should follow wall time, not how .12
    // seconds happens to divide into the rendering frame interval.
    auto repeatCount=[](int hz){
        MenuNavigator n;
        const double dt=1.0/hz;
        n.step(0,0,false,false,false,false,dt,true);
        assert(n.step(0,.8,false,false,false,false,dt,true)==MenuDirection::Down);
        int result=0;
        for(int i=0;i<hz*3;++i)
            if(n.step(0,.8,false,false,false,false,dt,true)==MenuDirection::Down)++result;
        return result;
    };
    assert(repeatCount(24)==23 && repeatCount(30)==23 &&
           repeatCount(60)==23 && repeatCount(144)==23);
    // Losing focus / leaving menu disarms: no accidental post-resume input.
    assert(step(.8,0,.016,false)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::Right);
    // Invalid sensor values / time steps cannot move the selection.
    const double nan=std::numeric_limits<double>::quiet_NaN();
    nav.reset();
    assert(step(nan,nan)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::None); // bad input didn't arm navigation
    assert(step(.52,0)==MenuDirection::None); // a partially held stick didn't arm it either
    assert(step(.8,0)==MenuDirection::None);
    assert(step(.8,0,nan)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::None);
    assert(step(0,0)==MenuDirection::None);
    assert(step(.8,0)==MenuDirection::Right);
}
