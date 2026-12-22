#pragma once
// Keep SDK SDL types confined to one Windows translation unit; the game
// uses its existing SDL ABI declarations elsewhere.
struct SDL_Window;
namespace dxsdl {
void* hwnd(SDL_Window* window) noexcept;
bool drawable(SDL_Window* window,int& width,int& height) noexcept;
}
