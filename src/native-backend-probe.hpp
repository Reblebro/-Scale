#pragma once
// Direct3D hardware-API probes. These determine whether Windows can create
// a D3D11 or D3D12 device; they do NOT implement !Scale's scene renderer.
// Dynamically loading the DLLs avoids new mandatory linker dependencies.
#include <ostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if defined(__has_include) && __has_include(<d3d11.h>) && __has_include(<d3d12.h>)
#include <d3d11.h>
#include <d3d12.h>
#define SCALE_HAVE_D3D_HEADERS 1
#endif
#endif
namespace nativebackend {
inline void report(std::ostream& out){
#ifdef SCALE_HAVE_D3D_HEADERS
    HMODULE dx11=LoadLibraryW(L"d3d11.dll");
    if(dx11){
        const auto create=reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(dx11,"D3D11CreateDevice"));
        if(create){
            ID3D11Device* device=nullptr;
            ID3D11DeviceContext* context=nullptr;
            D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
            const HRESULT status=create(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,
                D3D11_SDK_VERSION,&device,nullptr,&context);
            out<<"D3D11 hardware device: "<<(SUCCEEDED(status)?"available":"unavailable")
               <<" (scene renderer still unported)\n";
            if(context)context->Release();
            if(device)device->Release();
        }else out<<"D3D11 runtime entry point: unavailable\n";
        FreeLibrary(dx11);
    }else out<<"D3D11 runtime: unavailable\n";
    HMODULE dx12=LoadLibraryW(L"d3d12.dll");
    if(dx12){
        const auto create=reinterpret_cast<decltype(&D3D12CreateDevice)>(GetProcAddress(dx12,"D3D12CreateDevice"));
        if(create){
            ID3D12Device* device=nullptr;
            const HRESULT status=create(nullptr,D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),
                reinterpret_cast<void**>(&device));
            out<<"D3D12 hardware device: "<<(SUCCEEDED(status)?"available":"unavailable")
               <<" (device probe only; actual startup Present required)\n";
            if(device)device->Release();
        }else out<<"D3D12 runtime entry point: unavailable\n";
        FreeLibrary(dx12);
    }else out<<"D3D12 runtime: unavailable\n";
#elif defined(_WIN32)
    out<<"Direct3D hardware probe unavailable (Windows SDK headers missing at compile time)\n";
#else
    out<<"Direct3D 11/12: Windows-only APIs (not available on Linux)\n";
#endif
}
} // namespace nativebackend
