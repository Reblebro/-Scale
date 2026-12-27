// Offline and single-player safety: constructing a browser, signaling client
// or session never opens a socket, queries STUN/Tailscale or starts voice.
// Discovery/network sockets appear only after explicit host/join/browser calls.
#include "../src/lobby-browser.hpp"
#include "../src/lobby-signaling.hpp"
#include "../src/net-session.hpp"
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
    setEnv("SCALE_DISABLE_TAILSCALE","1");
    setEnv("SCALE_LOBBY_PEERS","");
    setEnv("SCALE_TAILSCALE_STATUS",nullptr);
    setEnv("SCALE_TAILSCALE_STATUS_FILE",nullptr);
    setEnv("SCALE_LOBBY_BROKER","off");

    // No implicit network from any default-constructed object.
    Session idle;
    assert(!idle.socketOpen()&&idle.state()==LobbyState::Offline);
    assert(!idle.guest()&&!idle.hosting()&&!idle.ready());
    assert(!idle.voiceEnabled()&&!idle.voiceKeyReady()&&!idle.automaticVoice());
    idle.pump(1000); // pumping an offline lobby is a no-op
    assert(!idle.socketOpen()&&idle.state()==LobbyState::Offline);
    idle.close();idle.close(); // idempotent
    assert(!idle.socketOpen());

    SignalingClient unconfigured;
    assert(!unconfigured.configured());
    const auto response=unconfigured.get("/v1/lobbies");
    assert(!response.ok&&response.status==0&&response.error.find("not configured")!=std::string::npos);

    LobbyBrowser browser;
    assert(!browser.brokerConfigured()&&!browser.scanner());
    assert(browser.results().empty()&&browser.wanLobbies().empty());
    browser.configure("off");
    assert(!browser.brokerConfigured()&&browser.brokerUrl().empty());
    std::string error;
    assert(!browser.refreshWan(1000,&error)&&error.empty());
    assert(browser.results().empty());
    // With broker off, Tailscale disabled and no peer env, refresh opens no
    // discovery socket and never probes the public network.
    assert(browser.refresh(1000,{},true));
    assert(!browser.scanner()&&browser.results().empty());
    // host-result cache/env were not read until an explicit refresh target.
    browser.stop();assert(!browser.scanner());
    browser.configure("");
    assert(!browser.brokerConfigured());

    // Explicit host opens a socket and derives the automatic voice key; close
    // wipes the in-memory key and closes the socket.
    Session host;
    host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(host.host({0x7f000001,0},9001,false,false));
    assert(host.socketOpen()&&host.hosting()&&host.automaticVoice()&&host.voiceKeyReady());
    assert(!host.manualVoice()&&host.voiceEnabled()); // automatic secure voice armed, no devices opened
    host.close();
    assert(!host.socketOpen()&&!host.hosting()&&!host.voiceKeyReady()&&!host.automaticVoice());
    assert(!host.voiceEnabled());

    // Explicit prepare (used by STUN/hole punching) opens the socket on demand.
    Session joining;
    assert(!joining.socketOpen());
    assert(joining.prepare({0x7f000001,0}));
    assert(joining.socketOpen());
    assert(!joining.stun(Address{0,0},1000)); // no bogus STUN server
    joining.close();
    assert(!joining.socketOpen());
    std::cout<<"PASS offline safety: no sockets or voice on construction/launch, explicit host/prepare/refresh only, and close wipes state\n";
}
