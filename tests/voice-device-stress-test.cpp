#include "../src/voice-device-proof.hpp"
int main(){
#ifdef _WIN32
    SDL_SetMainReady();
#endif
    return scale::voice::dummyDeviceProof()?0:2;
}
