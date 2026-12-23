// Explicit, standalone PC Link micro-world lab. No normal !Scale save or
// installed game files are opened. Build with official Khronos headers.
#ifndef SCALE_ENABLE_OPENXR
#define SCALE_ENABLE_OPENXR
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include "../src/vr-openxr-pc.hpp"
#include "../src/vr-fractal-bridge.hpp"
#include <wrl/client.h>
#include <iostream>
#include <filesystem>
#include <thread>
using Microsoft::WRL::ComPtr;
using namespace scalevr;
namespace {
void hr(HRESULT r){if(FAILED(r))throw std::runtime_error("D3D12 error "+std::to_string(unsigned(r)));}
void xr(XrResult r){if(XR_FAILED(r))throw std::runtime_error("OpenXR error "+std::to_string(int(r)));}
struct Loader {
    HMODULE lib{};bool handTracking{};PFN_xrGetInstanceProcAddr get{};XrInstance instance{};PFN_xrDestroyInstance destroy{};
    ~Loader(){if(instance&&destroy)destroy(instance);if(lib)FreeLibrary(lib);}
    template<class T> T proc(const char* n){
        PFN_xrVoidFunction p{};xr(get(instance,n,&p));if(!p)throw std::runtime_error("Missing OpenXR entry "+std::string(n));return reinterpret_cast<T>(p);
    }
    void load(const std::filesystem::path& p){
        if(!p.is_absolute()||p.filename()!=L"openxr_loader.dll")throw std::runtime_error("Provide an explicit absolute path to the official openxr_loader.dll");
        const auto flags=GetFileAttributesW(p.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES||(flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))throw std::runtime_error("OpenXR loader unavailable or unsafe path");
        lib=LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!lib)throw std::runtime_error("OpenXR loader unavailable");
        get=reinterpret_cast<PFN_xrGetInstanceProcAddr>(GetProcAddress(lib,"xrGetInstanceProcAddr"));
        if(!get)throw std::runtime_error("Missing OpenXR loader export");
        auto enumerate=proc<PFN_xrEnumerateInstanceExtensionProperties>("xrEnumerateInstanceExtensionProperties");
        auto create=proc<PFN_xrCreateInstance>("xrCreateInstance");
        uint32_t n{};xr(enumerate(nullptr,0,&n,nullptr));if(!n||n>1024)throw std::runtime_error("No usable OpenXR extensions");
        std::vector<XrExtensionProperties> ext(n,xrValue<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));xr(enumerate(nullptr,n,&n,ext.data()));
        if(std::none_of(ext.begin(),ext.end(),[](auto& e){return std::string_view(e.extensionName)==XR_KHR_D3D12_ENABLE_EXTENSION_NAME;}))
            throw std::runtime_error("Active OpenXR runtime does not support D3D12");
        handTracking=std::any_of(ext.begin(),ext.end(),[](auto& e){return std::string_view(e.extensionName)==XR_EXT_HAND_TRACKING_EXTENSION_NAME;});
        const char* names[]{XR_KHR_D3D12_ENABLE_EXTENSION_NAME,XR_EXT_HAND_TRACKING_EXTENSION_NAME};
        XrInstanceCreateInfo c=xrValue<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
        std::copy_n("Scale PC Link lab",17,c.applicationInfo.applicationName);
        std::copy_n("Scale",5,c.applicationInfo.engineName);
        c.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,34);
        c.enabledExtensionCount=handTracking?2u:1u;c.enabledExtensionNames=names;xr(create(&c,&instance));
        destroy=proc<PFN_xrDestroyInstance>("xrDestroyInstance");
    }
};
struct Gpu {
    ComPtr<ID3D12Device> device;ComPtr<ID3D12CommandQueue> queue;ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> pso,comfortPso;
    ComPtr<ID3D12DescriptorHeap> rtv,dsv;ComPtr<ID3D12Resource> depth,verts;ComPtr<ID3D12Fence> fence;
    HANDLE event{};uint64_t seq{};unsigned width{},height{};DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    ~Gpu(){if(event)CloseHandle(event);}
    void initDevice(Loader& l){
        XrSystemGetInfo s=xrValue<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);s.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;XrSystemId id{};
        xr(l.proc<PFN_xrGetSystem>("xrGetSystem")(l.instance,&s,&id));
        XrGraphicsRequirementsD3D12KHR req=xrValue<XrGraphicsRequirementsD3D12KHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR);
        xr(l.proc<PFN_xrGetD3D12GraphicsRequirementsKHR>("xrGetD3D12GraphicsRequirementsKHR")(l.instance,id,&req));
        ComPtr<IDXGIFactory4> f;hr(CreateDXGIFactory1(IID_PPV_ARGS(&f)));
        ComPtr<IDXGIAdapter> adapter;hr(f->EnumAdapterByLuid(req.adapterLuid,IID_PPV_ARGS(&adapter)));
        hr(D3D12CreateDevice(adapter.Get(),req.minFeatureLevel,IID_PPV_ARGS(&device)));
        initQueue();
    }
    void initWarp(){
        ComPtr<IDXGIFactory4> f;hr(CreateDXGIFactory1(IID_PPV_ARGS(&f)));
        ComPtr<IDXGIAdapter> a;hr(f->EnumWarpAdapter(IID_PPV_ARGS(&a)));
        hr(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)));initQueue();
    }
    void initQueue(){
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;hr(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)));
        hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)));hr(list->Close());
        hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event)throw std::runtime_error("No fence event");
    }
    void pipeline(DXGI_FORMAT fmt){
        format=fmt;
        constexpr char source[]=R"(
cbuffer View : register(b0) { column_major float4x4 m; };
struct V {float3 p:POSITION;float3 c:COLOR;};
struct O {float4 p:SV_Position;float3 c:COLOR;};
O vs(V v){O o;o.p=mul(m,float4(v.p,1));o.p.z=(o.p.z+o.p.w)*.5;o.c=v.c;return o;}
float4 ps(O i):SV_Target{return float4(i.c,1);}
struct C {float4 p:SV_Position;float2 uv:TEXCOORD0;};
C comfortVS(uint id:SV_VertexID){C o;float2 p=float2((id<<1)&2,id&2);o.uv=p*2.-1.;o.p=float4(o.uv,0,1);return o;}
float4 comfortPS(C i):SV_Target{return float4(0,0,0,smoothstep(.36,1.,length(i.uv))*m[0][0]);}
)";
        auto compile=[&](const char* entry,const char* target){
            ComPtr<ID3DBlob> result,error;const HRESULT r=D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,entry,target,D3DCOMPILE_WARNINGS_ARE_ERRORS,0,&result,&error);
            if(FAILED(r)&&error)std::cerr<<static_cast<const char*>(error->GetBufferPointer())<<"\n";
            hr(r);return result;
        };
        const auto vs=compile("vs","vs_5_0"),ps=compile("ps","ps_5_0");
        D3D12_ROOT_PARAMETER rp{};rp.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;rp.Constants.Num32BitValues=16;
        D3D12_ROOT_SIGNATURE_DESC rs{};rs.NumParameters=1;rs.pParameters=&rp;rs.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> serialized,error;hr(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&serialized,&error));
        hr(device->CreateRootSignature(0,serialized->GetBufferPointer(),serialized->GetBufferSize(),IID_PPV_ARGS(&root)));
        D3D12_INPUT_ELEMENT_DESC input[]{{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};p.pRootSignature=root.Get();p.InputLayout={input,2};
        p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        p.SampleMask=UINT_MAX;p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;
        auto& blend=p.BlendState.RenderTarget[0];blend.SrcBlend=D3D12_BLEND_ONE;blend.DestBlend=D3D12_BLEND_ZERO;blend.BlendOp=D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha=D3D12_BLEND_ONE;blend.DestBlendAlpha=D3D12_BLEND_ZERO;blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;blend.LogicOp=D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
        p.DepthStencilState.FrontFace={D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_COMPARISON_FUNC_ALWAYS};p.DepthStencilState.BackFace=p.DepthStencilState.FrontFace;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.NumRenderTargets=1;p.RTVFormats[0]=format;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;p.SampleDesc.Count=1;
        hr(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pso)));
        const auto cvs=compile("comfortVS","vs_5_0"),cps=compile("comfortPS","ps_5_0");
        p.InputLayout={nullptr,0};p.VS={cvs->GetBufferPointer(),cvs->GetBufferSize()};p.PS={cps->GetBufferPointer(),cps->GetBufferSize()};
        p.DepthStencilState.DepthEnable=FALSE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        blend.BlendEnable=TRUE;blend.SrcBlend=D3D12_BLEND_SRC_ALPHA;blend.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
        hr(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&comfortPso)));
        D3D12_DESCRIPTOR_HEAP_DESC h{};h.NumDescriptors=1;h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hr(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&rtv)));
        h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;hr(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&dsv)));
        D3D12_HEAP_PROPERTIES upload{};upload.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC v{};v.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;v.Width=1u<<20;v.Height=1;v.DepthOrArraySize=1;v.MipLevels=1;v.SampleDesc.Count=1;v.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr(device->CreateCommittedResource(&upload,D3D12_HEAP_FLAG_NONE,&v,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&verts)));
    }
    void draw(ID3D12Resource* image,unsigned w,unsigned h,const Matrix& m,const std::vector<TerrainVertex>& mesh,float vignette=0.f){
        if(!image||mesh.empty()||mesh.size()*sizeof(TerrainVertex)>1u<<20)throw std::runtime_error("Invalid lab draw");
        if(w!=width||h!=height){
            depth.Reset();width=w;height=h;D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.DepthOrArraySize=1;d.MipLevels=1;d.Format=DXGI_FORMAT_D32_FLOAT;d.SampleDesc.Count=1;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            D3D12_CLEAR_VALUE clear{};clear.Format=DXGI_FORMAT_D32_FLOAT;clear.DepthStencil.Depth=1.;
            hr(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(&depth)));
            device->CreateDepthStencilView(depth.Get(),nullptr,dsv->GetCPUDescriptorHandleForHeapStart());
        }
        void* ptr{};D3D12_RANGE read{0,0};hr(verts->Map(0,&read,&ptr));std::memcpy(ptr,mesh.data(),mesh.size()*sizeof(TerrainVertex));verts->Unmap(0,nullptr);
        auto r=rtv->GetCPUDescriptorHandleForHeapStart(),d=dsv->GetCPUDescriptorHandleForHeapStart();
        D3D12_RENDER_TARGET_VIEW_DESC rv{};rv.Format=format;rv.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;device->CreateRenderTargetView(image,&rv,r);
        hr(alloc->Reset());hr(list->Reset(alloc.Get(),pso.Get()));list->SetGraphicsRootSignature(root.Get());list->SetGraphicsRoot32BitConstants(0,16,m.data(),0);
        D3D12_VIEWPORT vp{0,0,float(w),float(h),0,1};D3D12_RECT sc{0,0,LONG(w),LONG(h)};
        list->RSSetViewports(1,&vp);list->RSSetScissorRects(1,&sc);list->OMSetRenderTargets(1,&r,FALSE,&d);
        const float sky[]{.025f,.055f,.07f,1};list->ClearRenderTargetView(r,sky,0,nullptr);list->ClearDepthStencilView(d,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
        D3D12_VERTEX_BUFFER_VIEW v{verts->GetGPUVirtualAddress(),UINT(mesh.size()*sizeof(TerrainVertex)),sizeof(TerrainVertex)};
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);list->IASetVertexBuffers(0,1,&v);list->DrawInstanced(UINT(mesh.size()),1,0,0);
        if(vignette>0.f){
            const float strength=std::clamp(vignette,0.f,.64f);
            list->SetPipelineState(comfortPso.Get());list->SetGraphicsRoot32BitConstants(0,1,&strength,0);
            list->DrawInstanced(3,1,0,0);
        }
        hr(list->Close());ID3D12CommandList* command=list.Get();queue->ExecuteCommandLists(1,&command);
        hr(queue->Signal(fence.Get(),++seq));hr(fence->SetEventOnCompletion(seq,event));
        if(WaitForSingleObject(event,10000)!=WAIT_OBJECT_0)throw std::runtime_error("OpenXR D3D12 lab fence timeout");
    }
    std::vector<unsigned char> readOffscreen(ID3D12Resource* image,unsigned w,unsigned h){
        auto desc=image->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};UINT rows{};UINT64 rowBytes{},bytes{};
        device->GetCopyableFootprints(&desc,0,1,0,&footprint,&rows,&rowBytes,&bytes);
        if(rows!=h||rowBytes!=w*4||bytes>4u*1024u*1024u)throw std::runtime_error("Invalid eye readback footprint");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;D3D12_RESOURCE_DESC rd{};
        rd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;rd.Width=bytes;rd.Height=1;rd.DepthOrArraySize=1;rd.MipLevels=1;rd.SampleDesc.Count=1;rd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> readback;hr(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback)));
        hr(alloc->Reset());hr(list->Reset(alloc.Get(),nullptr));D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition={image,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1,&barrier);D3D12_TEXTURE_COPY_LOCATION src{};src.pResource=image;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION dest{};dest.pResource=readback.Get();dest.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dest.PlacedFootprint=footprint;
        list->CopyTextureRegion(&dest,0,0,0,&src,nullptr);std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);list->ResourceBarrier(1,&barrier);
        hr(list->Close());ID3D12CommandList* command=list.Get();queue->ExecuteCommandLists(1,&command);
        hr(queue->Signal(fence.Get(),++seq));hr(fence->SetEventOnCompletion(seq,event));
        if(WaitForSingleObject(event,10000)!=WAIT_OBJECT_0)throw std::runtime_error("Eye readback fence timeout");
        void* mapped{};D3D12_RANGE read{0,SIZE_T(bytes)};hr(readback->Map(0,&read,&mapped));
        std::vector<unsigned char> pixels(w*h*3);const auto* base=static_cast<const unsigned char*>(mapped)+footprint.Offset;
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)std::memcpy(pixels.data()+(y*w+x)*3,base+std::size_t(y)*footprint.Footprint.RowPitch+x*4,3);
        D3D12_RANGE empty{0,0};readback->Unmap(0,&empty);return pixels;
    }

};
void labBox(std::vector<TerrainVertex>& out,Vec p,Vec size,Vec tint){
    const auto lo=p-size*.5,hi=p+size*.5;
    const std::array<Vec,8> v{{{lo.x,lo.y,lo.z},{hi.x,lo.y,lo.z},{hi.x,hi.y,lo.z},{lo.x,hi.y,lo.z},
        {lo.x,lo.y,hi.z},{hi.x,lo.y,hi.z},{hi.x,hi.y,hi.z},{lo.x,hi.y,hi.z}}};
    constexpr int face[6][6]={{0,2,1,0,3,2},{4,5,6,4,6,7},{0,1,5,0,5,4},{3,7,6,3,6,2},{0,4,7,0,7,3},{1,2,6,1,6,5}};
    for(unsigned f=0;f<6;++f)for(int i:face[f])out.push_back({float(v[i].x),float(v[i].y),float(v[i].z),float(tint.x),float(tint.y),float(tint.z)});
}
struct Lab {
    TrackingRig rig;FractalResidence room;bool initialized{},smooth{};double floor=.004,fall{},pulseLife{};unsigned shots{},discoveries{};Vec pulse{};
    std::vector<TerrainVertex> mesh;
    ComfortScale comfortScale;ScaleGesture scaleGesture;
    void disarm(){rig.turnInput.clear();comfortScale.clear();scaleGesture.clear();}
    Lab(){auto site=fractal::conform({fractal::Kind::Waystone,{0,0,0},8265},[](double,double){return 0.;});room.admit(*site);}
    void update(const PcOpenXr::Input& input,const std::array<StereoView,2>& views,double dt){
        const Vec head=(views[0].pose.position+views[1].pose.position)*.5;
        if(!initialized){rig.origin=Vec{0,1.5+floor,.16}-head;initialized=true;}
        if(input.toggleTurn){smooth=!smooth;rig.turnInput.clear();}
        if(smooth)rig.smoothTurn(input.turnX,head,input.active&&input.aim[1].has_value(),dt);
        else rig.snap(input.turnX,input.turnY,head,input.active&&input.aim[1].has_value(),SnapTurnInput::Clock::now());
        Vec eye=rig.toWorld({head,{}}).position,feet{eye.x,floor,eye.z};
        const auto movement=comfortScale.active?Vec{}:locomotion(input.walkX,input.walkY,rig.yaw,rig.scale,dt);
        for(int axis:{0,2}){const auto d=stepHorizontal(room,feet,rig.scale,axis,movement[axis],0.);feet+=d;floor=feet.y;rig.origin+=d;}
        const double dy=settleFeet(room,feet,rig.scale,0.,dt,fall);floor+=dy;rig.origin.y+=dy;feet.y+=dy;
        room.refresh(feet,rig.scale);
        const int hand=scaleGesture.hands(input.pinches),stick=scaleGesture.thumbstick(input.turnX,input.turnY,input.active&&input.aim[1].has_value());
        const int direction=input.shrink!=input.grow?(input.shrink?-1:1):hand?hand:stick;
        if(direction)comfortScale.request(rig,room,head,floor,direction);
        comfortScale.advance(rig,room,head,floor,dt,input.active&&(input.aim[0]||input.aim[1]||(input.pinches[0]&&input.pinches[1])));
        pulseLife=std::max(0.,pulseLife-dt);
        if(!comfortScale.active&&input.firePressed&&input.aim[1]){
            ++shots;const auto aim=rig.toWorld(*input.aim[1]);const auto direction=rotate(aim.orientation,{0,0,-1});
            const auto hit=room.rayContact(aim.position,direction,5*rig.scale);
            pulse=aim.position+direction*(hit?hit->distance:5*rig.scale);pulseLife=.15;
        }
        if(!comfortScale.active&&input.interactPressed&&input.aim[1]){const auto aim=rig.toWorld(*input.aim[1]);if(room.interact(aim.position,rotate(aim.orientation,{0,0,-1}),4*rig.scale))++discoveries;}
        mesh=room.mesh();labBox(mesh,{0,-.04,0},{4,.08,4},{.15,.24,.13});
        if(!room.parentActive)labBox(mesh,{0,.035,0},{.14,.07,.14},{.45,.54,.58});
        if(pulseLife>0)labBox(mesh,pulse,Vec{.015,.015,.015}*rig.scale,{1.,.7,.18});
        const auto wrist=input.pinches[0]?std::optional<Pose>(input.pinches[0]->wrist):input.aim[0];
        if(wrist){auto gauge=wristScaleGauge(rig.toWorld(*wrist),rig.scale,rig.yaw);mesh.insert(mesh.end(),gauge.begin(),gauge.end());}
    }
};
int warpProof(const std::filesystem::path& prefix){
    Gpu gpu;gpu.initWarp();gpu.pipeline(DXGI_FORMAT_R8G8B8A8_UNORM);
    constexpr unsigned w=192,h=128;
    const auto site=fractal::conform({fractal::Kind::Waystone,{0,0,0},8265},[](double,double){return 0.;});
    if(!site)throw std::runtime_error("No fractal proof site");
    FractalResidence room;room.admit(*site);
    const Vec feet=room.child->chamber.anchor.base+Vec{0,.001,.012};
    room.refresh(feet,fractal::NestedSize);
    if(!room.childActive)throw std::runtime_error("Nested room not revealed");
    const auto mesh=room.mesh();std::array<std::vector<unsigned char>,2> pixels;
    for(unsigned e=0;e<2;++e){
        ComPtr<ID3D12Resource> image;D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width=w;d.Height=h;d.DepthOrArraySize=1;d.MipLevels=1;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.SampleDesc.Count=1;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        hr(gpu.device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&image)));
        const Pose p{feet+Vec{(e?1.:-1.)*.032*fractal::NestedSize,1.5*fractal::NestedSize,0},{}};
        const auto m=multiply(projection({-.79,.79,-.75,.75},.025*fractal::NestedSize,.16),view(p));
        gpu.draw(image.Get(),w,h,m,mesh);pixels[e]=gpu.readOffscreen(image.Get(),w,h);
        // New output only, never overwrite prior evidence.
        const auto write=[&](const wchar_t* suffix,const std::vector<unsigned char>& rgb){
            auto path=prefix;path+=suffix;
            HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("Eye output already exists or invalid");
            const std::string header="P6\n192 128\n255\n";DWORD written{};
            bool ok=WriteFile(file,header.data(),DWORD(header.size()),&written,nullptr)&&written==header.size();
            ok=ok&&WriteFile(file,rgb.data(),DWORD(rgb.size()),&written,nullptr)&&written==rgb.size();
            CloseHandle(file);if(!ok){DeleteFileW(path.c_str());throw std::runtime_error("Eye write failed");}
        };
        write(e?L"-right.ppm":L"-left.ppm",pixels[e]);
        gpu.draw(image.Get(),w,h,m,mesh,.55f);
        const auto dark=gpu.readOffscreen(image.Get(),w,h);
        unsigned darkened=0,centerChanged=0;
        for(unsigned yy=0;yy<h;++yy)for(unsigned xx=0;xx<w;++xx){
            const auto i=3*(yy*w+xx);
            const double radius=std::hypot((2.*(xx+.5)/w)-1.,(2.*(yy+.5)/h)-1.);
            const int before=int(pixels[e][i])+pixels[e][i+1]+pixels[e][i+2];
            const int after=int(dark[i])+dark[i+1]+dark[i+2];
            if(radius<.33&&std::memcmp(pixels[e].data()+i,dark.data()+i,3))++centerChanged;
            if(radius>.8&&before>after+2)++darkened;
        }
        if(centerChanged||darkened<100)throw std::runtime_error("Comfort overlay changed center or failed to darken edge");
        write(e?L"-comfort-right.ppm":L"-comfort-left.ppm",dark);
        std::cout<<"WARP comfort eye "<<e<<": "<<darkened<<" darkened edge pixels, center exact\n";
    }
    unsigned changed=0;for(unsigned i=0;i<pixels[0].size();i+=3)if(std::memcmp(pixels[0].data()+i,pixels[1].data()+i,3))++changed;
    if(changed<10)throw std::runtime_error("No measured stereo disparity");
    std::cout<<"PASS native D3D12 WARP two real nested eye targets, strict SM5 lab shaders, "<<changed<<" differing pixels. No OpenXR runtime or headset used.\n";return 0;
}

}
int wmain(int argc,wchar_t** argv){
    if(argc==3&&std::wstring_view(argv[1])==L"--warp-stereo-proof"){
        try{return warpProof(argv[2]);}catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}
    }
    if(argc!=2){std::cout<<"OpenXR lab unavailable until an explicit official openxr_loader.dll path is provided. No headset test performed.\n";return 2;}
    try{
        Loader loader;loader.load(std::filesystem::path(argv[1]));
        Gpu gpu;gpu.initDevice(loader);PcOpenXr runtime;runtime.open(loader.instance,loader.get,gpu.device.Get(),gpu.queue.Get(),loader.handTracking);gpu.pipeline(runtime.format());
        Lab lab;unsigned reports=0;
        std::cout<<"OpenXR D3D12 lab ready. A/B or right stick vertical scale, two tracked-hand pinch gesture, left stick walk, right stick turn, left stick click toggles snap/smooth, trigger pulse, grip survey relic. Close via headset runtime.\n";
        while(!runtime.exited()){
            runtime.events([&]{lab.disarm();});
            if(!runtime.running()){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}
            const double dt=runtime.telemetry().lastPeriodNs>0?double(runtime.telemetry().lastPeriodNs)*1e-9:1./90.;
            runtime.render([&](auto input,auto views){lab.update(input,views,dt);},
                [&](unsigned,const StereoView& v,ID3D12Resource* image,unsigned w,unsigned h){
                    if(lab.mesh.empty())labBox(lab.mesh,{0,-.04,0},{4,.08,4},{.15,.24,.13});
                    const double far=lab.room.childActive?.16:lab.room.parentActive?1.2:100.;
                    const auto m=multiply(projection(v.fov,.025*lab.rig.scale,far),view(lab.rig.toWorld(v.pose)));
                    gpu.draw(image,w,h,m,lab.mesh,lab.comfortScale.vignette);
                },[&]{lab.disarm();});
            const auto& t=runtime.telemetry();
            if(t.frames/180>reports){reports=t.frames/180;std::cout<<"XR frames "<<t.frames<<", actual submitted "<<t.submitWall.count
                <<", wall mean "<<t.submitWall.meanMs()<<" ms, peak "<<t.submitWall.peakMs<<", 120 Hz target misses "<<t.target120Misses
                <<", scale "<<lab.rig.scale<<", virtual trigger presses "<<lab.shots<<", survey relics "<<lab.discoveries<<"\n";}
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"OpenXR lab unavailable or stopped safely: "<<e.what()<<"\n";return 3;}
}
