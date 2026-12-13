#pragma once

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <cstring>
#include "vr-frame-timing.hpp"

namespace scalevr {

// Optional GLES timer. The application continues normally on implementations
// without advertised timers or nonzero counter bits.
class QuestGpuTimer {
    static constexpr std::size_t slots=4;
    std::array<GLuint,slots> names_{};
    GpuQueryQueue<slots> queue_;
    PFNGLDELETEQUERIESEXTPROC delete_{};
    PFNGLBEGINQUERYEXTPROC begin_{};
    PFNGLENDQUERYEXTPROC end_{};
    PFNGLGETQUERYOBJECTUIVEXTPROC available_{};
    PFNGLGETQUERYOBJECTUI64VEXTPROC result_{};
    unsigned phase_{};
    bool supported_{};

    template<class Fn>
    static Fn proc(const char* name){
        return reinterpret_cast<Fn>(eglGetProcAddress(name));
    }
    static bool advertised(){
        GLint count=0;
        glGetIntegerv(GL_NUM_EXTENSIONS,&count);
        for(GLint i=0;i<count;++i){
            const auto* ext=reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,GLuint(i)));
            if(ext&&std::strcmp(ext,"GL_EXT_disjoint_timer_query")==0) return true;
        }
        return false;
    }
    static bool disjoint(){
        GLint state=0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT,&state);
        return state!=0;
    }

public:
    class Span {
        QuestGpuTimer* owner_{};
        std::size_t slot_{};
    public:
        Span()=default;
        Span(QuestGpuTimer& owner,std::size_t slot):owner_(&owner),slot_(slot){}
        Span(const Span&)=delete;
        Span& operator=(const Span&)=delete;
        ~Span(){
            if(owner_){
                owner_->end_(GL_TIME_ELAPSED_EXT);
                owner_->queue_.finish(slot_);
            }
        }
    };
    bool init(){
        if(!advertised()) return false;
        const auto gen=proc<PFNGLGENQUERIESEXTPROC>("glGenQueriesEXT");
        const auto bits=proc<PFNGLGETQUERYIVEXTPROC>("glGetQueryivEXT");
        delete_=proc<PFNGLDELETEQUERIESEXTPROC>("glDeleteQueriesEXT");
        begin_=proc<PFNGLBEGINQUERYEXTPROC>("glBeginQueryEXT");
        end_=proc<PFNGLENDQUERYEXTPROC>("glEndQueryEXT");
        available_=proc<PFNGLGETQUERYOBJECTUIVEXTPROC>("glGetQueryObjectuivEXT");
        result_=proc<PFNGLGETQUERYOBJECTUI64VEXTPROC>("glGetQueryObjectui64vEXT");
        if(!gen||!bits||!delete_||!begin_||!end_||!available_||!result_) return false;
        GLint validBits=0;
        bits(GL_TIME_ELAPSED_EXT,GL_QUERY_COUNTER_BITS_EXT,&validBits);
        if(validBits<=0) return false;
        gen(GLsizei(slots),names_.data());
        if(std::find(names_.begin(),names_.end(),0)!=names_.end()){
            release();
            return false;
        }
        (void)disjoint();
        supported_=true;
        return true;
    }
    bool supported() const {return supported_;}
    void invalidate(){queue_.invalidate();}
    void release(){
        if(delete_&&std::any_of(names_.begin(),names_.end(),[](GLuint name){return name!=0;}))
            delete_(GLsizei(slots),names_.data());
        names_={};
        supported_=false;
    }
    [[nodiscard]] Span measure(){
        if(!supported_||(++phase_%4)!=0) return {};
        const auto slot=queue_.start();
        if(!slot) return {};
        begin_(GL_TIME_ELAPSED_EXT,names_[*slot]);
        return Span(*this,*slot);
    }
    TimingSamples collect(){
        if(!supported_) return {};
        return queue_.collect(
            [this](std::size_t i){
                GLuint ready=0;
                available_(names_[i],GL_QUERY_RESULT_AVAILABLE_EXT,&ready);
                return ready!=0;
            },
            [this](std::size_t i){
                GLuint64 value=0;
                result_(names_[i],GL_QUERY_RESULT_EXT,&value);
                return value;
            },disjoint);
    }
};
} // namespace scalevr
