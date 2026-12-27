// Zero-config lobby naming: profile name sanitization, "Axl's World" style
// default lobby names, one-click edit bounds and LobbyInfo metadata limits.
#include "../src/lobby-signaling.hpp"
#include "../src/net-lobby.hpp"
#include "../src/player-identity.hpp"
#include "../src/coop-ui.hpp"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace scale;
using namespace scale::net;
namespace {
void setEnv(const char* name,const char* value){
#ifdef _WIN32
    _putenv_s(name,value?value:"");
#else
    if(value)setenv(name,value,1);else unsetenv(name);
#endif
}
}
int main(){
    using namespace identity;
    assert(cleanDisplayName("  axl  ")=="Axl");
    assert(cleanDisplayName("axl world")=="Axl world");
    assert(cleanDisplayName("axl\tworld")=="Axlworld"); // control bytes are stripped
    assert(cleanDisplayName("a\nb")=="Ab");
    assert(cleanDisplayName("\001\002")=="");
    assert(cleanDisplayName("  ")=="");
    assert(cleanDisplayName("A\xc3\xa9xl")=="Axl"); // non-ASCII bytes dropped
    assert(cleanDisplayName("abcdefghijklmnopqrstuvwxyz",16)=="Abcdefghijklmnop");
    assert(cleanDisplayName("abcdef",3)=="Abc");
    assert(defaultLobbyName("Axl")=="Axl's World");
    assert(defaultLobbyName("Fin")=="Fin's World");
    assert(defaultLobbyName("  ")=="Player's World");
    assert(defaultLobbyName("x")=="X's World");
    const auto longName=defaultLobbyName(std::string(64,'z'));
    assert(longName.size()==24&&longName.back()=='d');
    // Profile name env precedence drives default host and lobby names.
    setEnv("SCALE_PLAYER_NAME","  axl  ");
    assert(profilePlayerName()=="Axl");
    assert(defaultHostName()=="Axl");
    assert(defaultLobbyName()=="Axl's World");
    setEnv("SCALE_PLAYER_NAME","\001\002");
    const auto fallback=profilePlayerName();
    assert(!fallback.empty()&&fallback.size()<=16);
    for(unsigned char c:fallback)assert(c>=32&&c<127);
    // Display name is one-click editable with the shared bounded text input.
    using namespace scale::coopui;
    assert(textInput("Axl's World",32));
    assert(textInput("Fin's Bay",32));
    assert(!textInput("Axl\nWorld",32));
    assert(!textInput(std::string(33,'a'),32));

    // Lobby metadata sanitizes hostile/long names and clamps player counts.
    Lobby lobby;
    LobbyInfo raw{};
    raw.lobby_id=std::string(100,'i');
    raw.lobby_name="   ";
    raw.host_name="";
    raw.scale_mode="";
    raw.version="";
    raw.player_count=99;raw.max_players=99;raw.listed=true;
    lobby.setInfo(raw);
    auto info=lobby.info();
    assert(info.lobby_id.size()==32);
    assert(info.lobby_name=="Lobby"&&info.host_name=="Host");
    assert(info.scale_mode=="coop"&&info.version=="0.8.28");
    assert(info.max_players==4&&info.player_count==4&&info.listed);
    LobbyInfo longInfo{};
    longInfo.lobby_name=std::string(100,'x')+"\n";
    longInfo.host_name=std::string(100,'h');
    longInfo.lobby_id="";
    longInfo.player_count=0;longInfo.max_players=0;longInfo.listed=false;
    lobby.setInfo(longInfo);
    info=lobby.info();
    assert(info.lobby_name.size()<=40&&info.host_name.size()<=24);
    assert(info.max_players==1&&info.player_count==1&&!info.listed);
    // Hosting assigns a random 32-hex lobby id while preserving the editable name.
    LobbyInfo named{};
    named.lobby_name="Axl's World";named.host_name="Axl";named.listed=true;
    lobby.setInfo(named);
    assert(lobby.host({0x7f000001,0},0x1234,false,false));
    const auto hosted=lobby.info();
    assert(hosted.lobby_id.size()==32&&hosted.lobby_name=="Axl's World"&&hosted.host_name=="Axl");
    assert(hosted.player_count==1&&hosted.max_players==4&&hosted.listed);
    lobby.close();
    std::cout<<"PASS lobby profile naming: sanitized profile defaults, editable bounded names and LobbyInfo metadata limits\n";
}
