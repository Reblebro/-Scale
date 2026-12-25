#include "campaign-swim-checks.hpp"
#include "campaign-sub-checks.hpp"
#include "game.hpp"
#include <random>
#include "menu-frame-input.hpp"
#include "controller.hpp"
#include "gamepad-menu-nav.hpp"
#include "gyro-controls.hpp"
#include "sprint-control.hpp"
#include "platform.hpp"
#include "world-picker.hpp"
#include "scale-version.hpp"
#include "vulkan-capabilities.hpp"
#include "dlss-integration.hpp"
#include "native-backend-probe.hpp"
#include "dx-native.hpp"
#include "dx-sdl-window.hpp"
#include "render-command-packet.hpp"
// Windows capability headers may define the legacy near/far macros.
#ifdef _WIN32
#undef near
#undef far
#endif
#include "dx-replay.hpp"
#include <chrono>
#include <charconv>
#include <cstdlib>
#include <iostream>
#include <fstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far
#else
#include <unistd.h>
#endif
#include <stdexcept>
#include <thread>
#include <filesystem>
#include <string>
#include <memory>
#include <algorithm>
#include <cctype>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/types.h>
#endif
// Include the save implementation after the original SDK include order.
#include "campaign-save.hpp"

namespace {
std::filesystem::path executableDirectory(){
#ifdef _WIN32
    std::wstring path(32768,L'\0');
    const auto size=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if(!size || size>=path.size())throw std::runtime_error("Could not locate the game executable.");
    path.resize(size);
    return std::filesystem::path(path).parent_path();
#else
    return std::filesystem::canonical("/proc/self/exe").parent_path();
#endif
}
// Normal double-click startup is update-aware on both platforms, even when
// the player opens the executable instead of the Play-!Scale launcher.
// Test/diagnostic CLI invocations keep working directly with no network.
// The launcher sets SCALE_UPDATER_LAUNCHER while running the chosen game;
// that marker prevents recursion and keeps all activation outside the game.
int delegateDefaultLaunchToUpdater(int argc) {
    if(argc!=1 || std::getenv("SCALE_UPDATER_LAUNCHER") ||
       std::getenv("SCALE_DISABLE_UPDATE_CHECKS") ||
       std::getenv("SteamAppId") || std::getenv("SteamGameId"))return -1;
    auto root=executableDirectory();
    if(root.parent_path().filename()=="versions" &&
       root.parent_path().parent_path().filename()==".scale-updates")
        root=root.parent_path().parent_path().parent_path();
#ifdef _WIN32
    const auto script=root/"updater"/"Scale-Updater.ps1";
    if(!std::filesystem::is_regular_file(script))return -1;
    // File paths on Windows cannot contain literal double quotes. Avoid cmd.exe
    // and shell interpolation; keep the PowerShell runner hidden on double-click.
    std::wstring command=L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+
        script.wstring()+L"\" -Root \""+root.wstring()+L"\" -Launch";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                       nullptr,root.c_str(),&startup,&process))return -1;
    CloseHandle(process.hThread);
    const DWORD waited=WaitForSingleObject(process.hProcess,INFINITE);
    DWORD code=1;
    if(waited!=WAIT_OBJECT_0 || !GetExitCodeProcess(process.hProcess,&code))code=1;
    CloseHandle(process.hProcess);
    return static_cast<int>(code);
#else
    const auto script=root/"Play-!Scale.sh";
    if(!std::filesystem::is_regular_file(script))return -1;
    // exec preserves the original process lifetime and sends normal launches
    // through the stable-only updater. The launcher holds the save/session lock.
    const auto path=script.string();
    execl("/bin/sh","sh",path.c_str(),static_cast<char*>(nullptr));
    return -1;  // No launcher or exec failure: never prevent local gameplay.
#endif
}

// Menu-only update discovery. A different process may download and validate
// published STABLE releases. It must never activate a new executable or
// snapshot saves while this process is running (including at the menu).
void checkStableReleasesAtMenu(const std::filesystem::path& executableBase) {
    if(std::getenv("SCALE_DISABLE_UPDATE_CHECKS") || std::getenv("SteamAppId") ||
       std::getenv("SteamGameId"))return;
    auto root=executableBase;
    if(root.parent_path().filename()=="versions" &&
       root.parent_path().parent_path().filename()==".scale-updates")
        root=root.parent_path().parent_path().parent_path();
#ifdef _WIN32
    auto script=executableBase/"updater"/"Scale-Updater.ps1";
    if(!std::filesystem::exists(script))script=root/"updater"/"Scale-Updater.ps1";
    if(!std::filesystem::exists(script))return;
    // CreateProcessW avoids shell interpolation and never waits for network.
    std::wstring command=L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+
        script.wstring()+L"\" -Root \""+root.wstring()+L"\" -BackgroundCheck -MenuCheck";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if(CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                      nullptr,root.c_str(),&startup,&process)){
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
    }
#else
    auto script=executableBase/"updater"/"scale_update.py";
    if(!std::filesystem::exists(script))script=root/"updater"/"scale_update.py";
    if(!std::filesystem::exists(script))return;
    // Double-fork; no zombies and no inherited terminal pipes.
    const pid_t child=fork();
    if(child<0)return;
    if(child==0){
        const pid_t worker=fork();
        if(worker<0)_exit(127);
        if(worker>0)_exit(0);
        setsid();
        const int devnull=open("/dev/null",O_RDWR);
        if(devnull>=0){dup2(devnull,STDIN_FILENO);dup2(devnull,STDOUT_FILENO);
            dup2(devnull,STDERR_FILENO);if(devnull>2)close(devnull);}
        const auto s=script.string(),r=root.string();
        execlp("python3","python3",s.c_str(),"--root",r.c_str(),"--menu-check",static_cast<char*>(nullptr));
        _exit(127);
    }
    int result=0;
    while(waitpid(child,&result,0)<0 && errno==EINTR){}
#endif
}

// Only launchers activate staged updates. The game may request a controlled
// restart at the world-free picker, after all active saves have been closed.
constexpr int UpdateMenuRestart=42;
bool stagedUpdateAtMenu(const std::filesystem::path& executableBase){
    const char* restarted=std::getenv("SCALE_UPDATE_RESTARTED");
    if(!std::getenv("SCALE_UPDATER_LAUNCHER") ||
       std::getenv("SCALE_DISABLE_UPDATE_CHECKS") ||
       (restarted && std::string_view(restarted)=="1") ||
       std::getenv("SteamAppId") || std::getenv("SteamGameId"))return false;
    auto root=executableBase;
    if(root.parent_path().filename()=="versions" &&
       root.parent_path().parent_path().filename()==".scale-updates")
        root=root.parent_path().parent_path().parent_path();
    std::ifstream pending(root/".scale-updates"/"pending.txt");
    std::string tag;
    if(!(pending>>tag) || tag.size()>40 || tag.size()<6 ||
       tag.front()!='v' ||
       tag.find_first_not_of("v0123456789.")!=std::string::npos ||
       std::count(tag.begin(),tag.end(),'.')!=2)return false;
    // The launcher will still verify signature, hash and executable identity.
    return std::filesystem::is_regular_file(root/".scale-updates"/"versions"/tag/"scale-update.json");
}

// Backends are selected before any GL context is created. Until native GPU
// command encoders are ported, only OpenGL and Linux Mesa's Vulkan/Zink GL
// driver can actually render this scene. Never claim this uses native Vulkan,
// RTX, or DLSS; Zink translates OpenGL to Vulkan below our engine.
enum class BackendRequest { OpenGL, VulkanZink, D3D11, D3D12 };
BackendRequest parseBackend(std::string_view name){
    if(name=="opengl" || name=="gl")return BackendRequest::OpenGL;
    if(name=="vulkan" || name=="zink")return BackendRequest::VulkanZink;
    if(name=="d3d11" || name=="dx11")return BackendRequest::D3D11;
    if(name=="d3d12" || name=="dx12")return BackendRequest::D3D12;
    throw std::runtime_error("Unknown renderer. Choices: opengl, vulkan, d3d11, d3d12.");
}
void reportRenderers(std::ostream& out){
    out<<"OpenGL 3.3: ready (native scene renderer)\n";
#ifdef __linux__
    out<<"Vulkan: experimental via Mesa Zink (OpenGL translated to Vulkan); requires driver support\n";
#else
    out<<"Vulkan: native scene renderer not yet implemented\n";
#endif
    out<<"D3D11: native Windows geometry preview available (--dx-preview d3d11); full game still uses OpenGL\n";
    out<<"D3D12: experimental native Windows gameplay after actual startup probe; OpenGL fallback if unavailable\n";
    out<<"DLSS / hardware RTX: not active in any current !Scale renderer\n";
}
#ifndef _WIN32
struct MesaEnvironment {
    struct Entry {const char* name;bool existed;std::string previous;};
    std::array<Entry,3> entries{};
    bool active=false;
    void start(){
        if(active)return;
        int index=0;
        for(const char* key: {"GALLIUM_DRIVER","MESA_LOADER_DRIVER_OVERRIDE","__GLX_VENDOR_LIBRARY_NAME"}){
            const char* old=std::getenv(key);
            entries[index++]={key,old!=nullptr,old?old:""};
        }
        setenv("GALLIUM_DRIVER","zink",1);
        setenv("MESA_LOADER_DRIVER_OVERRIDE","zink",1);
        setenv("__GLX_VENDOR_LIBRARY_NAME","mesa",1);
        active=true;
    }
    void restore(){
        if(!active)return;
        for(const auto& item:entries){
            if(item.existed)setenv(item.name,item.previous.c_str(),1);
            else unsetenv(item.name);
        }
        active=false;
    }
    ~MesaEnvironment(){restore();}
};
bool isZinkContext(){
    using GetString=const unsigned char*(*)(unsigned);
    const auto get=reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    if(!get)return false;
    const auto* bytes=get(0x1f01); // GL_RENDERER
    if(!bytes)return false;
    std::string name(reinterpret_cast<const char*>(bytes));
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return std::tolower(c);});
    return name.find("zink")!=std::string::npos;
}
#endif

