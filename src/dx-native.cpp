#include "dx-native.hpp"
#include "dx-geometry-bridge.hpp"
#include "dx-preview-scene.hpp"
#include "dx-frame.hpp"
#include "dx-material-atlas.hpp"
#include "dx-texture-upload.hpp"
#include <ostream>
#include <exception>
namespace dxnative {
int reportScene(std::ostream& log){
    try{
        const auto& scene=dxscene::previewScene();
        log<<"DirectX shared scene: "<<scene.packets.size()<<" draw packets, "
           <<scene.mesh.vertices.size()<<" unique vertices, "
           <<scene.mesh.indices.size()/3<<" triangles, "
           <<scene.sourceTriangleVertices<<" source vertices, "
           <<(scene.mesh.vertices.size()*sizeof(dxbridge::Vertex)+
              scene.mesh.indices.size()*sizeof(std::uint32_t))
           <<" estimated GPU geometry bytes\n";
        for(const float t:{0.f,9.f,18.f}){
            const auto visibility=dxscene::collect(scene,dxframe::previewView(t),960,540);
            log<<"Camera t="<<t<<"s: "<<visibility.visiblePackets.size()
               <<" visible packets, "<<visibility.culledPackets<<" culled, "
               <<visibility.visibleTriangles<<" visible triangles\n";
        }
        return 0;
    }catch(const std::exception& e){
        log<<"DirectX scene preparation failed: "<<e.what()<<"\n";
        return 1;
    }
}
}
#ifndef _WIN32
namespace dxnative {
int runPreview(const Options&,std::ostream& log){
    log<<"Native Direct3D preview requires Windows. Game rendering remains OpenGL on Linux.\n";
    return 2;
}
}
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
#include <climits>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <algorithm>
#undef near
#undef far
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT kBufferCount=2;
constexpr DXGI_FORMAT kPixelFormat=DXGI_FORMAT_R8G8B8A8_UNORM;
using Vertex=dxbridge::Vertex;
// Preview materials use real !Scale CPU Geometry, with a camera, sky, fog and
// sun lighting supplied by View. This is NOT the full game world renderer.
const dxbridge::IndexedResult& previewMesh(){
    return dxscene::previewScene().mesh;
}
constexpr const char* shaderSource=R"HLSL(
Texture2D materialAtlas : register(t0);
SamplerState materialSampler : register(s0);
cbuffer SceneFrame : register(b0) {
    row_major float4x4 viewProjection;
    float4 cameraAndTime;
    float4 sunAndAmbient;
    float4 fogAndExposure;
    float4 skyColor;
};
struct VSInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float material : TEXCOORD1;
    float3 color : COLOR;
};
struct PSInput {
    float4 position : SV_POSITION;
    float3 world : TEXCOORD2;
    float3 normal : TEXCOORD3;
    float2 uv : TEXCOORD0;
    nointerpolation float material : TEXCOORD1;
    float3 color : COLOR;
};
PSInput VSMain(VSInput input) {
    PSInput output;
    output.position=mul(float4(input.position,1.0),viewProjection);
    output.world=input.position;
    output.normal=input.normal;
    output.uv=input.uv;
    output.material=input.material;
    output.color=input.color;
    return output;
}
float4 PSMain(PSInput input) : SV_TARGET {
    float3 n=normalize(input.normal);
    float sunlight=saturate(dot(n,normalize(sunAndAmbient.xyz)));
    float3 bounce=lerp(float3(0.68,0.59,0.51),float3(0.80,0.88,0.98),0.5+0.5*n.y);
    float light=sunAndAmbient.w+(1.0-sunAndAmbient.w)*sunlight;
    // Four-by-four atlas of preview material tiles. Stay away from the tile
    // edges to prevent linear-filter bleed into a neighboring material.
    uint material=(uint)abs(input.material)%16;
    float2 tile=float2(material%4,material/4);
    float2 atlasUV=(tile+0.05+0.90*frac(input.uv))/4.0;
    float3 tex=materialAtlas.Sample(materialSampler,atlasUV).rgb;
    float3 color=saturate(input.color*lerp(float3(1,1,1),tex,0.55)*bounce*light);
    float fogDistance=length(input.world-cameraAndTime.xyz);
    float fog=saturate((fogDistance-fogAndExposure.x)/max(0.01,fogAndExposure.y-fogAndExposure.x));
    color=lerp(color,skyColor.rgb,fog);
    return float4(color,1.0);
}
)HLSL";
void check(HRESULT hr,const char* where){
    if(SUCCEEDED(hr))return;
    std::ostringstream msg;msg<<where<<" failed (HRESULT 0x"<<std::hex<<std::uppercase<<static_cast<unsigned>(hr)<<")";
    throw std::runtime_error(msg.str());
}
ComPtr<ID3DBlob> compile(const char* entry,const char* profile){
    ComPtr<ID3DBlob> shader,errors;
    const HRESULT hr=D3DCompile(shaderSource,std::strlen(shaderSource),"scale-dx-preview",nullptr,nullptr,
        entry,profile,D3DCOMPILE_ENABLE_STRICTNESS,0,&shader,&errors);
    if(FAILED(hr)){
        const auto details=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):std::string{};
        throw std::runtime_error(std::string("HLSL compile ")+entry+": "+details);
    }
    return shader;
}
ComPtr<IDXGIFactory4> makeFactory(){
    ComPtr<IDXGIFactory4> f;
    check(CreateDXGIFactory2(0,IID_PPV_ARGS(&f)),"CreateDXGIFactory2");
    return f;
}
bool supports(IDXGIAdapter1* adapter,dxlifecycle::Api api){
    if(api==dxlifecycle::Api::D3D11){
        ComPtr<ID3D11Device> dev;
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        return SUCCEEDED(D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
            D3D11_SDK_VERSION,&dev,nullptr,nullptr));
    }
    ComPtr<ID3D12Device> dev;
    return SUCCEEDED(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
}
ComPtr<IDXGIAdapter1> findAdapter(IDXGIFactory4* factory,dxlifecycle::Api api,bool software,std::ostream& log){
    if(software){
        ComPtr<IDXGIAdapter> warp;
        check(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"EnumWarpAdapter");
        ComPtr<IDXGIAdapter1> result;
        check(warp.As(&result),"WARP adapter interface");
        if(!supports(result.Get(),api))throw std::runtime_error("WARP does not support the requested Direct3D version");
        log<<"DirectX adapter: WARP software rasterizer (explicit request)\n";
        return result;
    }
    ComPtr<IDXGIAdapter1> best;
    SIZE_T bestMemory=0;
    UINT selected=0;
    // Enumerating only the first DXGI adapter can choose an unsupported iGPU
    // while a capable dGPU exists. Prefer a supported high-memory GPU instead.
    for(UINT i=0;;++i){
        ComPtr<IDXGIAdapter1> a;
        const HRESULT hr=factory->EnumAdapters1(i,&a);
        if(hr==DXGI_ERROR_NOT_FOUND)break;
        check(hr,"EnumAdapters1");
        DXGI_ADAPTER_DESC1 desc{};
        if(FAILED(a->GetDesc1(&desc)) || (desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))continue;
        if(!supports(a.Get(),api))continue;
        if(!best || desc.DedicatedVideoMemory>bestMemory){
            selected=i;bestMemory=desc.DedicatedVideoMemory;best=a;
        }
    }
    if(best){
        log<<"DirectX adapter: supported GPU "<<selected<<", dedicated VRAM "
           <<(bestMemory/(1024*1024))<<" MiB\n";
        return best;
    }
    throw std::runtime_error("No compatible hardware DXGI adapter. Explicit --dx-warp is available for testing.");
}
void makeSwapchain(IDXGIFactory4* factory,IUnknown* deviceOrQueue,HWND hwnd,
                   unsigned width,unsigned height,ComPtr<IDXGISwapChain3>& swap){
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width=width;sd.Height=height;sd.Format=kPixelFormat;
    sd.Stereo=FALSE;sd.SampleDesc.Count=1;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=kBufferCount;
    sd.Scaling=DXGI_SCALING_STRETCH;sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode=DXGI_ALPHA_MODE_IGNORE;sd.Flags=0;
    ComPtr<IDXGISwapChain1> first;
    check(factory->CreateSwapChainForHwnd(deviceOrQueue,hwnd,&sd,nullptr,nullptr,&first),
          "CreateSwapChainForHwnd");
    check(first.As(&swap),"IDXGISwapChain3 interface");
    check(factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER),"MakeWindowAssociation");
}
struct Surface {
    dxlifecycle::SurfaceState state;
    explicit Surface(dxlifecycle::Api api):state(api){}
    virtual ~Surface()=default;
    virtual void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)=0;
    virtual void resize(unsigned w,unsigned h)=0;
    virtual void frame(float elapsedSeconds)=0;
    virtual const char* name()const=0;
};
struct Dx11 final : Surface {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11Texture2D> depthTexture;
    ComPtr<ID3D11DepthStencilView> depthView;
    ComPtr<ID3D11DepthStencilState> depthState;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> input;
    ComPtr<ID3D11Buffer> vertex;
    ComPtr<ID3D11Buffer> index;
    ComPtr<ID3D11Buffer> frameBuffer;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> textureView;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> rasterizer;
    Dx11():Surface(dxlifecycle::Api::D3D11){}
    const char* name()const override{return "Direct3D 11";}
    void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)override{
        factory=makeFactory();auto adapter=findAdapter(factory.Get(),state.api,warp,log);
        const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0};
        D3D_FEATURE_LEVEL chosen{};
        check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,1,D3D11_SDK_VERSION,&device,&chosen,&context),"D3D11CreateDevice");
        if(chosen<D3D_FEATURE_LEVEL_11_0)throw std::runtime_error("DX11 feature level below 11_0");
        makeSwapchain(factory.Get(),device.Get(),hwnd,w,h,swap);
        auto shaderVS=compile("VSMain","vs_5_0"),shaderPS=compile("PSMain","ps_5_0");
        check(device->CreateVertexShader(shaderVS->GetBufferPointer(),shaderVS->GetBufferSize(),nullptr,&vs),"CreateVertexShader");
        check(device->CreatePixelShader(shaderPS->GetBufferPointer(),shaderPS->GetBufferSize(),nullptr,&ps),"CreatePixelShader");
        D3D11_INPUT_ELEMENT_DESC attr[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,position)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,normal)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,uv)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,material)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,color)),D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        check(device->CreateInputLayout(attr,5,shaderVS->GetBufferPointer(),shaderVS->GetBufferSize(),&input),"CreateInputLayout");
        const auto& mesh=previewMesh();
        if(mesh.vertices.empty() || mesh.indices.empty() ||
           mesh.vertices.size()>UINT_MAX/sizeof(Vertex) ||
           mesh.indices.size()>UINT_MAX/sizeof(std::uint32_t))
            throw std::runtime_error("DX11 preview mesh invalid or exceeds GPU buffer limits");
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth=UINT(mesh.vertices.size()*sizeof(Vertex));vb.Usage=D3D11_USAGE_IMMUTABLE;
        vb.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA upload{};upload.pSysMem=mesh.vertices.data();
        check(device->CreateBuffer(&vb,&upload,&vertex),"DX11 CreateBuffer(vertex)");
        D3D11_BUFFER_DESC ib=vb;
        ib.ByteWidth=UINT(mesh.indices.size()*sizeof(std::uint32_t));ib.BindFlags=D3D11_BIND_INDEX_BUFFER;
        upload.pSysMem=mesh.indices.data();
        check(device->CreateBuffer(&ib,&upload,&index),"DX11 CreateBuffer(index)");
        const auto pixels=dxmaterial::generate();
        D3D11_TEXTURE2D_DESC td{};
        td.Width=dxmaterial::Width;td.Height=dxmaterial::Height;
        td.MipLevels=1;td.ArraySize=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_IMMUTABLE;
        td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA texels{};
        texels.pSysMem=pixels.data();texels.SysMemPitch=dxmaterial::Width*4;
        check(device->CreateTexture2D(&td,&texels,&texture),"DX11 CreateTexture2D(atlas)");
        check(device->CreateShaderResourceView(texture.Get(),nullptr,&textureView),
              "DX11 CreateShaderResourceView(atlas)");
        D3D11_SAMPLER_DESC sample{};
        sample.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sample.AddressU=sample.AddressV=sample.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sample.MaxLOD=D3D11_FLOAT32_MAX;
        check(device->CreateSamplerState(&sample,&sampler),"DX11 CreateSamplerState(atlas)");
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(dxframe::FrameConstants);
        cb.Usage=D3D11_USAGE_DYNAMIC;
        cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        check(device->CreateBuffer(&cb,nullptr,&frameBuffer),"D3D11 CreateBuffer(frame constants)");
        D3D11_RASTERIZER_DESC rast{};
        rast.FillMode=D3D11_FILL_SOLID;
        rast.CullMode=D3D11_CULL_NONE;
        rast.DepthClipEnable=TRUE;
        check(device->CreateRasterizerState(&rast,&rasterizer),"DX11 CreateRasterizerState");
        D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;
        ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_LESS;
        check(device->CreateDepthStencilState(&ds,&depthState),"DX11 CreateDepthStencilState");
        remakeTarget();state.created({w,h});
        log<<"DX11: indexed geometry, RGBA8 material atlas, HLSL shaders and flip-model swapchain.\n";
    }
    void remakeTarget(){
        ComPtr<ID3D11Texture2D> back;
        check(swap->GetBuffer(0,IID_PPV_ARGS(&back)),"DX11 GetBuffer");
        check(device->CreateRenderTargetView(back.Get(),nullptr,&rtv),"DX11 CreateRenderTargetView");
        D3D11_TEXTURE2D_DESC ds{};
        // The initial allocation precedes state.created(), so read the
        // backbuffer extent rather than relying on a stale cached size.
        D3D11_TEXTURE2D_DESC backDesc{};back->GetDesc(&backDesc);
        ds.Width=backDesc.Width;ds.Height=backDesc.Height;
        ds.MipLevels=1;ds.ArraySize=1;ds.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;
        ds.SampleDesc.Count=1;ds.Usage=D3D11_USAGE_DEFAULT;ds.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        check(device->CreateTexture2D(&ds,nullptr,&depthTexture),"DX11 depth texture");
        check(device->CreateDepthStencilView(depthTexture.Get(),nullptr,&depthView),"DX11 depth view");
    }
    void resize(unsigned w,unsigned h)override{
        if(!w||!h){state.resized({w,h});return;}
        if(!state.requiresResize({w,h})){
            if(state.minimized)state.resized({w,h});
            return;
        }
        context->OMSetRenderTargets(0,nullptr,nullptr);
        rtv.Reset();depthView.Reset();depthTexture.Reset();
        context->ClearState();context->Flush();
        check(swap->ResizeBuffers(kBufferCount,w,h,kPixelFormat,0),"DX11 ResizeBuffers");
        remakeTarget();state.resized({w,h});
    }
    void frame(float elapsedSeconds)override{
        if(!state.canRender())return;
        const auto currentView=dxframe::previewView(elapsedSeconds);
        const auto packets=dxscene::collect(dxscene::previewScene(),currentView,
                                             state.size.width,state.size.height);
        const dxframe::FrameConstants constants=dxframe::fromView(
            currentView,state.size.width,state.size.height,elapsedSeconds);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(frameBuffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"DX11 Map(frame constants)");
        std::memcpy(mapped.pData,&constants,sizeof(constants));
        context->Unmap(frameBuffer.Get(),0);
        const float clear[]={constants.skyColor[0],constants.skyColor[1],constants.skyColor[2],1.0f};
        context->OMSetRenderTargets(1,rtv.GetAddressOf(),depthView.Get());
        context->OMSetDepthStencilState(depthState.Get(),0);
        context->ClearRenderTargetView(rtv.Get(),clear);
        context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        const D3D11_VIEWPORT viewport{0.f,0.f,float(state.size.width),float(state.size.height),0.f,1.f};
        context->RSSetViewports(1,&viewport);
        context->RSSetState(rasterizer.Get());
        context->VSSetConstantBuffers(0,1,frameBuffer.GetAddressOf());
        context->PSSetConstantBuffers(0,1,frameBuffer.GetAddressOf());
        context->PSSetShaderResources(0,1,textureView.GetAddressOf());
        context->PSSetSamplers(0,1,sampler.GetAddressOf());
        UINT stride=sizeof(Vertex),offset=0;
        context->IASetVertexBuffers(0,1,vertex.GetAddressOf(),&stride,&offset);
        context->IASetIndexBuffer(index.Get(),DXGI_FORMAT_R32_UINT,0);
        context->IASetInputLayout(input.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
        for(const auto& packet:packets.visiblePackets)
            context->DrawIndexed(packet.indexCount,packet.firstIndex,0);
        const HRESULT hr=swap->Present(1,0);
        if(FAILED(hr)){
            const HRESULT removed=device->GetDeviceRemovedReason();
            state.fault(hr==DXGI_ERROR_DEVICE_REMOVED?dxlifecycle::Failure::DeviceRemoved:
                        hr==DXGI_ERROR_DEVICE_RESET?dxlifecycle::Failure::DeviceReset:dxlifecycle::Failure::PresentFailure);
            check(FAILED(removed)?removed:hr,"DX11 Present / device removed");
        }
    }
};
struct Dx12 final : Surface {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    ComPtr<ID3D12Resource> depth;
    ComPtr<ID3D12Resource> targets[kBufferCount];
    ComPtr<ID3D12CommandAllocator> allocator[kBufferCount];
    ComPtr<ID3D12GraphicsCommandList> commands;
    ComPtr<ID3D12RootSignature> roots;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12Resource> vertex;
    ComPtr<ID3D12Resource> index;
    ComPtr<ID3D12Resource> materialTexture;
    ComPtr<ID3D12DescriptorHeap> textureHeap;
    // One GPU-visible upload block per backbuffer. Never rewrite a block until
    // its corresponding DX12 fence has completed.
    ComPtr<ID3D12Resource> frameConstants[kBufferCount];
    void* mappedFrame[kBufferCount]{};
    D3D12_VERTEX_BUFFER_VIEW vbView{};
    D3D12_INDEX_BUFFER_VIEW ibView{};
    ComPtr<ID3D12Fence> fence;
    HANDLE fenceEvent=nullptr;
    UINT rtvStep=0;
    std::uint64_t nextFence=1;
    std::uint64_t inflight[kBufferCount]{};
    Dx12():Surface(dxlifecycle::Api::D3D12){}
    ~Dx12()override{
        if(queue && fence && fenceEvent){try{flush();}catch(...){}}
        for(UINT i=0;i<kBufferCount;++i){
            if(frameConstants[i] && mappedFrame[i])frameConstants[i]->Unmap(0,nullptr);
        }
        if(fenceEvent)CloseHandle(fenceEvent);
    }
    const char* name()const override{return "Direct3D 12";}
    void await(std::uint64_t target){
        if(!target || fence->GetCompletedValue()>=target)return;
        check(fence->SetEventOnCompletion(target,fenceEvent),"D3D12 SetEventOnCompletion");
        const DWORD result=WaitForSingleObject(fenceEvent,10000);
        if(result!=WAIT_OBJECT_0){
            state.fault(dxlifecycle::Failure::FenceTimeout);
            throw std::runtime_error(result==WAIT_TIMEOUT?
                "D3D12 GPU fence timed out; refusing to reuse in-flight resources":
                "D3D12 GPU fence wait failed; refusing to reuse in-flight resources");
        }
    }
    void flush(){
        const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"D3D12 queue fence Signal");
        await(value);
        for(auto& v:inflight)v=0;
    }
    void uploadStaticMesh(){
        const auto& mesh=previewMesh();
        if(mesh.vertices.empty() || mesh.indices.empty() ||
           mesh.vertices.size()>UINT_MAX/sizeof(Vertex) ||
           mesh.indices.size()>UINT_MAX/sizeof(std::uint32_t))
            throw std::runtime_error("DX12 preview mesh invalid or exceeds GPU buffer limits");
        const UINT vertexBytes=UINT(mesh.vertices.size()*sizeof(Vertex));
        const UINT indexBytes=UINT(mesh.indices.size()*sizeof(std::uint32_t));
        D3D12_HEAP_PROPERTIES gpuHeap{};gpuHeap.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_HEAP_PROPERTIES cpuHeap{};cpuHeap.Type=D3D12_HEAP_TYPE_UPLOAD;
        ComPtr<ID3D12Resource> vertexUpload,indexUpload;
        auto makeBuffer=[&](const void* data,UINT bytes,
                            ComPtr<ID3D12Resource>& destination,
                            ComPtr<ID3D12Resource>& staging){
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;
            desc.MipLevels=1;desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_UNKNOWN;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            check(device->CreateCommittedResource(&gpuHeap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&destination)),
                "DX12 create GPU-local geometry");
            check(device->CreateCommittedResource(&cpuHeap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&staging)),
                "DX12 create geometry staging buffer");
            void* mapped=nullptr;
            D3D12_RANGE noReads{0,0};
            check(staging->Map(0,&noReads,&mapped),"DX12 map staging geometry");
            std::memcpy(mapped,data,bytes);
            const D3D12_RANGE written{0,SIZE_T(bytes)};
            staging->Unmap(0,&written);
        };
        makeBuffer(mesh.vertices.data(),vertexBytes,vertex,vertexUpload);
        makeBuffer(mesh.indices.data(),indexBytes,index,indexUpload);
        const auto pixels=dxmaterial::generate();
        D3D12_HEAP_PROPERTIES texHeap{};texHeap.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC textureDesc{};
        textureDesc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        textureDesc.Width=dxmaterial::Width;textureDesc.Height=dxmaterial::Height;
        textureDesc.DepthOrArraySize=1;textureDesc.MipLevels=1;
        textureDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count=1;textureDesc.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        check(device->CreateCommittedResource(&texHeap,D3D12_HEAP_FLAG_NONE,&textureDesc,
            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&materialTexture)),
            "DX12 CreateCommittedResource(material atlas)");
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT textureRows=0;UINT64 textureRowBytes=0,textureUploadBytes=0;
        device->GetCopyableFootprints(&textureDesc,0,1,0,&footprint,&textureRows,
                                      &textureRowBytes,&textureUploadBytes);
        if(textureRows!=dxmaterial::Height ||
           textureRowBytes!=dxmaterial::Width*dxmaterial::BytesPerPixel || !textureUploadBytes)
            throw std::runtime_error("DX12 invalid texture-copy footprint");
        D3D12_RESOURCE_DESC atlasUploadDesc{};
        atlasUploadDesc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        atlasUploadDesc.Width=textureUploadBytes;atlasUploadDesc.Height=1;
        atlasUploadDesc.DepthOrArraySize=1;atlasUploadDesc.MipLevels=1;
        atlasUploadDesc.SampleDesc.Count=1;atlasUploadDesc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> atlasUpload;
        check(device->CreateCommittedResource(&cpuHeap,D3D12_HEAP_FLAG_NONE,&atlasUploadDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&atlasUpload)),
            "DX12 CreateCommittedResource(atlas upload)");
        D3D12_RANGE noReads{0,0};void* texDestination=nullptr;
        check(atlasUpload->Map(0,&noReads,&texDestination),"DX12 Map(atlas upload)");
        dxupload::copyRgbaRows(static_cast<std::uint8_t*>(texDestination)+footprint.Offset,
            std::size_t(textureUploadBytes-footprint.Offset),
            footprint.Footprint.RowPitch,pixels.data(),pixels.size(),
            dxmaterial::Width,dxmaterial::Height);
        const D3D12_RANGE writtenAtlas{SIZE_T(footprint.Offset),SIZE_T(textureUploadBytes)};
        atlasUpload->Unmap(0,&writtenAtlas);
        check(allocator[0]->Reset(),"DX12 staging allocator Reset");
        check(commands->Reset(allocator[0].Get(),nullptr),"DX12 staging command list Reset");
        commands->CopyBufferRegion(vertex.Get(),0,vertexUpload.Get(),0,vertexBytes);
        commands->CopyBufferRegion(index.Get(),0,indexUpload.Get(),0,indexBytes);
        D3D12_TEXTURE_COPY_LOCATION texFrom{},texTo{};
        texFrom.pResource=atlasUpload.Get();
        texFrom.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        texFrom.PlacedFootprint=footprint;
        texTo.pResource=materialTexture.Get();
        texTo.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        texTo.SubresourceIndex=0;
        commands->CopyTextureRegion(&texTo,0,0,0,&texFrom,nullptr);
        D3D12_RESOURCE_BARRIER barriers[3]{};
        for(auto& barrier:barriers){
            barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
        }
        barriers[0].Transition.pResource=vertex.Get();
        barriers[0].Transition.StateAfter=D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
        barriers[1].Transition.pResource=index.Get();
        barriers[1].Transition.StateAfter=D3D12_RESOURCE_STATE_INDEX_BUFFER;
        barriers[2].Transition.pResource=materialTexture.Get();
        barriers[2].Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        commands->ResourceBarrier(3,barriers);
        check(commands->Close(),"DX12 staging command list Close");
        ID3D12CommandList* work[]={commands.Get()};
        queue->ExecuteCommandLists(1,work);
        const auto submitted=nextFence++;
        check(queue->Signal(fence.Get(),submitted),"DX12 upload completion fence Signal");
        // Release staging resources only after the copy and transitions are
        // complete. This fence also makes allocator[0] reusable for frames.
        await(submitted);
        vbView.BufferLocation=vertex->GetGPUVirtualAddress();
        vbView.SizeInBytes=vertexBytes;vbView.StrideInBytes=sizeof(Vertex);
        ibView.BufferLocation=index->GetGPUVirtualAddress();
        ibView.SizeInBytes=indexBytes;ibView.Format=DXGI_FORMAT_R32_UINT;
    }
    void createTargets(){
        auto base=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for(UINT i=0;i<kBufferCount;++i){
            check(swap->GetBuffer(i,IID_PPV_ARGS(&targets[i])),"D3D12 swapchain GetBuffer");
            D3D12_CPU_DESCRIPTOR_HANDLE slot{base.ptr+SIZE_T(i)*rtvStep};
            device->CreateRenderTargetView(targets[i].Get(),nullptr,slot);
        }
    }
    void createDepth(unsigned w,unsigned h){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC texture{};
        texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texture.Width=w;texture.Height=h;texture.DepthOrArraySize=1;
        texture.MipLevels=1;texture.Format=DXGI_FORMAT_D32_FLOAT;
        texture.SampleDesc.Count=1;texture.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};clear.Format=DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth=1.f;
        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&texture,
            D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(&depth)),"D3D12 depth resource");
        device->CreateDepthStencilView(depth.Get(),nullptr,dsvHeap->GetCPUDescriptorHandleForHeapStart());
    }
    void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)override{
        factory=makeFactory();auto adapter=findAdapter(factory.Get(),state.api,warp,log);
        check(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"D3D12CreateDevice");
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"D3D12 CreateCommandQueue");
        makeSwapchain(factory.Get(),queue.Get(),hwnd,w,h,swap);
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.NumDescriptors=kBufferCount;heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtvHeap)),"D3D12 CreateDescriptorHeap");
        D3D12_DESCRIPTOR_HEAP_DESC depthDesc{};
        depthDesc.NumDescriptors=1;depthDesc.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        check(device->CreateDescriptorHeap(&depthDesc,IID_PPV_ARGS(&dsvHeap)),"D3D12 depth heap");
        rtvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        for(auto& a:allocator)check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)),"D3D12 CreateCommandAllocator");
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator[0].Get(),nullptr,IID_PPV_ARGS(&commands)),
              "D3D12 CreateCommandList");
        check(commands->Close(),"D3D12 close initial command list");
        auto shaderVS=compile("VSMain","vs_5_0"),shaderPS=compile("PSMain","ps_5_0");
        D3D12_ROOT_PARAMETER frameCbv{};
        frameCbv.ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        frameCbv.Descriptor.ShaderRegister=0;
        frameCbv.Descriptor.RegisterSpace=0;
        frameCbv.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_DESCRIPTOR_RANGE textureRange{};
        textureRange.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        textureRange.NumDescriptors=1;textureRange.BaseShaderRegister=0;
        D3D12_ROOT_PARAMETER params[2]{frameCbv,{}};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable.NumDescriptorRanges=1;
        params[1].DescriptorTable.pDescriptorRanges=&textureRange;
        params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC staticSampler{};
        staticSampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        staticSampler.AddressU=staticSampler.AddressV=staticSampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        staticSampler.MaxLOD=D3D12_FLOAT32_MAX;
        staticSampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        staticSampler.MaxAnisotropy=1;
        staticSampler.ShaderRegister=0;
        staticSampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC root{};
        root.NumParameters=2;root.pParameters=params;
        root.NumStaticSamplers=1;root.pStaticSamplers=&staticSampler;
        root.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> signature,errors;
        const HRESULT sigHr=D3D12SerializeRootSignature(&root,D3D_ROOT_SIGNATURE_VERSION_1,&signature,&errors);
        if(FAILED(sigHr))throw std::runtime_error("D3D12 root signature serialization failed");
        check(device->CreateRootSignature(0,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(&roots)),
              "D3D12 CreateRootSignature");
        D3D12_INPUT_ELEMENT_DESC attr[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,position)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,normal)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,uv)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,material)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,color)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=roots.Get();
        p.VS={shaderVS->GetBufferPointer(),shaderVS->GetBufferSize()};
        p.PS={shaderPS->GetBufferPointer(),shaderPS->GetBufferSize()};
        p.InputLayout={attr,5};p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;p.NumRenderTargets=1;p.RTVFormats[0]=kPixelFormat;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable=TRUE;
        p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
        p.DepthStencilState.StencilEnable=FALSE;
        p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline)),"D3D12 CreateGraphicsPipelineState");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width=sizeof(dxframe::FrameConstants);desc.Height=1;
        desc.DepthOrArraySize=1;desc.MipLevels=1;
        desc.Format=DXGI_FORMAT_UNKNOWN;desc.SampleDesc.Count=1;
        desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_RANGE readRange{0,0};
        for(UINT i=0;i<kBufferCount;++i){
            D3D12_RESOURCE_DESC cbDesc=desc;
            cbDesc.Width=sizeof(dxframe::FrameConstants);
            check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&cbDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&frameConstants[i])),
                "D3D12 CreateCommittedResource(frame constants)");
            check(frameConstants[i]->Map(0,&readRange,&mappedFrame[i]),"D3D12 Map(frame constants)");
        }
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"D3D12 CreateFence");
        fenceEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!fenceEvent)throw std::runtime_error("D3D12 CreateEvent failed");
        uploadStaticMesh();
        D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
        srvDesc.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvDesc.NumDescriptors=1;
        srvDesc.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        check(device->CreateDescriptorHeap(&srvDesc,IID_PPV_ARGS(&textureHeap)),
              "DX12 CreateDescriptorHeap(atlas SRV)");
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(materialTexture.Get(),&view,
                                         textureHeap->GetCPUDescriptorHandleForHeapStart());
        createTargets();createDepth(w,h);state.created({w,h});
        log<<"DX12: GPU-local indexed geometry/texture, fenced upload, native shaders and swapchain.\n";
    }
    void resize(unsigned w,unsigned h)override{
        if(!w||!h){state.resized({w,h});return;}
        if(!state.requiresResize({w,h})){
            if(state.minimized)state.resized({w,h});
            return;
        }
        flush();for(auto& target:targets)target.Reset();depth.Reset();
        check(swap->ResizeBuffers(kBufferCount,w,h,kPixelFormat,0),"D3D12 ResizeBuffers");
        createTargets();createDepth(w,h);state.resized({w,h});
    }
    void frame(float elapsedSeconds)override{
        if(!state.canRender())return;
        const UINT current=swap->GetCurrentBackBufferIndex();
        if(current>=kBufferCount)throw std::runtime_error("D3D12 invalid swapchain backbuffer index");
        await(inflight[current]);
        // The fence proves the GPU has stopped reading this backbuffer's CBV.
        const auto currentView=dxframe::previewView(elapsedSeconds);
        const auto packets=dxscene::collect(dxscene::previewScene(),currentView,
                                             state.size.width,state.size.height);
        const auto cb=dxframe::fromView(currentView,
                                        state.size.width,state.size.height,elapsedSeconds);
        std::memcpy(mappedFrame[current],&cb,sizeof(cb));
        check(allocator[current]->Reset(),"D3D12 allocator Reset");
        check(commands->Reset(allocator[current].Get(),pipeline.Get()),"D3D12 command list Reset");
        const auto resource=targets[current].Get();
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=resource;
        barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;
        commands->ResourceBarrier(1,&barrier);
        const auto begin=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_CPU_DESCRIPTOR_HANDLE slot{begin.ptr+SIZE_T(current)*rtvStep};
        const auto depthHandle=dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commands->OMSetRenderTargets(1,&slot,FALSE,&depthHandle);
        commands->ClearDepthStencilView(depthHandle,D3D12_CLEAR_FLAG_DEPTH,1.f,0,0,nullptr);
        const FLOAT clear[]{cb.skyColor[0],cb.skyColor[1],cb.skyColor[2],1.f};
        commands->ClearRenderTargetView(slot,clear,0,nullptr);
        D3D12_VIEWPORT viewport{0,0,FLOAT(state.size.width),FLOAT(state.size.height),0,1};
        D3D12_RECT scissor{0,0,LONG(state.size.width),LONG(state.size.height)};
        commands->RSSetViewports(1,&viewport);commands->RSSetScissorRects(1,&scissor);
        commands->SetGraphicsRootSignature(roots.Get());
        commands->SetGraphicsRootConstantBufferView(0,frameConstants[current]->GetGPUVirtualAddress());
        ID3D12DescriptorHeap* heaps[]={textureHeap.Get()};
        commands->SetDescriptorHeaps(1,heaps);
        commands->SetGraphicsRootDescriptorTable(1,textureHeap->GetGPUDescriptorHandleForHeapStart());
        commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commands->IASetVertexBuffers(0,1,&vbView);
        commands->IASetIndexBuffer(&ibView);
        for(const auto& packet:packets.visiblePackets)
            commands->DrawIndexedInstanced(packet.indexCount,1,packet.firstIndex,0,0);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        commands->ResourceBarrier(1,&barrier);
        check(commands->Close(),"D3D12 command list Close");
        ID3D12CommandList* lists[]={commands.Get()};queue->ExecuteCommandLists(1,lists);
        const HRESULT hr=swap->Present(1,0);
        if(FAILED(hr)){
            const HRESULT reason=device->GetDeviceRemovedReason();
            state.fault(hr==DXGI_ERROR_DEVICE_REMOVED?dxlifecycle::Failure::DeviceRemoved:
                        hr==DXGI_ERROR_DEVICE_RESET?dxlifecycle::Failure::DeviceReset:dxlifecycle::Failure::PresentFailure);
            check(FAILED(reason)?reason:hr,"D3D12 Present / device removed");
        }
        const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"D3D12 fence Signal");
        inflight[current]=value;
    }
};
LRESULT CALLBACK previewWindowProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    if(message==WM_CLOSE){DestroyWindow(hwnd);return 0;}
    return DefWindowProcW(hwnd,message,wp,lp);
}
} // namespace
namespace dxnative {
int runPreview(const Options& o,std::ostream& log){
    try{
        const wchar_t cls[]=L"ScaleDirectXNativePreview";
        const HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=previewWindowProc;
        wc.hInstance=instance;wc.lpszClassName=cls;wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("RegisterClassExW failed");
        RECT rect{0,0,LONG(o.width),LONG(o.height)};
        AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        HWND raw=CreateWindowExW(0,cls,o.api==dxlifecycle::Api::D3D11?L"!Scale DirectX 11 native preview":L"!Scale DirectX 12 native preview",
            WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
            rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
        if(!raw)throw std::runtime_error("CreateWindowExW failed");
        struct CloseWindow {void operator()(HWND__* h)const{if(h && IsWindow(h))DestroyWindow(h);}};
        std::unique_ptr<HWND__,CloseWindow> hwnd(raw);
        std::unique_ptr<Surface> surface;
        if(o.api==dxlifecycle::Api::D3D11)surface=std::make_unique<Dx11>();
        else surface=std::make_unique<Dx12>();
        surface->initialize(raw,o.width,o.height,o.warp,log);
        if(!o.hidden)ShowWindow(raw,SW_SHOW);
        unsigned frames=0;
        const auto started=std::chrono::steady_clock::now();
        MSG message{};
        while(frames<o.frames){
            while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
                if(message.message==WM_QUIT)break;
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            if(message.message==WM_QUIT)break;
            if(IsIconic(raw)){
                surface->resize(0,0);
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }
            RECT client{};if(!GetClientRect(raw,&client))throw std::runtime_error("GetClientRect failed");
            const auto w=std::max(0L,client.right-client.left),h=std::max(0L,client.bottom-client.top);
            surface->resize(unsigned(w),unsigned(h));
            if(!surface->state.canRender()){
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }
            const auto elapsed=std::chrono::duration<float>(
                std::chrono::steady_clock::now()-started).count();
            surface->frame(elapsed);++frames;
        }
        log<<surface->name()<<" native GPU preview completed "<<frames<<" presented frames.\n";
        return frames?0:2;
    }catch(const std::exception& error){
        log<<"DirectX preview failed safely: "<<error.what()<<"\n";
        return 1;
    }
}
}
#endif
