#include "dx-sdl-window.hpp"
#ifdef _WIN32
#define SDL_MAIN_HANDLED
#include <SDL_syswm.h>
namespace dxsdl {
void* hwnd(SDL_Window* window) noexcept {
    if(!window)return nullptr;
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if(SDL_GetWindowWMInfo(window,&info)!=SDL_TRUE||info.subsystem!=SDL_SYSWM_WINDOWS)
        return nullptr;
    return info.info.win.window;
}
bool drawable(SDL_Window* window,int& width,int& height) noexcept {
    width=height=0;
    const auto w=static_cast<HWND>(hwnd(window));
    if(!w)return false;
    RECT r{};
    if(!GetClientRect(w,&r))return false;
    width=int(r.right-r.left);height=int(r.bottom-r.top);
    return true;
}
}
#else
namespace dxsdl {
void* hwnd(SDL_Window*) noexcept{return nullptr;}
bool drawable(SDL_Window*,int& width,int& height) noexcept{width=height=0;return false;}
}
#endif