struct Window {
    SDL_Window* handle{};
    SDL_GLContext context{};
    bool fullscreen=false,offscreen=false,nativeDx=false;
    explicit Window(bool windowed,bool hidden,bool capture,bool campaignProfile=false,bool dx=false):nativeDx(dx) {
        if(nativeDx){
#ifdef _WIN32
            if(SDL_Init(platform::InitVideo)!=0)throw std::runtime_error(SDL_GetError());
            auto flags=platform::Resizable|platform::HighDpi|(hidden?platform::Hidden:0);
            handle=SDL_CreateWindow("!Scale | Native DX12 prototype",platform::Center,platform::Center,
                hidden?960:1280,hidden?540:720,flags);
            if(!handle||!dxsdl::hwnd(handle)){
                if(handle)SDL_DestroyWindow(handle);
                handle=nullptr;SDL_Quit();
                throw std::runtime_error("Could not obtain a native Windows SDL window for DX12.");
            }
            fullscreen=!hidden&&!windowed&&SDL_SetWindowFullscreen(handle,platform::Fullscreen)==0;
            return;
#else
            throw std::runtime_error("Native DX12 live prototype requires Windows.");
#endif
        }
        std::vector<const char*> choices{nullptr};
        if(!hidden && !std::getenv("SDL_VIDEODRIVER") && std::getenv("DISPLAY") && std::getenv("WAYLAND_DISPLAY"))
            choices={"x11","wayland"};
        std::string why;
        for(const char* name:choices){
            if(name)SDL_SetHint("SDL_VIDEODRIVER",name);
            if(SDL_Init(platform::InitVideo)==0){
                SDL_GL_ResetAttributes();
                SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);
                // SDL defaults only request RGB332 minima. Mesa WGL can select
                // RGBA4444, visibly quantizing otherwise full-detail terrain.
                // Require a true 8-bit drawable on both native platforms.
                SDL_GL_SetAttribute(0,8);SDL_GL_SetAttribute(1,8);SDL_GL_SetAttribute(2,8);
                SDL_GL_SetAttribute(3,8);SDL_GL_SetAttribute(4,32);
                SDL_GL_SetAttribute(5,1);SDL_GL_SetAttribute(6,24);
                const auto flags=platform::OpenGL|platform::Resizable|platform::HighDpi|(hidden?platform::Hidden:0);
                handle=SDL_CreateWindow("!Scale",platform::Center,platform::Center,campaignProfile?1920:capture?2560:1280,campaignProfile?1080:capture?1440:720,flags);
                if(handle)context=SDL_GL_CreateContext(handle);
                if(context){
                    int red=0,green=0,blue=0;
                    if(SDL_GL_GetAttribute(0,&red)!=0||SDL_GL_GetAttribute(1,&green)!=0||
                        SDL_GL_GetAttribute(2,&blue)!=0||red<8||green<8||blue<8){
                        SDL_GL_DeleteContext(context);context=nullptr;
                        SDL_DestroyWindow(handle);handle=nullptr;SDL_Quit();
                        if(!why.empty())why+="; ";
                        why+="OpenGL drawable does not provide 8-bit RGB";
                        continue;
                    }
                    std::cout<<"OpenGL drawable RGB bits: "<<red<<"/"<<green<<"/"<<blue<<"\n";
                    offscreen=std::string_view(SDL_GetCurrentVideoDriver())=="offscreen";
                    fullscreen=!hidden && !offscreen && !windowed && SDL_SetWindowFullscreen(handle,platform::Fullscreen)==0;
                    SDL_GL_SetSwapInterval(hidden?0:1);
                    std::cout<<"!Scale "<<scaleversion::Current<<" using "<<SDL_GetCurrentVideoDriver()<<" graphics.\n";
                    return;
                }
            }
            if(!why.empty())why+="; ";
            why+=std::string(name?name:"SDL")+": "+SDL_GetError();
            if(handle){SDL_DestroyWindow(handle);handle=nullptr;}
            SDL_Quit();
        }
        throw std::runtime_error("Could not open OpenGL 3.3 ("+why+"). Try launching with --windowed --software.");
    }
    ~Window(){if(context)SDL_GL_DeleteContext(context);if(handle)SDL_DestroyWindow(handle);SDL_Quit();}
    void drawable(int* w,int* h)const{
#ifdef _WIN32
        if(nativeDx){if(!dxsdl::drawable(handle,*w,*h))*w=*h=0;return;}
#endif
        SDL_GL_GetDrawableSize(handle,w,h);
    }
    bool useWarp=false, preferWarp=false, relative=false;
    void center(int& x,int& y) const {
        SDL_GetWindowSize(handle,&x,&y);
        x/=2;y/=2;
    }
    void capture(bool enabled) {
        SDL_SetRelativeMouseMode(0);
        useWarp=relative=false;
        if(enabled){
            const bool canWarp=std::string_view(SDL_GetCurrentVideoDriver())!="wayland";
            if(!preferWarp || !canWarp)
                relative=SDL_SetRelativeMouseMode(1)==0 && SDL_GetRelativeMouseMode();
            useWarp=canWarp && !relative;
            if(useWarp){
                int x,y;center(x,y);SDL_WarpMouseInWindow(handle,x,y);
            }
        }
        SDL_SetWindowGrab(handle,relative || useWarp);
        int x,y;SDL_GetRelativeMouseState(&x,&y);
        SDL_ShowCursor(!(relative || useWarp));
    }
    void look(Game& game,int eventX,int eventY,bool moved) {
        int x=0,y=0;
        if(useWarp){
            if(!moved)return;
            int cx,cy;center(cx,cy);
            SDL_GetMouseState(&x,&y);x-=cx;y-=cy;
            if(x||y)SDL_WarpMouseInWindow(handle,cx,cy);
        }else if(relative){
            SDL_GetRelativeMouseState(&x,&y);
            if(!x&&!y){x=eventX;y=eventY;}
        }else{
            x=eventX;y=eventY;
        }
        if(x||y)game.look(x,y);
    }
};
void checkBundle(const std::filesystem::path& base,const std::filesystem::path& data) {
    std::error_code error;
    const auto font=base/"assets"/"font.gray";
    if(std::filesystem::file_size(font,error)!=46080 || error)
        throw std::runtime_error("Missing or invalid font at "+font.string()+
            ". Extract the complete !Scale ZIP and launch the game.");
    if(std::filesystem::file_size(base/"assets"/"menu.gray",error)!=78336 || error)
        throw std::runtime_error("Missing menu font atlas. Extract the full !Scale ZIP.");
    for(int row=-64;row<64;row++){
        auto file=data/("row-"+std::to_string(row)+".bin");
        if(std::filesystem::file_size(file,error)!=8388608 || error)
            throw std::runtime_error("Missing or incomplete terrain file "+file.string()+
                ". Extract the full ZIP, including the world folder.");
    }
}
void reportLaunchError(const std::string& error,bool interactive) {
    std::cerr<<"!Scale: "<<error<<"\n";
    if(!interactive)return;
    std::filesystem::path state;
#ifdef _WIN32
    if(const auto* local=_wgetenv(L"LOCALAPPDATA");local && *local)state=local;
#else
    auto pref=std::getenv("XDG_STATE_HOME"),home=std::getenv("HOME");
    if(pref&&*pref)state=pref;
    else if(home&&*home)state=std::filesystem::path(home)/".local/state";
#endif
    std::string message=error;
    if(!state.empty()){
        const auto folder=state/"scale-frontier";
        std::error_code failure;
        std::filesystem::create_directories(folder,failure);
        if(!failure){
            const auto file=folder/"launch-error.log";
            std::ofstream out(file);
            if(out){
                out<<"!Scale "<<scaleversion::Current<<": "<<error<<"\n";
                message+="\n\nDetails saved to "+file.string();
            }
        }
    }
#ifdef _WIN32
    MessageBoxA(nullptr,message.c_str(),"!Scale launch error",MB_OK | MB_ICONERROR);
#else
    if(!isatty(STDERR_FILENO) && (std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY")))
        SDL_ShowSimpleMessageBox(0x10,"!Scale launch error",message.c_str(),nullptr);
#endif
}
std::filesystem::path defaultSave() {
#ifdef _WIN32
    const auto* local=_wgetenv(L"LOCALAPPDATA");
    return local && *local?std::filesystem::path(local)/"scale-frontier"/"world.save":std::filesystem::path{};
#else
    const char* data=std::getenv("XDG_DATA_HOME");
    if(data && *data)return std::filesystem::path(data)/"scale-frontier"/"world.save";
    const char* home=std::getenv("HOME");
    return home?std::filesystem::path(home)/".local/share/scale-frontier/world.save":std::filesystem::path{};
#endif
}
}

int runLeviathanDesktop(bool smoke);
int main(int argc,char* argv[]) {
    if(argc==2 && std::string_view(argv[1])=="--campaign-swim-test"){
        try {campaignSwimChecks();std::cout<<"PASS campaign swim, surface, shore exit, collision, and cadence\n";return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2 && std::string_view(argv[1])=="--campaign-sub-test"){
        try {campaignSubChecks();std::cout<<"PASS campaign scout sub: spawning, boarding, steering, water/terrain and safe exit\n";return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2 && std::string_view(argv[1])=="--leviathan-lab")return runLeviathanDesktop(false);
    if(argc==2 && std::string_view(argv[1])=="--leviathan-lab-smoke")return runLeviathanDesktop(true);
    if(argc==1){
        const int delegated=delegateDefaultLaunchToUpdater(argc);
        if(delegated>=0)return delegated;
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--version"){
        std::cout << "!Scale " << scaleversion::Current << '\n';
        return 0;
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dx-scene-report")
        return dxnative::reportScene(std::cout);
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dx-shader-check")
        return dxnative::checkShaders(std::cout);
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dx-replay-report"){
        if(i+1>=argc){std::cerr<<"--dx-replay-report requires a developer archive path\n";return 2;}
        try{
            const auto archive=dxreplay::read(argv[i+1]);
            std::cout<<"Actual captured scene subset: "<<archive.scene.packets.size()<<" draw packets, "
                     <<archive.scene.mesh.vertices.size()<<" retained vertices, "<<archive.scene.mesh.indices.size()/3
                     <<" triangles; "<<archive.width<<'x'<<archive.height<<" original drawable\n"
                     <<"Unported sky/post/HUD/shadow commands: "<<archive.omittedSky<<'/'
                     <<archive.omittedPost<<'/'<<archive.omittedHud<<'/'<<archive.omittedShadow
                     <<"; cached canopy dependency "<<archive.cachedCanopy<<". Not a complete gameplay frame.\n";
            return 0;
        }catch(const std::exception& e){std::cerr<<"Invalid replay: "<<e.what()<<'\n';return 1;}
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dlss-readiness"){
        dlss::reportReadiness(std::cout);
        return 0;
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--list-renderers"){
        reportRenderers(std::cout);
        nativebackend::report(std::cout);
        return 0;
    }
    // The native DirectX experiment is isolated from world load: it renders
    // real HLSL-driven geometry to a real DXGI swapchain, without claiming
    // that the complex OpenGL world renderer has been ported yet.
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dx-preview"){
        if(i+1>=argc){std::cerr<<"--dx-preview requires d3d11 or d3d12\n";return 2;}
        dxnative::Options options;
        const std::string_view api=argv[++i];
        if(api=="d3d11" || api=="dx11")options.api=dxlifecycle::Api::D3D11;
        else if(api=="d3d12" || api=="dx12")options.api=dxlifecycle::Api::D3D12;
        else {std::cerr<<"Unknown DirectX preview API; choose d3d11 or d3d12.\n";return 2;}
        for(int j=1;j<argc;++j){
            const std::string_view v=argv[j];
            if(v=="--dx-warp")options.warp=true;
            if(v=="--dx-hidden")options.hidden=true;
            if(v=="--dx-replay" || v=="--dx-capture"){
                auto& path=v=="--dx-replay"?options.replay:options.capture;
                if(!path.empty() || j+1>=argc || std::string_view(argv[j+1]).empty() ||
                   std::string_view(argv[j+1]).starts_with("--")){
                    std::cerr<<v<<" requires one file path\n";return 2;
                }
                const std::string_view raw=argv[++j];
                try{
                    path=std::filesystem::path(std::u8string(raw.begin(),raw.end()));
                }catch(const std::filesystem::filesystem_error&){
                    std::cerr<<v<<" requires a valid UTF-8 file path\n";return 2;
                }
            }
            if(v=="--dx-frames"){
                if(j+1>=argc){std::cerr<<"Missing --dx-frames count\n";return 2;}
                unsigned count=0;const std::string_view value=argv[++j];
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),count);
                if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || count<1 || count>10000){
                    std::cerr<<"--dx-frames must be 1..10000\n";return 2;
                }
                options.frames=count;
            }
        }
        if(options.api!=dxlifecycle::Api::D3D12 &&
           (!options.replay.empty() || !options.capture.empty())){
            std::cerr<<"DirectX replay and capture require --dx-preview d3d12\n";return 2;
        }
        return dxnative::runPreview(options,std::cout);
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dx-replay" ||
                               std::string_view(argv[i])=="--dx-capture"){
        std::cerr<<"DirectX replay and capture require --dx-preview d3d12\n";return 2;
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--graphics-report"){
        reportRenderers(std::cout);
        nativebackend::report(std::cout);
        graphicsbackend::reportCapabilities(std::cout);
        return 0;
    }
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--rtx-capabilities"){
        graphicsbackend::reportCapabilities(std::cout);
        return 0;
    }
