#pragma once
#include <algorithm>
// Shared pixel-space menu geometry for drawing, mouse input and smoke tests.
// Coordinates are drawable pixels; SDL window coordinates must be scaled
// before being passed here on high-DPI displays.
namespace menuui {
struct Rect {float x{},y{},w{},h{};
    bool contains(float px,float py) const {return px>=x && px<x+w && py>=y && py<y+h;}
};
inline float scale(int width,int height){
    if(width<=0 || height<=0)return 0.f;
    // The lower scale floor clipped the shared panels on compact windows.
    return std::min({width/1280.0f,height/720.0f,2.2f});
}
inline Rect pauseRow(int row,int width,int height,bool hasWorld){
    const float s=scale(width,height),w=440*s,h=(hasWorld?300:263)*s;
    const float x=(width-w)/2,y=(height-h)/2;
    return {x+17*s,y+(52+35*row)*s,w-34*s,35*s};
}
// 0 Resume, 1 Camp, 2 Settings, 3 Fullscreen, 4 Main Menu.
// For direct-save sessions without a world-picker, row 4 is Desktop instead.
// -1 means no action. Saving happens before either exit, never in the label.
inline int hitPause(float x,float y,int width,int height,bool hasWorld){
    for(int row=0;row<5;++row)
        if(pauseRow(row,width,height,hasWorld).contains(x,y))return row;
    return -1;
}
// Keep two-column palettes aligned to complete rows, even when the final
// page has fewer than twelve items. This same window is used by hit testing
// and drawing so the focused tile never moves to the opposite column.
inline int paletteFirst(int selected,int count){
    if(count<=12)return 0;
    const int last=((count-12+1)/2)*2;
    return std::clamp((selected/2-3)*2,0,last);
}
inline Rect coopPauseButton(int width,int height,bool hasWorld){
    const float s=scale(width,height),h=(hasWorld?300:263)*s;
    return {width*.5f+232*s,(height-h)*.5f+52*s,220*s,50*s};
}
// Both crafting and the two-column build palette use the same geometry for
// rendering and input. The raised face is decorative; hitboxes stay stable.
inline Rect craftRow(int visibleRow,int width,int height){
    const float s=scale(width,height),w=740*s,h=575*s;
    const float x=(width-w)*.5f,y=(height-h)*.5f;
    return {x+17*s,y+(86+visibleRow*27)*s,w-34*s,26*s};
}
inline Rect materialTile(int visibleIndex,int width,int height){
    const float s=scale(width,height),w=590*s,h=407*s;
    const float x=(width-w)*.5f,y=(height-h)*.5f;
    return {x+(21+(visibleIndex%2)*277)*s,
            y+(87+(visibleIndex/2)*36)*s,262*s,31*s};
}
// The inventory's three-column, sixteen-row pages share pixel-perfect
// hitboxes with rendering. Never include the decorative raised shadow.
inline Rect inventoryTile(int slot,int width,int height){
    const float s=scale(width,height),w=656*s,h=515*s;
    const float x=(width-w)*.5f,y=(height-h)*.5f;
    const int column=std::clamp(slot,0,47)/16;
    const int row=std::clamp(slot,0,47)%16;
    return {x+(23+column*208)*s,y+(63+row*25)*s,197*s,23*s};
}
// World-select home screen uses a different 1280x720 logical canvas from
// the in-game pause menu. Keep Desktop rendering and clicks on one hitbox.
inline Rect homeDesktop(int width,int height){
    const float s=std::max(.35f,std::min(width/1280.0f,height/720.0f));
    const float baseX=(width-1280*s)*.5f,baseY=(height-720*s)*.5f;
    return {baseX+51*s,baseY+657*s,144*s,36*s};
}
inline Rect homeCoop(int width,int height){
    const auto r=homeDesktop(width,height);
    return {r.x+r.w+17*(r.w/144.f),r.y,165*(r.w/144.f),r.h};
}
inline Rect settingsHomeRow(int row,int width,int height){
    const float s=scale(width,height),w=596*s,h=582*s;
    const float left=(width-w)/2,top=(height-h)/2;
    const float y=row<9?52+38*row:401+39*(row-9)-(row==11?1:0);
    return {left+17*s,top+y*s,w-34*s,(row<9?36.f:34.f)*s};
}
inline int hitSettingsHome(float x,float y,int width,int height){
    for(int row=0;row<13;++row)
        if(settingsHomeRow(row,width,height).contains(x,y))return row;
    return -1;
}
} // namespace menuui
