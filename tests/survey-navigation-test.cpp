#include "../src/survey-navigation.hpp"
#include <cassert>
#include <iostream>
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
    std::cout<<"PASS north-up chart, distant map recentering, clamped markers and relative heading\n";
}
