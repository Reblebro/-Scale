#pragma once
// Optional PC OpenXR/D3D12 runtime bridge. Host provides the actual OpenXR
// instance (KHR_D3D12 enabled), and its matched D3D12 device/direct queue.
// No bundled runtime, side-loaded plugin or fabricated headset detection.
#if defined(_WIN32) && defined(SCALE_ENABLE_OPENXR)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#undef near
#undef far
#undef small
#define XR_USE_GRAPHICS_API_D3D12
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "vr-openxr-session.hpp"
#include "vr-selection.hpp"
#include <chrono>
#include <cstring>
#include <vector>
#include "vr-hand-tracking.hpp"
namespace scalevr {
template<class T> T xrValue(XrStructureType type){T v{};v.type=type;return v;}
class PcOpenXr {
    XrInstance instance{};
    XrSession session{};
    XrSpace space{};
    XrSystemId system{};
    XrActionSet actions{};
    XrAction walk{},turn{},shrink{},grow{},trigger{},grip{},aim{},comfort{};
    std::array<XrSpace,2> handSpaces{};
    XrPinchReader pinchReader;
    std::array<SelectionTrigger,5> edges{};
    std::array<XrPath,2> hands{};
    struct Eye {XrSwapchain swap{};uint32_t w{},h{};std::vector<XrSwapchainImageD3D12KHR> images;};
    std::array<Eye,2> eye;
    DXGI_FORMAT format_=DXGI_FORMAT_UNKNOWN;
    SessionLifecycle lifecycle;
    SessionFrame frames;
    PFN_xrGetInstanceProcAddr resolver{};
#define XR_FN(name) PFN_xr##name name{}
    XR_FN(GetSystem);XR_FN(GetD3D12GraphicsRequirementsKHR);XR_FN(CreateSession);XR_FN(DestroySession);
    XR_FN(CreateReferenceSpace);XR_FN(DestroySpace);XR_FN(EnumerateViewConfigurationViews);
    XR_FN(EnumerateSwapchainFormats);XR_FN(CreateSwapchain);XR_FN(DestroySwapchain);XR_FN(EnumerateSwapchainImages);
    XR_FN(PollEvent);XR_FN(BeginSession);XR_FN(EndSession);XR_FN(WaitFrame);XR_FN(BeginFrame);XR_FN(EndFrame);
    XR_FN(LocateViews);XR_FN(AcquireSwapchainImage);XR_FN(WaitSwapchainImage);XR_FN(ReleaseSwapchainImage);
    XR_FN(StringToPath);XR_FN(CreateActionSet);XR_FN(DestroyActionSet);XR_FN(CreateAction);XR_FN(DestroyAction);
    XR_FN(SuggestInteractionProfileBindings);XR_FN(AttachSessionActionSets);XR_FN(SyncActions);
    XR_FN(GetActionStateVector2f);XR_FN(GetActionStateBoolean);XR_FN(GetActionStateFloat);
    XR_FN(GetActionStatePose);XR_FN(CreateActionSpace);XR_FN(LocateSpace);
#undef XR_FN
    static void check(XrResult r){if(XR_FAILED(r)||r==XR_SESSION_LOSS_PENDING)throw std::runtime_error("OpenXR runtime returned "+std::to_string(int(r)));}
    template<class T> void resolve(T& fn,const char* n){PFN_xrVoidFunction p{};check(resolver(instance,n,&p));if(!p)throw std::runtime_error("OpenXR missing required entry");fn=reinterpret_cast<T>(p);}
    XrPath path(const char* text){XrPath p{};check(StringToPath(instance,text,&p));return p;}
    XrAction action(XrActionType type,const char* n,const char* label,unsigned hand){
        XrActionCreateInfo c=xrValue<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);c.actionType=type;c.countSubactionPaths=1;c.subactionPaths=&hands[hand];
        std::copy_n(n,std::min(std::strlen(n),sizeof(c.actionName)-1),c.actionName);
        std::copy_n(label,std::min(std::strlen(label),sizeof(c.localizedActionName)-1),c.localizedActionName);
        XrAction a{};check(CreateAction(actions,&c,&a));return a;
    }
    void controls(){
        hands={path("/user/hand/left"),path("/user/hand/right")};
        XrActionSetCreateInfo c=xrValue<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);std::copy_n("scale_controls",14,c.actionSetName);
        std::copy_n("Scale controls",14,c.localizedActionSetName);check(CreateActionSet(instance,&c,&actions));
        walk=action(XR_ACTION_TYPE_VECTOR2F_INPUT,"walk","Walk",0);turn=action(XR_ACTION_TYPE_VECTOR2F_INPUT,"turn","Turn",1);
        shrink=action(XR_ACTION_TYPE_BOOLEAN_INPUT,"shrink","Shrink",1);grow=action(XR_ACTION_TYPE_BOOLEAN_INPUT,"grow","Grow",1);
        comfort=action(XR_ACTION_TYPE_BOOLEAN_INPUT,"turn_mode","Toggle smooth or snap turn",0);
        trigger=action(XR_ACTION_TYPE_FLOAT_INPUT,"fire","Fire",1);grip=action(XR_ACTION_TYPE_FLOAT_INPUT,"interact","Interact",1);
        XrActionCreateInfo pose=xrValue<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);pose.actionType=XR_ACTION_TYPE_POSE_INPUT;
        pose.subactionPaths=hands.data();pose.countSubactionPaths=2;
        std::copy_n("aim",3,pose.actionName);std::copy_n("Controller aim",14,pose.localizedActionName);
        check(CreateAction(actions,&pose,&aim));
        const XrActionSuggestedBinding b[]{
            {walk,path("/user/hand/left/input/thumbstick")},{turn,path("/user/hand/right/input/thumbstick")},
            {shrink,path("/user/hand/right/input/a/click")},{grow,path("/user/hand/right/input/b/click")},
            {trigger,path("/user/hand/right/input/trigger/value")},{grip,path("/user/hand/right/input/squeeze/value")},
            {comfort,path("/user/hand/left/input/thumbstick/click")},
            {aim,path("/user/hand/left/input/aim/pose")},{aim,path("/user/hand/right/input/aim/pose")}};
        XrInteractionProfileSuggestedBinding binding=xrValue<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
        binding.interactionProfile=path("/interaction_profiles/oculus/touch_controller");binding.countSuggestedBindings=9;
        binding.suggestedBindings=b;check(SuggestInteractionProfileBindings(instance,&binding));
        XrSessionActionSetsAttachInfo attach=xrValue<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);attach.actionSets=&actions;attach.countActionSets=1;
        check(AttachSessionActionSets(session,&attach));
        for(unsigned h=0;h<2;++h){XrActionSpaceCreateInfo sc=xrValue<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);sc.action=aim;sc.subactionPath=hands[h];sc.poseInActionSpace.orientation.w=1;check(CreateActionSpace(session,&sc,&handSpaces[h]));}
    }
