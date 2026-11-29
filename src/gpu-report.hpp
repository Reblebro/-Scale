#pragma once
// A hardware-readable graphics report. Invoked with an actual OpenGL context,
// before the world bundle is loaded, to diagnose Windows RTX 5060 systems.
#include "platform.hpp"
#include <ostream>
#include <string>
#include <algorithm>

namespace graphicsbackend {
inline void reportOpenGL(std::ostream& output){
    using GetString=const unsigned char*(*)(unsigned int);
    using GetInteger=void(*)(unsigned int,int*);
    const auto glString=reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    const auto glInteger=reinterpret_cast<GetInteger>(SDL_GL_GetProcAddress("glGetIntegerv"));
    const auto get=[&](unsigned int field)->std::string{
        if(!glString)return "unavailable";
        const unsigned char* value=glString(field);
        if(!value)return "unavailable";
        std::string text=reinterpret_cast<const char*>(value);
        text.erase(std::remove(text.begin(),text.end(),'\n'),text.end());
        return text.substr(0,240);
    };
    const auto integer=[&](unsigned int field)->int{
        int result=0;
        if(glInteger)glInteger(field,&result);
        return result;
    };
    const auto vendor=get(0x1f00);
    const auto renderer=get(0x1f01);
    output<<"!Scale graphics diagnostics (actual OpenGL context)\n"
        <<"GL_VENDOR: "<<vendor<<"\n"
        <<"GL_RENDERER: "<<renderer<<"\n"
        <<"GL_VERSION: "<<get(0x1f02)<<"\n"
        <<"GLSL_VERSION: "<<get(0x8b8c)<<"\n"
        <<"Max texture size: "<<integer(0x0d33)<<"\n"
        <<"Max framebuffer samples: "<<integer(0x8d57)<<"\n";
    if(renderer.find("5060")!=std::string::npos){
        output<<"RTX 5060 detected in GL renderer; optional OpenGL profile available.\n";
    }else{
        output<<"RTX 5060 NOT identified in active OpenGL renderer.\n";
    }
    output<<"Native RTX rays: inactive (no Vulkan/D3D renderer)\n"
          <<"NVIDIA DLSS inference: inactive (no NGX/Streamline backend)\n"
          <<"Current spatial scale/sharpen: not NVIDIA DLSS\n";
}
}