#ifdef _WIN32
    SDL_SetMainReady();
#endif
    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--coop-voice-device-proof"){
        // This proof is explicitly dummy-only even on a workstation with a
        // real microphone. Verify the driver before creating either device.
        SDL_SetHint("SDL_AUDIODRIVER","dummy");
        if(SDL_Init(0x10)!=0){std::cerr<<"Dummy SDL audio initialization failed\n";return 2;}
        const char* driver=SDL_GetCurrentAudioDriver();
        if(!driver||std::string_view(driver)!="dummy"){SDL_Quit();std::cerr<<"No dummy driver; microphone not opened\n";return 2;}
        bool ok=false;
        {
            scale::voice::Devices devices;
            ok=!devices.recording()&&!devices.playing()&&!devices.capture(false)&&devices.capture(true)&&devices.recording();
            for(unsigned n=0;n<25&&devices.queuedInputFrames()==0;++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
            ok=ok&&devices.queuedInputFrames()>0&&!devices.read()&&devices.inputLevel==0.;
            devices.stopInput();ok=ok&&!devices.recording()&&devices.output();
            scale::voice::Stereo silence{};ok=ok&&devices.write(silence);
            devices.stop();ok=ok&&!devices.recording()&&!devices.playing();
        }
        SDL_Quit();
        if(ok)std::cout<<"PASS dummy-only SDL capture/playback lifecycle: default closed, explicit start, gate silence, stop and clear\n";
        return ok?0:2;
    }
    bool interactive=true;
    try {
        const auto base=executableDirectory();
        auto data=base/"world",save=defaultSave();
        std::filesystem::path smoke;
        std::optional<scale::net::Invite> coopHost,coopJoin;
        bool coopProof=false;
        std::filesystem::path coopVoiceKeyFile,coopRadioFile;
        scale::voice::Settings coopVoiceSettings;coopVoiceSettings.mode=scale::voice::Mode::Listen;
        bool explicitVoiceSettings=false;

        int renderPercent=100,benchmarkPreset=-1;bool explicitRenderScale=false;
        bool explicitBackend=false;BackendRequest requestedBackend=BackendRequest::OpenGL;
        bool dxLivePrototype=false,dxLiveSmoke=false,dxLiveWarp=false,dxLiveTemporal=false;
        std::filesystem::path dxLiveCapture;
        bool renderPacketProof=false,fractalTest=false,worldThreadTest=false,generatedHorrorTest=false,windowed=false,witnessRecoilTest=false,verify=false,animationTest=false,patrolTest=false,playTest=false,scoutPlayTest=false,noSave=false,installation=false,startup=false,benchmark=false,goblinBenchmark=false,campaignBenchmark=false,explicitSave=false,menuPreview=false,witnessPreview=false,modernPreview=false,graphicsPreview=false,horrorVerify=false,goblinPreview=false,fortressPreview=false,districtPreview=false,northPreview=false,realmPreview=false;
        for(int i=1;i<argc;i++) {
            std::string_view arg=argv[i];
            if(arg=="--coop-host" && i+1<argc){
                coopHost=scale::net::parseJoinSecret(argv[++i]);
                if(!coopHost)throw std::runtime_error("Co-op host requires sc1/IPv4:port/hex-token.");
            }else if(arg=="--coop-join" && i+1<argc){
                coopJoin=scale::net::parseJoinSecret(argv[++i]);
                if(!coopJoin)throw std::runtime_error("Co-op join requires sc1/IPv4:port/hex-token.");
                noSave=true;
            }else if(arg=="--coop-radio-file"&&i+1<argc){coopRadioFile=argv[++i];}
            else if(arg=="--coop-voice-key-file"&&i+1<argc){coopVoiceKeyFile=argv[++i];explicitVoiceSettings=true;}
            else if(arg=="--coop-voice-mode"&&i+1<argc){
                const std::string_view mode=argv[++i];explicitVoiceSettings=true;
                if(mode=="ptt")coopVoiceSettings.mode=scale::voice::Mode::PushToTalk;
                else if(mode=="open")coopVoiceSettings.mode=scale::voice::Mode::OpenMic;
                else if(mode=="listen")coopVoiceSettings.mode=scale::voice::Mode::Listen;
                else throw std::runtime_error("Voice mode must be listen, ptt, or open.");
            }else if(arg=="--coop-voice-device"&&i+1<argc){coopVoiceSettings.device=argv[++i];explicitVoiceSettings=true;}
            else if(arg=="--coop-voice-no-pitch"){coopVoiceSettings.pitch=false;explicitVoiceSettings=true;}
            else if(arg=="--coop-render-proof" && i+1<argc){coopProof=true;smoke=argv[++i];noSave=true;modernPreview=true;}
            else if(arg=="--windowed")windowed=true;
            else if(arg=="--no-save")noSave=true;
            else if(arg=="--render-packet-proof")renderPacketProof=true;
            else if(arg=="--dx-live-prototype")dxLivePrototype=true;
            else if(arg=="--dx-live-smoke")dxLivePrototype=dxLiveSmoke=true;
            else if(arg=="--dx-live-temporal-smoke")dxLivePrototype=dxLiveSmoke=dxLiveTemporal=true;
            else if(arg=="--dx-live-warp")dxLiveWarp=true;
            else if(arg=="--dx-live-capture" && i+1<argc){
                std::string_view raw=argv[++i];
                if(raw.empty()||raw.starts_with("--"))throw std::runtime_error("Missing live capture path.");
                dxLiveCapture=std::filesystem::path(std::u8string(raw.begin(),raw.end()));
            }
            else if(arg=="--self-test")verify=true;
            else if(arg=="--play-test")playTest=true;
            else if(arg=="--campaign-sub-play-test")scoutPlayTest=true;
            else if(arg=="--verify-witness-recoil")witnessRecoilTest=true;
            else if(arg=="--verify-goblin-ai")patrolTest=true;
            else if(arg=="--verify-goblin-animation")animationTest=true;
            else if(arg=="--check-install")installation=true;
            else if(arg=="--startup-test")startup=true;
            else if(arg=="--benchmark")benchmark=true;
            else if(arg=="--benchmark-goblins")benchmark=goblinBenchmark=true;
            else if(arg=="--benchmark-campaign")benchmark=campaignBenchmark=true;
            else if(arg=="--benchmark-preset" && i+1<argc){
                const std::string_view value=argv[++i];
                if(value=="standard")benchmarkPreset=1;
                else if(value=="pace120")benchmarkPreset=4;
                else throw std::runtime_error("Benchmark preset must be standard or pace120.");
            }
            else if(arg=="--renderer" && i+1<argc){
                requestedBackend=parseBackend(argv[++i]);
                explicitBackend=true;
            }
            else if(arg=="--render-scale" && i+1<argc){
                explicitRenderScale=true;
                const std::string_view value=argv[++i];
                const auto result=std::from_chars(value.data(),value.data()+value.size(),renderPercent);
                if(result.ec!=std::errc{} || result.ptr!=value.data()+value.size() || renderPercent<25 || renderPercent>200)
                    throw std::runtime_error("Render scale must be between 25 and 200.");
            }
            else if(arg=="--software"){
#ifdef _WIN32
                throw std::runtime_error("Software mode is available on Linux. Use --windowed on Windows.");
#else
                setenv("LIBGL_ALWAYS_SOFTWARE","1",1);
#endif
            }
            else if(arg=="--world" && i+1<argc)data=argv[++i];
            else if(arg=="--save" && i+1<argc){save=argv[++i];explicitSave=true;}
            else if(arg=="--smoke" && i+1<argc)smoke=argv[++i];
            else if(arg=="--preview-menu" && i+1<argc){smoke=argv[++i];menuPreview=true;}
            else if(arg=="--verify-fractal" && i+1<argc){smoke=argv[++i];modernPreview=fractalTest=true;}
            else if(arg=="--verify-world-threads" && i+1<argc){smoke=argv[++i];modernPreview=worldThreadTest=true;}
            else if(arg=="--verify-horror-generated")generatedHorrorTest=true;
            else if(arg=="--verify-horror" && i+1<argc){smoke=argv[++i];modernPreview=horrorVerify=true;}
            else if(arg=="--preview-realms" && i+1<argc){smoke=argv[++i];modernPreview=realmPreview=true;}
            else if(arg=="--preview-north" && i+1<argc){smoke=argv[++i];modernPreview=northPreview=true;}
            else if(arg=="--preview-goblin" && i+1<argc){smoke=argv[++i];modernPreview=goblinPreview=true;}
            else if(arg=="--preview-fortress" && i+1<argc){smoke=argv[++i];modernPreview=fortressPreview=true;}
            else if(arg=="--preview-district" && i+1<argc){smoke=argv[++i];modernPreview=districtPreview=true;}
            else if(arg=="--preview-witness" && i+1<argc){smoke=argv[++i];modernPreview=witnessPreview=true;}
            else if(arg=="--preview-modern" && i+1<argc){smoke=argv[++i];modernPreview=true;}
            else if(arg=="--preview-graphics" && i+1<argc){smoke=argv[++i];modernPreview=graphicsPreview=true;}
            else if(arg=="--help"){
                std::cout<<"!Scale "<<scaleversion::Current<<"\n  --windowed     Start in a window\n  --software     Use the Mesa software renderer\n  --check-install  Check all bundle files without a display\n  --no-save      Play a temporary session\n  --coop-host sc1/IP:PORT/TOKEN  Host an explicit LAN session\n  --coop-join sc1/IP:PORT/TOKEN  Join a temporary host replica\n  --coop-voice-key-file PATH   Explicit encrypted voice, listen-only by default\n  --coop-voice-mode listen|ptt|open   Opt into capture by PTT or open mic\n  --coop-voice-device NAME    Optional SDL microphone name\n"
                    "  --world PATH   Read terrain files from PATH\n  --save PATH    Open this save directly\n"
                    "  --self-test    Verify the game model and fortress geometry\n"
                    "  --campaign-swim-test  Verify campaign water movement without a display or save\n"
                    "  --campaign-sub-test   Verify campaign scout boarding, helm, and egress\n"
                    "  --campaign-sub-play-test  Verify the same route in the native campaign\n"
                    "  --verify-witness-recoil  Test Witness hit mesh, limb contacts and recovery\n"
                    "  --verify-goblin-ai  Test goblin roaming and collision in the overworld\n"
                    "  --verify-goblin-animation  Test 20/30 Hz animation and indexed geometry\n"
                    "  --leviathan-lab  Open the experimental desktop physics lab (no save)\n"
                    "  --play-test    Exercise the tutorial, shrinking and expedition in a hidden context\n"
                    "  --benchmark    Report frame times in the surface, quarry and Elderbough\n"
                    "  --benchmark-goblins  Measure an active citadel against the 120 FPS frame budget\n"
                    "  --benchmark-campaign  300 measured full-scene frames at each of zoom 0, 2, 5 (1920 x 1080)\n"
                    "  --benchmark-preset standard|pace120  Use an isolated preset for a benchmark\n"
                    "  --render-scale 25-200  Set 3D render resolution without scaling the HUD\n"
                    "  --renderer opengl|vulkan|d3d11|d3d12  Select API (experimental DX12 checks device before opening saves)\n"
                    "  --list-renderers  Show available renderer choices and fallbacks\n"
                    "  --dx-preview d3d11|d3d12  Launch real native Windows geometry + swapchain test\n"
                    "  --dx-warp --dx-hidden --dx-frames N  Preview options (WARP is software)\n"
                    "  --dx-replay PATH --dx-capture PATH  DX12 captured scene replay and final RGB PPM\n"
                    "  --dx-live-prototype --no-save  Experimental native DX12 game, no GL or save access\n"
                    "  --dx-live-smoke --dx-live-warp --no-save  Native live WARP smoke test\n"
                    "  --dx-scene-report  Validate DirectX scene packets and frustum culling without a GPU\n"
                    "  --dx-shader-check  Compile all exact native SM5 runtime shaders, no device or save\n"
                    "  --graphics-report  Inspect Vulkan queues, swapchain, RTX extension prerequisites\n"
                    "  --preview-menu PREFIX  Capture menu scene animation and test world selection\n"
                    "  --preview-realms PREFIX  Render all seven hidden realms in a temporary world\n"
                    "  --preview-graphics PREFIX  Render modern trail and graphics settings test images\n"
                    "  --verify-horror-generated  Test seeded citadel defense and natural Witness hunt\n"
                    "  --verify-horror PREFIX  Test Witness encounters, rewards and persistence in a temporary world\n"
                    "  --verify-fractal PREFIX  Verify seeded miniature worlds, transitions and persistence\n"
                    "  --render-packet-proof  Record actual frame-command receipts in isolated verification only\n"
                    "  --preview-goblin PREFIX  Render the articulated goblin in a temporary world\n"
                    "  --preview-fortress PREFIX  Render the micro fortress and its patrols\n"
                    "  --preview-district PREFIX  Render a populated territory near an arbitrary finest-scale zoom point\n"
                    "  --preview-witness FILE  Render the Witness and verify sight obstruction\n";
                return 0;
            }else throw std::runtime_error("Unknown option: "+std::string(arg));
        }
        if(coopHost&&coopJoin)throw std::runtime_error("Choose host or join, not both.");
        if(!coopRadioFile.empty()&&!coopHost)throw std::runtime_error("Radio persistence requires explicit co-op host.");
        if(coopJoin&&explicitSave)throw std::runtime_error("Guest sessions cannot open a local save.");
        if(coopHost&&!explicitSave)noSave=true;
        if(benchmarkPreset>=0 && !benchmark)throw std::runtime_error("--benchmark-preset requires a benchmark.");
        const bool hidden=dxLiveSmoke || generatedHorrorTest || !smoke.empty() || playTest || scoutPlayTest || patrolTest || startup || benchmark || witnessRecoilTest;
        interactive=!hidden && !verify && !installation;
        if(!dxLiveCapture.empty()&&!dxLiveSmoke)throw std::runtime_error("Live readback is limited to the no-save smoke test.");
        if(dxLiveWarp&&!dxLivePrototype)throw std::runtime_error("--dx-live-warp requires the native live prototype.");
        if(dxLivePrototype){
            if(!noSave||explicitSave||renderPacketProof||verify||installation||!smoke.empty()||
               generatedHorrorTest||playTest||scoutPlayTest||patrolTest||startup||benchmark||witnessRecoilTest)
                throw std::runtime_error("Live DX12 prototype requires --no-save and no other verification/save mode.");
#ifndef _WIN32
            throw std::runtime_error("Native DX12 live prototype is only available on Windows; use OpenGL on Linux.");
#endif
            if(explicitBackend&&requestedBackend!=BackendRequest::D3D12)
                throw std::runtime_error("Live DX12 prototype cannot be combined with another renderer.");
            explicitBackend=true;requestedBackend=BackendRequest::D3D12;
        }
        if(renderPacketProof&&(!noSave||(!fractalTest&&!graphicsPreview&&!worldThreadTest&&!coopProof)||smoke.empty()))
            throw std::runtime_error("--render-packet-proof requires --no-save with --verify-fractal, --verify-world-threads or --preview-graphics.");
        std::optional<renderpacket::RetainGeometry> retainedPacketGeometry;
        std::optional<renderpacket::Recorder> packetRecorder;
        if(renderPacketProof){retainedPacketGeometry.emplace();packetRecorder.emplace();}
        if(verify){campaignSwimChecks();modelTests(data);terrainStressTests(data);worldLibraryTests();overworldFortressTests(data);return 0;}
        // Unsupported native APIs must report accurately even if an asset ZIP
        // is not installed yet. Do not silently label OpenGL as Direct3D.
        // Requested backends are retained as development selections; only
        // supported backends may become ACTIVE, never silently mislabel GL.
        checkBundle(base,data);
        if(animationTest){settlement::goblinAnimationTests();return 0;}
        if(installation){
            std::cout<<"!Scale "<<scaleversion::Current<<" installation OK. Font and 128 terrain rows found.\n";
            return 0;
        }
        // Backend selection must precede SDL_Init and SDL_GL_CreateContext.
        // Graphics settings v1/v2 remain readable and default to OpenGL.
        const auto graphicsFile=noSave || save.empty()?std::filesystem::path{}:save.parent_path()/"graphics.txt";
        GraphicsOptions savedGraphics;
        if(!hidden && !graphicsFile.empty())savedGraphics.load(graphicsFile);
        if(benchmarkPreset>=0)savedGraphics.preset(benchmarkPreset);
        if(!explicitBackend)requestedBackend=static_cast<BackendRequest>(savedGraphics.backend);
        std::unique_ptr<Window> activeWindow;
        std::unique_ptr<Renderer> activeRenderer;
        std::unique_ptr<dxnative::LiveSurface> live;
#ifdef _WIN32
        const bool requestNativeGame=!dxLivePrototype&&!hidden&&requestedBackend==BackendRequest::D3D12;
        if(dxLivePrototype||requestNativeGame){
            try{
                auto attempt=std::make_unique<Window>(dxLivePrototype?true:windowed,hidden,false,false,true);
                auto gpu=std::make_unique<Renderer>(renderpacket::PacketOnly,base/"assets");
                auto surface=std::make_unique<dxnative::LiveSurface>(dxsdl::hwnd(attempt->handle),dxLiveWarp);
                if(!surface->available())throw std::runtime_error("Native DX12 window unavailable.");
                if(requestNativeGame){
                    // Prove a real device, shader pipeline, resources and Present
                    // using a disposable campaign BEFORE opening a player save.
                    // No world lock or migration backup has been touched.
                    gpu->graphics()=savedGraphics;gpu->graphics().backend=3;
                    int w=0,h=0;attempt->drawable(&w,&h);
                    if(w<=0||h<=0)throw std::runtime_error("Native drawable unavailable.");
                    {
                        Game probe(*gpu,data,{},false,true);probe.readOnly();
                        for(int j=0;j<8;++j)probe.draw(std::min(w,480),std::min(h,270));
                        gpu->refreshRecordedCanopy();
                        probe.draw(w,h);
                        const auto* packet=gpu->lastRecordedFrame();
                        if(!packet||!packet->complete)throw std::runtime_error("Native startup packet incomplete.");
                        const auto presented=surface->submit(*packet,std::cout);
                        if(presented.status!=dxnative::LiveStatus::Presented)
                            throw std::runtime_error("Native startup could not present: "+presented.detail);
                        gpu->nativeTargetFeedback(presented.sceneWidth,presented.sceneHeight,presented.samples,
                            presented.omittedShadows==0&&!presented.cachedCanopyOmitted);
                        gpu->nativeTemporalFeedback(presented.upscalerState,presented.temporalMatched);
                    }
                    gpu->refreshRecordedCanopy(); // the real campaign/picker owns its own next map
                }
                activeRenderer=std::move(gpu);activeWindow=std::move(attempt);live=std::move(surface);
                std::cout<<"!Scale: experimental native DirectX 12 game backend (no OpenGL context).\n";
            }catch(const std::exception& error){
                if(dxLivePrototype)throw;
                std::cerr<<"!Scale: native DX12 startup failed ("<<error.what()<<"). No player save opened; falling back to OpenGL 3.3.\n";
            }
        }
        if(!dxLivePrototype&&requestedBackend==BackendRequest::D3D11)
            std::cerr<<"!Scale: Direct3D 11 game backend is not implemented; using OpenGL 3.3.\n";
        if(!dxLivePrototype&&hidden&&requestedBackend==BackendRequest::D3D12)
            std::cerr<<"!Scale: native DX12 gameplay proof uses explicit --dx-live-smoke; this verification uses OpenGL.\n";
#else
        if(requestedBackend==BackendRequest::D3D11||requestedBackend==BackendRequest::D3D12)
            std::cerr<<"!Scale: native Direct3D is Windows-only; using OpenGL 3.3.\n";
#endif
        bool zinkActive=false;
#ifndef _WIN32
        MesaEnvironment mesa;
        if(requestedBackend==BackendRequest::VulkanZink){
            try{
                mesa.start();
                auto attempt=std::make_unique<Window>(windowed,hidden,!smoke.empty() && !startup,campaignBenchmark);
                if(!isZinkContext())throw std::runtime_error("Mesa Zink OpenGL-to-Vulkan driver not active");
                auto gpu=std::make_unique<Renderer>(base/"assets");
                activeRenderer=std::move(gpu);
                activeWindow=std::move(attempt);
                zinkActive=true;
                std::cout<<"!Scale renderer: OpenGL 3.3 through Mesa Zink (Vulkan translation; NOT native Vulkan/DLSS/RTX).\n";
            }catch(const std::exception& error){
                mesa.restore();
                std::cerr<<"!Scale: Vulkan/Zink start failed ("<<error.what()<<"). Falling back to native OpenGL.\n";
                // Keep the requested Vulkan backend in settings. The GL
                // fallback gets the player back into the game, and a later
                // driver/install update can make Zink usable without losing
                // the player's original choice.
            }
        }
#else
        if(requestedBackend==BackendRequest::VulkanZink)
            std::cerr<<"!Scale: native Vulkan drawing on Windows is not ready; using OpenGL 3.3 for this launch.\n";
#endif
        if(!activeRenderer){
            auto attempt=std::make_unique<Window>(windowed,hidden,!smoke.empty() && !startup,campaignBenchmark);
            auto gpu=std::make_unique<Renderer>(base/"assets");
            activeRenderer=std::move(gpu);
            activeWindow=std::move(attempt);
        }
        Window& window=*activeWindow;
        Renderer& renderer=*activeRenderer;
        if(packetRecorder)renderer.recordPackets(&*packetRecorder);
        loadCreatureVoices(base/"assets");
        renderer.graphics()=savedGraphics;
        // Keep the player's REQUESTED backend independent of the API drawing
        // this frame. This allows DX11/12 to be refined in later updates.
        renderer.graphics().backend=explicitBackend?int(requestedBackend):savedGraphics.backend;
        renderer.activeBackend(live?3:(zinkActive?1:0));
        const auto presentLive=[&](const std::filesystem::path& capture=std::filesystem::path{}){
            if(!live)return false;
            const auto* frame=renderer.lastRecordedFrame();
            if(!frame||!frame->complete)throw std::runtime_error("Packet-only native renderer returned an incomplete frame.");
            auto result=live->submit(*frame,std::cout,capture);
#ifdef _WIN32
            if(result.status==dxnative::LiveStatus::RecreateRequired){
                // Explicit prototype-only resource rebuild on topology changes.
                // No Game, simulation or save state is reset.
                live.reset();
                live=std::make_unique<dxnative::LiveSurface>(dxsdl::hwnd(window.handle),dxLiveWarp);
                renderer.refreshRecordedCanopy(); // next frame regenerates a cache absent on the new device
                result=live->submit(*frame,std::cout,capture);
            }
#endif
            if(result.status==dxnative::LiveStatus::Presented||result.status==dxnative::LiveStatus::Occluded){
                renderer.activeBackend(3);renderer.nativeTargetFeedback(result.sceneWidth,result.sceneHeight,result.samples,
                    result.omittedShadows==0&&!result.cachedCanopyOmitted);
                renderer.nativeTemporalFeedback(result.upscalerState,result.temporalMatched);
                return result.status==dxnative::LiveStatus::Presented;
            }
            if(result.status==dxnative::LiveStatus::Suspended)return false;
            throw std::runtime_error("Native DX12 live prototype could not present: "+result.detail+
                ". User saves are untouched; relaunch normally for OpenGL.");
        };
        if(dxLiveSmoke){
            Game test(renderer,data,{},false,true);test.readOnly();
            renderer.graphics().preset(1);
            if(dxLiveTemporal)renderer.graphics().upscaler=1;
            // Warm real streamed chunks with CPU packet draws before the
            // measured native submits; do not present or count warmup frames.
            for(int j=0;j<18;++j)test.draw(480,270);
            renderer.refreshRecordedCanopy(); // warm packets were never submitted to a native device
            Motion move;move.ahead=.35;
            const auto smokeStart=std::chrono::steady_clock::now();
            for(int i=0;i<3;++i){
                test.look(3.,0.);test.update(1./60.,move);test.draw(960,540);
                if(!presentLive(i==2?dxLiveCapture:std::filesystem::path{})||renderer.activeBackend()!=3)throw std::runtime_error("Native live frame was not submitted.");
                if(dxLiveTemporal&&renderer.nativeUpscalerState()<2)throw std::runtime_error("Temporal proof did not run actual reconstruction.");
            }
            if(dxLiveTemporal){
                if(!renderer.nativeTemporalMatched())throw std::runtime_error("Temporal proof has no actual previous-frame correspondence.");
                if(!dxLiveCapture.empty()){
                    test.showGraphicsForProof();test.draw(960,540);
                    auto menu=dxLiveCapture;menu+=".menu.ppm";
                    if(!presentLive(menu))throw std::runtime_error("Temporal graphics menu was not presented.");
                }
                std::cout<<"PASS native temporal smoke: actual moving-frame history and graphics status\n";
            }
            const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-smokeStart).count();
            std::cout<<"PASS native DX12 live game: three actual moving campaign frames (experimental, no GL context, no save)\n"
                     <<"Measured entire three-frame smoke wall time including CPU updates, GPU waits and readback: "<<elapsed<<" ms (not a sustained FPS benchmark).\n";
            return 0;
        }
        // Preserve the player's saved resolution. --render-scale is applied
        // below only when explicitly requested, never on every launch.
        if(explicitRenderScale)renderer.renderScale(renderPercent);
        SDL_StopTextInput();
        if(hidden){
            if(menuPreview){worldPickerPlayTests(renderer,smoke);return 0;}
            if(patrolTest){
                Game patrol(renderer,data,{},false,true);
                patrol.verifyGoblinPatrol();return 0;
            }
            Game game(renderer,data,startup&&!noSave?save:std::filesystem::path{},startup&&!noSave,modernPreview || benchmark || scoutPlayTest || witnessRecoilTest || generatedHorrorTest);
            if(coopProof){game.verifyCoopRender(data,smoke);return 0;}
            if(fractalTest){game.verifyFractal(data,smoke);return 0;}
            if(worldThreadTest){game.verifyWorldThreads(data,smoke);return 0;}
            if(scoutPlayTest){game.verifyCampaignScout();return 0;}
            if(generatedHorrorTest){game.verifyHorrorGenerated();return 0;}
            if(witnessRecoilTest){game.verifyWitnessRecoil();return 0;}
            if(playTest){
                game.verifySession(data);
                worldPickerPlayTests(renderer);
                {
                    Game modern(renderer,data,{},false,true);
                    modern.verifyModern(data);
                }
                Game scout(renderer,data,{},false,true);
                scout.verifyCampaignScout();
            }else if(horrorVerify)game.verifyHorror(smoke);
            else if(campaignBenchmark){
                int w=0,h=0;window.drawable(&w,&h);
                if(w!=1920||h!=1080)throw std::runtime_error("Campaign profile requires a real 1920x1080 drawable.");
                using GetString=const unsigned char*(*)(unsigned);
                const auto get=reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
                if(get){const auto* bytes=get(0x1f01);if(bytes)std::cout<<"GL_RENDERER="<<bytes<<'\n';}
                game.benchmarkCampaign(w,h,[&]{SDL_GL_SwapWindow(window.handle);});
            }
            else if(goblinBenchmark)game.benchmarkGoblins();
            else if(benchmark)game.benchmark();
            else if(startup){
                game.readOnly();
                for(int i=0;i<16;i++){game.update(1.0/60,{});game.draw(1280,720);}
                if(!smoke.empty())game.capture(smoke);
                std::cout<<"Loaded the save and rendered initial gameplay.\n";
            }else if(realmPreview)game.previewRealms(smoke);
            else if(northPreview)game.previewNorth(smoke);
            else if(fortressPreview)game.previewFortress(smoke);
            else if(districtPreview)game.previewMicroDistrict(smoke);
            else if(goblinPreview)game.previewGoblin(smoke);
            else if(witnessPreview)game.previewWitness(smoke);
            else if(graphicsPreview)game.previewGraphics(smoke);
            else if(modernPreview)game.previewModern(smoke);
            else{
                game.smoke(smoke);
                worldPickerPlayTests(renderer,smoke);
                std::cout<<"Rendered the world picker, terrain, menus, entities and hidden worlds.\n";
            }
            return 0;
        }
        const auto sharedControls=save.parent_path()/"controls";
        auto appliedGraphics=renderer.graphics();
        if(window.context)SDL_GL_SetSwapInterval(appliedGraphics.vsync);
        const bool selectWorld=!coopHost&&!coopJoin&&!explicitSave && !noSave && !save.empty();
        if(selectWorld){
            save=save.parent_path()/"campaigns"/"0.6.0"/"world.save";
        }
        input::Bindings bindings(noSave || save.empty()?std::filesystem::path{}:sharedControls);
        // Separate configuration preserves keyboard mappings and all old saves.
        gamepad::Bindings gamepadBindings(noSave || save.empty()?std::filesystem::path{}:
                                          std::filesystem::path(sharedControls.string()+".gamepad"));
        std::unique_ptr<SaveLock> lock;
        std::unique_ptr<Game> game;
        std::unique_ptr<WorldPicker> picker;
        std::filesystem::path activeSave;
        if(explicitVoiceSettings&&((!coopHost&&!coopJoin)||coopVoiceKeyFile.empty()))
            throw std::runtime_error("Explicit co-op session and separate private --coop-voice-key-file are required for voice.");
        const auto openWorld=[&](const std::filesystem::path& path,std::unique_ptr<SaveLock> owned=nullptr){
            if(!owned)owned=std::make_unique<SaveLock>(path);
            if(!coopHost&&!coopJoin&&!campaign_save::preserveLegacyBackup(path))
                throw std::runtime_error("Could not protect the old world before migration. Original kept intact; check storage and the migration backup.");
            auto next=std::make_unique<Game>(renderer,data,path,!coopJoin,selectWorld || noSave || bool(coopHost) || bool(coopJoin));
            if(selectWorld){
                const auto options=WorldLibrary(save).list();
                const auto chosen=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.save==path;});
                next->enableWorldPicker(chosen==options.end()?"Expedition":chosen->name);
            }
            if(coopHost)next->readOnly();
            if(coopHost&&!next->startCoopHost(coopHost->address,coopHost->token,false))
                throw std::runtime_error("Could not host co-op session at the requested local address.");
            if(!coopRadioFile.empty()&&!next->configureCoopRadios(coopRadioFile))throw std::runtime_error("Radio state file rejected (same world, .scale-radio required).");
            if(coopJoin){
                std::random_device rng;
                const uint64_t nonce=(uint64_t(rng())<<32)^uint64_t(rng());
                if(!nonce||!next->startCoopGuest(*coopJoin,nonce))
                    throw std::runtime_error("Could not open guest co-op session.");
            }
            if(explicitVoiceSettings){
                auto key=scale::voice::loadKey(coopVoiceKeyFile);
                if(!key)throw std::runtime_error("Private voice key file must contain exactly 64 hexadecimal characters.");
                const bool enabled=next->enableCoopVoice(*key,coopVoiceSettings);
                scale::voice::wipeKey(*key);
                if(!enabled)throw std::runtime_error("Could not enable encrypted co-op voice.");
            }
            next->useBindings(bindings);
            next->useGamepadBindings(gamepadBindings);
            activeSave=path;
            lock=std::move(owned);
            game=std::move(next);
        };
        if(selectWorld){
            picker=std::make_unique<WorldPicker>(renderer,save);
            picker->setUpdaterRoot(base);
            if(!hidden)checkStableReleasesAtMenu(base);
        }
        else openWorld(noSave?std::filesystem::path{}:save);

        Controller controller;
        controller.useBindings(gamepadBindings);
        gamepad::MenuNavigator menuNavigation;
        input::SprintLatch sprint;
        gamepad::GyroMotion gyroMotion;
        int gyroContext=0;
        double viewHeldSeconds=0,menuWheelCarry=0;
        auto viewController=controller.connectionRevision();
        bool viewWasDown=false,viewOpenedWheel=false,viewArmed=false;
        bool running=true,captured=false,fullscreen=window.fullscreen;
        int exitCode=0;
        bool focused=(SDL_GetWindowFlags(window.handle)&0x200)!=0;
        auto last=std::chrono::steady_clock::now();
        // The main menu must keep discovering releases even if nobody opens
        // a world or restarts the game. This is purely asynchronous staging:
        // it never activates an executable while a game owns its saves.
        constexpr auto MenuUpdateRefresh=std::chrono::seconds(90);
        auto nextMenuUpdateCheck=last+MenuUpdateRefresh;
        while(running){
            SDL_Event event{};
            int motionX=0,motionY=0;
            bool mouseMoved=false,suspendedThisFrame=false;
            std::array<int,16> clicks{};
            std::size_t clickCount=0;
            bool padFireEdge=false,padAimEdge=false;
            const auto gameInput=[&](int code){
                using namespace platform;
                if(code==F7){
                    const int current=renderer.renderScale();
                    const int next=current>85?85:current>70?70:current>55?55:100;
                    renderer.renderScale(next);
                    const std::string label="3D resolution "+std::to_string(next)+" percent";
                    if(game)game->renderMessage(label);
                    else picker->error(label);
                }else if(code==F11){
                    const bool want=!fullscreen;
                    if(SDL_SetWindowFullscreen(window.handle,want?Fullscreen:0)==0){
                        fullscreen=want;
                        if(captured)window.capture(true);
                    }
                }else if(picker)picker->key(code);
                else if(code==input::WheelUp || code==input::WheelDown)
                    game->wheel(code==input::WheelUp?1:-1);
                else if(code==F8){
                    window.preferWarp=!window.preferWarp;
                    if(captured)window.capture(true);
                    motionX=motionY=0;
                    game->mouseMode(window.useWarp);
                    mouseMoved=false;
                }else if(code>=input::Primary && code<=input::Secondary){
                    if(captured && clickCount<clicks.size())clicks[clickCount++]=code-input::FirstMouse;
                }else if(code && code<input::FirstMouse)game->key(code);
            };
            controller.advancedGestures(game&&game->advancedTouch(),game&&game->surveyTouchActive(),game?game->touchGain():1.);
            controller.beginFrame();
            while(running&&SDL_PollEvent(&event)){
                using namespace platform;
                switch(event.type){
                case Quit:
                    if(game&&!game->save()){
                        game->renderMessage("Could not save this world. Closed nothing; try again after checking storage.");
                        break;
                    }
                    if(game)game->readOnly(); // Already committed; don't write twice on shutdown.
                    running=false;break;
                case ControllerAdded:case ControllerRemoved:
                    controller.reconnect();break;
                case ControllerRemapped:
                    if(controller.mappingChanged(event.cdevice.which)){
                        viewHeldSeconds=0;viewWasDown=viewArmed=false;
                        if(game&&viewOpenedWheel)game->cancelCommandWheel();
                        viewOpenedWheel=false;
                        menuNavigation.reset();gyroMotion.reset();gyroContext=0;
                    }
                    break;
                case ControllerTouchpadDown:case ControllerTouchpadMotion:case ControllerTouchpadUp:
                    controller.touchEvent(event.ctouchpad);break;
                case ControllerSensorUpdate:controller.sensorEvent(event.csensor);break;
                case ControllerButtonDown:case ControllerButtonUp:
                    controller.buttonEvent(event.cbutton);break;
                case platform::Window:
                    if(event.window.event==12)focused=true;
                    if(event.window.event==13){
                        focused=false;suspendedThisFrame=true;controller.suspendInput();gyroMotion.reset();gyroContext=0;
                        viewHeldSeconds=0;viewWasDown=viewOpenedWheel=viewArmed=false;
                        menuNavigation.reset();menuWheelCarry=0.;
                        if(game){game->cancelCommandWheel();if(game->remapping())game->key(platform::Escape);}
                        if(captured){captured=false;window.capture(false);}
                        motionX=motionY=0;mouseMoved=false;
                        clickCount=0;padFireEdge=padAimEdge=false;
                        sprint.reset();
                    }
                    break;
                case platform::Motion:
                    if(!focused)break;
                    if(captured){motionX+=event.motion.xrel;motionY+=event.motion.yrel;mouseMoved=true;}
                    else if(game && game->inspectingObject()){
                        if(event.motion.state & 1)
                            game->rotateInspection(event.motion.xrel*.008,-event.motion.yrel*.008);
                    }
                    else if(game && game->commandWheelOpen()){
                        int lw,lh,w,h;
                        SDL_GetWindowSize(window.handle,&lw,&lh);
                        window.drawable(&w,&h);
                        if(lw>0 && lh>0 && w>0 && h>0)
                            game->pointCommandWheel(float(event.motion.x)*w/lw,
                                                    float(event.motion.y)*h/lh);
                    }
                    else if(game && game->navigating()){
                        int logicalW,logicalH,w,h;
                        SDL_GetWindowSize(window.handle,&logicalW,&logicalH);
                        window.drawable(&w,&h);
                        if(logicalW>0 && logicalH>0 && w>0 && h>0)
                            game->menuHover(float(event.motion.x)*w/logicalW,float(event.motion.y)*h/logicalH);
                    }
                    break;
                case ButtonDown:{
                    if(!focused)break;
                    menuWheelCarry=0.;
                    const int code=input::FirstMouse+event.button.button;
                    if(game && game->remapping())game->bindInput(code);
                    else if((picker || (game && game->navigating())) && event.button.button==1){
                        int logicalW,logicalH,w,h;
                        SDL_GetWindowSize(window.handle,&logicalW,&logicalH);
                        window.drawable(&w,&h);
                        if(logicalW>0 && logicalH>0 && w>0 && h>0){
                            const float x=float(event.button.x)*w/logicalW,y=float(event.button.y)*h/logicalH;
                            if(picker)picker->click(x,y,w,h);
                            else{
                                if(game->commandWheelOpen())game->executeCommandWheel();
                                else game->settingsClick(x,y,w,h);
                                if(game->consumeFullscreenMenuToggle())gameInput(platform::F11);
                            }
                        }
                    }else if(game && (game->commandWheelOpen() || game->inspectingObject())){
                        // Thumb-button mappings stay active inside their
                        // overlays even after normal mouse capture is released.
                        const int mapped=bindings.logical(code);
                        if(mapped==platform::T || mapped==platform::K)game->key(mapped);
                    }else if(captured)gameInput(bindings.logical(code));
                    break;
                }
                case TextInput:
                    if(focused&&picker)picker->text(event.text.text);
                    else if(focused&&game&&game->coopTextActive())game->coopText(event.text.text);
                    break;
                case Wheel:{
                    if(!focused)break;
                    double amount=event.wheel.preciseY?event.wheel.preciseY:event.wheel.y;
                    if(!std::isfinite(amount))break;
                    if(event.wheel.direction==1)amount=-amount;
                    if(picker)picker->wheel(amount);
                    else if(game && game->remapping() && amount!=0){
                        // Binding capture takes precedence over settings
                        // scrolling, so wheel directions are actually bindable.
                        game->bindInput(amount>0?input::WheelUp:input::WheelDown);
                    }
                    else if(game && game->navigating() &&
                            !game->commandWheelOpen() && !game->inspectingObject() &&
                            amount!=0){
                        // UI scroll stays in the active menu. Do not pass it
                        // through to world-scale changes or material cycling.
                        const int steps=menu_frame_input::wheelSteps(menuWheelCarry,amount);
                        if(steps)game->menuScroll(steps);
                    }
                    else if(amount!=0){
                        const int code=amount>0?input::WheelUp:input::WheelDown;
                        if(game->remapping())game->bindInput(code);
                        else {
                            const int action=bindings.logical(code);
                            if(action==input::WheelUp || action==input::WheelDown)
                                game->wheel((action==input::WheelUp?1:-1)*std::abs(amount));
                            else gameInput(action);
                        }
                    }
                    break;
                }
                case KeyDown:{
                    if(!focused)break;
                    menuWheelCarry=0.;
                    const int code=event.key.keysym.scancode;
                    if(game&&game->coopTextActive()&&(event.key.keysym.mod&0x00c0)){
                        if(code==platform::V){game->coopPaste();break;}
                        if(code==platform::A){game->coopSelectAllText();break;}
                    }
                    if(event.key.repeat){
                        if(picker && code==Backspace)picker->key(code);
                        else if(game&&game->coopTextActive()&&code==Backspace)game->key(code);
                        else if(game && game->navigating() && !game->remapping() &&
                                (code==Up || code==Down || code==Left || code==Right))
                            game->menuInput(code,bindings.logical(code));
                        // Never repeat one-shot gameplay actions like weapon
                        // swaps, flashlights, zoom modes or the command wheel.
                        break;
                    }
                    if(picker)gameInput(code);
                    else if(game->remapping())game->bindInput(code);
                    else if(code==platform::Escape)game->key(code);
                    else if(game->cooperative()&&!game->navigating()&&
                            (code==F4||code==F5||code==F6||code==F9||code==F10||code==F12||code==G))
                        game->key(code); // explicit co-op controls, not discarded as unmapped keys

                    else if(game->navigating()){
                        const int action=bindings.logical(code);
                        if(action==F7 || action==F8 || action==F11)gameInput(action);
                        else game->menuInput(code,action);
                    }else if(code==bindings.physical(Space) && !bindings.logical(RAlt) &&
                        SDL_GetKeyboardState(nullptr)[RAlt])
                        game->key(V);
                    else gameInput(bindings.logical(code));
                    break;
                }
                }
            }
            const auto now=std::chrono::steady_clock::now();
            const double elapsed=std::chrono::duration<double>(now-last).count();
            const double dt=std::clamp(elapsed,0.001,0.075);
            last=now;
            const bool wheelContext=game && game->commandWheelOpen();
            controller.sample(focused,game && (captured||wheelContext) &&
                (!game->navigating()||wheelContext),
                picker || (game && game->navigating() && !wheelContext));
            controller.updateTouchHold(dt);
            if(viewController!=controller.connectionRevision()){
                if(game&&viewOpenedWheel)game->cancelCommandWheel();
                viewHeldSeconds=0;viewWasDown=viewOpenedWheel=viewArmed=false;
                menuNavigation.reset();
                viewController=controller.connectionRevision();
            }
            // Losing focus cancels a pending bind. Otherwise returning from
            // alt-tab with a held button could silently assign that button.
            if(!focused && game && game->remapping())game->key(platform::Escape);
            // Capture raw buttons only after a full release of the button
            // used to enter capture mode. This also disables normal UI routing.
            const bool capturingPad=focused && game && game->controllerRemapping();
            const int newGamepadCode=controller.capturePhysical(capturingPad);
            if(capturingPad && newGamepadCode>=0)
                game->bindGamepadInput(newGamepadCode);
            if(game){
                game->setGamepadConnected(controller.connected());
                game->setTouchpadAvailable(controller.hasTouchSurface());
                const auto& gyro=controller.gyroSample();
                game->setGyroStatus(gyro.available,gyro.streaming);
                game->setNorthTouchCursor(focused&&controller.touchDown(),controller.touchX(),controller.touchY());
                // An SDL gesture can move and release entirely within one
                // frame. Apply its FINAL direction, including the cancel zone,
                // before executing the wheel action.
                if(focused&&game->commandWheelOpen() &&
                   (controller.commandWheelHeld() || controller.commandWheelReleased()))
                    game->selectCommandWheel(controller.commandWheelDirection());
                if(focused&&controller.commandWheelReleased() && game->commandWheelOpen()){
                    // Cancel takes priority over release in the same frame.
                    if(controller.pressed(Controller::Back) ||
                       controller.pressed(Controller::Start))game->cancelCommandWheel();
                    else game->executeCommandWheel();
                }
                else if(controller.commandWheelStarted() && captured && !game->voicePTT())
                    game->openCommandWheel();
            }
            // Quick View/Create = inventory, hold = command wheel.
            // The same menu is available on keyboard T and the touchpad hold.
            const bool viewNow=controller.held(Controller::View);
            // Only a fresh View/Create press can arm its long hold.
            // Returning from alt-tab with the button held is not a new press.
            if(game && focused && captured && !game->navigating() &&
               controller.pressed(Controller::View)){
                viewHeldSeconds=0;viewOpenedWheel=false;viewArmed=viewNow;
                if(!viewNow)game->key(platform::Tab);
            }
            if(game && focused && captured && !game->navigating() &&
               viewNow && viewArmed && !viewOpenedWheel){
                viewHeldSeconds+=dt;
                if(viewHeldSeconds>=.42){
                    game->openCommandWheel();
                    viewOpenedWheel=game->commandWheelOpen();
                }
            }
            if(viewWasDown && !viewNow){
                if(game && viewArmed && viewOpenedWheel && game->commandWheelOpen()){
                    const bool cancel=controller.pressed(Controller::Back) ||
                        controller.pressed(Controller::Start);
                    if(focused && !cancel)game->executeCommandWheel();
                    else game->cancelCommandWheel();
                }else if(game && viewArmed && !viewOpenedWheel && !game->navigating() && focused)
                    game->key(platform::Tab);
                viewHeldSeconds=0;viewOpenedWheel=viewArmed=false;
            }
            // Neither a touch-held nor View-held command may execute after
            // losing window focus. Close the wheel rather than retaining it.
            if(game && !focused && game->commandWheelOpen())game->cancelCommandWheel();
            if(!game || !focused || (!captured && !viewOpenedWheel)){
                viewHeldSeconds=0;viewOpenedWheel=viewArmed=false;
            }
            viewWasDown=viewNow;
            using Pad=Controller;
            const bool menuActive=focused && controller.connected() &&
                !(game && game->remapping()) && (picker ||
                (game && game->navigating() &&
                 !game->commandWheelOpen() && !game->inspectingObject()));
            const auto menuMove=menuNavigation.step(
                controller.axis(0),controller.axis(1),
                controller.held(Pad::DUp)||controller.pressed(Pad::DUp),
                controller.held(Pad::DDown)||controller.pressed(Pad::DDown),
                controller.held(Pad::DLeft)||controller.pressed(Pad::DLeft),
                controller.held(Pad::DRight)||controller.pressed(Pad::DRight),
                dt,menuActive);
            if(game && capturingPad){
                // Options/Menu is always a recoverable Cancel, regardless
                // of the player's custom gamepad layout.
                if(controller.pressed(Pad::Start))game->key(platform::Escape);
            }else if(game && game->commandWheelOpen()){
                if(controller.pressed(Pad::Back) || controller.pressed(Pad::Start))
                    game->cancelCommandWheel();
                else{
                    const double x=controller.axis(2),y=controller.axis(3);
                    if(std::hypot(x,y)>.44){
                        const double angle=std::atan2(-y,x);
                        const int index=(int(std::lround(angle*3./3.141592653589793))+6)%6;
                        game->selectCommandWheel(index);
                    }
                    if(controller.pressed(Pad::DUp))game->key(platform::Up);
                    if(controller.pressed(Pad::DDown))game->key(platform::Down);
                    if(controller.pressed(Pad::DLeft))game->key(platform::Left);
                    if(controller.pressed(Pad::DRight))game->key(platform::Right);
                    if(controller.pressed(Pad::Jump) || controller.touchpadClicked())
                        game->executeCommandWheel();
                }
            }else if(game && game->inspectingObject()){
                if(controller.pressed(Pad::Back) || controller.pressed(Pad::Start) ||
                   controller.pressed(Pad::Jump))game->key(platform::Escape);
                else{
                    game->rotateInspection(controller.axis(2)*dt*2.6,
                                           -controller.axis(3)*dt*2.6);
                    if(controller.pressed(Pad::DLeft))game->key(platform::Left);
                    if(controller.pressed(Pad::DRight))game->key(platform::Right);
                    if(controller.pressed(Pad::DUp))game->key(platform::Up);
                    if(controller.pressed(Pad::DDown))game->key(platform::Down);
                }
            }else if(focused&&(picker || (game && game->navigating()))){
                // SDL gamepad slots: Xbox A/B/X/Y = PS5 Cross/Circle/Square/Triangle.
                // Left stick and D-pad share deliberate, repeatable menu
                // directions; they never drive menus while exploring.
                // Key capture accepts actual keyboard/mouse events, not
                // synthesized navigation keys from a held gamepad. B/Circle
                // can still cancel capture without assigning a new binding.
                const auto menuKey=[&](int key){
                    if(picker)picker->key(key);
                    else if(!game->remapping() || key==platform::Escape)game->key(key);
                };
                // One menu action per frame. If Back and Confirm are
                // reported together, Back must not also install or buy.
                const auto swipe=game&&game->northTerminalOpen()?Pad::Swipe::None:controller.swipe();
                const auto action=menu_frame_input::select(
                    controller.pressed(Pad::Back)||controller.pressed(Pad::Start),
                    controller.pressed(Pad::Jump)||controller.touchpadClicked(),
                    game&&controller.pressed(Pad::View),
                    menuMove!=gamepad::MenuDirection::None,swipe!=Pad::Swipe::None);
                using enum menu_frame_input::Action;
                bool advancedConsumed=false;
                if(game&&game->advancedTouch()&&game->surveyTouchActive()&&action!=Cancel){
                    const auto [panX,panY]=controller.mapPan();
                    game->touchGesture(controller.zoomSteps(),panX,panY);
                    if(action==Gesture)advancedConsumed=game->touchTab(swipe==Pad::Swipe::PreviousMaterial||swipe==Pad::Swipe::Day?-1:1);
                    else if(controller.touchpadClicked())advancedConsumed=game->touchQuickPing();
                }
                switch(advancedConsumed?None:action){
                    case Cancel:menuKey(platform::Escape);break;
                    case Confirm:menuKey(platform::Enter);break;
                    case Cycle:menuKey(platform::Tab);break;
                    case Direction:switch(menuMove){
                        case gamepad::MenuDirection::Up:menuKey(platform::Up);break;
                        case gamepad::MenuDirection::Down:menuKey(platform::Down);break;
                        case gamepad::MenuDirection::Left:menuKey(platform::Left);break;
                        case gamepad::MenuDirection::Right:menuKey(platform::Right);break;
                        default:break;
                    }break;
                    case Gesture:switch(swipe){
                        case Pad::Swipe::Day:menuKey(platform::Up);break;
                        case Pad::Swipe::Night:menuKey(platform::Down);break;
                        case Pad::Swipe::PreviousMaterial:menuKey(platform::Left);break;
                        case Pad::Swipe::NextMaterial:menuKey(platform::Right);break;
                        default:break;
                    }break;
                    case None:break;
                }
            }else if(game && focused){
                if(controller.pressed(Pad::Start))game->key(platform::Escape);
                else if(captured){
                    if(controller.pressed(Pad::Back))game->controllerInteractOrAscend();
                    if(controller.pressed(Pad::Context))game->controllerContextAction();
                    if(controller.pressed(Pad::Weapon))game->key(platform::X);
                    if(controller.pressed(Pad::Grow))game->wheel(-1);
                    if(controller.pressed(Pad::Shrink))game->wheel(1);
                    padFireEdge=controller.pressed(Pad::Fire);
                    // LT remains aim while armed; unarmed LT is place/interact.
                    padAimEdge=controller.pressed(Pad::Aim);
                    if(controller.pressed(Pad::DDown))game->key(platform::F);
                    if(controller.pressed(Pad::DUp))game->key(platform::M);
                    if(controller.pressed(Pad::DLeft))game->key(platform::LeftBracket);
                    if(controller.pressed(Pad::DRight))game->key(platform::RightBracket);
                    switch(controller.swipe()){
                        case Pad::Swipe::Day:game->setDaytime(true);break;
                        case Pad::Swipe::Night:game->setDaytime(false);break;
                        case Pad::Swipe::PreviousMaterial:game->key(platform::LeftBracket);break;
                        case Pad::Swipe::NextMaterial:game->key(platform::RightBracket);break;
                        case Pad::Swipe::Map:game->key(platform::M);break;
                        case Pad::Swipe::Flashlight:game->key(platform::F);break;
                        case Pad::Swipe::None:break;
                    }
                    if(controller.scrubSteps()!=0)game->shiftSolarTime(controller.scrubSteps());
                    if(game->advancedTouch())game->touchGesture(controller.zoomSteps(),0,0);
                    // Click on release; no click action after swipes. Xbox L3+R3 still toggles.
                    const bool sticksTime=controller.timeTogglePressed();
                    if(!game->voicePTT()){
                        if(controller.touchpadClicked() && game->advancedTouch())game->touchQuickPing();
                        else if(controller.touchpadClicked() || sticksTime)game->key(platform::P);
                    }else if(sticksTime)game->key(platform::P);
                }
            }
            // Mouse clicks already consume this request in the SDL event loop.
            // A controller can now activate the same fullscreen menu row.
            if(game && game->consumeFullscreenMenuToggle())gameInput(platform::F11);
            if(!running || (picker && picker->finished()) || (game && game->finished()))break;
            if(picker){
                if(picker->consumeCoopRequest()){
                    try{
                        auto shell=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
                        shell->readOnly();shell->enableWorldPicker("Co-op session");
                        shell->useBindings(bindings);shell->useGamepadBindings(gamepadBindings);shell->openCoopDrawer(true);
                        game=std::move(shell);lock.reset();picker.reset();
                    }catch(const std::exception& e){if(picker)picker->error(e.what());}
                    motionX=motionY=0;clickCount=0;
                }else if(auto selected=picker->lockedSelection()){
                    try{
                        openWorld(selected->save,std::move(selected->lock));
                        picker.reset();
                    }catch(const std::exception& problem){picker->error(problem.what());}
                    motionX=motionY=0;
                    clickCount=0;
                }
            }else if(game->requestsWorldPicker()){
                game.reset();
                lock.reset();
                picker=std::make_unique<WorldPicker>(renderer,save,activeSave);
                picker->setUpdaterRoot(base);
                checkStableReleasesAtMenu(base);
                nextMenuUpdateCheck=now+MenuUpdateRefresh;
            }
            const bool next=game && focused && game->wantsCapture();
            if(next!=captured){captured=next;window.capture(captured);motionX=motionY=0;mouseMoved=false;
                menuWheelCarry=0.;clickCount=0;padFireEdge=padAimEdge=false;}
            const auto* keys=SDL_GetKeyboardState(nullptr);
            const auto mouseButtons=SDL_GetMouseState(nullptr,nullptr);
            const auto held=[&](int action){return bindings.down(action,keys,mouseButtons);};
            if(captured){
                window.look(*game,motionX,motionY,mouseMoved);
            }
            if(game){
                if(focused&&!suspendedThisFrame)game->frameDuration(elapsed);
                Motion controls;
                if(captured){
                    using namespace platform;
                    controls.ahead=int(held(W))-held(S);controls.across=int(held(D))-held(A);
                    const bool flightChord=keys[RAlt]&&!bindings.logical(RAlt);
                    controls.rise=int(held(Space)&&!flightChord)-held(Q);
                    controls.crouch=held(Shift);controls.jump=held(Space)&&!flightChord;
                    // Menu confirmation, reconnection and focus restoration
                    // must not leak held gamepad actions into gameplay.
                    // Movement sticks remain analog; gameplay buttons wait
                    // for a release if held when the context was entered.
                    controls.aim=held(input::Secondary) || controller.gameplayHeld(Pad::Aim);
                    controls.fire=held(input::Primary) || controller.gameplayHeld(Pad::Fire);
                    controls.ahead=std::clamp(controls.ahead-controller.axis(1),-1.0,1.0);
                    controls.across=std::clamp(controls.across+controller.axis(0),-1.0,1.0);
                    controls.crouch|=controller.gameplayHeld(Pad::Crouch);
                    controls.brisk=sprint.update(held(Control) || controller.gameplayHeld(Pad::Sprint) ||
                        controller.gameplayTapped(Pad::Sprint),
                        std::hypot(controls.ahead,controls.across),true,dt);
                    const bool padJump=controller.gameplayHeld(Pad::Jump) ||
                        controller.gameplayTapped(Pad::Jump);
                    controls.jump|=padJump;
                    if(padJump)controls.rise=1;
                    const double x=controller.axis(2),y=controller.axis(3);
                    if(x!=0 || y!=0)game->look(x*dt*740,y*dt*650,true);
                }
                const auto& gyro=controller.gyroSample();
                const int nextGyroContext=focused && gyro.streaming?
                    (game->gyroInspectionAllowed()?2:
                     captured&&game->gyroVehicleAllowed()?3:
                     captured && game->gyroAimActive(controls.aim)?1:0):0;
                if(!gyro.streaming || !focused)gyroMotion.reset();
                if(nextGyroContext!=3||gyroContext!=3)game->resetGyroVehicle();
                // Events collected before a context transition cannot rotate
                // the newly opened view. The next batch belongs to that view.
                if(gyro.streaming && focused && nextGyroContext==gyroContext){
                    for(const auto& sample:controller.gyroTrace().samples()){
                        if(nextGyroContext==0){
                            gyroMotion.observe(sample.rates,sample.seconds);
                            continue;
                        }
                        const auto d=gyroMotion.step(sample.rates,sample.seconds,
                            nextGyroContext==1?game->gyroAimGain():nextGyroContext==3?game->gyroVehicleGain():game->gyroInspectGain(),true,
                            game->gyroYawInverted(),game->gyroPitchInverted(),game->gyroDeadZone(),game->gyroRollInverted());
                        if(nextGyroContext==1)game->applyGyroAim(d.yaw,d.pitch);
                        else if(nextGyroContext==3)game->applyGyroVehicle(d.yaw,d.pitch,d.roll);
                        else game->rotateInspection(d.yaw,d.pitch);
                    }
                }
                gyroContext=nextGyroContext;
                // Resolve all look sources before any edge-triggered world action.
                if(captured){
                    if(padFireEdge)game->button(1);
                    if(padAimEdge)game->button(3);
                    for(std::size_t i=0;i<clickCount;i++)game->button(clicks[i],held(platform::Shift));
                }
                if(!captured)sprint.reset();
                // Losing desktop focus suspends the campaign, not just its input.
                // Wall time keeps advancing, so refocusing causes no catch-up jump.
                if(focused&&!suspendedThisFrame)game->update(dt,controls,elapsed);
                game->voiceFrame(focused&&captured&&!suspendedThisFrame,keys[platform::V]||controller.touchpadVoiceHeld());
                game->coopCommsFrame(focused&&!suspendedThisFrame,dt);
            }else {
                sprint.reset();gyroMotion.reset();gyroContext=0;
                picker->update(dt);
                if(now>=nextMenuUpdateCheck){
                    nextMenuUpdateCheck=now+MenuUpdateRefresh;
                    checkStableReleasesAtMenu(base);
                }
            }
            // Returning from a world has destroyed Game and released SaveLock.
            // Only then may the launcher promote a fully staged build.
            if(picker && stagedUpdateAtMenu(base)){
                exitCode=UpdateMenuRestart;
                break;
            }
            int width,height;window.drawable(&width,&height);
            if(width>0 && height>0){
                if(game)game->draw(width,height);
                else picker->draw(width,height);
                if(live)presentLive();else if(!window.offscreen)SDL_GL_SwapWindow(window.handle);
            }
            if(renderer.graphics()!=appliedGraphics){
                if(window.context&&renderer.graphics().vsync!=appliedGraphics.vsync)SDL_GL_SetSwapInterval(renderer.graphics().vsync);
                appliedGraphics=renderer.graphics();appliedGraphics.save(graphicsFile);
            }
            const int cap=std::array<int,5>{0,30,45,60,120}[appliedGraphics.fps];
            if(!focused)std::this_thread::sleep_for(std::chrono::milliseconds(30));
            else if(cap>0)std::this_thread::sleep_until(now+std::chrono::microseconds(1000000/cap));
            else if(dt<0.008)std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return exitCode;
    }catch(const std::exception& error){reportLaunchError(error.what(),interactive);return 1;}
}
