#include "../src/render.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
int main(){
    namespace fs=std::filesystem;
    const auto dir=fs::temp_directory_path()/"scale-graphics-backend-smoke";
    fs::create_directories(dir);
    const auto file=dir/"graphics.txt";
    GraphicsOptions requested;
    for(int backend=0;backend<4;backend++){
        requested.backend=backend;
        requested.preset(0);assert(requested.backend==backend);
        requested.preset(3);assert(requested.backend==backend);
        requested.save(file);
        GraphicsOptions loaded;loaded.load(file);
        assert(loaded.backend==backend);
        const std::array<std::string,4> names={"OpenGL 3.3","Vulkan/Zink","DX11 preview","DX12 experimental"};
        assert(loaded.label(18)==names[backend]);
    }
    {std::ofstream old(file);old<<"SCALE_GRAPHICS 3\n";
     for(int i=0;i<18;i++)old<<GraphicsOptions{}.value(i)<<' ';
     old<<"1\n";}
    GraphicsOptions v3;v3.load(file);assert(v3.backend==1);
    {std::ofstream old(file);old<<"SCALE_GRAPHICS 2\n";
     for(int i=0;i<18;i++)old<<GraphicsOptions{}.value(i)<<' ';
     old<<'\n';}
    GraphicsOptions v2;v2.load(file);assert(v2.backend==0 && v2.resolution==100);
    {std::ofstream old(file);old<<"SCALE_GRAPHICS 1\n";
     for(int i=0;i<12;i++)old<<GraphicsOptions{}.value(i)<<' ';
     old<<'\n';}
    GraphicsOptions v1;v1.load(file);assert(v1.backend==0 && v1.resolution==100);
    v1.adjust(18,1);assert(v1.backend==1);
    v1.adjust(18,1);assert(v1.backend==2);
    v1.adjust(18,1);assert(v1.backend==3);
    v1.adjust(18,1);assert(v1.backend==3);
    fs::remove(file);fs::remove(dir);
    std::cout<<"PASS: graphics legacy schemas and current exact backend choices; all four requested API selections roundtrip and presets preserve choice\n";
}
