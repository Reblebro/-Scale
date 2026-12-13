// Native Quest lab, not yet the full !Scale world renderer.
#include <android_native_app_glue.h>
#include <android/log.h>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "vr-stereo.hpp"
#include "vr-terrain.hpp"
#include <array>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <string>
#include <algorithm>

namespace {
void check(XrResult r,const char* where){if(XR_FAILED(r))throw std::runtime_error(std::string(where)+": "+std::to_string(r));}
#define XR(call) check((call),#call)
void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
void log(const char* s){__android_log_print(ANDROID_LOG_INFO,"ScaleQuest", "%s",s);}
struct Eye {
    XrSwapchain swap{XR_NULL_HANDLE};
    int width{},height{};
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint fbo{},depth{};
};
struct Lab {
    XrInstance instance{XR_NULL_HANDLE};XrSystemId system{XR_NULL_SYSTEM_ID};
    XrSession session{XR_NULL_HANDLE};XrSpace space{XR_NULL_HANDLE};
    EGLDisplay display{EGL_NO_DISPLAY};EGLContext context{EGL_NO_CONTEXT};EGLSurface surface{EGL_NO_SURFACE};
    EGLConfig config{};std::array<Eye,2> eyes;
    GLuint program{},vao{},vbo{},terrainVao{},terrainVbo{};GLsizei terrainCount{};GLint matrix{};
    bool running=false,exit=false;
    ~Lab(){
        if(display!=EGL_NO_DISPLAY&&context!=EGL_NO_CONTEXT){
            for(auto& e:eyes){glDeleteFramebuffers(1,&e.fbo);glDeleteRenderbuffers(1,&e.depth);}
            glDeleteBuffers(1,&terrainVbo);glDeleteVertexArrays(1,&terrainVao);
            glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
        }
        for(auto& e:eyes)if(e.swap!=XR_NULL_HANDLE)xrDestroySwapchain(e.swap);
        if(space!=XR_NULL_HANDLE)xrDestroySpace(space);
        if(session!=XR_NULL_HANDLE)xrDestroySession(session);
        if(instance!=XR_NULL_HANDLE)xrDestroyInstance(instance);
        if(display!=EGL_NO_DISPLAY){eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);
            if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);eglTerminate(display);}
    }
    GLuint shader(GLenum kind,const char* source){
        GLuint s=glCreateShader(kind);glShaderSource(s,1,&source,nullptr);glCompileShader(s);
        GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
        if(!ok){char message[512]{};glGetShaderInfoLog(s,sizeof(message),nullptr,message);glDeleteShader(s);throw std::runtime_error(message);}
        return s;
    }
    void initGraphics(){
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr),"EGL initialize");
        require(eglBindAPI(EGL_OPENGL_ES_API),"EGL API");
        EGLint attr[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
        EGLint count=0;require(eglChooseConfig(display,attr,&config,1,&count)&&count==1,"EGL config");
        EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};context=eglCreateContext(display,config,EGL_NO_CONTEXT,ca);
        EGLint pa[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};surface=eglCreatePbufferSurface(display,config,pa);
        require(context!=EGL_NO_CONTEXT&&surface!=EGL_NO_SURFACE&&eglMakeCurrent(display,surface,surface,context),"EGL context");
        GLuint vs=shader(GL_VERTEX_SHADER,"#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec3 color; out vec3 tint; uniform mat4 m; void main(){tint=color;gl_Position=m*vec4(p,1.0);}");
        GLuint fs=shader(GL_FRAGMENT_SHADER,"#version 300 es\nprecision mediump float; in vec3 tint; out vec4 c; void main(){c=vec4(tint,1.0);}");
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        glDeleteShader(vs);glDeleteShader(fs);GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);require(ok,"shader link");matrix=glGetUniformLocation(program,"m");
        // Generate once. Both eyes reuse the same uploaded vertex buffer.
        const auto terrain=scalevr::terrainPatch();terrainCount=GLsizei(terrain.size());
        glGenVertexArrays(1,&terrainVao);glBindVertexArray(terrainVao);
        glGenBuffers(1,&terrainVbo);glBindBuffer(GL_ARRAY_BUFFER,terrainVbo);
        glBufferData(GL_ARRAY_BUFFER,terrain.size()*sizeof(scalevr::TerrainVertex),terrain.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),nullptr);
        glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),reinterpret_cast<void*>(3*sizeof(float)));
        // Stationary landmark, not a head-locked reticle or artificial motion.
        std::vector<float> vertices;
        auto point=[&](float x,float y,float z){vertices.insert(vertices.end(),{x,y,z});};
        // A single metre-wide landmark two metres forward.
        point(-.5f,0,-2);point(.5f,0,-2);point(.5f,0,-2);point(.5f,1,-2);
        point(.5f,1,-2);point(-.5f,1,-2);point(-.5f,1,-2);point(-.5f,0,-2);
        vertexCount=GLsizei(vertices.size()/3);
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(float),vertices.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
    }
    GLsizei vertexCount{};
    void init(android_app* app){
        PFN_xrInitializeLoaderKHR loader{};
        XR(xrGetInstanceProcAddr(XR_NULL_HANDLE,"xrInitializeLoaderKHR",reinterpret_cast<PFN_xrVoidFunction*>(&loader)));
        XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};li.applicationVM=app->activity->vm;li.applicationContext=app->activity->clazz;
        require(loader!=nullptr,"Android OpenXR loader unavailable");XR(loader(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&li)));
        const char* extensions[]={XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
        XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};ai.applicationVM=app->activity->vm;ai.applicationActivity=app->activity->clazz;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};ci.next=&ai;
        std::strncpy(ci.applicationInfo.applicationName,"!Scale Quest Lab",XR_MAX_APPLICATION_NAME_SIZE-1);
        ci.applicationInfo.applicationVersion=1;ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        ci.enabledExtensionCount=2;ci.enabledExtensionNames=extensions;XR(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;XR(xrGetSystem(instance,&si,&system));
        PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements{};
        XR(xrGetInstanceProcAddr(instance,"xrGetOpenGLESGraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        require(requirements!=nullptr,"GLES requirements unavailable");
        XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};XR(requirements(instance,system,&req));
        initGraphics();
        GLint major=0,minor=0;glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        auto version=XR_MAKE_VERSION(major,minor,0);require(version>=req.minApiVersionSupported&&version<=req.maxApiVersionSupported,"Unsupported GLES version");
        XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};binding.display=display;binding.config=config;binding.context=context;
        XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};sc.next=&binding;sc.systemId=system;XR(xrCreateSession(instance,&sc,&session));
        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;rs.poseInReferenceSpace.orientation.w=1;
        XR(xrCreateReferenceSpace(session,&rs,&space));
        uint32_t count=0;XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr));require(count==2,"Expected stereo views");
        std::array<XrViewConfigurationView,2> views{{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}}};
        XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,views.data()));
        XR(xrEnumerateSwapchainFormats(session,0,&count,nullptr));std::vector<int64_t> formats(count);XR(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
        int64_t format=GL_RGBA8;if(std::find(formats.begin(),formats.end(),format)==formats.end())format=GL_SRGB8_ALPHA8;
        require(std::find(formats.begin(),formats.end(),format)!=formats.end(),"No supported color format");
        for(size_t i=0;i<2;++i){
            auto& e=eyes[i];e.width=int(views[i].recommendedImageRectWidth);e.height=int(views[i].recommendedImageRectHeight);
            XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;sw.format=format;
            sw.sampleCount=1;sw.width=e.width;sw.height=e.height;sw.faceCount=1;sw.arraySize=1;sw.mipCount=1;
            XR(xrCreateSwapchain(session,&sw,&e.swap));XR(xrEnumerateSwapchainImages(e.swap,0,&count,nullptr));
            e.images.assign(count,{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
            XR(xrEnumerateSwapchainImages(e.swap,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())));
            glGenFramebuffers(1,&e.fbo);glGenRenderbuffers(1,&e.depth);glBindRenderbuffer(GL_RENDERBUFFER,e.depth);
            glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,e.width,e.height);
        }
        log("Native OpenXR stereo session initialized");
    }
    void events(){
        XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};XrResult result;
        while((result=xrPollEvent(instance,&e))==XR_SUCCESS){
            if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                auto state=reinterpret_cast<XrEventDataSessionStateChanged*>(&e)->state;
                if(state==XR_SESSION_STATE_READY&&!running){XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};begin.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;XR(xrBeginSession(session,&begin));running=true;}
                else if(state==XR_SESSION_STATE_STOPPING&&running){XR(xrEndSession(session));running=false;}
                else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)exit=true;
            }else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)exit=true;
            e={XR_TYPE_EVENT_DATA_BUFFER};
        }
        if(result!=XR_EVENT_UNAVAILABLE)check(result,"xrPollEvent");
    }
    void frame(){
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};XrFrameState state{XR_TYPE_FRAME_STATE};XR(xrWaitFrame(session,&wait,&state));
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};XR(xrBeginFrame(session,&begin));
        std::array<XrCompositionLayerProjectionView,2> layers{{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}}};
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;
        const XrCompositionLayerBaseHeader* submitted=nullptr;
        if(state.shouldRender){
            std::array<XrView,2> views{{{XR_TYPE_VIEW},{XR_TYPE_VIEW}}};XrViewState vs{XR_TYPE_VIEW_STATE};uint32_t count=0;
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;locate.displayTime=state.predictedDisplayTime;locate.space=space;
            XR(xrLocateViews(session,&locate,&vs,2,&count,views.data()));
            if(count==2&&(vs.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT)&&(vs.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT)){
                for(size_t i=0;i<2;++i){
                    const auto& p=views[i].pose;const auto& f=views[i].fov;auto& e=eyes[i];
                    auto m=scalevr::multiply(scalevr::projection({f.angleLeft,f.angleRight,f.angleDown,f.angleUp},.05,100),
                        scalevr::view({{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}}));
                    XrSwapchainImageAcquireInfo ac{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};uint32_t index;XR(xrAcquireSwapchainImage(e.swap,&ac,&index));
                    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=XR_INFINITE_DURATION;XR(xrWaitSwapchainImage(e.swap,&wi));
                    glBindFramebuffer(GL_FRAMEBUFFER,e.fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,e.images.at(index).image,0);
                    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,e.depth);
                    require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Eye framebuffer incomplete");
                    glViewport(0,0,e.width,e.height);glEnable(GL_DEPTH_TEST);glClearColor(.035f,.055f,.075f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    glUseProgram(program);glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
                    glBindVertexArray(terrainVao);glDrawArrays(GL_TRIANGLES,0,terrainCount);
                    glBindVertexArray(vao);glVertexAttrib3f(1,.30f,.85f,.56f);glDrawArrays(GL_LINES,0,vertexCount);
                    glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();
                    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};XR(xrReleaseSwapchainImage(e.swap,&ri));
                    layers[i].pose=p;layers[i].fov=f;layers[i].subImage.swapchain=e.swap;layers[i].subImage.imageRect.extent={e.width,e.height};
                }
                layer.viewCount=2;layer.views=layers.data();submitted=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
            }
        }
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};end.displayTime=state.predictedDisplayTime;end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        end.layerCount=submitted?1:0;end.layers=submitted?&submitted:nullptr;XR(xrEndFrame(session,&end));
    }
};
}
void android_main(android_app* app){
    app_dummy();
    try{
        Lab lab;lab.init(app);
        while(!app->destroyRequested&&!lab.exit){
            int events=0;android_poll_source* source=nullptr;
            int timeout=lab.running?0:100;
            while(ALooper_pollOnce(timeout,nullptr,&events,reinterpret_cast<void**>(&source))>=0){
                if(source)source->process(app,source);if(app->destroyRequested)break;timeout=0;
            }
            if(app->destroyRequested)break;
            lab.events();if(lab.running&&!lab.exit)lab.frame();
        }
    }catch(const std::exception& e){__android_log_print(ANDROID_LOG_ERROR,"ScaleQuest","%s",e.what());}
    if(!app->destroyRequested)ANativeActivity_finish(app->activity);
    while(!app->destroyRequested){
        int events=0;android_poll_source* source=nullptr;
        if(ALooper_pollOnce(100,nullptr,&events,reinterpret_cast<void**>(&source))>=0&&source)source->process(app,source);
    }
}
