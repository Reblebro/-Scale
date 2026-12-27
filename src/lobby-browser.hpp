#pragma once
#include "lobby-signaling.hpp"
#include "net-session.hpp"
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace scale::net {
// Merges LAN broadcast, Tailscale peers and WAN broker results into one live
// list. Duplicate lobbies are collapsed by lobby_id (or endpoint when the id is
// absent), keeping the lowest measured ping and richest metadata; results are
// sorted by ascending ping.
std::vector<DiscoveredHost> mergeDiscovered(const std::vector<std::vector<DiscoveredHost>>& sources,
    bool listedOnly=true);
std::vector<DiscoveredHost> filterLobbies(const std::vector<DiscoveredHost>& lobbies,
    std::string_view query);
std::vector<Address> parseTailscaleStatus(std::string_view statusJson,uint16_t port);
// Reads SCALE_TAILSCALE_STATUS / SCALE_TAILSCALE_STATUS_FILE, or runs the local
// `tailscale status --json` command when available. Never called on launch.
std::string tailscaleStatusJson();

class LobbyBrowser {
    SignalingClient wan_;
    std::unique_ptr<Session> scanner_;
    uint64_t nonce_=0,lastProbeAt_=0,retryAt_=0;
    mutable std::string tailscaleCache_;
    mutable uint64_t tailscaleCacheAt_=0;
    mutable bool tailscaleLoaded_=false;
    std::vector<Address> probed_{};
    std::vector<DiscoveredHost> wanLobbies_{};
    std::string query_,error_;
    uint64_t startedAt_=0,lastWanAt_=0;
    uint32_t wanListedAt_=0;
    double wanPingMs_=0;
    bool wanDirty_=true,wanRequested_=false;
    std::vector<Address> combineTargets(const std::vector<Address>& lanTargets,bool includeTailscale,uint64_t now) const;
public:
    LobbyBrowser()=default;
    void configure(std::string brokerUrl);
    bool brokerConfigured() const{return wan_.configured();}
    const std::string& brokerUrl() const{return wan_.baseUrl();}
    const SignalingClient& signaling() const{return wan_;}
    // Query string filters both LAN and WAN results instantly. Changing it
    // marks the WAN list dirty so the next refresh re-queries the broker.
    void setQuery(std::string query);
    const std::string& query() const{return query_;}
    const std::string& error() const{return error_;}
    // Starts or refreshes LAN/Tailscale probes on the browser's own socket.
    // Only explicit browser/open/host/join actions call this.
    bool refresh(uint64_t now,const std::vector<Address>& lanTargets={},bool includeTailscale=true);
    void pump(uint64_t now);
    // Blocking WAN list refresh; call at a bounded interval from the UI loop
    // or directly from tests/mock brokers.
    bool refreshWan(uint64_t now,std::string* error=nullptr);
    bool wanDue(uint64_t now) const{
        if(wanDirty_)return now>=retryAt_;
        if(!wanListedAt_)return now>=retryAt_;
        return now>=lastWanAt_+4000;
    }
    std::vector<DiscoveredHost> allResults() const;
    std::vector<DiscoveredHost> results() const;
    const std::vector<DiscoveredHost>& wanLobbies() const{return wanLobbies_;}
    const Session* scanner() const{return scanner_.get();}
    SignalingClient& wanClient(){return wan_;}
    void stop(){scanner_.reset();probed_.clear();lastProbeAt_=0;}
};
}
