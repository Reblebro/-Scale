#include "dx-native.hpp"
#include "render-command-packet.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <type_traits>
int main(){
    static_assert(!std::is_copy_constructible_v<dxnative::LiveSurface>);
    dxnative::LiveSurface surface(nullptr);
    assert(!surface.available());
    assert(!surface.resize(1280,720));
    renderpacket::Frame f;
    std::ostringstream log;
    const auto result=surface.submit(f,log);
    assert(result.status==dxnative::LiveStatus::Unavailable);
    assert(!result.detail.empty()&&!result.sky&&!result.post&&!result.hud);
    std::cout<<"PASS native live API rejects invalid HWND or unavailable platform without a device\n";
}
