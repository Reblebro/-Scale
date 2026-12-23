#include "../src/dx-postprocess.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <string_view>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3dcompiler.h>
#undef near
#undef far
#include <cstring>
#endif

int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="--hlsl"){
        std::cout<<dxpost::ShaderHlsl<<dxpost::DepthResolveHlsl;return 0;
    }
    using namespace dxpost;
    renderpacket::PostPass post{};
    post.drawableWidth=1920;post.drawableHeight=1080;
    post.sceneWidth=3840;post.sceneHeight=2160;post.settings.aa=5;
    post.settings.hdr=1;post.settings.occlusion=4;post.settings.depthOfField=3;
    post.settings.aoPower=4;post.settings.bloomRadius=4;post.settings.exposure=4;
    post.settings.motionBlur=3;
    auto caps=Caps{1u|2u|4u|8u};
    auto native=planTargets(post,caps);
    assert(native.width==3840&&native.height==2160);
    assert(native.linearHdr&&native.samples==1&&native.effectiveAA==1&&native.limitedAA);
    assert(native.bytes==3840ull*2160*12);
    post.settings.aa=3;
    auto pure=planTargets(post,caps);
    assert(pure.samples==1&&pure.effectiveAA==0&&pure.limitedAA&&pure.width==3840&&pure.height==2160);
    post.settings.aa=5;
    constexpr auto GiB=1ull<<30,MiB=1ull<<20;
    auto desktop=caps;
    desktop.maxTargetBytes=targetBudget(false,8*GiB,7*GiB,1*GiB);
    const auto desktopUltra=planTargets(post,desktop);
    assert(desktopUltra.width==3840&&desktopUltra.height==2160&&desktopUltra.samples==4);
    assert(desktopUltra.bytes==3840ull*2160*60&&desktopUltra.bytes<=desktop.maxTargetBytes);
    assert(targetBudget(true,8*GiB,7*GiB,0)==240*MiB);
    assert(targetBudget(false,8*GiB,0,0)==240*MiB);
    assert(targetBudget(false,8*GiB,1*GiB,2*GiB)==32*MiB);
    assert(targetBudget(false,0,1*GiB,768*MiB)==64*MiB);

    post.sceneWidth=1920;post.sceneHeight=1080;
    auto multisample=planTargets(post,caps);
    assert(multisample.samples==4&&multisample.effectiveAA==5&&!multisample.limitedAA);
    assert(multisample.bytes==1920ull*1080*60);
    post.settings.aa=4;
    assert(planTargets(post,caps).samples==8);
    post.settings.hdr=0;post.settings.aa=3;
    post.sceneWidth=3840;post.sceneHeight=2160;
    auto sdrUhd=planTargets(post,caps);
    assert(sdrUhd.samples==2&&sdrUhd.width==3840&&sdrUhd.height==2160&&sdrUhd.bytes<=caps.maxTargetBytes);
    post.settings.aa=5;post.settings.hdr=1;post.sceneWidth=1920;post.sceneHeight=1080;
    auto limited=planTargets(post,Caps{1u|2u});
    assert(limited.samples==2&&limited.limitedAA&&limited.effectiveAA==5);
    auto capsNoHdr=caps;capsNoHdr.hdrTarget=false;
    auto sdr=planTargets(post,capsNoHdr);assert(!sdr.linearHdr&&sdr.limitedHdr);
    post.sceneWidth=7680;post.sceneHeight=4320;
    auto big=planTargets(post,caps);
    assert(big.width<=4096&&std::uint64_t(big.width)*big.height<=caps.maxScenePixels);
    assert(big.limitedResolution&&big.bytes<=caps.maxTargetBytes);
    assert(big.width>big.height&&std::abs(double(big.width)/big.height-16./9)<.004);
    // Sub-pixel dimension rounding cannot exceed either budget.
    post.sceneWidth=16384;post.sceneHeight=1;
    auto thin=planTargets(post,Caps{1u,4096,7,84});
    assert(thin.width==7&&thin.height==1&&thin.bytes==84);
    post.sceneWidth=1920;post.sceneHeight=1080;
    View micro;micro.near=.00001;micro.far=14.;micro.fov=1.21f;micro.effectTime=8.75;
    const auto noDepth=pack(post,micro,multisample);
    assert((noDepth.depth==std::array<std::uint32_t,4>{0,0,0,0}));
    const auto withDepth=pack(post,micro,multisample,DepthEncoding::DeviceZeroToOne);
    assert((withDepth.depth==std::array<std::uint32_t,4>{1,4,3,0}));
    const auto withLog=pack(post,micro,multisample,DepthEncoding::LogarithmicZeroToOne);
    assert(withLog.depth[0]==2&&withLog.projection[0]==float(micro.near)&&withLog.projection[1]==14.f);
    assert((withLog.grade==std::array<float,4>{1,1,1,0}));
    assert(withLog.texels[0]==1.f/1920&&withLog.texels[1]==1.f/1080);
    assert(withLog.light[0]==1.5f&&withLog.light[3]==2.f);
    assert(withLog.effects[0]==2.f&&withLog.effects[2]==525.f);
    post.settings.motionBlur=0;
    const auto legacyNeutral=pack(post,micro,multisample,DepthEncoding::DeviceZeroToOne);
    assert(withDepth.tone==legacyNeutral.tone&&withDepth.effects==legacyNeutral.effects&&withDepth.depth==legacyNeutral.depth);
    bool rejected=false;
    micro.near=std::numeric_limits<double>::infinity();
    try{(void)pack(post,micro,multisample);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    rejected=false;post.sceneWidth=0;
    try{(void)planTargets(post,caps);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
#ifdef _WIN32
    // Uses the exact Windows D3DCompile profiles expected by native replay.
    // Build this test with d3dcompiler.lib or -ld3dcompiler.
    const auto source=std::string(dxpost::ShaderHlsl)+dxpost::DepthResolveHlsl;
    for(const char* entry:{"postVS","postPS","resolveDepthPS"}){
        ID3DBlob* compiled=nullptr,*diagnostics=nullptr;
        const HRESULT hr=D3DCompile(source.data(),source.size(),"dx-postprocess.hlsl",nullptr,nullptr,
            entry,std::string_view(entry)=="postVS"?"vs_5_0":"ps_5_0",D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS,
            0,&compiled,&diagnostics);
        if(diagnostics){std::cerr<<static_cast<const char*>(diagnostics->GetBufferPointer());diagnostics->Release();}
        if(FAILED(hr)||!compiled)return 1;
        compiled->Release();
    }
    std::cout<<"PASS DX12 SM5 post HLSL VS/PS compiled with warnings as errors\n";
#endif
    std::cout<<"PASS DX12 post target bounds, 4K/HDR/MSAA budgeting, depth gating, cbuffer packing and no motion blur\n";
}
