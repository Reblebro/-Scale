from pathlib import Path
p=Path(__file__).resolve().parents[1]

def change(name,old,new,count=1):
    f=p/name
    s=f.read_text()
    if s.count(old)!=count: raise RuntimeError(f'{name} expected {count}, got {s.count(old)} for {old[:90]!r}')
    f.write_text(s.replace(old,new))

# Background checks originating from menu must NOT bypass failed-release quarantine.
change('updater/Scale-Updater.ps1','    [switch]$BackgroundCheck,\n','    [switch]$BackgroundCheck,\n    [switch]$MenuCheck,\n')
change('updater/Scale-Updater.ps1',"if ($age -ge 0 -and $age -lt 3600) { return 'check-cached' }", "if ($age -ge 0 -and $age -lt $(if ($MenuCheck) { 30 } else { 3600 })) { return 'check-cached' }")
change('updater/Scale-Updater.ps1','-Delegated -BackgroundCheck:$BackgroundCheck','-Delegated -BackgroundCheck:$BackgroundCheck -MenuCheck:$MenuCheck')
change('updater/scale_update.py',"def update(root: Path, platform: str, *, get=get_release, fetch=download,\n           validator=basic_validate, force=False)", "def update(root: Path, platform: str, *, get=get_release, fetch=download,\n           validator=basic_validate, force=False, menu_check=False)")
change('updater/scale_update.py','if 0 <= age < CHECK_INTERVAL:', 'if 0 <= age < (30 if menu_check else CHECK_INTERVAL):')
change('updater/scale_update.py','    p.add_argument("--force", action="store_true", help="ignore hourly check cache")','    p.add_argument("--force", action="store_true", help="ignore hourly check cache")\n    p.add_argument("--menu-check", action="store_true", help="check after entering the main menu; retain failed-release quarantine")')
change('updater/scale_update.py','else update(args.root, platform, force=args.force))','else update(args.root, platform, force=args.force, menu_check=args.menu_check))')

# Menu check in a fire-and-forget OS process, run once on each menu entry,
# excluding gameplay, offline errors and Steam-managed installs. The
# downloaded update remains staged; the game never replaces itself.
main='src/main.cpp'
change(main,'#include "vulkan-capabilities.hpp"','#include "vulkan-capabilities.hpp"\n#include "dlss-integration.hpp"')
change(main,'#include <thread>','#include <thread>\n#include <filesystem>\n#include <string>\n#ifndef _WIN32\n#include <fcntl.h>\n#include <sys/wait.h>\n#include <sys/types.h>\n#endif')
needle='struct Window {'
new=r'''// Menu-only update discovery. A different process may download and validate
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

'''
change(main,needle,new+needle)
change(main,'        if(selectWorld)picker=std::make_unique<WorldPicker>(renderer,save);','        if(selectWorld){\n            picker=std::make_unique<WorldPicker>(renderer,save);\n            if(!hidden)checkStableReleasesAtMenu(base);\n        }')
change(main,'                picker=std::make_unique<WorldPicker>(renderer,save,activeSave);','                picker=std::make_unique<WorldPicker>(renderer,save,activeSave);\n                checkStableReleasesAtMenu(base);')
change(main,'    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--rtx-capabilities"){', '    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--dlss-readiness"){\n        dlss::reportReadiness(std::cout);\n        return 0;\n    }\n    for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--rtx-capabilities"){')

