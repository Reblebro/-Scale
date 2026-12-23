#pragma once
#include "vr-swapchain.hpp"
#include "vr-frame-timing.hpp"
#include "vr-stereo.hpp"
#include <stdexcept>
namespace scalevr {
enum class SessionEvent { idle,ready,synchronized,visible,focused,stopping,exiting,loss };
struct SessionLifecycle {
    bool running{},focused{},exit{};
    template<class Begin,class End,class Disarm>
    void event(SessionEvent e,Begin begin,End end,Disarm disarm){
        if(exit)return;
        focused=e==SessionEvent::focused&&running;
        if(!focused)disarm();
        if(e==SessionEvent::ready&&!running){begin();running=true;}
        else if(e==SessionEvent::stopping&&running){end();running=false;}
        else if(e==SessionEvent::exiting||e==SessionEvent::loss){exit=true;focused=false;}
    }
};
struct StereoView {Pose pose;Fov fov;};
struct FrameInput {bool shouldRender{},validViews{},tracked{};std::int64_t periodNs{};std::array<StereoView,2> eyes{};};
struct SessionFrame {
    StereoImages images;FrameTiming timing;
    template<class Acquire,class Wait,class Release,class Update,class Draw,class Disarm,class Submit,class Elapsed>
    FrameOutcome frame(const FrameInput& in,Acquire acquire,Wait wait,Release release,Update update,Draw draw,Disarm disarm,Submit submit,Elapsed elapsed){
        auto result=FrameOutcome::runtimeSkip;
        if(in.shouldRender&&in.validViews){
            bool rendered=images.render(in.periodNs,acquire,wait,release,[&](auto idx){
                // A tracked frame consumes input and simulation exactly once,
                // before either eye is drawn. Invalid tracking never moves.
                if(in.tracked)update(in.eyes);else disarm();
                for(std::size_t e=0;e<2;++e)draw(e,in.eyes[e],idx[e]);
            });
            result=rendered?FrameOutcome::submitted:FrameOutcome::imageWait;
            if(!rendered)disarm();
        }else{
            disarm();images.recycle(wait,release);
            if(in.shouldRender)result=FrameOutcome::invalidViews;
        }
        submit(result==FrameOutcome::submitted);
        const auto ns=elapsed();timing.finish(result,ns,in.periodNs);
        return result;
    }
};
}
