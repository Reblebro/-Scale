#include "../src/goblin-foot-ik.hpp"
#include <cassert>
#include <iostream>

int main(){
    constexpr double upper=.29,lower=.265;
    constexpr Vec hip{.04,.65,0};
    int checks=0;
    for(bool right:{false,true}){
        const double sign=right?1.:-1.;
        // Exact collinearity with the preferred knee direction (incl. rear)
        // must not inflate a thigh or shin, even on extreme ledges.
        for(double direction:{1.,-1.})for(double perturbation:{0.,1e-6,.004}){
            const Vec wish=hip+Vec{direction*sign*.04,perturbation,direction*.36};
            const auto p=goblin_foot::solve(hip,wish,upper,lower,right);
            assert(length(p.ankle-wish)<1e-9);
            assert(std::abs(length(p.knee-hip)-upper)<1e-9);
            assert(std::abs(length(p.ankle-p.knee)-lower)<1e-9);
            checks+=3;
        }
        for(const Vec wish:{hip,hip+Vec{0,0,50},hip+Vec{0,-.45,0},hip+Vec{.23,-.32,.14}}){
            const auto p=goblin_foot::solve(hip,wish,upper,lower,right);
            assert(std::abs(length(p.knee-hip)-upper)<1e-9);
            assert(std::abs(length(p.ankle-p.knee)-lower)<1e-9);
            checks+=2;
        }
    }
    std::cout<<"PASS "<<checks<<" planted-ankle and preserved leg-length checks\n";
}