# Simple non-licensed procedural meow, sharing the existing bounded SDL mixer.
change('src/atmosphere.hpp','void footstepSound(int material,double strength,unsigned alternation);', 'void footstepSound(int material,double strength,unsigned alternation);\n// Tuxedo kitten Settings button: one short original procedural meow.\nvoid tuxedoKittenMeow();')
change('src/atmosphere.cpp','std::array<Clip,3> clips; // North, "god.", and independent footstep lane','std::array<Clip,4> clips; // North, "god.", footsteps, tuxedo kitten')
needle='void footstepSound(int material,double strength,unsigned alternation){'
new=r'''void tuxedoKittenMeow(){
    // A tiny articulated two-syllable "mrr-MEOW". Original procedural signal;
    // no copyrighted samples, external libraries or network required.
    constexpr int rate=24000,frames=rate*62/100;
    std::vector<float> clip(frames);
    double phase=0;
    for(int i=0;i<frames;i++){
        const double t=double(i)/rate;
        const bool second=t>.18;
        const double local=second?t-.18:t;
        const double pitch=second?(725.-390.*std::clamp(local/.39,0.,1.)):
                                  (360.+220.*std::clamp(local/.18,0.,1.));
        phase+=2*Pi*pitch/rate;
        const double attack=std::min(1.,local*65);
        const double release=second?std::exp(-local*5.0):std::exp(-local*7.0);
        const double envelope=attack*release*(second?1.:.46);
        const double voice=std::sin(phase)+.33*std::sin(phase*2.0)+.14*std::sin(phase*3.0);
        clip[i]=float(std::clamp(.17*envelope*voice,-.35,.35));
    }
    queueHorrorClip(3,std::move(clip),1);
}

'''
change('src/atmosphere.cpp',needle,new+needle)
change('src/game.cpp','            else if(mouseY>=y+174*s && mouseY<y+208*s)settingsPage=3;', '            else if(mouseY>=y+174*s && mouseY<y+208*s)settingsPage=3;\n            else if(mouseY>=y+211*s && mouseY<y+245*s)tuxedoKittenMeow();')
change('src/game.cpp','            if(key==G)settingsPage=3;', '            if(key==G)settingsPage=3;\n            if(key==M)tuxedoKittenMeow();')
change('src/game.cpp','    renderer.text(x+25*s,y+209*s,"ESC  Back",menuMuted,0.82f*s);', '''        // Draw a tiny tuxedo-cat face and a clickable MEOW button.
        renderer.rect(x+17*s,y+211*s,w-34*s,34*s,{.12f,.16f,.17f,.96f});
        renderer.rect(x+23*s,y+216*s,22*s,24*s,{.04f,.04f,.05f,.99f});
        renderer.rect(x+28*s,y+224*s,11*s,11*s,{.94f,.94f,.91f,.99f});
        renderer.rect(x+28*s,y+222*s,3*s,2*s,{.48f,.94f,.70f,.99f});
        renderer.rect(x+36*s,y+222*s,3*s,2*s,{.48f,.94f,.70f,.99f});
        renderer.text(x+55*s,y+218*s,"TUXEDO KITTEN     [ MEOW ]     M",creamInk,.84f*s);
        renderer.text(x+25*s,y+247*s,"ESC Back",menuMuted,0.66f*s);''')

# Use separate development version. Stable v0.7.20 is NOT modified.
change('src/scale-version.hpp','Current = "0.7.20"','Current = "0.8.1-alpha.1"')

# Compatibility with Windows SDK Escape and GitHub-normalized release filenames.
change('src/main.cpp','else if(code==Escape)game->key(code);','else if(code==platform::Escape)game->key(code);')
change('src/world-picker.cpp','if(code==Escape)','if(code==platform::Escape)',2)
change('updater/Scale-Updater.ps1',
    '$names = @("!Scale-$tag-Windows-x64-update.zip", "!Scale-$tag-Windows-x64.zip")',
    '$names = @("Scale-$tag-Windows-x64-update.zip", "Scale-$tag-Windows-x64.zip", "!Scale-$tag-Windows-x64-update.zip", "!Scale-$tag-Windows-x64.zip")')
change('updater/scale_update.py',
    '    expected = (platform_asset(latest, platform, "-update"), platform_asset(latest, platform))',
    '    legacy_names = (platform_asset(latest, platform, "-update"), platform_asset(latest, platform))\n    expected = tuple(name.removeprefix("!") for name in legacy_names) + legacy_names')
print('Applied dev v0.8.1-alpha.1 menu-only checker and kitty Settings audio.')
