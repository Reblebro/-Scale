#pragma once
#include "menu-hit-test.hpp"
#include <array>

namespace field_ui {
using menuui::Rect;
enum class Page { Map, Journal, Workshop, Dispatch };
enum class Direction { Previous, Next, Cycle };
inline Page adjacent(Page page,Direction move){
    const int n=static_cast<int>(page);
    return static_cast<Page>(move==Direction::Cycle?(n+1)%4:
                             std::clamp(n+(move==Direction::Next?1:-1),0,3));
}
inline constexpr std::array names{"Map","Journal","Workshop","Dispatch"};
struct Panel {
    Rect frame;
    float s;
    Rect at(float x,float y,float w,float h) const {
        return {frame.x+x*s,frame.y+y*s,w*s,h*s};
    }
    Rect tab(int n) const {
        const float width=frame.w/s<500.f?72.f:96.f;
        return at(16+(width+8)*n,53,width,26);
    }
    Rect close() const {return at(frame.w/s-92,53,76,26);}
    Rect scoutButton() const {return at(frame.w/s-161,frame.h/s-97,144,25);}
    Rect chart(bool tabs) const {
        return at(18,tabs?91.f:51.f,frame.w/s-36,frame.w/s-36);
    }
    Rect waypointButton(int column) const {
        return at(18+136*column,frame.h/s-72,125,25);
    }
    Rect zoomButton() const {return at(frame.w/s-151,frame.h/s-72,133,25);}
    Rect row(int n,Page page) const{
        if(page==Page::Dispatch||page==Page::Workshop)return at(18+(n%2)*288,109+(n/2)*50,282,45);
        return page==Page::Journal?at(18,109+n*47,frame.w/s-36,42):
             at(18,109+n*56,frame.w/s-36,51);
    }
    Rect button(Page page) const {
        return at(frame.w/s-184,page==Page::Journal?400:page==Page::Dispatch?379:323,166,29);
    }
};
inline Panel panel(Page page,int width,int height,bool scout=false,bool tabs=true){
    const float w=page==Page::Map?438.f:606.f;
    const float h=page==Page::Map?(tabs?(scout?642.f:617.f):(scout?484.f:462.f)):
        page==Page::Journal?458.f:page==Page::Dispatch?432.f:379.f;
    const float s=std::max(.0001f,std::min({2.2f,width/1280.f,height/720.f,
                     float(std::max(1,width-12))/(w+10),float(std::max(1,height-12))/(h+12)}));
    return {{(width-w*s)*.5f,(height-h*s)*.5f,w*s,h*s},s};
}
}
