#include "../src/survey-atlas.hpp"
#include <cassert>
#include <limits>
#include <iostream>

int main(){
    using namespace survey_atlas;
    assert(key({-5,2,7})==key({-5,0,7}));
    assert(chartable({-64,0,63})&&!chartable({64,0,0})&&!chartable({0,0,-65}));
    assert(classify(19.99).terrain==Terrain::Deep && classify(20).terrain==Terrain::Shallows);
    assert(classify(23.99).terrain==Terrain::Shallows && classify(24.).terrain==Terrain::Shore);
    assert(classify(27.).terrain==Terrain::Lowland && classify(48.).terrain==Terrain::Ridge);
    assert(classify(54.).terrain==Terrain::Summit);
    assert(classify(std::numeric_limits<double>::quiet_NaN()).terrain==Terrain::Lowland);
    constexpr auto seed=62108432;
    Atlas atlas;
    int budget=SampleBudget;
    for(int i=0;i<SampleBudget;++i)assert(atlas.tile({-i,0,0},seed,budget));
    assert(budget==0&&atlas.size()==SampleBudget);
    assert(!atlas.tile({1,0,0},seed,budget));
    assert(atlas.tile({0,4,0},seed,budget)&&budget==0);
    assert(!atlas.tile({64,0,0},seed,budget)&&atlas.size()==SampleBudget);
    budget=1;
    const auto* different=atlas.tile({0,0,0},seed+1,budget);
    assert(different&&atlas.size()==1&&budget==0);
    const auto base=sample({0,0,0},seed+1);
    for(int i=0;i<Edge*Edge;++i){
        assert((*different)[i].terrain==base[i].terrain && (*different)[i].band==base[i].band);
    }
    atlas.clear();assert(atlas.size()==0);
    std::cout<<"PASS Survey Atlas terrain thresholds, normalized keys, seed isolation and sampling budget\n";
}
