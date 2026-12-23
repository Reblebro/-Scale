#include "../src/vr-openxr-pc.hpp"
#if defined(_WIN32) && defined(SCALE_ENABLE_OPENXR)
void instantiate(scalevr::PcOpenXr& xr){
    xr.events([]{});
    if(xr.running())xr.render([](auto,auto){},[](auto,auto,ID3D12Resource*,auto,auto){},[]{});
}
#endif
int main(){return 0;}
