#include "../src/menu-hit-test.hpp"
#include <cassert>
#include <iostream>
#include <utility>
int main(){
    for(const auto& [width,height]: {std::pair{1280,720},std::pair{960,540},std::pair{2560,1440}}){
        for(int row=0;row<5;row++){
            const auto rectangle=menuui::pauseRow(row,width,height,true);
            assert(menuui::hitPause(rectangle.x+rectangle.w*.5f,rectangle.y+rectangle.h*.5f,width,height,true)==row);
        }
        const auto removed=menuui::pauseRow(5,width,height,true);
        assert(menuui::hitPause(removed.x+removed.w*.5f,removed.y+removed.h*.5f,width,height,true)==-1);
        for(int row=0;row<5;row++){
            const auto r=menuui::pauseRow(row,width,height,false);
            assert(menuui::hitPause(r.x+r.w*.5f,r.y+r.h*.5f,width,height,false)==row);
        }
        const auto s=menuui::scale(width,height);
        const auto x=(width-596*s)/2,y=(height-544*s)/2;
        for(const auto& [action,offsetY]: {std::pair{0,65.f},std::pair{1,103.f},std::pair{2,141.f},
                                          std::pair{3,179.f},std::pair{4,217.f},std::pair{5,255.f},
                                          std::pair{6,293.f},std::pair{7,331.f},
                                          std::pair{8,369.f},std::pair{9,413.f},
                                          std::pair{10,452.f},std::pair{11,490.f}})
            assert(menuui::hitSettingsHome(x+100*s,y+offsetY*s,width,height)==action);
        // Two-column material paging must begin with a left-column item and
        // keep the focused item visible, including partial final pages.
        for(int count=1;count<=48;++count)for(int cursor=0;cursor<count;++cursor){
            const int first=menuui::paletteFirst(cursor,count);
            assert(first>=0 && first%2==0);
            assert(first<=cursor && cursor<first+12);
        }
        // Crafting and material palette button surfaces must use exactly
        // their rendered geometry, with no collisions between adjacent tiles.
        for(int slot=0;slot<15;++slot){
            const auto box=menuui::craftRow(slot,width,height);
            const float cx=box.x+box.w*.5f,cy=box.y+box.h*.5f;
            assert(box.contains(cx,cy));
            for(int other=0;other<15;++other)
                if(slot!=other)assert(!menuui::craftRow(other,width,height).contains(cx,cy));
        }
        for(int slot=0;slot<12;++slot){
            const auto box=menuui::materialTile(slot,width,height);
            const float cx=box.x+box.w*.5f,cy=box.y+box.h*.5f;
            assert(box.contains(cx,cy));
            for(int other=0;other<12;++other)
                if(slot!=other)assert(!menuui::materialTile(other,width,height).contains(cx,cy));
        }
        // Every inventory tile is exactly where its raised selection is drawn.
        // Different columns must remain non-overlapping at every tested DPI.
        for(int slot=0;slot<48;++slot){
            const auto tile=menuui::inventoryTile(slot,width,height);
            const float cx=tile.x+tile.w*.5f,cy=tile.y+tile.h*.5f;
            assert(tile.contains(cx,cy));
            assert(!tile.contains(tile.x-1,cy));
            assert(!tile.contains(tile.x+tile.w+1,cy));
            for(int other=0;other<48;++other){
                if(other==slot)continue;
                const auto adjacent=menuui::inventoryTile(other,width,height);
                assert(!adjacent.contains(cx,cy));
            }
        }
        const auto home=menuui::homeDesktop(width,height);
        assert(home.contains(home.x+home.w*.5f,home.y+home.h*.5f));
        assert(!home.contains(home.x-1,home.y-1));
        assert(!home.contains(home.x+home.w+1,home.y+home.h+1));
        assert(menuui::hitPause(0,0,width,height,true)==-1);
    }
    // A non-standard high-DPI window also preserves Desktop hitboxes.
    const auto desktop=menuui::homeDesktop(1649,928);
    assert(desktop.contains(desktop.x+desktop.w*.5f,desktop.y+desktop.h*.5f));
    std::cout<<"PASS: pause, settings and Desktop mouse targets at multiple DPIs\n";
}
