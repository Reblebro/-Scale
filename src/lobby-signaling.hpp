#pragma once
#include "net-lobby.hpp"
#include <string>
#include <vector>
namespace scale::net {
// Minimal JSON protocol used by the Cloudflare Worker in tools/lobby-broker.
// The client opens a socket only when a request is explicitly made; constructing
// it (or a LobbyBrowser/Session) never touches the network.
struct SignalResponse {
    bool ok=false;
    int status=0;
    std::string body,error;
};
struct SignalCandidate {
    std::string peer_id;
    std::vector<Address> addresses;
};
std::string jsonEscape(std::string_view text);
std::string serializeLobbyRegistration(const LobbyInfo& info,Address mapped,const std::vector<Address>& candidates);
std::vector<DiscoveredHost> parseLobbyList(std::string_view json,double pingMs=0);
std::vector<SignalCandidate> parseGuests(std::string_view json);
std::vector<Address> parseAddressArray(std::string_view json,std::string_view key);

class SignalingClient {
    std::string baseUrl_;
    unsigned timeoutMs_=4000;
public:
    SignalingClient()=default;
    explicit SignalingClient(std::string baseUrl,unsigned timeoutMs=4000);
    void setBaseUrl(std::string baseUrl);
    const std::string& baseUrl() const{return baseUrl_;}
    void setTimeoutMs(unsigned ms){timeoutMs_=std::max(250u,std::min(ms,30000u));}
    unsigned timeoutMs() const{return timeoutMs_;}
    bool configured() const{return !baseUrl_.empty();}
    SignalResponse get(std::string_view path) const;
    SignalResponse post(std::string_view path,std::string_view body) const;
    bool registerLobby(const LobbyInfo&,Address mapped,const std::vector<Address>& candidates,
        std::vector<SignalCandidate>* guests=nullptr,std::string* error=nullptr) const;
    bool unregisterLobby(std::string_view lobbyId,std::string* error=nullptr) const;
    std::vector<DiscoveredHost> listLobbies(std::string_view query={},double pingMs=0,std::string* error=nullptr) const;
    bool exchangeCandidates(std::string_view lobbyId,bool host,std::string_view peerId,
        const std::vector<Address>& candidates,std::vector<SignalCandidate>* guests=nullptr,
        std::vector<Address>* hostCandidates=nullptr,std::string* error=nullptr) const;
};
}
