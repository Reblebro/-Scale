// Deployable lobby broker contract: validate the shared JS core with Node and
// verify the Cloudflare Worker/mock wiring files stay aligned with the C++
// signaling client (routes, Durable Object binding, deploy guide, caps).
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
namespace {
std::string slurp(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);
    if(!in)return {};
    std::ostringstream out;out<<in.rdbuf();return out.str();
}
void requireContains(const std::string& text,const char* needle,const char* file){
    if(text.find(needle)==std::string::npos){
        std::cerr<<"broker contract missing \""<<needle<<"\" in "<<file<<"\n";
        std::abort();
    }
}
}
int main(){
    const std::filesystem::path root="tools/lobby-broker";
    const auto core=slurp(root/"broker-core.js");
    const auto worker=slurp(root/"worker.js");
    const auto wrangler=slurp(root/"wrangler.toml");
    const auto mock=slurp(root/"mock-broker.mjs");
    const auto readme=slurp(root/"README.md");
    const auto contract=slurp(root/"contract-test.mjs");
    assert(!core.empty()&&!worker.empty()&&!wrangler.empty()&&!mock.empty()&&!readme.empty()&&!contract.empty());
    for(const char* route:{"/health","/v1/register","/v1/heartbeat","/v1/unregister","/v1/lobbies","/v1/candidates"})
        requireContains(core,route,"broker-core.js");
    for(const char* marker:{"LOBBY_TTL_MS = 20000","GUEST_TTL_MS = 20000","MAX_BODY_BYTES = 8192",
        "MAX_CANDIDATES = 12","createStore","hydrateStore","serializeStore","validAddress","CORS_HEADERS",
        "lobby_name","host_name","player_count","listed"})
        requireContains(core,marker,"broker-core.js");
    for(const char* marker:{"class LobbyStore","LOBBY_STORE","idFromName('global')","hydrateStore","serializeStore"})
        requireContains(worker,marker,"worker.js");
    for(const char* marker:{"main = \"worker.js\"","class_name = \"LobbyStore\"","new_sqlite_classes = [\"LobbyStore\"]"})
        requireContains(wrangler,marker,"wrangler.toml");
    for(const char* marker:{"handleRequest","createMockServer","MAX_BODY_BYTES"})
        requireContains(mock,marker,"mock-broker.mjs");
    for(const char* marker:{"1-minute deploy","wrangler deploy","SCALE_LOBBY_BROKER","stun.cloudflare.com:3478",
        "/v1/lobbies?q=name","20 seconds"})
        requireContains(readme,marker,"README.md");
#ifdef _WIN32
    const bool haveNode=std::system("node --version >NUL 2>&1")==0;
#else
    const bool haveNode=std::system("node --version >/dev/null 2>&1")==0;
#endif
    if(haveNode){
        if(std::system("node tools/lobby-broker/contract-test.mjs")!=0){
            std::cerr<<"broker-core.js contract test failed\n";return 1;
        }
    }else{
        std::cout<<"SKIP node broker-core.js contract (node not installed)\n";
    }
    std::cout<<"PASS broker contract: Worker routes, Durable Object binding, deploy docs and shared broker-core protocol\n";
}
