#include "../src/vr-terrain-upload.hpp"
#include "../src/vr-world.hpp"
#include <cassert>
#include <climits>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>

using namespace scalevr;
struct CellRange {
    std::size_t first,count;
    bool operator==(const CellRange&)const=default;
};

std::vector<CellRange> spans(std::vector<int> ids,std::size_t count){
    std::vector<CellRange> result;
    forEachTerrainUpload(ids,count,[&](auto first,auto length){result.push_back({first,length});});
    return result;
}

int main(){
    constexpr std::size_t cells=GridSide*GridSide;
    assert(spans({},cells).empty());
    assert(spans({0,-1,INT_MAX},0).empty());
    assert((spans({INT_MAX,7,6,2,-1,6,0,1,7,8,11},11)==
            std::vector<CellRange>{{0,3},{6,3}}));
    assert((spans({0,0,1,63,64,65},cells)==std::vector<CellRange>{{0,2},{63,3}}));
    std::vector<int> all(cells);
    std::iota(all.begin(),all.end(),0);
    assert((spans(all,cells)==std::vector<CellRange>{{0,cells}}));

    LabWorld w;
    const int cell=(5+TerrainRadius-1)*GridSide+(5+TerrainRadius-1);
    const std::vector<CellRange> editRanges{{std::size_t(cell),2},{std::size_t(cell+GridSide),2}};
    for(int i=1;i<=2;++i){
        assert(w.edit({5,0,5},-1,{0,0,0}));
        assert(w.dirtyCells.size()==std::size_t(i*4));
        assert(spans(w.dirtyCells,cells)==editRanges);
    }

    constexpr std::size_t vertices=6;
    std::vector<int> mesh(cells*vertices);
    std::iota(mesh.begin(),mesh.end(),1);
    std::mt19937 rng(0x5CA1E);
    std::uniform_int_distribution<int> cellId(-10,int(cells)+10);
    for(int run=0;run<250;++run){
        std::vector<int> input(std::size_t(run)*3);
        for(auto& i:input)i=cellId(rng);
        // Verify both paths leave identical final buffers and no gap, overlap,
        // or out-of-bounds copy occurs.
        std::vector<int> before(mesh.size(),-1),after=before;
        for(int i:input)if(i>=0&&std::size_t(i)<cells)
            std::copy_n(mesh.begin()+i*vertices,vertices,before.begin()+i*vertices);
        std::size_t last=0,callCount=0;
        forEachTerrainUpload(input,cells,[&](auto first,auto len){
            assert(len>0&&first+len<=cells);
            assert(!callCount||first>last);
            std::copy_n(mesh.begin()+first*vertices,len*vertices,after.begin()+first*vertices);
            last=first+len;++callCount;
        });
        assert(before==after&&callCount<=input.size());
    }
    std::cout<<"PASS terrain buffer equivalence and bounds: 4 uploads to 2 per edit, 8 to 2 for overlapping edits, 4096 to 1 for contiguous cells\n";
}
