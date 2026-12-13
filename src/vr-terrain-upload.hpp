#pragma once
#include <algorithm>
#include <cstddef>
#include <span>

namespace scalevr {
// Group neighboring dirty cell IDs in place. One callback per contiguous
// range, with no duplicates or uploads of cells in the gaps.
template<class Upload>
void forEachTerrainUpload(std::span<int> cells,std::size_t cellCount,Upload&& upload){
    if(cells.empty()||!cellCount)return;
    if(!std::is_sorted(cells.begin(),cells.end()))std::sort(cells.begin(),cells.end());
    std::size_t first=0,end=0;
    for(int id:cells){
        if(id<0)continue;
        const auto cell=static_cast<std::size_t>(id);
        if(cell>=cellCount)break;
        if(cell<end)continue;
        if(cell==end&&end!=first){++end;continue;}
        if(end!=first)upload(first,end-first);
        first=cell;end=cell+1;
    }
    if(end!=first)upload(first,end-first);
}
}
