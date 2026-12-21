#include "../src/survey-navigation.hpp"
#include <cassert>
#include <iostream>
#include <limits>
int main(){
    using enum survey_nav::Turn;
    assert(survey_nav::steer({0,0,-13},0).turn==Ahead);
    assert(survey_nav::steer({13,0,0},0).turn==Right);
    assert(survey_nav::steer({-13,0,0},0).turn==Left);
    assert(survey_nav::steer({0,0,13},0).turn==Around);
    assert(survey_nav::steer({13,0,0},Pi/2).turn==Ahead);
    assert(survey_nav::steer({13,0,0},-3*Pi/2).turn==Ahead);
    assert(survey_nav::steer({0,-5,0},0).turn==Here);
    assert(survey_nav::steer({10,0,-10},0).degrees==45);
    // +/- zero on the axial component must not turn an ahead/around
    // instruction into a turn when heading wraps across the south meridian.
    for(const double signedZero:{0.,-0.}){
        assert(survey_nav::steer({signedZero,0,12},Pi).turn==Ahead);
        assert(survey_nav::steer({signedZero,0,12},-Pi).turn==Ahead);
        assert(survey_nav::steer({signedZero,0,12},signedZero).turn==Around);
    }
    const auto near=survey_nav::Chart::around({32,0,0},1);
    assert(near.half==8&&near.centerX==0&&near.locate({32,0,0}).x>.5);
    assert(near.locate({0,0,-32}).z<.5);
    for(const auto player:{Vec{4096,0,-7168},Vec{-4096,0,7168}}){
        const auto far=survey_nav::Chart::around(player,224);
        const auto self=far.locate(player,.02);
        assert(far.half==64&&self.inside&&self.x==.5&&self.z==.5);
        const auto route=far.route(player,{0,0,-7},.02);
        assert(!route.inside);
        assert(route.x>=.02&&route.x<=.98&&route.z>=.02&&route.z<=.98);
        assert((route.x<.5)==(player.x>0)&&(route.z<.5)==(player.z>0));
    }
    const Vec farPlayer{4096,0,4096};
    const auto far=survey_nav::Chart::around(farPlayer,128);
    const auto northeast=far.route(farPlayer,farPlayer+Vec{2048,0,-8192},.02);
    assert(!northeast.inside&&std::abs(northeast.z-.02)<1e-9);
    assert(std::abs(northeast.x-.62)<1e-9); // north edge, not the NE corner
    // Moving across the old cutover used to shift the entire chart nearly half
    // a panel in one step. It now moves smoothly along world axes.
    const auto eastBefore=survey_nav::Chart::around({1919.99,0,0},59);
    const auto eastAfter=survey_nav::Chart::around({1920.01,0,0},60);
    assert(std::abs(eastBefore.centerX-eastAfter.centerX)<.01);
    assert(eastBefore.locate({1919.99,0,0},.02).inside);
    assert(eastAfter.locate({1920.01,0,0},.02).inside);
    const auto smallExtent=survey_nav::Chart::around({768,0,1024},0);
    assert(smallExtent.locate({768,0,1024},.02).inside);

    // Route and point mapping must sanitize the same margins.
    assert(far.route(farPlayer,{9000,0,4096},1.).x==.51);
    assert(far.route(farPlayer,{9000,0,4096},-1.).x==1.);
    const double nan=std::numeric_limits<double>::quiet_NaN();
    const double inf=std::numeric_limits<double>::infinity();
    assert(far.route(farPlayer,{9000,0,4096},nan).x==1.);
    const auto badPosition=far.locate({inf,0,nan},.02);
    assert(!badPosition.inside&&badPosition.x==.5&&badPosition.z==.5);
    assert(survey_nav::Chart::around({inf,0,nan},nan).half==8.);
    assert(survey_nav::steer({13,0,0},nan).turn==Here);
    assert(survey_nav::steer({nan,0,0},0).degrees==0);
    const auto extremeFacing=survey_nav::steer({13,0,0},1.e55);
    const auto reducedFacing=survey_nav::steer({13,0,0},std::remainder(1.e55,2.*Pi));
    assert(extremeFacing.turn==reducedFacing.turn&&extremeFacing.degrees==reducedFacing.degrees);
    const double huge=std::numeric_limits<double>::max();
    const Vec extremePlayer{huge,0,huge},extremeDestination{-huge,0,-huge};
    const auto extremeChart=survey_nav::Chart::around(extremePlayer,huge);
    const auto extremeRoute=extremeChart.route(extremePlayer,extremeDestination,.02);
    assert(!extremeRoute.inside&&std::isfinite(extremeRoute.x)&&std::isfinite(extremeRoute.z));
    std::cout<<"PASS north-up chart, distant map recentering, clamped markers and relative heading\n";
}
