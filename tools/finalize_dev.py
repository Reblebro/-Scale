from pathlib import Path
p=Path(__file__).resolve().parents[1]

def replace(name,needle,new,required=1):
 f=p/name;s=f.read_text(); assert s.count(needle)==required,(name,needle,s.count(needle));f.write_text(s.replace(needle,new))

# Apply the exact MSVC shader literal fix used in the verified v0.7.20 CI.
file=p/'src/render.cpp'
s=file.read_text()
opening='constexpr const char* fieldFragment=R"GLSL('
closing=')GLSL";'
assert s.count(opening)==1
start=s.index(opening);end=s.index(closing,start)+len(closing)
shader=s[start+len(opening):end-len(closing)]
parts=[shader[i:i+8000] for i in range(0,len(shader),8000)]
replacement=('const std::string fieldFragmentStorage =\n    ' +
   ' +\n    '.join('std::string(R"GLSL('+part+')GLSL")' for part in parts) +
   ';\nconst char* fieldFragment=fieldFragmentStorage.c_str();')
file.write_text(s[:start]+replacement+s[end:]);print('shader sections',len(parts))

replace('src/main.cpp','!Scale v0.7.20 using ', '!Scale v0.8.1-alpha.1 using ')
replace('src/main.cpp','!Scale v0.7.20 installation OK.', '!Scale v0.8.1-alpha.1 installation OK.')
replace('src/main.cpp','!Scale v0.7.20\\n  --windowed', '!Scale v0.8.1-alpha.1\\n  --windowed')
replace('src/game.cpp','''    key(Escape);if(settingsPage!=1)throw std::runtime_error("Graphics back navigation failed");
    key(Escape);key(Escape);if(settingsPage || paused)throw std::runtime_error("Graphics menu did not close");''','''    key(Escape);if(settingsPage!=1)throw std::runtime_error("Graphics back navigation failed");
    const float catScale=.75f, catX=(960-596*catScale)/2,catY=(540-258*catScale)/2;
    settingsClick(catX+125*catScale,catY+227*catScale,960,540);
    if(settingsPage!=1)throw std::runtime_error("Kitten meow click navigated away from Settings");
    image("tuxedo-kitten-settings",2);
    key(Escape);key(Escape);if(settingsPage || paused)throw std::runtime_error("Graphics menu did not close");''')
print('Applied MSVC shader fix, corrected dev version labels, and added kitten screenshot regression.')
