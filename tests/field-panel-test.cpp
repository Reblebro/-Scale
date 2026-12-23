#include "../src/field-panel.hpp"
#include <cassert>
#include <iostream>

int main(){
    using enum field_ui::Page;
    using enum field_ui::Direction;
    assert(field_ui::adjacent(Map,Previous)==Map);
    assert(field_ui::adjacent(Map,Next)==Journal);
    assert(field_ui::adjacent(Journal,Previous)==Map);
    assert(field_ui::adjacent(Journal,Next)==Workshop);
    assert(field_ui::adjacent(Workshop,Next)==Dispatch);
    assert(field_ui::adjacent(Dispatch,Next)==Dispatch);
    assert(field_ui::adjacent(Dispatch,Cycle)==Map);
    const auto inside=[](menuui::Rect a,menuui::Rect b){
        return a.x>=b.x&&a.y>=b.y&&a.x+a.w<=b.x+b.w+.01f&&a.y+a.h<=b.y+b.h+.01f;
    };
    for(const auto& window:{std::pair{320,180},std::pair{640,480},
                          std::pair{1280,720},std::pair{1920,1080},
                          std::pair{2560,1440},std::pair{800,1440}}){
        const auto [w,h]=window;
        for(const auto page:{Map,Journal,Workshop,Dispatch}){
            const auto view=field_ui::panel(page,w,h,true);
            const menuui::Rect screen{0,0,float(w),float(h)};
            assert(inside(view.frame,screen));
            for(int i=0;i<4;++i){
                const auto tab=view.tab(i);
                assert(inside(tab,view.frame));
                assert(!view.close().contains(tab.x+tab.w*.5f,tab.y+tab.h*.5f));
                for(int j=0;j<i;++j)assert(!view.tab(j).contains(tab.x+tab.w*.5f,tab.y+tab.h*.5f));
            }
            if(page==Map){
                const auto plot=view.chart(true),place=view.waypointButton(0),clear=view.waypointButton(1),
                    scout=view.scoutButton();
                const auto zoom=view.zoomButton();
                for(const auto r:{plot,place,clear,scout,zoom})assert(inside(r,view.frame));
                assert(clear.x+clear.w<zoom.x);
                assert(plot.y+plot.h<scout.y&&scout.y+scout.h<=place.y+.01f);
                assert(place.x+place.w<clear.x);
                continue;
            }
            const auto action=view.button(page);
            assert(inside(action,view.frame));
            for(int i=0;i<(page==Dispatch?8:page==Journal?4:6);++i){
                const auto row=view.row(i,page);
                assert(inside(row,view.frame));
                assert(row.y+row.h<action.y);
                for(int j=0;j<i;++j){const auto prior=view.row(j,page);assert(!prior.contains(row.x+row.w*.5f,row.y+row.h*.5f));}
            }
        }
    }
    std::cout<<"PASS survey tabs, intentional row/action hit targets and six drawable sizes\n";
}