public:
    struct Input {float walkX{},walkY{},turnX{},turnY{},trigger{},grip{};bool shrink{},grow{},firePressed{},interactPressed{},toggleTurn{},active{};std::array<std::optional<Pose>,2> aim{};std::array<std::optional<PinchHand>,2> pinches{};};
    PcOpenXr()=default;PcOpenXr(const PcOpenXr&)=delete;PcOpenXr& operator=(const PcOpenXr&)=delete;
    ~PcOpenXr(){
        pinchReader.release();
        for(auto& e:eye)if(e.swap)DestroySwapchain(e.swap);
        for(auto h:handSpaces)if(h)DestroySpace(h);
        if(space)DestroySpace(space);
        if(session)DestroySession(session);
        for(auto a:{walk,turn,shrink,grow,trigger,grip,aim,comfort})if(a)DestroyAction(a);
        if(actions)DestroyActionSet(actions);
    }
    // Must be invoked before xrCreateSession, on the same owner thread.
    void open(XrInstance i,PFN_xrGetInstanceProcAddr get,ID3D12Device* device,ID3D12CommandQueue* queue,bool handTracking=false){
        if(instance||!i||!get||!device||!queue)throw std::invalid_argument("OpenXR bridge needs fresh instance/device/direct queue");
        instance=i;resolver=get;
#define RESOLVE(n) resolve(n,"xr" #n)
        RESOLVE(GetSystem);RESOLVE(GetD3D12GraphicsRequirementsKHR);RESOLVE(CreateSession);RESOLVE(DestroySession);
        RESOLVE(CreateReferenceSpace);RESOLVE(DestroySpace);RESOLVE(EnumerateViewConfigurationViews);
        RESOLVE(EnumerateSwapchainFormats);RESOLVE(CreateSwapchain);RESOLVE(DestroySwapchain);RESOLVE(EnumerateSwapchainImages);
        RESOLVE(PollEvent);RESOLVE(BeginSession);RESOLVE(EndSession);RESOLVE(WaitFrame);RESOLVE(BeginFrame);RESOLVE(EndFrame);
        RESOLVE(LocateViews);RESOLVE(AcquireSwapchainImage);RESOLVE(WaitSwapchainImage);RESOLVE(ReleaseSwapchainImage);
        RESOLVE(StringToPath);RESOLVE(CreateActionSet);RESOLVE(DestroyActionSet);RESOLVE(CreateAction);RESOLVE(DestroyAction);
        RESOLVE(SuggestInteractionProfileBindings);RESOLVE(AttachSessionActionSets);RESOLVE(SyncActions);
        RESOLVE(GetActionStateVector2f);RESOLVE(GetActionStateBoolean);RESOLVE(GetActionStateFloat);
        RESOLVE(GetActionStatePose);RESOLVE(CreateActionSpace);RESOLVE(LocateSpace);
#undef RESOLVE
        XrSystemGetInfo si=xrValue<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;check(GetSystem(instance,&si,&system));
        XrGraphicsRequirementsD3D12KHR req=xrValue<XrGraphicsRequirementsD3D12KHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR);
        check(GetD3D12GraphicsRequirementsKHR(instance,system,&req));
        const auto luid=device->GetAdapterLuid();
        ID3D12Device* owner=nullptr;
        if(FAILED(queue->GetDevice(IID_PPV_ARGS(&owner)))||!owner)throw std::runtime_error("OpenXR queue has no device");
        const bool same=owner==device;owner->Release();
        if(!same)throw std::runtime_error("OpenXR queue belongs to another device");
        if(luid.HighPart!=req.adapterLuid.HighPart||luid.LowPart!=req.adapterLuid.LowPart||queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)
            throw std::runtime_error("OpenXR requires its exact adapter and a direct command queue");
        D3D_FEATURE_LEVEL required=req.minFeatureLevel;
        D3D12_FEATURE_DATA_FEATURE_LEVELS levels{1,&required,{}};
        if(FAILED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS,&levels,sizeof(levels)))||levels.MaxSupportedFeatureLevel<required)
            throw std::runtime_error("D3D12 device below OpenXR feature level");
        XrGraphicsBindingD3D12KHR graphics=xrValue<XrGraphicsBindingD3D12KHR>(XR_TYPE_GRAPHICS_BINDING_D3D12_KHR);graphics.device=device;graphics.queue=queue;
        XrSessionCreateInfo sc=xrValue<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);sc.next=&graphics;sc.systemId=system;check(CreateSession(instance,&sc,&session));
        (void)pinchReader.open(handTracking,instance,system,session,get);
        XrReferenceSpaceCreateInfo sp=xrValue<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);sp.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;sp.poseInReferenceSpace.orientation.w=1;
        check(CreateReferenceSpace(session,&sp,&space));controls();
        uint32_t count{};check(EnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr));
        if(count!=2)throw std::runtime_error("OpenXR primary stereo needs two views");
        std::array<XrViewConfigurationView,2> v{xrValue<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW),xrValue<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW)};
        check(EnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,v.data()));
        check(EnumerateSwapchainFormats(session,0,&count,nullptr));if(!count||count>256)throw std::runtime_error("OpenXR invalid swapchain formats");
        std::vector<int64_t> formats(count);check(EnumerateSwapchainFormats(session,count,&count,formats.data()));
        int64_t format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        if(std::find(formats.begin(),formats.end(),format)==formats.end())format=DXGI_FORMAT_R8G8B8A8_UNORM;
        if(std::find(formats.begin(),formats.end(),format)==formats.end())throw std::runtime_error("OpenXR no supported RGBA format");
        format_=DXGI_FORMAT(format);
        for(unsigned e=0;e<2;++e){
            auto& x=eye[e];x.w=v[e].recommendedImageRectWidth;x.h=v[e].recommendedImageRectHeight;
            if(!x.w||!x.h||x.w>4096||x.h>4096)throw std::runtime_error("OpenXR eye target outside bounded bridge");
            XrSwapchainCreateInfo s=xrValue<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);s.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
            s.format=format;s.sampleCount=1;s.width=x.w;s.height=x.h;s.faceCount=1;s.arraySize=1;s.mipCount=1;
            check(CreateSwapchain(session,&s,&x.swap));check(EnumerateSwapchainImages(x.swap,0,&count,nullptr));
            if(!count||count>16)throw std::runtime_error("OpenXR invalid image count");
            x.images.resize(count,xrValue<XrSwapchainImageD3D12KHR>(XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR));
            check(EnumerateSwapchainImages(x.swap,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(x.images.data())));
        }
    }
    bool running()const{return lifecycle.running&&!lifecycle.exit;}
    bool exited()const{return lifecycle.exit;}
    template<class Disarm> void events(Disarm disarm){
        const auto reset=[&]{for(auto& e:edges)e.press(0,false);disarm();};
        XrEventDataBuffer e=xrValue<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);XrResult r;
        while((r=PollEvent(instance,&e))==XR_SUCCESS){
            if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                const auto& v=*reinterpret_cast<const XrEventDataSessionStateChanged*>(&e);
                if(v.session==session){
                    const auto s=v.state;using E=SessionEvent;
                    lifecycle.event(s==XR_SESSION_STATE_READY?E::ready:s==XR_SESSION_STATE_FOCUSED?E::focused:s==XR_SESSION_STATE_VISIBLE?E::visible:
                        s==XR_SESSION_STATE_STOPPING?E::stopping:s==XR_SESSION_STATE_EXITING?E::exiting:s==XR_SESSION_STATE_LOSS_PENDING?E::loss:E::idle,
                        [&]{XrSessionBeginInfo b=xrValue<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);b.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;check(BeginSession(session,&b));},
                        [&]{check(EndSession(session));},reset);
                }
            }else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)lifecycle.event(SessionEvent::loss,[]{},[]{},reset);
            e=xrValue<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
        }
        if(r!=XR_EVENT_UNAVAILABLE)check(r);
    }
    Input input(XrTime time){
        Input out{};if(!lifecycle.focused){for(auto& e:edges)e.press(0,false);return out;}
        XrActiveActionSet a{actions,XR_NULL_PATH};XrActionsSyncInfo s=xrValue<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);s.countActiveActionSets=1;s.activeActionSets=&a;
        if(SyncActions(session,&s)!=XR_SUCCESS){for(auto& e:edges)e.press(0,false);return out;}
        XrActionStateGetInfo g=xrValue<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
        const auto vector=[&](XrAction act,unsigned hand,float& x,float& y){g.action=act;g.subactionPath=hands[hand];XrActionStateVector2f v=xrValue<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);check(GetActionStateVector2f(session,&g,&v));if(v.isActive){x=v.currentState.x;y=v.currentState.y;}};
        for(unsigned h=0;h<2;++h){
            g.action=aim;g.subactionPath=hands[h];XrActionStatePose p=xrValue<XrActionStatePose>(XR_TYPE_ACTION_STATE_POSE);check(GetActionStatePose(session,&g,&p));
            if(!p.isActive)continue;
            XrSpaceLocation where=xrValue<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);check(LocateSpace(handSpaces[h],space,time,&where));
            constexpr auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if((where.locationFlags&valid)==valid){const auto& q=where.pose;out.aim[h]=Pose{{q.position.x,q.position.y,q.position.z},{q.orientation.x,q.orientation.y,q.orientation.z,q.orientation.w}};}
        }
        const auto boolean=[&](XrAction act,unsigned edge,unsigned hand=1){g.action=act;g.subactionPath=hands[hand];XrActionStateBoolean v=xrValue<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);check(GetActionStateBoolean(session,&g,&v));return edges[edge].press(v.currentState?1.f:0.f,v.isActive&&out.aim[hand].has_value());};
        const auto analog=[&](XrAction act,unsigned edge,float& value){g.action=act;g.subactionPath=hands[1];XrActionStateFloat v=xrValue<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);check(GetActionStateFloat(session,&g,&v));value=v.isActive?v.currentState:0.f;return edges[edge].press(value,v.isActive&&out.aim[1].has_value());};
        vector(walk,0,out.walkX,out.walkY);vector(turn,1,out.turnX,out.turnY);
        if(!out.aim[0])out.walkX=out.walkY=0;if(!out.aim[1])out.turnX=out.turnY=0;
        out.shrink=boolean(shrink,0);out.grow=boolean(grow,1);out.firePressed=analog(trigger,2,out.trigger);out.interactPressed=analog(grip,3,out.grip);out.toggleTurn=boolean(comfort,4,0);out.pinches=pinchReader.sample(space,time);out.active=true;return out;
    }
    // Renderer callback must render the actual runtime image in RENDER_TARGET
    // state, leave it in RENDER_TARGET, and complete submission on the original queue.
    // No eye simulation occurs in the draw callback.
    template<class Update,class Draw,class Disarm> FrameOutcome render(Update update,Draw draw,Disarm disarm){
        if(!running())return FrameOutcome::runtimeSkip;
        XrFrameWaitInfo w=xrValue<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);XrFrameState state=xrValue<XrFrameState>(XR_TYPE_FRAME_STATE);check(WaitFrame(session,&w,&state));
        auto start=std::chrono::steady_clock::now();
        XrFrameBeginInfo b=xrValue<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);check(BeginFrame(session,&b));
        XrFrameEndInfo end=xrValue<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);end.displayTime=state.predictedDisplayTime;end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        bool ended=false;
        try{
            std::array<XrView,2> views{xrValue<XrView>(XR_TYPE_VIEW),xrValue<XrView>(XR_TYPE_VIEW)};XrViewState vs=xrValue<XrViewState>(XR_TYPE_VIEW_STATE);uint32_t count=0;
            XrViewLocateInfo loc=xrValue<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);loc.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;loc.displayTime=state.predictedDisplayTime;loc.space=space;
            if(state.shouldRender)check(LocateViews(session,&loc,&vs,2,&count,views.data()));
            FrameInput in{};in.shouldRender=state.shouldRender;in.periodNs=state.predictedDisplayPeriod;
            constexpr auto valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
            constexpr auto tracked=XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
            in.validViews=count==2&&(vs.viewStateFlags&valid)==valid;in.tracked=(vs.viewStateFlags&tracked)==tracked;
            if(in.validViews)for(unsigned i=0;i<2;++i){
                const auto& p=views[i].pose;const auto& f=views[i].fov;
                in.eyes[i]={{{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}},
                    {f.angleLeft,f.angleRight,f.angleDown,f.angleUp}};
            }
            std::array<XrCompositionLayerProjectionView,2> layerViews{xrValue<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW),xrValue<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW)};
            XrCompositionLayerProjection layer=xrValue<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);layer.space=space;layer.viewCount=2;layer.views=layerViews.data();
            const XrCompositionLayerBaseHeader* header=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
            return frames.frame(in,[&](std::size_t i){XrSwapchainImageAcquireInfo a=xrValue<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);uint32_t index{};check(AcquireSwapchainImage(eye[i].swap,&a,&index));return index;},
                [&](std::size_t i,int64_t timeout){XrSwapchainImageWaitInfo a=xrValue<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);a.timeout=timeout;auto r=WaitSwapchainImage(eye[i].swap,&a);if(r==XR_SESSION_LOSS_PENDING)return true;check(r);return r==XR_SUCCESS;},
                [&](std::size_t i){XrSwapchainImageReleaseInfo a=xrValue<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);check(ReleaseSwapchainImage(eye[i].swap,&a));},
                [&](const auto& poses){update(input(state.predictedDisplayTime),poses);},
                [&](std::size_t i,const StereoView& pose,uint32_t image){
                    auto& e=eye[i];draw(i,pose,e.images.at(image).texture,e.w,e.h);
                    auto& l=layerViews[i];l.pose=views[i].pose;l.fov=views[i].fov;l.subImage.swapchain=e.swap;l.subImage.imageRect.extent={int32_t(e.w),int32_t(e.h)};
                },[&]{for(auto& e:edges)e.press(0,false);disarm();},[&](bool shown){end.layerCount=shown?1:0;end.layers=shown?&header:nullptr;ended=true;check(EndFrame(session,&end));},
                [&]{return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count());});
        }catch(...){if(!ended){end.layerCount=0;end.layers=nullptr;(void)EndFrame(session,&end);}throw;}
    }
    const FrameTiming& telemetry()const{return frames.timing;}
    // The host must drain its D3D12 queue before destruction; this exposes
    // exactly the selected runtime swapchain format for RTV/PSO construction.
    DXGI_FORMAT format()const{return format_;}
};
}
#endif
